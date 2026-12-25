#include "discovery_sim.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/satellite/passes.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <random>
#include <stdexcept>

namespace datapump::gui::recovery_ui {
namespace {
using namespace satellite;
using legacy::Mode;
constexpr double c_km_s=299792.458,day=86400.,pi=std::numbers::pi;
constexpr unsigned fs=legacy::sample_rate,visit_seconds=15;
constexpr std::size_t visit_samples=std::size_t(fs)*visit_seconds;
constexpr double epoch=1798070400.; // fixed synthetic epoch, 2026-12-24 UTC
struct SitePath { Site site; };
}

struct DiscoverySim::Impl {
    Site receiver;
    Orbit hidden;
    std::array<SitePath,2> sources;
    double center,start;
    std::vector<std::pair<double,double>> windows;

    Impl(Site observing,double scan_center)
        :receiver(observing),
         hidden(Orbit::from_mean_elements(99001,epoch,89.1,219.3,.0012,77.1,143.7,15.18)),
         sources{{SitePath{{observing.latitude_deg-.7,observing.longitude_deg-.9,observing.altitude_m}},
                  SitePath{{observing.latitude_deg+.8,observing.longitude_deg+.75,observing.altitude_m}}}},
         center(scan_center),start(epoch) {
        if(!std::isfinite(center)||center<1000.||center>1.e10||
           !std::isfinite(receiver.latitude_deg)||std::abs(receiver.latitude_deg)>90||
           !std::isfinite(receiver.longitude_deg)||std::abs(receiver.longitude_deg)>180||
           !std::isfinite(receiver.altitude_m)||receiver.altitude_m< -500||receiver.altitude_m>10000)
            throw std::invalid_argument("Invalid catalog-independent simulation site or RF center");
        for(auto& source:sources) {
            source.site.latitude_deg=std::clamp(source.site.latitude_deg,-90.,90.);
            source.site.longitude_deg=std::remainder(source.site.longitude_deg,360.);
        }
        const auto passes=predict_passes(hidden,receiver,epoch,10*day,{},3.);
        auto selected=std::ranges::find_if(passes,[&](const Pass& p) {
            if(p.peak_elevation_deg<30.)return false;
            const auto a=hidden.at(p.peak_utc,sources[0].site);
            const auto b=hidden.at(p.peak_utc,sources[1].site);
            return a&&b&&a->elevation_deg>20.&&b->elevation_deg>20.;
        });
        if(selected==passes.end())
            throw std::runtime_error("No synthetic pass visible to all recovery test sites");
        for(auto p=selected;p!=passes.end()&&windows.size()<8;++p) {
            if(p->peak_elevation_deg<12.)continue;
            windows.emplace_back(std::floor((p->start_utc-15.)/visit_seconds)*visit_seconds,p->end_utc);
        }
        start=windows.front().first;
    }

    static const std::vector<std::complex<float>>& waveform(Mode mode) {
        static const auto ft4=legacy::ftx_baseband(Mode::ft4,"CQ K1ABC EM10");
        static const auto ft8=legacy::ftx_baseband(Mode::ft8,"CQ K1ABC EM10");
        return mode==Mode::ft4?ft4:ft8;
    }

    double signal_rf(unsigned source,double t,double base,bool terrestrial) const {
        if(terrestrial)return base;
        const auto remote=hidden.at(t,sources[source].site);
        const auto local=hidden.at(t,receiver);
        if(!remote||!local)return base;
        // Site 0 models a frequency-corrected uplink. Site 1 leaves part of
        // its uplink Doppler. The receiver is not given either site.
        const double residual_up=source==0?0.:.65*remote->range_rate_km_s;
        return base*(1.-(local->range_rate_km_s+residual_up)/c_km_s);
    }

    void render(std::vector<float>& pcm,double capture_utc,double dial,
                Mode mode,unsigned source,bool terrestrial,double rf_base,
                long long slot,double slot_seconds) const {
        const auto& wave=waveform(mode);
        const double slot_start=slot*slot_seconds+(mode==Mode::ft8?.5:.452);
        double reception_start=slot_start;
        if(!terrestrial) {
            const auto a=hidden.at(slot_start,sources[source].site);
            const auto b=hidden.at(slot_start,receiver);
            if(!a||!b)return;
            reception_start+=(a->range_km+b->range_km)/c_km_s;
        }
        const double reception_end=reception_start+wave.size()/double(fs);
        if(reception_end<=capture_utc||reception_start>=capture_utc+visit_seconds)return;
        const double mid=reception_start+std::min(reception_end-reception_start,1.);
        if(!terrestrial) {
            const auto up=hidden.at(mid,sources[source].site);
            const auto down=hidden.at(mid,receiver);
            if(!up||!down||up->elevation_deg<=0||down->elevation_deg<=0)return;
        }
        const auto first=std::max<std::int64_t>(0,std::llround((std::max(capture_utc,reception_start)-capture_utc)*fs));
        const auto last=std::min<std::int64_t>(visit_samples,std::llround((std::min(capture_utc+visit_seconds,reception_end)-capture_utc)*fs));
        double phase=0.;
        double prior_audio=signal_rf(source,reception_start,rf_base,terrestrial)-dial;
        constexpr std::int64_t block=160; // update the hidden orbit at 50 Hz
        for(std::int64_t begin=first;begin<last;begin+=block) {
            const auto end=std::min(last,begin+block);
            const double t0=capture_utc+double(begin)/fs;
            const double t1=capture_utc+double(end)/fs;
            double rf0=signal_rf(source,t0,rf_base,terrestrial);
            double rf1=signal_rf(source,t1,rf_base,terrestrial);
            if(!terrestrial) {
                const auto p=hidden.at((t0+t1)*.5,sources[source].site);
                const auto q=hidden.at((t0+t1)*.5,receiver);
                if(!p||!q||p->elevation_deg<=0||q->elevation_deg<=0)continue;
            }
            // Keep retuned stations outside the USB audio filter from
            // folding back into it at a multiple of the sample rate.
            if(std::max(rf0,rf1)<dial+300.||std::min(rf0,rf1)>dial+2600.)continue;
            const double scale=terrestrial?1.:.5*(rf0+rf1)/rf_base;
            const auto n=end-begin;
            for(std::int64_t out=begin;out<end;++out) {
                const double relative=capture_utc+double(out)/fs-reception_start;
                const double position=relative*fs*scale;
                const auto i=std::clamp<std::int64_t>(std::int64_t(position),0,std::int64_t(wave.size()-1));
                const double u=double(out-begin)/std::max<std::int64_t>(1,n);
                const double audio=rf0+(rf1-rf0)*u-dial;
                phase+=2*pi*.5*(prior_audio+audio)/fs;
                prior_audio=audio;
                const auto carrier=std::polar(1.f,float(std::remainder(phase,2*pi)));
                const float edge=float(std::clamp(std::min(audio-300.,2600.-audio)/100.,0.,1.));
                // A second operating convention on the same orbit. The
                // FT8 tones arrive in descending frequency order.
                const auto symbol=wave[std::size_t(i)];
                pcm[std::size_t(out)]+=edge*.14f*((mode==Mode::ft8?std::conj(symbol):symbol)*carrier).real();
            }
        }
    }

    std::vector<float> visit(double utc,double dial) const {
        if(!std::isfinite(utc)||utc<0||utc>7.e9||!std::isfinite(dial)||dial<=0||dial>1.e10)
            throw std::invalid_argument("Invalid synthetic receiver capture time or dial");
        std::vector<float> pcm(visit_samples);
        std::mt19937 random(std::uint32_t(std::llround(utc*1000.))^0x6d2b79f5u);
        std::normal_distribution<float> noise(0.f,.008f);
        for(auto& sample:pcm)sample=noise(random);
        const double site_a=center+1550.;
        const double site_b=center+1850.;
        const double terrestrial=center+4200.;
        const auto first4=static_cast<long long>(std::floor(utc/7.5))-1;
        const auto last4=static_cast<long long>(std::ceil((utc+visit_seconds)/7.5))+1;
        for(long long slot=first4;slot<=last4;++slot) {
            const auto parity=((slot%2)+2)%2;
            // The second geographic station appears on alternate FT4 slots;
            // every fifth primary burst is absent.
            if((slot+int(std::floor(epoch/7.5)))%5!=0)
                render(pcm,utc,dial,Mode::ft4,0,false,site_a,slot,7.5);
            if(parity&&((slot+3)%7)!=0)
                render(pcm,utc,dial,Mode::ft4,1,false,site_b,slot,7.5);
            const auto slot8=static_cast<long long>(std::floor((slot*7.5)/15.));
            if(std::abs(slot*7.5/15.-slot8)<1.e-8) {
                render(pcm,utc,dial,Mode::ft8,0,false,site_a-850.,slot8,15.);
            }
            // A stationary, low-duty signal reuses the same callsign and
            // payload as a direct-path association control.
            if(slot%4==0)render(pcm,utc,dial,Mode::ft4,0,true,terrestrial,slot,7.5);
        }
        for(auto& sample:pcm)sample=std::clamp(sample,-.92f,.92f);
        return pcm;
    }
};

DiscoverySim::DiscoverySim(Site site,double center_hz):impl_(std::make_unique<Impl>(site,center_hz)) {}
DiscoverySim::~DiscoverySim()=default;
DiscoverySim::DiscoverySim(DiscoverySim&&) noexcept=default;
DiscoverySim& DiscoverySim::operator=(DiscoverySim&&) noexcept=default;
double DiscoverySim::start_utc() const {return impl_->start;}
std::optional<double> DiscoverySim::next_visit(double utc) const {
    for(const auto& [a,b]:impl_->windows)if(utc<b)return std::max(a,utc);
    return {};
}
std::vector<float> DiscoverySim::visit(double utc,double dial) const {return impl_->visit(utc,dial);}

}
