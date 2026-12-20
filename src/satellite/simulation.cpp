#include "datapump/satellite/simulation.hpp"
#include "datapump/satellite/region.hpp"
#include "datapump/satellite/traffic.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <stdexcept>
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
#include <thread>
#define DATAPUMP_SURVEY_THREADS
#endif

namespace datapump::satellite {
namespace {
constexpr double light=299792.458;
constexpr double step_seconds=.125;
constexpr double day=86400;
}

// An illustrative mean-motion error, bounded to avoid implying reliable
// extrapolation. Near the TLE epoch the drift is 0.35 s/day for lower LEO
// and 0.10 s/day for longer-period LEO. No assigned error for GEO.
Adjustment simulated_orbit_error(const Orbit& orbit,double utc) {
    if(orbit.period_seconds()>7200)return {};
    const double drift=(orbit.norad()%2?1:-1)*(orbit.period_seconds()<6000?.35:.10)/day;
    const double fraction=std::tanh(drift*(utc-orbit.epoch_utc())/12.);
    return {12*fraction,drift*(1-fraction*fraction),utc};
}
Selection select_window(std::span<const Candidate> candidates,double utc,bool scan,
                        std::optional<std::size_t> active,double since) {
    if(candidates.empty())return {};
    if(scan) {
        // Increment tile number per visit to this mode, including when the
        // mode count and the channel count have a common divisor.
        const auto slot=static_cast<std::uint64_t>(utc/40);
        const auto index=candidates[slot%candidates.size()].index;
        const auto visit=slot/candidates.size();
        const auto& mode=catalog()[index];
        const bool split=mode.beacon_hz>0&&mode.norad!=43700;
        return {index,40.*(split?visit/2:visit),split&&visit%2==0};
    }
    if(active&&utc>=since) {
        const auto current=std::ranges::find(candidates,*active,&Candidate::index);
        // A regional fringe can still see the relay. Give it a shorter
        // turn when another spacecraft is available, then resume fair rotation.
        if(current!=candidates.end()&&utc-since<(current->elevation<0?40:180))return {active};
    }
    const auto next=std::ranges::min_element(candidates,[](auto a,auto b) {
        if(a.last_use!=b.last_use)return a.last_use<b.last_use;
        return a.elevation>b.elevation;
    });
    return {next->index};
}

double listening_anchor(double utc) {
    return listening_dwell_seconds*std::floor(utc/listening_dwell_seconds);
}
double listening_offset(double hz,double utc) {
    // USB window about 1550 Hz, allowing room for a complete FT signal.
    // Step through adjacent bins around a circle, changing the starting
    // bin each sweep. A periodic caller can otherwise miss the same tile
    // indefinitely. Keep the retunes on UTC FT4 and FT8 slot boundaries.
    if(!std::isfinite(hz)||!std::isfinite(utc)||hz<=1000||utc<0)return 0;
    const int pairs=static_cast<int>(std::clamp(std::ceil((hz-1000)/1800),1.,4096.));
    const int count=2*pairs+1;
    const double k=std::floor(utc/listening_dwell_seconds);
    const int slot=static_cast<int>(std::fmod(k+std::floor(k/count),count));
    return 1800.*(slot<=pairs?slot:slot-count);
}

struct SurveyScene::Impl {
    SurveySetup config;
    SurveyState view;
    std::vector<double> last_use;
    std::array<Site,3> senders;
    Site receiver;
    double since=0,previous_dial=0,scan_slope=0;
    Traffic traffic,auxiliary;
    Detector detector;
    std::vector<Candidate> candidates;
    std::array<float,1000> samples{};
    Impl(SurveySetup setup,double start):config(std::move(setup)),last_use(catalog().size()) {
        if(!std::isfinite(start)||start<0||config.enabled.size()!=catalog().size()||
           (config.operation!="listen"&&config.operation!="beacon"&&config.operation!="scan"))
            throw std::invalid_argument("Invalid passive simulation setup");
        view.utc=std::floor(start/step_seconds)*step_seconds;
        view.evidence.resize(catalog().size());
        view.activity.resize(catalog().size());
        view.rows.reserve(spectrum_history_rows);
        // Fixed illustrative stations around the listening site. Geography,
        // visibility, signed uplink Doppler and the transmitted grid all use
        // the same station for the entire duration of each call.
        const auto nearby=[&](double lat,double lon) {
            return Site{std::clamp(config.site.latitude_deg+lat,-89.99,89.99),
                        std::remainder(config.site.longitude_deg+lon,360.),0};
        };
        senders={nearby(-2.5,-4),nearby(1.5,-2.5),nearby(4.,5.5)};
        // The nominal site is what the receiver knows. Put the actual
        // listener halfway to the edge of the disk along a meridian.
        receiver=config.site;
        const double displacement=config.radius_miles*1.609344*.5/112.;
        receiver.latitude_deg+=receiver.latitude_deg>0?-displacement:displacement;
    }
    std::optional<Position> position(std::size_t i,double t) const {
        const int id=catalog()[i].norad;
        const auto a=config.adjustments.find(id);
        const bool valid=a!=config.adjustments.end()&&std::abs(t-a->second.reference_utc)<=7*day;
        return adjusted_position(config.orbits.at(id),t,config.site,valid?a->second:Adjustment{});
    }
    Selection select(double t) {
        candidates.clear();
        for(std::size_t i=0;i<catalog().size();++i) {
            if(!config.enabled[i]||(config.target&&i!=config.target))continue;
            if(config.operation=="beacon"&&!catalog()[i].beacon_hz)continue;
            const auto p=position(i,t);
            if(!p)continue;
            if(!config.target&&config.operation!="scan"&&
               p->elevation_deg+region_bounds(*p,config.radius_miles).elevation_error_deg<0)continue;
            candidates.push_back({i,p->elevation_deg,last_use[i]});
        }
        return select_window(candidates,t,config.operation=="scan",view.selection.index,since);
    }
    void boundary() {
        detector.reset();
        traffic.reset();
        auxiliary.reset();
        if(previous_dial!=0&&!view.rows.empty()) {
            if(view.rows.size()==spectrum_history_rows)view.rows.erase(view.rows.begin());
            view.rows.emplace_back().fill(160);
        }
        view.residual_hz_s=view.rx_hz=previous_dial=0;
    }
    void remember(const Detection& d) {
        if(!d.qth||d.kind==Detection::power)return;
        auto& points=view.locations;
        const auto old=std::ranges::find_if(points,[&](const Detection& other) {
            return other.qth->latitude_deg==d.qth->latitude_deg&&other.qth->longitude_deg==d.qth->longitude_deg;
        });
        if(old!=points.end()) {
            if(old->utc>=d.utc)return;
            points.erase(old);
        }
        points.insert(std::ranges::upper_bound(points,d.utc,{},&Detection::utc),d);
        if(points.size()>64)points.erase(points.begin());
    }
    void receive(std::size_t i,double t) {
        const auto& m=catalog()[i];
        const auto p=position(i,t),next=position(i,t+step_seconds);
        if(!p||!next){boundary();return;}
        const bool scan=config.operation=="scan",beacon=config.operation=="beacon";
        const double base=beacon?m.beacon_hz:listening_center_hz(m);
        const auto& choice=view.selection;
        const double down=scan?(choice.beacon_tile?scan_beacon_hz(m,choice.tile_time):
                                 scan_center_hz(m,choice.tile_time)):base;
        // Use the same geometric envelope throughout one dwell. Changes in
        // an instantaneous error estimate must not cut a burst in half.
        const auto anchor=config.operation=="listen"?position(i,listening_anchor(t)):p;
        const auto error=region_bounds(anchor?*anchor:*p,config.radius_miles).rate_error_km_s*base/light;
        const double offset=config.operation=="listen"?listening_offset(error,t):0.;
        const double dial=scan?down-1500:base*(1-p->range_rate_km_s/light)-1550+offset;
        const double accel=(next->range_rate_km_s-p->range_rate_km_s)/step_seconds;
        const double slew=-down*accel/light;
        if(previous_dial!=0&&std::abs(previous_dial-dial)>1000)boundary();
        if(previous_dial==0)scan_slope=scan?slew:0;
        previous_dial=view.rx_hz=dial;

        // The transmitter follows its own orbit solution. The receiver's
        // optional empirical correction is never applied to synthetic truth.
        const auto& orbit=config.orbits.at(m.norad);
        const bool historical=m.norad==24278&&config.target==i&&config.operation=="listen";
        const auto peer=traffic_peer(m,t,historical);
        const auto error_model=config.aging?simulated_orbit_error(orbit,t):Adjustment{};
        const auto actual=[&](double utc,Site station){return adjusted_position(orbit,utc,station,error_model);};
        const auto rx=actual(t,receiver),rx_next=actual(t+step_seconds,receiver);
        if(!rx||!rx_next){boundary();return;}
        view.receiver_visible=rx->elevation_deg>0;
        const double rx_accel=(rx_next->range_rate_km_s-rx->range_rate_km_s)/step_seconds;
        view.residual_hz_s=-down*rx_accel/light-(scan?0:slew);
        // Representative small residual at the IF after calibration, with
        // a gradual drift. Do not assume a 10 GHz converter shares this LO.
        const double if_hz=m.norad==43700?144e6:down;
        const double oscillator_hz=if_hz*1e-6*(.045+.005*std::sin(t/120.));
        const auto render=[&](Traffic& channel,unsigned who,bool extra,std::span<float> out) {
            const auto sender=senders[who];
            const auto tx=actual(t,sender),tx_next=actual(t+step_seconds,sender);
            if(!tx||!tx_next)return false;
            const auto frame=channel.render({m,t,dial+oscillator_hz,rx->range_rate_km_s,rx_accel,
                rx->range_km,rx->elevation_deg,tx->elevation_deg>=0,tx->range_rate_km_s,
                (tx_next->range_rate_km_s-tx->range_rate_km_s)/step_seconds,scan?0:slew,
                historical,sender,who,config.gain_db,tx->range_km,extra},out);
            view.complete_visible+=frame.complete;
            view.complete_in_band+=frame.in_band;
            if(frame.in_band) {
                auto& counts=view.activity[i];
                if(frame.ft8)++counts.in_band_ft8;
                else ++counts.in_band_ft4;
                if(frame.snr_db<-20)++counts.below_minus20_db;
            }
            return true;
        };
        if(!render(traffic,peer,false,samples)){boundary();return;}
        if(concurrent_caller(m,t)) {
            std::array<float,1000> second;
            if(render(auxiliary,(peer+1)%3,true,second))
                for(std::size_t j=0;j<samples.size();++j)samples[j]+=second[j];
        }
        // Only receiver audio and the scheduled compensation enter the DSP.
        // No generated message, level or contact event enters this path.
        for(const auto& d:detector.push(samples,8000,t,scan_slope)) {
            const auto when=position(i,d.utc);
            if(!when)continue;
            const double q=1-when->range_rate_km_s/light;
            const double rf=(scan?dial:base*q-1550+offset)+d.audio_hz;
            const double guard=scan?m.downlink_hz*30e-6:500.;
            const bool relay=std::abs(rf-m.downlink_hz*(scan?1.:q))<=.5*m.bandwidth_hz+guard;
            const bool reference=m.beacon_hz&&d.kind==Detection::power&&
                std::abs(rf-m.beacon_hz*(scan?1.:q))<=(scan?m.beacon_hz*30e-6+500:500.);
            if(!relay&&!reference)continue;
            if(d.kind==Detection::ft4) {++view.ft4;++view.activity[i].decoded_ft4;}
            else if(d.kind==Detection::ft8) {++view.ft8;++view.activity[i].decoded_ft8;}
            else ++view.power;
            remember(d);
            auto& e=view.evidence[i];
            if(!e||e->kind==Detection::power||d.kind!=Detection::power||d.utc-e->utc>900)e=d;
        }
        auto rows=detector.take_spectrum();
        const auto total=rows.size()+view.rows.size();
        if(total>spectrum_history_rows) {
            const auto remove=total-spectrum_history_rows;
            view.rows.erase(view.rows.begin(),view.rows.begin()+static_cast<std::ptrdiff_t>(remove));
        }
        view.rows.insert(view.rows.end(),rows.begin(),rows.end());
    }
    void step() {
        const double t=view.utc;
        // No sampling is skipped for a scheduled window, including a scan
        // below the predicted horizon. Idle periods still evaluate geometry.
        const auto choice=select(t);
        if(choice.index!=view.selection.index) {boundary();since=t;}
        view.selection=choice;
        view.receiver_visible=false;
        if(choice.index) {
            last_use[*choice.index]=t;
            receive(*choice.index,t);
        }
        view.utc+=step_seconds;
        for(auto& e:view.evidence)if(e&&view.utc-e->utc>900)e.reset();
        while(!view.locations.empty()&&view.utc-view.locations.front().utc>day)
            view.locations.erase(view.locations.begin());
    }
};
SurveyScene::SurveyScene(SurveySetup config,double utc):impl_(std::make_unique<Impl>(std::move(config),utc)) {}
SurveyScene::~SurveyScene()=default;
void SurveyScene::step(){impl_->step();}
const SurveyState& SurveyScene::state() const {return impl_->view;}

#ifdef DATAPUMP_SURVEY_THREADS
struct SurveySimulation::Impl {
    SurveyScene scene;
    std::mutex mutex;
    std::condition_variable wake;
    SurveyState published;
    double goal;
    unsigned requested=0;
    bool stopping=false;
    std::thread worker;
    Impl(SurveySetup config,double start):scene(std::move(config),start),published(scene.state()),goal(published.utc),
        worker([this]{run();}) {}
    ~Impl() {
        {std::lock_guard lock(mutex);stopping=true;}
        wake.notify_one();
        worker.join();
    }
    void run() noexcept {
        using Clock=std::chrono::steady_clock;
        using namespace std::chrono_literals;
        auto last=Clock::now();
        try {
            std::unique_lock lock(mutex);
            for(;;) {
                wake.wait(lock,[&]{return stopping||scene.state().utc+step_seconds<=goal;});
                if(stopping)return;
                lock.unlock();
                scene.step();
                lock.lock();
                const auto now=Clock::now();
                if(now-last>=25ms||scene.state().utc+step_seconds>goal) {
                    published=scene.state();
                    last=now;
                }
            }
        } catch(const std::exception& e) {
            std::lock_guard lock(mutex);
            published.error=e.what();
        }
    }
};
SurveySimulation::SurveySimulation(SurveySetup setup,double start)
    :impl_(std::make_unique<Impl>(std::move(setup),start)) {}
SurveyState SurveySimulation::advance(double elapsed,unsigned speed,std::optional<double> until) {
    auto& s=*impl_;
    std::lock_guard lock(s.mutex);
    speed=std::clamp(speed,1u,1000u);
    if(speed!=s.requested) {s.goal=s.published.utc;s.requested=speed;}
    if(!std::isfinite(elapsed))elapsed=0;
    const double rate=speed;
    s.goal=std::min(s.goal+std::clamp(elapsed,0.,1.)*rate,s.published.utc+std::max(1.,.3*rate));
    if(until&&std::isfinite(*until)) {
        const double cap=std::floor(*until/step_seconds)*step_seconds;
        s.goal=std::clamp(s.goal,s.published.utc,std::max(s.published.utc,cap));
    }
    s.wake.notify_one();
    return s.published;
}
#else
struct SurveySimulation::Impl {};
SurveySimulation::SurveySimulation(SurveySetup,double) {}
SurveyState SurveySimulation::advance(double,unsigned,std::optional<double>) {
    SurveyState state;
    state.error="Passive simulation needs native worker threads";
    return state;
}
#endif
SurveySimulation::~SurveySimulation()=default;
}
