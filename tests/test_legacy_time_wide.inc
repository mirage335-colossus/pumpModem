#include "datapump/legacy/wwv_wide.hpp"
#include "datapump/legacy/wwv.hpp"
#include "datapump/legacy/time_activity.hpp"

namespace {
void test_wwv_wide() {
    using namespace datapump::legacy::detail;
    for(unsigned rf:{2500000u,5000000u,10000000u,15000000u,20000000u,25000000u}) {
        const double edge=rf*20e-6;
        for(double hz:{-edge,-.417*edge,.36,.614*edge,edge}) {
            auto x=signal(1000,hz,.7,.3,.015,6);
            // A louder unrelated signal is inside the wide search but
            // outside the narrow tracker's competing-line interval.
            for(unsigned i=0;i<x.size();++i) {
                const double t=double(i)/rate;
                x[i]*=1.+(i%rate<rate/5?.35:.1)*std::cos(2*pi*100*t);
                x[i]+=.4*std::cos(2*pi*(1000+hz+(hz>0?-37:37))*t+.1);
            }
            WwvWide wide(rf);
            TimeCarrier carrier(1000);
            TimeActivity screen(1000);
            std::size_t emitted=0;
            for(unsigned i=0;i<x.size();i+=317) {
                wide.push(std::span(x).subspan(i,std::min<std::size_t>(317,x.size()-i)),
                    [&](std::span<const float> samples) {
                        emitted+=samples.size();
                        carrier.push(samples);screen.push(samples);
                    });
            }
            require(wide.coarse_hz()&&std::abs(*wide.coarse_hz()-hz)<.6&&wide.skipped()==0,
                    "Wide search mistook an unrelated tone for the modulated carrier");
            require(emitted==x.size()-(*wide.coarse_hz()?64:0)&&screen.active()==true,
                    "Wide replay lost samples or supplied no activity");
            const auto r=carrier.reading();
            require(r&&std::abs(*wide.coarse_hz()+r->offset_microhz*1e-6-hz)<.01,
                    "Wide carrier residual does not reconstruct the received beat");
        }
    }
    // No selected RF, the wrong outlet, a competing carrier, or an invalid
    // acquisition interval must not start a narrow tracker.
    const auto reject=[](unsigned rf,const std::vector<float>& pcm) {
        WwvWide wide(rf);
        wide.push(pcm,[](std::span<const float>){throw std::runtime_error("Unqualified wide acquisition");});
        require(!wide.coarse_hz(),"Invalid acquisition supplied a shift");
    };
    reject(0,signal(1000,0,0,.3,0,1));
    reject(2499000,signal(1000,20,0,.3,0,1));
    reject(2500000,signal(1000,99,0,.3,0,2));
    reject(25000000,signal(1000,-510,0,.3,0,2));
    reject(25000000,signal(1000,-30,0,.3,.001,2,false,.3));
    // A modulated center and a second strong line in the fine search
    // cannot safely be separated by a coarse translation.
    auto split=signal(1000,100,0,.3,.001,2);
    for(unsigned i=0;i<split.size();++i) {
        const double t=double(i)/rate;
        split[i]*=1.+.3*std::cos(2*pi*100*t);
        split[i]+=.4*std::cos(2*pi*1115*t+.1);
    }
    reject(25000000,split);
    reject(25000000,signal(1000,0,0,0,.5,5));
    reject(25000000,std::vector<float>(rate,std::numeric_limits<float>::quiet_NaN()));

    WwvWide delayed(25000000);
    TimeRfSupport support;
    const auto feed=[&](std::span<const float> pcm){support.push(pcm);};
    delayed.push(std::vector<float>(rate*2,0.f),feed);
    delayed.push(signal(1000,500.3,0,.3,.005,12),feed);
    require(delayed.skipped()==rate*2&&delayed.coarse_hz()==500&&support.reading()&&
            std::abs(support.reading()->offset_microhz-300000)<20000,
            "Delayed wide acquisition lost the capture origin or RF line residual");

    // A sub-bin pair can bias a coherent fit even with a correctly
    // detected WWV envelope. Keep the timing cue, but verify that the
    // independent spectral support required for RF calibration is absent.
    for(double separation:{.3,1.}) {
        auto close=scale_signal(true,0.,true,false,1499.75);
        close.resize(20*rate);
        for(unsigned i=0;i<close.size();++i)
            close[i]+=.5*std::cos(2*pi*(1499.75+separation)*i/rate+.1);
        WwvWide pair(25000000);
        TimeRfSupport line;
        bool cue=false;
        datapump::legacy::WwvDecoder decoder({}, {},true,{},
            [&](unsigned period,unsigned second,std::uint64_t sample) {
                if(period==1&&second==0&&sample%rate==0)cue=true;
            });
        for(unsigned i=0;i<close.size();i+=rate) {
            pair.push(std::span(close).subspan(i,rate),[&](std::span<const float> pcm) {
                decoder.push(pcm);line.push(pcm);
            });
            require(!line.reading(),"Unresolved pair supplied independent RF support");
        }
        require(cue,"A split RF line discarded valid WWV phase evidence");
    }

    // Synthetic sample rate error is independent of the receiver offset.
    // The two sidebands move together in USB but retain their separation.
    WwvWide wide(25000000);
    TimeScale scale(true);
    WwvSpacing spacing;
    auto x=scale_signal(true,30.,true,false,1499.75);
    for(unsigned i=0;i<x.size();++i) {
        const double t=double(i)/(rate*1.000030);
        x[i]+=.25*std::cos(2*pi*1499.75*t+.7)*std::cos(2*pi*600*t);
    }
    wide.push(x,[&](std::span<const float> pcm){scale.push(pcm);spacing.push(pcm);});
    require(wide.coarse_hz()==500&&scale.pulses()&&scale.sample_ppb()&&
            std::abs(*scale.sample_ppb()-30000)<1000,"Wide WWV code scale changed");
    require(spacing.sample_ppb()&&std::abs(*spacing.sample_ppb()-30000)<1000,
            "Wide WWV tone separation changed");
}
}
