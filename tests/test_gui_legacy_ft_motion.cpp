#include "../src/gui/legacy/ft_bearing.hpp"
#include "../src/gui/legacy/gnss.hpp"

#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <vector>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

using namespace std::chrono;
using namespace datapump;
using namespace datapump::gui;
using namespace datapump::gui::legacy_ui;

namespace {
void check(bool condition,std::string_view message) {
    if(!condition)throw std::runtime_error(std::string(message));
}

constexpr auto origin=FtMotion::Time{}+hours(1);
constexpr std::uint64_t dial=144174000;
constexpr double c=299792458.;

// Grid centers around 0.5 N, 1 E, spread around all bearings at 400–700 km.
constexpr std::uint16_t grid(unsigned lon_field,unsigned lat_field,unsigned lon_square,unsigned lat_square) {
    return static_cast<std::uint16_t>(1+(((lon_field*18+lat_field)*10+lon_square)*10+lat_square));
}
constexpr std::array<std::uint16_t,6> grids{
    grid(9,9,3,0), grid(9,9,1,5), grid(8,9,9,5), grid(8,9,7,0),
    grid(8,8,9,5), grid(9,8,1,5)
};
constexpr std::array<std::uint32_t,6> ids{101,102,103,104,105,106};

ScanStation site() {
    return {{.5,1.,0},5,origin};
}
double projection(std::uint16_t locator,double east,double north) {
    const auto b=ft_bearing(site(),locator,0);
    check(bool(b),"test grid has no usable bearing");
    return east*b->east+north*b->north;
}
legacy::FtxCalibration fit(std::uint32_t id,std::uint16_t locator,double carrier) {
    legacy::FtxCalibration f;
    f.station_id=id; f.start_samples=1.; f.timing_error_samples=1.;
    f.sample_error_ppm=.1; f.sample_ppm=0.; f.carrier_hz=carrier;
    f.drift_hz_s=0.; f.grid4=locator; f.carrier_error_hz=.1;
    return f;
}

void moving_epoch(FtMotion& m,FtMotion::Time slot_start,double east,double north,double common);

void parked_epoch(FtMotion& m,FtMotion::Time slot_start,double shift,unsigned catalog_senders=0) {
    for(int q=0;q<3;++q) {
        const auto measured=slot_start+seconds(15*q);
        const auto slot=duration_cast<milliseconds>(measured.time_since_epoch()).count();
        for(unsigned i=0;i<6;++i) {
            const double initial=400.+ids[i]*3.0+160.*i;
            auto f=fit(ids[i],grids[i],initial+shift);
            m.observe(f,dial,false,slot,measured,measured+seconds(14),1,0,0,i<catalog_senders);
        }
        m.advance(measured+seconds(14));
    }
}

void catalog_supported_motion_and_exclusion() {
    FtMotion preferred;
    preferred.begin(origin,site());
    parked_epoch(preferred,origin,0,5);
    check(!preferred.recording(),"independent five-caller catalog cohort was not accepted");
    moving_epoch(preferred,origin+45s,24,-11,1.7);
    moving_epoch(preferred,origin+60s,24,-11,1.7);
    const auto selected=preferred.estimate(origin+75s);
    check(selected&&selected->catalog_supported&&selected->senders==5,
          "supported five-caller cohort did not take precedence over an unknown caller");

    FtMotion m;
    m.begin(origin,site());
    parked_epoch(m,origin,0,6);
    check(!m.recording(),"independent catalog-supported parked subset was not accepted");
    moving_epoch(m,origin+45s,24,-11,1.7);
    moving_epoch(m,origin+60s,24,-11,1.7);
    const auto initial=m.estimate(origin+75s);
    check(initial&&initial->catalog_supported,
          "motion result did not preserve catalog-supported cohort provenance");
    m.exclude(ids[0]);
    check(!m.estimate(origin+75s),"contradicted catalog caller left a published motion estimate");
    moving_epoch(m,origin+75s,24,-11,1.7);
    moving_epoch(m,origin+90s,24,-11,1.7);
    const auto recovered=m.estimate(origin+105s);
    check(recovered&&recovered->catalog_supported&&recovered->senders==5,
          "excluding one contradicted caller erased unrelated supported motion evidence");
}

void moving_epoch(FtMotion& m,FtMotion::Time slot_start,double east,double north,double common) {
    const auto slot=duration_cast<milliseconds>(slot_start.time_since_epoch()).count();
    for(unsigned i=0;i<6;++i) {
        const double baseline=400.+ids[i]*3.0+160.*i;
        const double delta=(common+projection(grids[i],east,north))*dial/c;
        auto f=fit(ids[i],grids[i],baseline+delta);
        m.observe(f,dial,false,slot,slot_start,slot_start+seconds(14),1,0,0);
    }
    m.advance(slot_start+seconds(14));
}

void estimate_motion_and_reject_common_shift() {
    FtMotion m;
    m.begin(origin,site(),.5,50);
    parked_epoch(m,origin,0);
    check(!m.recording(),"a qualifying 30-second parked reference did not finish");
    check(!m.estimate(origin+seconds(50)),"parked reference reported motion");

    // Independent later slots carry the same small common receiver drift and
    // a stable east/north velocity. Both vector fits are required.
    moving_epoch(m,origin+seconds(45),24,-11,1.7);
    check(!m.estimate(origin+seconds(60)),"one moving slot was accepted without confirmation");
    moving_epoch(m,origin+seconds(60),24,-11,1.7);
    const auto result=m.estimate(origin+seconds(75));
    check(result.has_value(),"confirmed diverse directional motion was not estimated");
    check(std::abs(result->east_m_s-24)<3&&std::abs(result->north_m_s+11)<3,
          "motion vector was not recovered within coarse-grid uncertainty");
    check(result->senders>=5&&result->parked_span_s>=30,
          "estimate omitted independent callers or the parked span");
    check(std::abs(result->course_deg_true-114.6)<12,"true course is inconsistent with the vector");
    check(!m.estimate(origin+seconds(106)),"stale motion estimate remained available");

    FtMotion alternating;
    alternating.begin(origin,site());
    parked_epoch(alternating,origin,0);
    moving_epoch(alternating,origin+45s,18.,-11.,1.7);
    const auto odd=duration_cast<milliseconds>((origin+60s).time_since_epoch()).count();
    alternating.observe(fit(ids[0],0,716.),dial,false,odd,origin+60s,origin+74s);
    alternating.advance(origin+74s);
    moving_epoch(alternating,origin+75s,18.,-11.,1.7);
    check(alternating.estimate(origin+89s).has_value(),"sparse opposite parity prevented confirmation");
    moving_epoch(alternating,origin+90s,0.,0.,1.7);
    check(!alternating.estimate(origin+104s),"common shift left a stale directional estimate");

    FtMotion common;
    common.begin(origin,site(),.5,50);
    parked_epoch(common,origin,0);
    moving_epoch(common,origin+seconds(45),0,0,8.0);
    moving_epoch(common,origin+seconds(60),0,0,8.0);
    check(!common.estimate(origin+seconds(75)),"common frequency drift alone reported a direction");
}

void enforce_parked_window_and_threshold() {
    auto batch=[](FtMotion& m,milliseconds t,std::int64_t slot,seconds delay=seconds(13)) {
        for(unsigned i=0;i<6;++i)
            m.observe(fit(ids[i],grids[i],800.+100*i),dial,false,slot,origin+t,origin+t+delay);
        m.advance(origin+t+delay);
    };
    FtMotion short_window;
    short_window.begin(origin,site());
    batch(short_window,0s,15000);
    batch(short_window,15s,30000);
    batch(short_window,29999ms,45000);
    check(short_window.recording(),"29.999s of evidence plus decode latency was accepted");
    batch(short_window,45s,60000);
    check(short_window.active()&&!short_window.recording(),"eligible longer measurement failed");
    short_window.advance(origin+358s);
    check(!short_window.active(),"expired stationary reference continued to hold a dial");

    FtMotion late;
    late.begin(origin,site());
    batch(late,130s,15000);
    batch(late,145s,30000);
    batch(late,160s,45000,21s);
    check(!late.active(),"late decoding extended the three-minute deadline");

    FtMotion edge;
    edge.begin(origin,site());
    batch(edge,137s,15000);
    batch(edge,152s,30000);
    batch(edge,167s,45000);
    check(edge.active()&&!edge.recording(),"measurement available at exactly 180 s was lost");
    edge.clear();
    edge.begin(origin,site());
    batch(edge,0s,15000);
    batch(edge,15s,30000);
    edge.capture_changed(2);
    batch(edge,30s,45000);
    check(edge.recording(),"a capture discontinuity combined unrelated measurements");
    edge.advance(origin+179999ms);
    check(edge.recording(),"incomplete survey timed out early");
    edge.advance(origin+180s);
    check(!edge.active(),"a discontinuity restarted the acquisition deadline");

    FtMotion threshold;
    threshold.begin(origin,site());
    // This movement easily clears the fitting allowance on a steady receiver.
    // A 6 Hz peak-to-peak parked drift is ~12.48 m/s, making 24 m/s insufficient.
    for(int q=0;q<3;++q) {
        const auto measured=origin+seconds(15*q);
        const auto slot=duration_cast<milliseconds>(measured.time_since_epoch()).count();
        for(unsigned i=0;i<6;++i) {
            const double baseline=400.+ids[i]*3.0+160.*i;
            const double park=(q==1)?6.:0.;
            threshold.observe(fit(ids[i],grids[i],baseline+park),dial,false,slot,
                measured,measured+seconds(14),1,0,0);
        }
        threshold.advance(measured+seconds(14));
    }
    check(threshold.active()&&!threshold.recording(),"drifting parked interval failed to record");
    moving_epoch(threshold,origin+seconds(45),24,0,0);
    moving_epoch(threshold,origin+seconds(60),24,0,0);
    check(!threshold.estimate(origin+seconds(75)),"sub-threshold movement was accepted");
    moving_epoch(threshold,origin+seconds(75),56,0,0);
    moving_epoch(threshold,origin+seconds(90),56,0,0);
    const auto above=threshold.estimate(origin+seconds(105));
    check(above&&std::abs(above->parked_drift_m_s-12.48)<.02&&
          above->speed_m_s-above->uncertainty_m_s>2.25*above->parked_drift_m_s,
          "clear motion above measured drift plus uncertainty failed");
}

void continuing_stationary_drift() {
    // A correlated oscillator/path trend can look like smooth acceleration
    // and clear a fixed threshold several minutes after a short reference.
    for(const double slope:{.12,.005}) {
        FtMotion m;
        m.begin(origin,site());
        for(int t=0;t<=300;t+=15) {
            const auto measured=origin+seconds(t);
            for(unsigned i=0;i<6;++i) {
                const double hz=700.+200*i;
                const double rate=projection(grids[i],slope,0)*(dial+hz)/c;
                const double moving=slope<.01&&t>=270?projection(grids[i],24.,0)*(dial+hz)/c:0.;
                auto f=fit(ids[i],grids[i],hz+rate*t+moving);
                f.drift_hz_s=rate;
                m.observe(f,dial,false,1000000+1000*t,measured,measured+14s);
            }
            m.advance(measured+14s);
            if(t>=30)check(m.active()&&!m.recording(),"trend fixture failed to capture parked signals");
            const auto v=m.estimate(measured+14s);
            if(slope>.01||t<285)check(!v,"continuing parked slopes produced a false motion vector");
            else check(v&&v->speed_m_s>20&&v->drift_gate_m_s>2.25*v->parked_drift_m_s&&
                       v->speed_m_s-v->uncertainty_m_s>v->drift_gate_m_s,
                       "elapsed-time gate suppressed clear motion above a slower trend");
        }
    }
}

void reject_bad_geometry_retune_and_bad_quality() {
    FtMotion m;
    auto broad=site();broad.radius_miles=500;
    m.begin(origin,broad);
    parked_epoch(m,origin,0);
    check(m.recording(),"site uncertainty too broad reached tracking");
    check(!m.estimate(origin+seconds(50)),"broad station prior produced an estimate");

    FtMotion bad;
    bad.begin(origin,site());
    auto invalid=fit(1,grids[0],1000);
    invalid.carrier_error_hz=0;
    check(!bad.observe(invalid,dial,false,15000,origin,origin+13s),"unrefined carrier entered the fit");
    invalid.carrier_error_hz=.1;
    check(!bad.observe(invalid,14074000,false,15000,origin,origin+13s),"HF provided a local bearing");
    for(int q=0;q<3;++q) {
        for(unsigned i=0;i<6;++i)
            bad.observe(fit(ids[i],grids[0],900+100*i),dial,false,15000*(q+1),origin+15s*q,origin+15s*q+13s);
        bad.advance(origin+15s*q+13s);
    }
    check(bad.recording(),"one bearing was sufficient to estimate a direction");
    FtMotion changed;
    changed.begin(origin,site());
    parked_epoch(changed,origin,0);
    moving_epoch(changed,origin+seconds(45),24,-11,1.7);
    // An observation at another dial starts a distinct tuning segment and
    // cannot be compared as Doppler motion against the parked reference.
    auto f=fit(ids[0],grids[0],ids[0]*3.0+400);
    changed.observe(f,dial+1000,false,4000000,origin+60s,origin+73s,2,0,0);
    moving_epoch(changed,origin+seconds(60),24,-11,1.7);
    check(!changed.estimate(origin+seconds(80)),"retuned segment inherited a stale parked baseline");
}

// Exercise the live decoder's bounded fit budget with overlapping callers.
// Use the native FT waveforms and one continuous audio timeline. Nothing
// in the receiver is told which signals are present or their velocities.
void native_crowded_audio(legacy::Mode mode) {
    using namespace datapump::legacy;
    constexpr std::array<std::string_view,6> calls{"CQ K1ABC JJ30","CQ W1XYZ JJ15","CQ K7XYZ IJ95",
        "CQ W2ABC IJ70","CQ N4XYZ II95","CQ K5ABC JI15"};
    const bool ft4=mode==Mode::ft4;
    const auto rf=ft4?144170000:144174000;
    const auto repeat=ft4?15:30;
    const auto start_samples=ft4?3616:4000;
    FtMotion motion;
    motion.begin(origin,site());
    auto now=origin;
    FtxBrowser browser(false,[&](Config config,std::string_view,std::int64_t,bool,
                                  std::optional<FtxCalibration> measured) {
        if(config.mode!=mode||!measured||!measured->carrier_error_hz)return;
        const auto start=duration_cast<steady_clock::duration>(duration<double>(measured->start_samples/sample_rate));
        const auto slot=repeat*1000*std::llround(measured->start_samples/(sample_rate*repeat));
        motion.observe(*measured,rf,ft4,1000000+slot,origin+start,now);
    },true);
    browser.calibration_enabled(true);
    for(int q=0;q<6;++q) {
        std::vector<float> pcm(repeat*sample_rate);
        for(unsigned i=0;i<calls.size();++i) {
            const auto base=ftx_baseband(mode,calls[i]);
            const auto hz=500.+400*i;
            const double frequency=hz+(q<4?0.:(3.+projection(grids[i],21.,-10.))*(rf+hz)/c);
            for(unsigned j=0;j<base.size();++j) {
                const auto phase=2*std::numbers::pi*frequency*j/sample_rate;
                pcm[start_samples+j]+=.1f*std::imag(base[j]*std::polar(1.f,float(phase)));
            }
        }
        now=origin+seconds(repeat)*(q+1);
        browser.push(pcm);
        motion.advance(now);
    }
    const auto v=motion.estimate(now);
    check(v&&std::abs(v->east_m_s-21)<.5&&std::abs(v->north_m_s+10)<.5,
          ft4?"live FT4 decoder did not recover motion from six simultaneous callers":
              "live FT8 decoder did not recover motion from six simultaneous callers");
}
unsigned writes=0;
std::string snapshot;
bool write_snapshot(std::string_view value) noexcept {++writes;snapshot=value;return true;}

void through_survey_and_file() {
    FtSurvey survey;
    CommunityGnss gnss(write_snapshot);
    const auto epoch=system_clock::time_point{seconds(1798070400)};
    constexpr auto mode=legacy::Mode::ft4;
    const legacy::Frequency row{"FT","test",144170000,"USB",1500,mode,""};
    auto pair=[](auto now) {
        return legacy::TimeCorrection{0,now,duration_cast<microseconds>(
            (system_clock::time_point{seconds(1798070400)}+(now-origin)).time_since_epoch()).count()};
    };
    survey.source="previous-radio";
    survey.motion.begin(origin,site());
    for(int slot=0;slot<=4;++slot) {
        const auto t=slot*15s;
        const auto now=origin+t+6s;
        for(unsigned i=0;i<6;++i) {
            const auto hz=600.+i*260.;
            const auto delta=slot<3?0.:(projection(grids[i],18.,-8.)+6.)*(row.dial_hz+hz)/c;
            legacy::Detection d{{mode,1500,1,false},"PRIVATE"};
            d.ft_start_utc=epoch+t+legacy::FtSlot::offset(mode);
            d.sample_end=legacy::ftx_waveform_samples(mode);
            d.ft_calibration=fit(ids[i],slot?0:grids[i],hz+delta);
            d.ft_calibration->start_samples=0;
            check(survey.observe(d,row,"PRIVATE",0.,now,pair(now),{},{},7),"valid live FT4 observation ignored");
        }
        survey.motion.advance(now);
        gnss.update(survey,now,pair(now),false);
        check(!writes,"disabled motion export wrote a snapshot");
        if(slot<4)check(!gnss.snapshot().motion,"motion published without two confirmation slots");
    }
    const auto now=origin+66s;
    gnss.update(survey,now,pair(now),true);
    check(writes==1&&gnss.snapshot().motion&&snapshot.size()<=1024&&snapshot.back()=='\n'&&
          snapshot.find("PRIVATE")==snapshot.npos&&snapshot.find("\"motion\":{\"reference\":\"parked\"")!=snapshot.npos&&
          snapshot.find("\"east_m_s\":18.00")!=snapshot.npos&&snapshot.find("\"north_m_s\":-8.00")!=snapshot.npos&&
          snapshot.find("\"parked_span_s\":30.0")!=snapshot.npos,"motion file did not reflect the live FT4 fit");
    const auto old=gnss.snapshot();
    survey.motion.advance(now+1s);
    gnss.update(survey,now+1s,pair(now+1s),true);
    check(writes==1,"unchanged motion was re-published");
    check(old.record(now+45s,1798070511000).find("\"motion\":null")!=snapshot.npos,
          "standalone record retained expired motion");
    survey.motion.clear();
    gnss.update(survey,now+2s,pair(now+2s),true);
    check(writes==2&&snapshot.find("\"motion\":null")!=snapshot.npos&&gnss.snapshot().phase,
          "clearing motion failed to withdraw the vector or lost time");
}
}

int main() {
    try {
        estimate_motion_and_reject_common_shift();
        catalog_supported_motion_and_exclusion();
        enforce_parked_window_and_threshold();
        continuing_stationary_drift();
        reject_bad_geometry_retune_and_bad_quality();
        through_survey_and_file();
        native_crowded_audio(legacy::Mode::ft4);
        native_crowded_audio(legacy::Mode::ft8);
        std::cout<<"Legacy FT motion checks passed\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<"Legacy FT motion check failed: "<<error.what()<<'\n';
        return 1;
    }
}
