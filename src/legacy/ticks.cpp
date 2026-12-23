#include "datapump/legacy/ticks.hpp"

#include <array>
#include <bit>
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
// RWM's 1 Hz mode doubles selected 100 ms pulses at +200 ms. The
// marked seconds must form a consecutive run starting at the beginning
// of one of the two sign groups. Missing pulses are not zero bits.
int signed_run(std::uint64_t bits,unsigned positive,unsigned negative,unsigned width) {
    const auto mask=(std::uint64_t{1}<<width)-1;
    const auto pos=(bits>>positive)&mask,neg=(bits>>negative)&mask;
    if((pos&&neg)||(pos&(pos+1))||(neg&(neg+1)))return 100;
    return int(std::popcount(pos))-int(std::popcount(neg));
}
std::string hundredths(int n) {
    const auto magnitude=std::abs(n);
    return std::string(n<0?"-":"+")+std::to_string(magnitude/100)+"."+
        char('0'+magnitude/10%10)+char('0'+magnitude%10);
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
    struct Fortieths {
        std::uint64_t previous=0,last_report=0;
        unsigned run=0;
    } fortieths;
    struct RwmMinute {
        bool active=false,invalid=false;
        std::uint64_t start=0,base=0,doubled=0;
    } rwm;
    struct ShortCode {
        bool active=false,invalid=false;
        std::uint64_t start=0,base=0,doubled=0;
    } hla;
    struct LengthCode {
        bool active=false;
        unsigned run=0;
        std::uint64_t start=0,previous=0,seen=0,marked=0;
    } lol;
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
    void forty_tick(std::uint64_t start,std::uint64_t length) {
        auto& s=fortieths;
        // A1N acquisition bursts at RAB/RJH use 12.5 ms pulses on
        // a 25 ms grid. The short analysis window trims their edges.
        if(length<8||length>16) {s={};return;}
        const auto gap=start-s.previous;
        if(!s.run||gap<23||gap>27) {s.run=1;s.last_report=0;}
        else if(s.run<100)++s.run;
        s.previous=start;
        if(s.run>=40&&(!s.last_report||start-s.last_report>=30000)) {
            if(announce)announce(1000.,"40 Hz 12.5 ms pulses (RAB/RJH-like)");
            s.last_report=start;
        }
    }
    void rwm_tick(std::uint64_t start,std::uint64_t length) {
        if(shape(length)==Shape::marker500) {
            if(rwm.active&&start>rwm.start&&
               start-rwm.start>=59980&&start-rwm.start<=60020&&
               !rwm.invalid) {
                // Require every base pulse. In particular a missing signal
                // during a sign group must never be interpreted as a zero.
                constexpr auto required=(std::uint64_t{1}<<60)-2;
                const int dut=signed_run(rwm.doubled,1,9,8);
                const int fine=signed_run(rwm.doubled,21,31,4);
                constexpr auto groups=(((std::uint64_t{1}<<16)-1)<<1)|
                    (std::uint64_t{15}<<21)|(std::uint64_t{15}<<31);
                if((rwm.base&required)==required&&!(rwm.doubled&~groups)&&
                   dut!=100&&fine!=100&&announce) {
                    const int total=dut*10+fine*2;
                    const auto label="RWM-like 1 Hz DUT1 "+hundredths(dut*10)+
                        " s, dUT1 "+hundredths(fine*2)+" s, UT1-UTC "+
                        hundredths(total)+" s";
                    announce(1000.,label);
                }
            }
            rwm={true,false,start,0,0};
            return;
        }
        if(!rwm.active||start<=rwm.start)return;
        const auto elapsed=start-rwm.start;
        if(elapsed>=60000) {rwm={};return;}
        // A minute marker and subsequent 100 ms pulses share the same
        // measurement-window delay. Allow a small amount of timing jitter.
        if(length<85||length>110) {rwm.invalid=true;return;}
        const auto second=(elapsed+10)/1000;
        const auto remainder=std::int64_t(elapsed)-std::int64_t(second*1000);
        if(second<1||second>59) {rwm.invalid=true;return;}
        const auto bit=std::uint64_t{1}<<second;
        if(std::abs(remainder)<=15) {
            if(rwm.base&bit)rwm.invalid=true;
            rwm.base|=bit;
        } else if(std::abs(remainder-200)<=15) {
            if(rwm.doubled&bit)rwm.invalid=true;
            rwm.doubled|=bit;
        } else rwm.invalid=true;
    }
    void hla_tick(std::uint64_t start,std::uint64_t length) {
        if(shape(length)==Shape::marker800) {
            if(hla.active&&start>hla.start&&start-hla.start>=59980&&
               start-hla.start<=60020&&!hla.invalid&&announce) {
                constexpr auto required=(std::uint64_t{1}<<17)-2;
                const int dut=signed_run(hla.doubled,1,9,8);
                if((hla.base&required)==required&&dut!=100) {
                    const auto label="HLA-like doubled ticks DUT1 "+hundredths(dut*10)+" s";
                    announce(1800.,label);
                }
            }
            hla={true,false,start,0,0};
            return;
        }
        if(!hla.active||start<=hla.start)return;
        const auto elapsed=start-hla.start;
        // Only the first sixteen seconds carry this code. Retain the
        // candidate until the next minute marker confirms the frame.
        if(elapsed>=17000)return;
        if(length<2||length>18) {hla.invalid=true;return;}
        const auto second=(elapsed+10)/1000;
        if(second<1||second>16) {hla.invalid=true;return;}
        const auto remainder=std::int64_t(elapsed)-std::int64_t(second*1000);
        const auto bit=std::uint64_t{1}<<second;
        if(std::abs(remainder)<=15) {
            if(hla.base&bit)hla.invalid=true;
            hla.base|=bit;
        } else if(std::abs(remainder-100)<=15) {
            if(hla.doubled&bit)hla.invalid=true;
            hla.doubled|=bit;
        } else hla.invalid=true;
    }
    void lol_tick(std::uint64_t start,std::uint64_t length) {
        auto& s=lol;
        const bool normal=length>=2&&length<=18;
        // LOL uses lengthened 45 ms ticks for the ITU DUT1 code.
        const bool marked=length>=32&&length<=55;
        if(!normal&&!marked) {s={};return;}
        const auto gap=start-s.previous;
        if(s.run>=5&&gap>=1950&&gap<=2050) {
            if(s.active&&start>s.start&&start-s.start>=59980&&start-s.start<=60020&&
               announce) {
                constexpr auto required=(std::uint64_t{1}<<59)-2;
                const int dut=signed_run(s.marked,1,9,8);
                constexpr auto code_bits=(std::uint64_t{1}<<17)-2;
                if((s.seen&required)==required&&!(s.marked&~code_bits)&&dut!=100) {
                    const auto label="LOL-like lengthened ticks DUT1 "+hundredths(dut*10)+" s";
                    announce(1000.,label);
                }
            }
            // A missing 59th tick identifies the next minute boundary.
            s.active=true;s.start=start;s.seen=s.marked=0;s.run=1;
        } else if(s.run&&gap>=950&&gap<=1050) {
            if(s.run<100)++s.run;
            if(s.active) {
                const auto elapsed=start-s.start;
                const auto second=(elapsed+10)/1000;
                if(second>=1&&second<=58&&
                   std::abs(std::int64_t(elapsed)-std::int64_t(second*1000))<=20) {
                    const auto bit=std::uint64_t{1}<<second;
                    s.seen|=bit;
                    if(marked)s.marked|=bit;
                } else s.active=false;
            }
        } else {s={};s.run=1;}
        s.previous=start;
    }
    void finished(std::size_t t,Track& s) {
        s.active=false;
        const auto length=s.last-s.first+1;
        const auto type=shape(length);
        const auto start=s.first;
        if(tones[t]==1000.) {
            fast_tick(start,length);
            forty_tick(start,length);
            rwm_tick(start,length);
            lol_tick(start,length);
        }
        if(tones[t]==1800.)hla_tick(start,length);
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
