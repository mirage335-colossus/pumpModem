#include "datapump/legacy/ticks.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <utility>

namespace datapump::legacy {
namespace {
// Five milliseconds separates 1000 and 1200 Hz by exactly one cycle.
// The one millisecond hop gives adequate resolution for the 5 ms WWV ticks.
constexpr std::size_t window=40,hop=8;
constexpr double hour_hz=1500.;
constexpr std::array<double,4> tones{1000.,1200.,1800.,hour_hz};
enum class Shape { none,short_tick,long_tick,marker300,marker500,marker800 };
Shape shape(std::uint64_t ms) {
    if(ms>=2&&ms<=18)return Shape::short_tick;
    if(ms>=55&&ms<=145)return Shape::long_tick;
    if(ms>=230&&ms<=370)return Shape::marker300;
    if(ms>=410&&ms<=590)return Shape::marker500;
    if(ms>=710&&ms<=890)return Shape::marker800;
    return Shape::none;
}
int marker_ms(Shape s) {
    switch(s) {
    case Shape::marker300:return 300;
    case Shape::marker500:return 500;
    case Shape::marker800:return 800;
    default:return 0;
    }
}
}

struct TickDecoder::Impl {
    struct Track {
        bool active=false;
        unsigned missed=0;
        std::uint64_t first=0,last=0,previous=0,last_report=0;
        unsigned run=0,short_length=0;
        Shape regular=Shape::none,marker=Shape::none;
        bool hour=false;
    };
    struct Tenths {
        std::uint64_t previous=0,last_report=0,last_wide=0;
        unsigned run=0;
        bool marker=false;
    } tenths;
    std::function<void(double,std::string_view)> announce;
    std::array<float,window> history{};
    std::array<std::array<double,window>,tones.size()> cosine{},sine{};
    std::array<Track,tones.size()> tracks{};
    std::uint64_t samples=0;
    explicit Impl(std::function<void(double,std::string_view)> cb):announce(std::move(cb)) {
        for(std::size_t t=0;t<tones.size();++t)
            for(std::size_t i=0;i<window;++i) {
                const auto angle=2*std::numbers::pi*tones[t]*double(i)/8000.;
                cosine[t][i]=std::cos(angle);
                sine[t][i]=std::sin(angle);
            }
    }
    void fast_tick(std::uint64_t start,std::uint64_t length) {
        auto& s=tenths;
        const auto gap=start-s.previous;
        const bool aligned=s.run&&gap>=95&&gap<=105;
        // A prolonged carrier can cover the first five tenths of a
        // minute. Require the preceding train and the next distinct pulse.
        if(aligned&&s.run>=20&&shape(length)==Shape::marker500) {
            s.previous=start;
            s.marker=true;
            return;
        }
        // The 5 ms measurement window shortens a measured pulse slightly.
        const bool wide=length>=35&&length<=43;
        if(!((length>=15&&length<=23)||wide)) {
            s={};
            return;
        }
        const bool confirmed=s.marker&&((gap>=490&&gap<=510)||(gap>=590&&gap<=610));
        if(!aligned&&!confirmed)s={};
        if(wide) {
            // A widened tick can mark a second, not every tenth.
            if(s.last_wide&&start-s.last_wide<950)s={};
            s.last_wide=start;
        }
        s.previous=start;
        s.marker=false;
        if(s.run<100)++s.run;
        if(s.run>=20&&(!s.last_report||start-s.last_report>=30000||confirmed)) {
            if(announce)announce(1000.,confirmed?"10 Hz ticks 1000 Hz, 500 ms marker":"10 Hz ticks 1000 Hz");
            s.last_report=start;
        }
    }
    void finished(std::size_t t,Track& s) {
        s.active=false;
        const auto length=s.last-s.first+1;
        const auto type=shape(length);
        const auto start=s.first;
        if(tones[t]==1000.)fast_tick(start,length);
        if(tones[t]==hour_hz) {
            // The hour mark changes tone. Couple it only to a recent
            // short-tick train, then wait for that original tone to resume.
            if(type==Shape::marker800)for(auto& train:tracks) {
                if(train.run<5||train.regular!=Shape::short_tick||train.short_length>6||
                   start<=train.previous||train.marker!=Shape::none)continue;
                const auto gap=start-train.previous;
                if((gap>=950&&gap<=1050)||(gap>=1950&&gap<=2050)) {
                    train.hour=true;train.marker=type;train.previous=start;
                }
            }
            return;
        }
        const bool aligned=s.run&&start>s.previous&&start-s.previous>=950&&start-s.previous<=1050;
        // WWV, WWVH and HLA omit second 59 immediately before their
        // 800 ms minute marker. Permit exactly this missing tick only for
        // a short-pulse train. The next second must still be observed.
        const bool omitted_before_minute=s.run&&s.regular==Shape::short_tick&&
            type==Shape::marker800&&start>s.previous&&
            start-s.previous>=1950&&start-s.previous<=2050;
        if(marker_ms(type)) {
            if((aligned||omitted_before_minute)&&s.run>=4) {
                s.hour=false;
                s.marker=type;
                s.previous=start;
                return;
            }
        } else if(type==Shape::short_tick||type==Shape::long_tick) {
            const bool same=aligned&&type==s.regular&&
                (type!=Shape::short_tick||std::abs(int(length)-int(s.short_length))<=5);
            if(same) {
                if(s.run<100)++s.run;
            } else {
                s.run=1;s.regular=type;s.short_length=static_cast<unsigned>(length);
                s.marker=Shape::none;s.last_report=0;
            }
            s.previous=start;
            const bool confirmed_marker=same&&s.marker!=Shape::none;
            if(s.run>=6&&(!s.last_report||start-s.last_report>=30000||confirmed_marker)) {
                std::string label="1 s ticks "+std::to_string(int(tones[t]))+" Hz";
                label+=type==Shape::short_tick?" short pulses":" 100 ms pulses";
                if(confirmed_marker) {
                    label+=", "+std::to_string(marker_ms(s.marker))+" ms";
                    label+=s.hour?" 1500 Hz hour marker":" marker";
                }
                if(announce)announce(tones[t],label);
                s.last_report=start;
            }
            s.marker=Shape::none;
            return;
        }
        // Unexpected duration or spacing breaks continuity. Never infer a
        // timestamp from a plausible sequence of generic audio pulses.
        s.run=0;s.regular=s.marker=Shape::none;s.last_report=0;
    }
    void analyse() {
        const auto first=(samples-window)%window;
        double energy=0;
        for(std::size_t i=0;i<window;++i) {
            const double v=history[(first+i)%window];energy+=v*v;
        }
        const auto ms=samples/hop-3;
        for(std::size_t t=0;t<tones.size();++t) {
            double re=0,im=0;
            for(std::size_t i=0;i<window;++i) {
                const double v=history[(first+i)%window];
                re+=v*cosine[t][i];im+=v*sine[t][i];
            }
            // Fraction of power accounted for by a sinusoid at the
            // candidate frequency. The absolute floor rejects digital zero.
            const bool hit=energy>window*1e-8&&
                2*(re*re+im*im)>.72*window*energy;
            auto& s=tracks[t];
            if(hit) {
                if(!s.active) {s.active=true;s.first=ms;}
                s.last=ms;s.missed=0;
            } else if(s.active&&++s.missed>=2)finished(t,s);
        }
    }
    void push(std::span<const float> pcm) {
        for(float v:pcm) {
            history[samples%window]=std::isfinite(v)?v:0.f;
            ++samples;
            if(samples>=window&&samples%hop==0)analyse();
        }
    }
};
TickDecoder::TickDecoder(std::function<void(double,std::string_view)> cb):
    impl_(std::make_unique<Impl>(std::move(cb))) {}
TickDecoder::~TickDecoder()=default;
void TickDecoder::push(std::span<const float> pcm) {impl_->push(pcm);}
}
