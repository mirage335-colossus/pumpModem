#include "legacy_wwv_fixture.hpp"
#include "datapump/legacy/wwv.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace datapump::legacy;
constexpr unsigned rate=8000;
struct Seen {std::int64_t utc;std::uint64_t sample;};
void check(bool condition,const char* reason) {if(!condition)throw std::runtime_error(reason);}
using namespace wwv_fixture;
std::vector<Seen> decode(std::span<const float> pcm,std::size_t block=137) {
    std::vector<Seen> seen;
    WwvDecoder decoder([&](double hz,datapump::legacy::TimeSource source,std::int64_t utc,std::uint64_t sample) {
        check(hz==100&&source==datapump::legacy::TimeSource::wwv,"WWV station or waterfall frequency changed");
        check(sample<=pcm.size(),"WWV observation points beyond input");
        seen.push_back({utc,sample});
    },{},false);
    for(std::size_t i=0;i<pcm.size();i+=block)
        decoder.push(pcm.subspan(i,std::min(block,pcm.size()-i)));
    return seen;
}
std::vector<Bits> ordinary() {
    return {frame(26,352,6,30),frame(26,352,6,31),frame(26,352,6,32),frame(26,352,6,33)};
}
void acquisition() {
    for(const double skip:{0.,.037,17.219,58.413}) {
        Sound sound;sound.skip=skip;sound.other_tones=true;sound.noise=.015;
        const auto seen=decode(audio(ordinary(),sound),static_cast<unsigned>(1+skip*791)%811+1);
        check(seen.size()==2,"WWV did not acquire consecutive complete frames");
        for(const auto event:seen) {
            const auto seconds=(event.utc-1797575400000)/1000;
            const auto expected=static_cast<std::int64_t>(std::llround((seconds-skip)*rate));
            check(std::abs(static_cast<std::int64_t>(event.sample)-expected)<=120,"WWV second boundary exceeds 15 ms fixture tolerance");
            check(seconds==119||seconds==179||seconds==239,"WWV UTC calendar or minute semantics differ");
        }
    }
}
void gain_and_frequency() {
    for(const double frequency:{98.,100.7,102.}) {
        Sound sound;sound.frequency=frequency;sound.gain=.15;sound.noise=.0015;sound.ppm=100;
        const auto seen=decode(audio(ordinary(),sound),619);
        check(seen.size()==2,"WWV failed modest gain/frequency/sample-clock changes");
        for(const auto event:seen) {
            const double seconds=(event.utc-1797575400000)/1000.;
            const auto expected=static_cast<std::int64_t>(std::llround(seconds*rate/1.0001));
            check(std::abs(static_cast<std::int64_t>(event.sample)-expected)<=120,"WWV sample clock movement corrupted its timestamp");
        }
    }
}
void invalid_fields() {
    for(unsigned kind=0;kind<8;++kind) {
        auto frames=ordinary();
        for(auto& f:frames) {
            if(kind==0)f[14]=1;
            if(kind==1)f[9]=0;
            if(kind==2)f[10]=f[11]=f[12]=f[13]=1;
            if(kind==3)f[35]=f[38]=1; // invalid BCD day tens
        }
        if(kind==4) {
            // Individually valid timestamps advancing by two minutes must
            // never satisfy consecutive-frame corroboration.
            for(unsigned j=0;j<frames.size();++j)frames[j]=frame(26,352,6,30+2*j);
        }
        if(kind==5)for(auto& f:frames)f=frame(26,352,24,30);
        if(kind==6)for(auto& f:frames)f=frame(26,352,6,60);
        if(kind==7)for(auto& f:frames)f=frame(26,0,6,30);
        check(decode(audio(frames)).empty(),"WWV accepted malformed or inconsistent calendar frames");
    }
}
void rollovers() {
    const std::array<Bits,4> frames{frame(24,366,23,57),frame(24,366,23,58),frame(24,366,23,59),frame(25,1,0,0)};
    const auto seen=decode(audio(frames));
    check(seen.size()==2&&seen[0].utc==1735689599000&&seen[1].utc==1735689659000,
        "WWV failed a leap-year and century-day rollover");
    auto warned=frames;warned[2][2]=1;
    check(decode(audio(warned)).empty(),"WWV accepted the warned leap-second minute");
    const std::array<Bits,2> nonleap{frame(25,366,23,58),frame(25,366,23,59)};
    check(decode(audio(nonleap)).empty(),"WWV accepted day 366 in a non-leap year");
    auto control=ordinary();
    for(auto& f:control)f[1]=f[2]=f[3]=f[55]=1;
    check(decode(audio(control)).size()==2,"WWV control flags changed the ordinary UTC calendar");
}
void interruptions_and_noise() {
    auto pcm=audio(ordinary());
    std::fill(pcm.begin()+85*rate,pcm.begin()+95*rate,0.f);
    const auto recovered=decode(pcm);
    check(recovered.size()==1&&recovered.back().utc==1797575639000,"WWV failed reacquisition after lost symbols");
    std::vector<float> noise(190*rate);
    std::mt19937 random(615812);std::normal_distribution<float> gaussian(0,.12);
    for(auto& sample:noise)sample=gaussian(random);
    check(decode(noise).empty(),"WWV accepted noise");
    for(unsigned i=0;i<noise.size();++i)noise[i]=.3f*std::sin(2*std::numbers::pi*100*i/rate);
    check(decode(noise).empty(),"WWV accepted a continuous 100 Hz tone");
    std::fill(noise.begin(),noise.end(),0.f);
    check(decode(noise).empty(),"WWV accepted silence");
    for(const double frequency:{90.,110.,150.,200.}) {
        Sound wrong;wrong.frequency=frequency;
        check(decode(audio(ordinary(),wrong)).empty(),"WWV accepted time-like keying on an unrelated subcarrier");
    }
}
void folded_clock() {
    // Strong gain changes defeat a six-second peak reference. The USB
    // carrier still provides a phase reference during the low intervals.
    auto pcm=audio(ordinary(),Sound{.skip=.233});
    std::mt19937 rng(4711);
    std::normal_distribution<float> noise(0,.008f);
    for(std::size_t i=0;i<pcm.size();++i) {
        const double t=double(i)/rate;
        const double gain=std::fmod(t+.233,4.)<2?.20:1.;
        pcm[i]=static_cast<float>(gain*(.62+pcm[i])*std::cos(2*std::numbers::pi*1002.75*t+.21))+noise(rng);
    }
    unsigned fixes=0,seconds=0;
    WwvDecoder d([&](double,TimeSource source,std::int64_t utc,std::uint64_t sample){
        check(source==TimeSource::wwv,"Wrong time source for fitted code");
        const double edge=(utc-1797575400000LL)/1000.-.233;
        check(std::abs(double(sample)/rate-edge)<.016,"Fitted USB clock edge drifted");
        ++fixes;
    },{},true,{},[&](unsigned period,unsigned second,std::uint64_t sample){
        check(period==1&&second==0&&sample<pcm.size(),"Unexpected partial phase");
        ++seconds;
    });
    for(std::size_t i=0;i<pcm.size();i+=389)
        d.push(std::span(pcm).subspan(i,std::min<std::size_t>(389,pcm.size()-i)));
    check(fixes&&seconds,"No time recovered under periodic gain changes");

    // An hour or date conflict preserves the minute of the hour. If the
    // minute conflicts as well, only the second in the minute is known.
    auto conflict=ordinary();
    conflict[2]=frame(26,353,7,32);
    conflict[3]=frame(26,353,7,43);
    unsigned hour=0,minute=0;
    WwvDecoder disagree([](double,TimeSource,std::int64_t,std::uint64_t) {
        throw std::runtime_error("Inconsistent calendars became a UTC fix");
    },{},false,{},[&](unsigned period,unsigned second,std::uint64_t) {
        if(period==3600&&second==32*60+59)++hour;
        else if(period==60&&second==59)++minute;
        else check(period==1&&second==0,"Impossible clock phase");
    });
    auto signal=audio(conflict);
    signal.resize(signal.size()+rate);
    disagree.push(signal);
    check(hour==1&&minute==1,"Lost useful phase when civil time disagreed");
    std::normal_distribution<float> hiss(0,.12f);
    for(auto& x:signal)x=hiss(rng);
    WwvDecoder reject({}, {},false,{},[](unsigned,unsigned,std::uint64_t){
        throw std::runtime_error("Noise became a phase suggestion");
    });
    reject.push(signal);
}
void early_folded_cue() {
    const double skip=.233;
    auto pcm=audio(ordinary(),Sound{.skip=skip});
    pcm.resize(18*rate);
    unsigned reports=0;
    std::uint64_t sample=0;
    WwvDecoder decoder({}, {},false,{},[&](unsigned period,unsigned second,std::uint64_t at) {
        check(period==1&&second==0,"Early WWV cue was not fractional-second only");
        ++reports;sample=at;
    });
    decoder.push(pcm);
    check(reports==1,"Strong valid WWV did not produce one early cue");
    const double recovered=double(sample)/rate+skip;
    check(std::abs(recovered-std::round(recovered))<.018,
        "Early WWV cue did not preserve the measured second origin");
    check(sample/rate<11,"Strong WWV cue waited beyond the early acquisition window");

    // One-second periodic keyed carriers are easy to fit by phase alone.
    // Equal-duration pulses (and an in-between 300 ms pulse) must not
    // masquerade as a valid WWV sequence with its distinct pulse widths.
    for(const double width:{.20,.30}) {
        std::vector<float> periodic(20*rate);
        for(std::size_t i=0;i<periodic.size();++i) {
            const double t=double(i)/rate;
            const double level=std::fmod(t,1.)<width?.20:.06;
            periodic[i]=static_cast<float>(level*std::sin(2*std::numbers::pi*100*t+.3));
        }
        unsigned false_reports=0;
        WwvDecoder reject({}, {},false,{},[&](unsigned,unsigned,std::uint64_t){++false_reports;});
        reject.push(periodic);
        check(false_reports==0,"Periodic keyed tone passed WWV pulse-shape gate");
    }
    std::vector<float> shallow(20*rate);
    for(std::size_t i=0;i<shallow.size();++i) {
        const double t=double(i)/rate;
        const double level=std::fmod(t,1.)<.8?.20:.17;
        shallow[i]=static_cast<float>(level*std::sin(2*std::numbers::pi*100*t+.3));
    }
    unsigned shallow_reports=0;
    WwvDecoder shallow_reject({}, {},false,{},[&](unsigned,unsigned,std::uint64_t){++shallow_reports;});
    shallow_reject.push(shallow);
    check(shallow_reports==0,"Shallow periodic AM passed WWV contrast gate");
}
void early_folded_cue_offsets() {
    const auto frames=ordinary();
    for(const double skip:{.233,.995})
    for(const double noise:{0.,.008,.02})
    for(const int shift_ms:{-30,30}) {
        auto pcm=audio(std::span(frames).first(1),Sound{.skip=skip,.noise=noise,.seed=4711});
        pcm.resize(18*rate);
        const auto shift=std::ptrdiff_t(shift_ms)*rate/1000;
        if(shift>0)pcm.insert(pcm.begin(),static_cast<std::size_t>(shift),0.f);
        else pcm.erase(pcm.begin(),pcm.begin()+static_cast<std::ptrdiff_t>(-shift));
        unsigned reports=0;
        double residual_ms=0;
        WwvDecoder decoder({}, {},false,{},[&](unsigned period,unsigned second,std::uint64_t sample) {
            if(reports++)return;
            check(period==1&&second==0,"Shifted WWV cue was not fractional-second only");
            // Undo the deliberate sample shift and compare with the source
            // second boundary. The near-wrap skip catches a phase that is
            // consistently early or late across the 1 s fold boundary.
            residual_ms=std::remainder(double(sample)/rate+skip-shift_ms/1000.,1.)*1000.;
        });
        decoder.push(pcm);
        check(reports&&std::abs(residual_ms)<=10.,
            "First WWV phase cue moved by more than 10 ms under sample shift/noise");
    }
}
void usb_and_unverified_activity() {
    // An SSB receiver tuned 1 kHz below the RF carrier translates the
    // modulation to 900/1100 Hz. Generate the RF envelope independently of
    // the detector, including a carrier and a small tuning error.
    auto base=audio(ordinary());
    for(const double offset:{0.,1.2,-1.2,5.,-5.,10.,-10.}) {
        auto usb=base;
        for(std::size_t i=0;i<usb.size();++i) {
            const double carrier=std::cos(2*std::numbers::pi*(1000+offset)*i/rate+.31);
            usb[i]=static_cast<float>((.7+usb[i])*carrier);
        }
        std::vector<std::int64_t> times;
        WwvDecoder decoder([&](double hz,datapump::legacy::TimeSource source,std::int64_t utc,std::uint64_t) {
            check(hz==100&&source==datapump::legacy::TimeSource::wwv,"USB changed WWV announcement convention");
            times.push_back(utc);
        });
        for(std::size_t i=0;i<usb.size();i+=397)
            decoder.push(std::span(usb).subspan(i,std::min<std::size_t>(397,usb.size()-i)));
        if(times.size()!=2)throw std::runtime_error("USB sideband failed to recover WWV calendar at offset "+std::to_string(offset));
    }
    auto frames=ordinary();
    for(auto& f:frames) {f[0]=2;f[14]=1;} // valid position markers, non-WWV calendar
    auto pcm=audio(frames);
    unsigned activity=0,utc=0;
    WwvDecoder decoder([&](double,datapump::legacy::TimeSource,std::int64_t,std::uint64_t){++utc;},
        [&](double hz,std::uint64_t sample) {
            check(hz==100&&sample<pcm.size(),"unverified activity has invalid provenance");
            ++activity;
        },false);
    decoder.push(pcm);
    check(activity>0&&utc==0,"BCD activity was confused with a verified UTC calendar");
}
Bits irig_h(unsigned day,unsigned hour,unsigned minute) {
    Bits b{};b[0]=2;
    for(unsigned i=0;i<60;i+=10)b[(i+59)%60]=2;
    // IRIG 200, format H, table 7. Decimal weights in transmitted order.
    const auto digit=[&](unsigned pos,unsigned n,unsigned width) {
        for(unsigned i=0;i<width;++i)b[pos+i]=(n>>i)&1;
    };
    digit(10,minute%10,4);digit(15,minute/10,3);
    digit(20,hour%10,4);digit(25,hour/10,2);
    digit(30,day%10,4);digit(35,day/10%10,4);digit(40,day/100,2);
    b[53]=1; // Uninterpreted control function
    return b;
}
std::vector<float> irig_audio(std::span<const Bits> frames) {
    std::vector<float> pcm(frames.size()*60*rate);
    for(std::size_t i=0;i<pcm.size();++i) {
        const auto second=i/rate;
        const auto symbol=frames[second/60][second%60];
        const double width=symbol==2?.8:symbol==1?.5:.2;
        // IRIG-H has continuous mark/space modulation, with no WWV
        // 30 ms blanking at the start of each second.
        const double amplitude=(double(i%rate)/rate<width)?.20:.06;
        pcm[i]=static_cast<float>(amplitude*std::sin(2*std::numbers::pi*100*i/rate+.4));
    }
    return pcm;
}
void hla_partial() {
    const std::array<Bits,4> frames{irig_h(365,23,58),irig_h(365,23,59),
        irig_h(1,0,0),irig_h(1,0,1)};
    auto pcm=irig_audio(frames);
    struct Partial {unsigned day,hour,minute;std::uint64_t sample;};
    std::vector<Partial> seen;
    unsigned utc=0;
    WwvDecoder decoder([&](double,datapump::legacy::TimeSource,std::int64_t,std::uint64_t){++utc;},
        {},false,[&](double hz,unsigned day,unsigned hour,unsigned minute,std::uint64_t sample) {
            check(hz==100,"IRIG-H frequency convention changed");
            seen.push_back({day,hour,minute,sample});
        });
    for(std::size_t i=0;i<pcm.size();i+=173)
        decoder.push(std::span(pcm).subspan(i,std::min<std::size_t>(173,pcm.size()-i)));
    check(utc==0&&seen.size()==2,"IRIG-H partial frame acquisition failed");
    check(seen[0].day==1&&seen[0].hour==0&&seen[0].minute==0&&
          std::abs(static_cast<std::int64_t>(seen[0].sample)-120*rate)<120,
          "IRIG-H midnight rollover or frame epoch failed");
    check(seen[1].day==1&&seen[1].minute==1,"IRIG-H minute progression failed");
    auto bad=frames;
    for(auto& f:bad)f[14]=1; // index marker must be zero
    unsigned rejected=0;
    WwvDecoder invalid({}, {},false,[&](double,unsigned,unsigned,unsigned,std::uint64_t){++rejected;});
    invalid.push(irig_audio(bad));
    check(rejected==0,"IRIG-H accepted invalid index markers");
}
}
int main() {
    try {
        acquisition();gain_and_frequency();invalid_fields();rollovers();interruptions_and_noise();
        folded_clock();early_folded_cue();early_folded_cue_offsets();
        usb_and_unverified_activity();hla_partial();
        std::cout<<"WWV/WWVH calendar, sample epochs, acquisition and rejection checks passed\n";
    } catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
    return 0;
}
