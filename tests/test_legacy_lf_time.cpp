#include "datapump/legacy/lf_time.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using namespace datapump::legacy;
namespace {
using namespace std::chrono;
enum class Station {wwvb,dcf,msf,jjy,mikes};
using Frame=std::array<std::array<int,2>,60>;
struct Event {TimeSource name;std::int64_t utc;std::uint64_t sample;};
void require(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}
std::int64_t epoch(int year,int month,int day,int hour,int minute) {
    return duration_cast<milliseconds>((sys_days{std::chrono::year{year}/std::chrono::month{static_cast<unsigned>(month)}/
        std::chrono::day{static_cast<unsigned>(day)}}+hours{hour}+minutes{minute}).time_since_epoch()).count();
}
void msb(Frame& frame,int pos,int count,int value) {
    for(int i=0;i<count;++i)frame[static_cast<std::size_t>(pos+i)][0]=(value>>(count-i-1))&1;
}
void lsb(Frame& frame,int pos,int count,int value) {
    for(int i=0;i<count;++i)frame[static_cast<std::size_t>(pos+i)][0]=(value>>i)&1;
}
int parity(const Frame& frame,int first,int last) {
    int result=0;
    for(int i=first;i<=last;++i)result^=frame[static_cast<std::size_t>(i)][0];
    return result;
}
// These generators encode fields from the published NIST, PTB, NPL and NICT
// specifications. They share no parsing or pulse-classification production code.
Frame encode(Station station,std::int64_t start,int zone) {
    auto civil_time=sys_time<milliseconds>{milliseconds{start}};
    if(station==Station::dcf||station==Station::msf||station==Station::mikes)civil_time+=minutes{1};
    civil_time+=hours{zone};
    const auto date_floor=floor<days>(civil_time);
    const year_month_day date{date_floor};
    const hh_mm_ss tod{civil_time-date_floor};
    const int y=int(date.year())%100,m=static_cast<int>(unsigned(date.month())),d=static_cast<int>(unsigned(date.day()));
    const auto doy=static_cast<int>((date_floor-sys_days{date.year()/January/1}).count()+1);
    const int h=static_cast<int>(tod.hours().count()),n=static_cast<int>(tod.minutes().count());
    const int w=static_cast<int>(weekday{date_floor}.c_encoding());
    Frame f{};
    if(station==Station::wwvb||station==Station::jjy) {
        for(int i:{0,9,19,29,39,49,59})f[static_cast<std::size_t>(i)][0]=2;
        msb(f,1,3,n/10);msb(f,5,4,n%10);
        msb(f,12,2,h/10);msb(f,15,4,h%10);
        msb(f,22,2,doy/100);msb(f,25,4,(doy/10)%10);msb(f,30,4,doy%10);
        if(station==Station::wwvb) {
            msb(f,45,4,y/10);msb(f,50,4,y%10);f[36][0]=f[38][0]=1;
            f[55][0]=date.year().is_leap();
        } else {
            msb(f,41,4,y/10);msb(f,45,4,y%10);msb(f,50,3,w);
            f[36][0]=parity(f,12,18);f[37][0]=parity(f,1,8);
        }
    } else if(station==Station::dcf||station==Station::mikes) {
        f[17][0]=zone==2;f[18][0]=zone==1;f[20][0]=1;
        lsb(f,21,4,n%10);lsb(f,25,3,n/10);f[28][0]=parity(f,21,27);
        lsb(f,29,4,h%10);lsb(f,33,2,h/10);f[35][0]=parity(f,29,34);
        lsb(f,36,4,d%10);lsb(f,40,2,d/10);lsb(f,42,3,w?w:7);
        lsb(f,45,4,m%10);f[49][0]=m/10;lsb(f,50,4,y%10);lsb(f,54,4,y/10);
        f[58][0]=parity(f,36,57);f[59][0]=-1;
    } else {
        f[0][0]=2;
        msb(f,17,4,y/10);msb(f,21,4,y%10);
        f[25][0]=m/10;msb(f,26,4,m%10);msb(f,30,2,d/10);msb(f,32,4,d%10);
        msb(f,36,3,w);msb(f,39,2,h/10);msb(f,41,4,h%10);msb(f,45,3,n/10);msb(f,48,4,n%10);
        for(int i=53;i<=58;++i)f[static_cast<std::size_t>(i)][0]=1;
        f[54][1]=1^parity(f,17,24);f[55][1]=1^parity(f,25,35);
        f[56][1]=1^parity(f,36,38);f[57][1]=1^parity(f,39,51);
        f[58][1]=zone;
    }
    return f;
}
struct Options {
    double hz=1000.0,noise=0;int zone=0;int cut=0;
    bool corrupt=false,phase_code=false;int corrupt_frame=-1;
    bool positive=false,extra_am=false;int zone_bits=-1;
    double residual=0;
};
std::vector<float> audio(Station station,std::int64_t utc,int frames,Options options={}) {
    std::vector<float> pcm;
    pcm.reserve(static_cast<std::size_t>(frames)*60*8000);
    std::mt19937 random(379162);std::normal_distribution<float> noise(0,1);
    for(int k=0;k<frames;++k) {
        auto code=encode(station,utc+60000*k,options.zone);
        if(station==Station::mikes&&options.zone_bits>=0) {
            code[17][0]=options.zone_bits&1;code[18][0]=(options.zone_bits>>1)&1;
        }
        if(options.corrupt||options.corrupt_frame==k) {
            // Damage one checked field, without changing its redundancy.
            if(station==Station::dcf||station==Station::mikes)code[28][0]^=1;
            else if(station==Station::msf)code[55][1]^=1;
            else if(station==Station::jjy)code[37][0]^=1;
            else code[24][0]=1;
        }
        for(unsigned sec=0;sec<60;++sec)for(unsigned i=0;i<8000;++i) {
            const auto bit=code[sec][0];
            double amplitude=1;
            const double seconds=i/8000.;
            if(station==Station::wwvb) {
                const double width=bit==2?.8:bit==1?.5:.2;
                if(seconds<width)amplitude=.14;
            } else if(station==Station::jjy) {
                const double width=bit==2?.2:bit==1?.5:.8;
                if(seconds>=width)amplitude=.1;
            } else if(station==Station::dcf||station==Station::mikes) {
                const bool mark=bit>=0&&seconds<(bit?.2:.1);
                amplitude=station==Station::mikes&&options.positive?(mark?1:0):(mark?.15:1);
            } else {
                if(sec==0) {if(seconds<.5)amplitude=0;}
                else if(seconds<.1||(seconds<.2&&code[sec][0])||(seconds>=.2&&seconds<.3&&code[sec][1]))amplitude=0;
            }
            const auto index=pcm.size();
            amplitude=options.residual+(1-options.residual)*amplitude;
            // WWVB phase symbols begin 100 ms after each second boundary and
            // persist into the next second, even when capture starts mid-bit.
            const auto symbol=(index+7200)/8000;
            const double phase=options.phase_code&&((symbol*7+symbol/3)%5<2)?std::numbers::pi:0.;
            const double modulation=options.extra_am?1+.5*std::cos(2*std::numbers::pi*1000*static_cast<double>(index)/8000.):1;
            const double sample=.5*amplitude*modulation*std::cos(2*std::numbers::pi*options.hz*static_cast<double>(index)/8000.+.371+phase);
            pcm.push_back(static_cast<float>(sample)+static_cast<float>(options.noise)*noise(random));
        }
    }
    if(options.cut>0)pcm.erase(pcm.begin(),pcm.begin()+options.cut);
    return pcm;
}
using Channel=LfTimeDecoder::Channel;
std::vector<Event> receive(std::span<const float> pcm,double hz=1000,Channel channel=Channel::discover) {
    std::vector<Event> result;
    std::uint64_t received=0;
    LfTimeDecoder decoder([&](double carrier,datapump::legacy::TimeSource name,std::int64_t utc,std::uint64_t sample) {
        require(carrier==hz,"LF decode changed its beat carrier");
        require(sample<=received+317,"LF decode claims an unobserved future sample");
        result.push_back({name,utc,sample});
    },hz,channel);
    while(!pcm.empty()) {
        const auto part=pcm.first(std::min<std::size_t>(317,pcm.size()));
        decoder.push(part);received+=part.size();pcm=pcm.subspan(part.size());
    }
    return result;
}
void successful_frames() {
    const auto date=epoch(2026,12,18,23,57);
    for(auto station:{Station::wwvb,Station::dcf,Station::msf,Station::jjy}) {
        Options options;
        options.zone=station==Station::dcf?1:station==Station::jjy?9:0;
        options.phase_code=station==Station::wwvb;
        options.noise=.01;options.hz=1003.7;options.cut=11213;
        const auto result=receive(audio(station,date,4,options));
        require(!result.empty(),"LF time format was not acquired from a partial first minute");
        for(const auto& e:result) {
            const auto expected=station==Station::wwvb?TimeSource::wwvb_am:station==Station::dcf?TimeSource::dcf_am:station==Station::msf?TimeSource::msf:TimeSource::jjy;
            require(e.name==expected,"LF time format misidentified another protocol");
            const auto sample_time=date+(static_cast<std::int64_t>(e.sample)+options.cut)/8;
            require(std::llabs(e.utc-sample_time)<=12,"LF time decode used the wrong minute or pulse edge");
        }
        require(receive(audio(station,date,3,{.zone=options.zone,.corrupt=true})).empty(),"Corrupt LF time frames supplied clock time");
        require(receive(audio(station,date,2,{.zone=options.zone})).empty(),"LF time supplied clock time before two full frames");
        const auto interrupted=receive(audio(station,date,6,{.zone=options.zone,.corrupt_frame=2}));
        require(!interrupted.empty(),"LF time did not recover after a damaged minute");
        for(const auto& e:interrupted)require(e.utc>=date+300000,"LF time accepted nonconsecutive valid minutes");
    }
}
void detuned_frames() {
    const auto date=epoch(2026,12,18,23,57);
    const std::array stations{Station::wwvb,Station::dcf,Station::msf,Station::jjy};
    constexpr std::array offsets{100.,-120.,180.,-180.};
    constexpr std::array zones{0,1,0,9};
    for(unsigned j=0;j<stations.size();++j) {
        Options options{.hz=1000.+offsets[j],.noise=.035,.zone=zones[j],.cut=11213,
                        .phase_code=stations[j]==Station::wwvb};
        auto pcm=audio(stations[j],date,4,options);
        // Slow fading and changing receiver gain across the capture.
        for(std::size_t i=0;i<pcm.size();++i)
            pcm[i]*=static_cast<float>(.75+.25*std::cos(2*std::numbers::pi*i/(8000.*17.)));
        const auto result=receive(pcm,1000,stations[j]==Station::dcf?Channel::dcf77:Channel::shared60);
        require(!result.empty(),"An offset LF beat was not acquired");
        for(const auto& event:result)
            require(std::llabs(event.utc-(date+(static_cast<std::int64_t>(event.sample)+options.cut)/8))<=12,
                    "A detuned LF beat produced an incorrect UTC time");
    }
}
void preset_isolation() {
    const auto date=epoch(2026,12,18,8,12);
    const auto wrong=[](double,datapump::legacy::TimeSource,std::int64_t,std::uint64_t) {
        throw std::runtime_error("A time preset accepted an unrelated LF service");
    };
    LfTimeDecoder shared(wrong,1000,Channel::shared60);
    shared.push(audio(Station::dcf,date,4,{.zone=1}));
    require(shared.status().source!=TimeSource::dcf_am,"60 kHz indicated a DCF77 frame");
    LfTimeDecoder forty(wrong,1000,Channel::jjy40);
    forty.push(audio(Station::wwvb,date,4,{}));
    require(forty.status().source!=TimeSource::wwvb_am,"40 kHz indicated a WWVB frame");
}
void shallow_modulation() {
    const auto date=epoch(2026,12,18,23,57);
    for(auto station:{Station::wwvb,Station::dcf,Station::msf,Station::jjy}) {
        Options options{.hz=1120,.noise=.007,.zone=station==Station::dcf?1:station==Station::jjy?9:0,
                        .cut=11213,.phase_code=station==Station::wwvb,.residual=.75};
        const auto result=receive(audio(station,date,4,options),1000,station==Station::jjy?Channel::jjy40:Channel::discover);
        require(!result.empty(),"Shallow LF modulation was not acquired");
        for(const auto& event:result) {
            const auto error=event.utc-(date+(static_cast<std::int64_t>(event.sample)+options.cut)/8);
            if(std::llabs(error)>12)throw std::runtime_error("Shallow LF modulation UTC error: "+std::string(time_source_name(event.name))+" "+std::to_string(error)+" ms");
        }
    }
    LfTimeDecoder decoder([](double,datapump::legacy::TimeSource,std::int64_t,std::uint64_t){});
    require(decoder.status().state==LfProgress::State::searching,"Missing acquisition status");
    const auto signal=audio(Station::wwvb,date,2,{.hz=1100,.noise=.01,.phase_code=true});
    decoder.push(std::span(signal).first(80000));
    require(decoder.status().beat_hz==1100,
            "Displayed the nearest bin instead of the measured beat");
}
void calendar_cases() {
    for(const auto march:{epoch(2024,2,29,23,58),epoch(2000,2,29,23,58)})
      for(auto station:{Station::wwvb,Station::dcf,Station::msf,Station::jjy}) {
        const int zone=station==Station::dcf?2:station==Station::msf?1:station==Station::jjy?9:0;
        const auto result=receive(audio(station,march,4,{.zone=zone}));
        require(!result.empty(),"LF leap-year/date rollover failed");
        for(const auto& e:result)require(std::llabs(e.utc-(march+static_cast<std::int64_t>(e.sample)/8))<=12,"LF local clock to UTC conversion failed");
    }
    // Test calendar validation directly, independently of minute acquisition.
    auto frame=encode(Station::dcf,epoch(2026,12,18,8,12),1);
    std::array<int,59> bits{};
    for(unsigned i=0;i<59;++i)bits[i]=frame[i][0];
    require(detail::decode_dcf_time(bits)==epoch(2026,12,18,8,13),"Shared DCF calendar did not decode the announced minute");
    bits[42]^=1;bits[58]^=1;
    require(!detail::decode_dcf_time(bits),"DCF accepted an inconsistent weekday with valid parity");
    bits[42]^=1;bits[58]^=1;bits[17]=bits[18];
    require(!detail::decode_dcf_time(bits),"DCF accepted ambiguous time-zone flags");
    require(!detail::decode_dcf_time(std::span(bits).first(58)),"DCF accepted a short calendar frame");
    bits[18]=0;bits[17]=1;bits[1]=-1;
    require(!detail::decode_dcf_time(bits),"DCF accepted a nonbinary frame");
    // A digit of ten can leave the weighted minute total in range. BCD
    // validity must be checked in addition to whole-field bounds/parity.
    for(unsigned i=0;i<59;++i)bits[i]=frame[i][0];
    bits[21]=0;bits[22]=1;bits[23]=0;bits[24]=1;
    bits[28]=0;for(unsigned i=21;i<28;++i)bits[28]^=bits[i];
    require(!detail::decode_dcf_time(bits),"DCF accepted an invalid BCD digit with valid parity");
    const auto final=encode(Station::dcf,epoch(2016,12,31,23,59),1);
    for(unsigned i=0;i<59;++i)bits[i]=final[i][0];
    require(detail::decode_dcf_time(bits)==epoch(2017,1,1,0,0),"DCF midnight boundary");
    bits[19]=1;
    require(!detail::decode_dcf_time(bits),"DCF extrapolated a warned leap-minute boundary");
}
void bad_inputs() {
    std::vector<float> pcm(190*8000);
    require(receive(pcm).empty(),"Silence produced LF time");
    std::mt19937 random(7164);std::normal_distribution<float> noise(0,.25f);
    for(auto& value:pcm)value=noise(random);
    require(receive(pcm).empty(),"Noise produced LF time");
    LfTimeDecoder status({});
    status.push(std::span(pcm).first(80000));
    require(status.status().state==LfProgress::State::no_beat,"Noise displayed as an acquired LF tone");
    for(std::size_t i=0;i<pcm.size();++i)pcm[i]=static_cast<float>(.5*std::cos(2*std::numbers::pi*1000*static_cast<double>(i)/8000.));
    require(receive(pcm).empty(),"An unmodulated carrier produced LF time");
    status.push(std::span(pcm).first(80000));
    require(status.status().state==LfProgress::State::no_contrast,"Steady carrier reported as pulsed");
    for(std::size_t i=0;i<pcm.size();++i)if(i%7919==0)pcm[i]=std::numeric_limits<float>::quiet_NaN();
    require(receive(pcm).empty(),"Invalid samples produced LF time");
    for(double hz:{0.,99.,3501.,std::numeric_limits<double>::infinity()}) {
        bool failed=false;try {LfTimeDecoder decoder({},hz);}catch(const std::invalid_argument&) {failed=true;}
        require(failed,"Invalid LF audio frequency accepted");
    }
}
void adjacent_interference() {
    const auto date=epoch(2026,12,18,23,57);
    auto signal=audio(Station::wwvb,date,4,{.hz=1003.7,.noise=.01,.phase_code=true});
    // A much stronger, off-channel audio signal can dominate the broadband
    // waterfall without being the time carrier. The decoder must retain the
    // narrow beat and its pulse widths, including phase reversals.
    for(std::size_t i=0;i<signal.size();++i) {
        const double t=static_cast<double>(i)/8000.;
        signal[i]+=static_cast<float>(.8*std::cos(2*std::numbers::pi*559*t)+
                                     .15*std::cos(2*std::numbers::pi*573.4*t));
    }
    const auto events=receive(signal,1000,Channel::shared60);
    require(!events.empty(),"Adjacent interference obscured a valid WWVB carrier");
    for(const auto& event:events)
        require(event.name==TimeSource::wwvb_am&&
            std::llabs(event.utc-(date+static_cast<std::int64_t>(event.sample)/8))<=12,
            "Adjacent interference produced an incorrect WWVB timestamp");
    std::vector<float> carrier(10*8000);
    for(std::size_t i=0;i<carrier.size();++i) {
        const double t=static_cast<double>(i)/8000.;
        carrier[i]=static_cast<float>(.1*std::cos(2*std::numbers::pi*1000.016*t)+
                                     .8*std::cos(2*std::numbers::pi*559*t));
    }
    LfTimeDecoder decoder({},1000,Channel::shared60);
    decoder.push(carrier);
    const auto status=decoder.status();
    require(status.state==LfProgress::State::no_contrast&&status.beat_hz==1000,
            "An adjacent signal hid the steady beat or invented time pulses");
    require(receive(carrier,1000,Channel::shared60).empty(),
            "Unmodulated carrier and adjacent interference supplied time");
}
void wwvb_announcements() {
    // Preserve the reviewer's PCM-level counterexample. A legal year digit
    // can be damaged repeatedly while all framing and clock fields agree.
    const auto start=epoch(2024,6,30,23,57);
    auto faulty=audio(Station::wwvb,start,4);
    for(unsigned i=0;i<4;++i) {
        auto frame=faulty.begin()+i*480000;
        std::copy_n(frame+51*8000,8000,frame+52*8000); // 2024 -> 2026, LYI stays 1.
    }
    require(receive(faulty).empty(),"WWVB year damage contradicted the leap-year indicator");

    const auto january=epoch(2024,1,15,8,23);
    auto late=audio(Station::wwvb,january,4);
    for(unsigned i=0;i<4;++i) {
        auto frame=late.begin()+i*480000;
        std::copy_n(frame+54*8000,8000,frame+55*8000); // Delayed assertion is allowed.
    }
    require(!receive(late).empty(),"WWVB rejected the allowed early-year indicator transition");
    auto missing=audio(Station::wwvb,start,4);
    for(unsigned i=0;i<4;++i) {
        auto frame=missing.begin()+i*480000;
        std::copy_n(frame+54*8000,8000,frame+55*8000);
    }
    require(receive(missing).empty(),"WWVB accepted a missing leap-year indicator after February 28");

    // The actual 2016 UTC leap second. Repeat the position marker at 23:59:60
    // and shift the following ordinary frames by one physical second.
    const auto leap_start=epoch(2016,12,31,23,57);
    auto leap=audio(Station::wwvb,leap_start,7);
    for(unsigned i=0;i<3;++i) {
        auto frame=leap.begin()+i*480000;
        std::copy_n(frame+51*8000,8000,frame+56*8000); // Leap-second warning.
    }
    const std::vector<float> marker(leap.begin()+179*8000,leap.begin()+180*8000);
    leap.insert(leap.begin()+180*8000,marker.begin(),marker.end());
    const auto result=receive(leap);
    bool resumed=false;
    for(const auto& e:result)if(e.utc>=leap_start+180000) {
        require(e.utc>=leap_start+300000,"WWVB extrapolated a warned leap minute or reused stale confidence");
        const auto corrected=leap_start+static_cast<std::int64_t>(e.sample)/8-1000;
        require(std::llabs(e.utc-corrected)<=12,"WWVB resumed at the wrong sample after a leap second");
        resumed=true;
    }
    require(resumed,"WWVB did not reacquire ordinary minutes after the leap second");
}
void mikes_frames() {
    const auto start=epoch(2026,12,18,23,57);
    for(const bool positive:{false,true})for(int flags=0;flags<4;++flags) {
        Options options{.hz=1003.7,.noise=.01,.cut=11213,.positive=positive,.extra_am=!positive,.zone_bits=flags};
        const auto result=receive(audio(Station::mikes,start,4,options),1000,Channel::mikes);
        require(!result.empty(),"MIKES did not acquire its explicitly selected UTC code");
        for(const auto& e:result) {
            require(e.name==datapump::legacy::TimeSource::mikes,"MIKES preset emitted a competing LF time format");
            require(std::llabs(e.utc-(start+(static_cast<std::int64_t>(e.sample)+options.cut)/8))<=12,
                "MIKES interpreted zone flags or pulse polarity as a UTC adjustment");
        }
    }
    require(receive(audio(Station::mikes,start,4,{.corrupt=true,.positive=true}),1000,Channel::mikes).empty(),
        "MIKES accepted damaged minute parity");
    require(receive(audio(Station::mikes,start,2,{.positive=true}),1000,Channel::mikes).empty(),
        "MIKES supplied time before two complete valid frames");
    for(const auto station:{Station::wwvb,Station::jjy,Station::msf}) {
        const int zone=station==Station::jjy?9:0;
        require(receive(audio(station,start,4,{.zone=zone}),1000,Channel::mikes).empty(),
            "Explicit MIKES reception emitted an unrelated time protocol");
    }
    const auto positive=audio(Station::mikes,start,4,{.positive=true});
    require(receive(positive).empty(),"Ordinary LF reception guessed MIKES from UTC-like data");
}
}
int main() {
    try {successful_frames();detuned_frames();preset_isolation();shallow_modulation();calendar_cases();bad_inputs();adjacent_interference();wwvb_announcements();mikes_frames();std::cout<<"LF time pulse, calendar, continuity and negative controls passed\n";}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
    return 0;
}
