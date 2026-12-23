#include "datapump/legacy/lf_time.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <deque>
#include <limits>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <utility>

namespace datapump::legacy {
namespace {
constexpr std::uint64_t rate=8000,block=80,second=rate,minute=60*rate;
using Bits=std::array<int,60>;
using Epoch=std::optional<std::int64_t>;
bool near(std::uint64_t value,std::uint64_t target,std::uint64_t tolerance=320) {
    return value>target?value-target<=tolerance:target-value<=tolerance;
}
int msb(const Bits& b,unsigned start,unsigned count) {
    int value=0;
    for(unsigned i=0;i<count;++i)value=2*value+b[start+i];
    return value;
}
int lsb(const Bits& b,unsigned start,unsigned count) {
    int value=0;
    for(unsigned i=0;i<count;++i)value+=b[start+i]<<i;
    return value;
}
bool parity(const Bits& b,unsigned first,unsigned last,int check,int odd=0) {
    for(auto i=first;i<=last;++i)check^=b[i];
    return check==odd;
}
Epoch civil(int year,int month,int day,int hour,int minutes,int offset_hours,
            std::optional<unsigned> weekday={}) {
    using namespace std::chrono;
    if(year<2000||year>2099||month<1||month>12||day<1||day>31||hour<0||hour>23||minutes<0||minutes>59)return {};
    const year_month_day date{std::chrono::year{year},std::chrono::month{static_cast<unsigned>(month)},
                              std::chrono::day{static_cast<unsigned>(day)}};
    if(!date.ok())return {};
    const sys_days days{date};
    if(weekday&&std::chrono::weekday{days}.c_encoding()!=*weekday)return {};
    return duration_cast<milliseconds>((days+hours{hour-offset_hours}+std::chrono::minutes{minutes}).time_since_epoch()).count();
}
Epoch ordinal(int year,int day,int hour,int minutes,int offset_hours,std::optional<unsigned> weekday={}) {
    using namespace std::chrono;
    if(year<2000||year>2099||day<1||day>(std::chrono::year{year}.is_leap()?366:365))return {};
    const year_month_day date{sys_days{std::chrono::year{year}/January/1}+days{day-1}};
    return civil(year,static_cast<unsigned>(date.month()),static_cast<unsigned>(date.day()),hour,minutes,offset_hours,weekday);
}
bool binary(const Bits& b,unsigned size=60) {
    return std::all_of(b.begin(),b.begin()+size,[](int v){return v==0||v==1;});
}
Epoch decode_irig(Bits b,bool jjy) {
    for(unsigned i:{0u,9u,19u,29u,39u,49u,59u}) {
        if(b[i]!=2)return {};
        b[i]=0;
    }
    if(!binary(b))return {};
    for(unsigned i:{4u,10u,11u,14u,20u,21u,24u,34u,35u})if(b[i])return {};
    const int mt=msb(b,1,3),mu=msb(b,5,4),ht=msb(b,12,2),hu=msb(b,15,4);
    const int dh=msb(b,22,2),dt=msb(b,25,4),du=msb(b,30,4);
    const int yt=msb(b,jjy?41:45,4),yu=msb(b,jjy?45:50,4);
    if(mt>5||mu>9||ht>2||hu>9||dt>9||du>9||yt>9||yu>9)return {};
    if(jjy) {
        for(unsigned i:{38u,40u,55u,56u,57u,58u})if(b[i])return {};
        if(!parity(b,12,18,b[36])||!parity(b,1,8,b[37]))return {};
        // At minutes 15 and 45 JJY sends its Morse callsign instead of year.
        if(10*mt+mu==15||10*mt+mu==45)return {};
        const auto dow=msb(b,50,3);
        if(dow>6)return {};
        return ordinal(2000+10*yt+yu,100*dh+10*dt+du,10*ht+hu,10*mt+mu,9,static_cast<unsigned>(dow));
    }
    for(unsigned i:{44u,54u})if(b[i])return {};
    const auto sign=msb(b,36,3);
    if(sign!=5&&sign!=2)return {};
    if(msb(b,40,4)>9)return {};
    const int year=2000+10*yt+yu,day=100*dh+10*dt+du;
    const bool leap=std::chrono::year{year}.is_leap();
    // NIST SP 250-67 permits delayed assertion before February 29.
    // The flag is reset on January 1 of the following year. Away from
    // assertion that redundancy rejects plausible but damaged year digits.
    if((b[55]&&!leap)||(!b[55]&&leap&&day>=60))return {};
    auto utc=ordinal(year,day,10*ht+hu,10*mt+mu,0);
    if(!utc)return {};
    // During an announced leap minute, a repeated second-59 marker can
    // already look like next minute's marker. Do not extrapolate the
    // ordinary +60 seconds before the exceptional minute has finished.
    if(b[56]&&10*ht+hu==23&&10*mt+mu==59) {
        using namespace std::chrono;
        const auto next_day=floor<days>(sys_time<milliseconds>{milliseconds{*utc}})+days{1};
        if(year_month_day{next_day}.day()==std::chrono::day{1})return {};
    }
    return utc;
}
Epoch decode_dcf(const Bits& b,bool utc=false) {
    if(!binary(b,59)||b[0]||!b[20]||(!utc&&b[17]==b[18])||b[15])return {};
    if(!parity(b,21,28,0)||!parity(b,29,35,0)||!parity(b,36,58,0))return {};
    const int mu=lsb(b,21,4),mt=lsb(b,25,3),hu=lsb(b,29,4),ht=lsb(b,33,2);
    const int du=lsb(b,36,4),dt=lsb(b,40,2),monu=lsb(b,45,4),mont=b[49];
    const int yu=lsb(b,50,4),yt=lsb(b,54,4),dow=lsb(b,42,3);
    if(mu>9||mt>5||hu>9||ht>2||du>9||monu>9||yu>9||yt>9||dow<1||dow>7)return {};
    auto result=civil(2000+10*yt+yu,10*mont+monu,10*dt+du,10*ht+hu,10*mt+mu,utc?0:b[17]?2:1,static_cast<unsigned>(dow%7));
    // DCF77 announces the *next* minute. A2 warns of an exceptional
    // second. A 60-second PM window alone cannot date that boundary.
    if(result&&!utc&&b[19]&&*result%86400000==0) {
        using namespace std::chrono;
        const auto next=floor<days>(sys_time<milliseconds>{milliseconds{*result}});
        if(year_month_day{next}.day()==day{1})return {};
    }
    return result;
}
Epoch decode_msf(const Bits& a,const Bits& b) {
    // Position zero is the long minute marker, remaining positions have A/B.
    if(!binary(a)||!binary(b)||a[52]||a[59]||b[52]||b[59])return {};
    for(unsigned i=53;i<=58;++i)if(!a[i])return {};
    for(unsigned i=1;i<=16;++i)if(a[i])return {};
    for(unsigned i=17;i<=51;++i)if(b[i])return {};
    if(!parity(a,17,24,b[54],1)||!parity(a,25,35,b[55],1)||
       !parity(a,36,38,b[56],1)||!parity(a,39,51,b[57],1))return {};
    const int yt=msb(a,17,4),yu=msb(a,21,4),mont=a[25],monu=msb(a,26,4);
    const int dt=msb(a,30,2),du=msb(a,32,4),dow=msb(a,36,3);
    const int ht=msb(a,39,2),hu=msb(a,41,4),mt=msb(a,45,3),mu=msb(a,48,4);
    if(yt>9||yu>9||monu>9||du>9||dow>6||hu>9||ht>2||mu>9||mt>5)return {};
    return civil(2000+10*yt+yu,10*mont+monu,10*dt+du,10*ht+hu,10*mt+mu,b[58],static_cast<unsigned>(dow));
}
struct Pulse {std::uint64_t start,width;};
// Pulse widths are deliberately classified separately from the date parser.
int irig_width(std::uint64_t width,bool jjy) {
    if(near(width,1600,400))return jjy?2:0;
    if(near(width,4000,400))return 1;
    if(near(width,6400,400))return jjy?0:2;
    return -1;
}
int dcf_width(std::uint64_t width) {
    if(near(width,800,240))return 0;
    if(near(width,1600,240))return 1;
    return -1;
}
}
namespace detail {
std::optional<std::int64_t> decode_dcf_time(std::span<const int> bits) {
    if(bits.size()!=59)return {};
    Bits frame{};
    std::copy(bits.begin(),bits.end(),frame.begin());
    return decode_dcf(frame);
}
}

struct LfTimeDecoder::Impl {
    Callback announce;
    double carrier;
    const bool mikes,wwvb,jjy_enabled,dcf_enabled;
    std::complex<double> phase=1.,step,sum{};
    // A 10 ms coherent integration has a null at a 100 Hz tuning error.
    // Integrate four shorter pieces, then combine them at several nearby
    // audio frequencies. Select a stable frequency using accumulated power.
    // This keeps the narrowband processing gain when a USB beat is off dial.
    static constexpr unsigned pieces=4,frequencies=9,piece_samples=block/pieces;
    std::array<std::complex<double>,pieces> pieces_iq{};
    std::array<std::array<std::complex<double>,pieces>,frequencies> rotations{};
    std::array<double,frequencies> beat_hz{};
    std::array<double,frequencies> power{};
    std::array<std::complex<double>,frequencies> prior{},correlation{};
    unsigned selected_frequency=frequencies/2;
    std::uint64_t count=0;
    unsigned accumulated=0;
    bool finite=true;
    struct Point {double amplitude=0;std::uint64_t center=0;bool valid=false;bool high=false;};
    std::array<Point,320> points{};
    std::uint64_t ticks=0;
    Point previous{};
    bool initialized=false,high=false,pending_high=false;
    unsigned pending=0;
    std::uint64_t pending_at=0,invalid_ticks=0;
    std::optional<std::uint64_t> low_start,high_start,msf_start;
    std::deque<Pulse> negative,positive;
    struct MsfSecond {std::uint64_t start;int a,b;};
    std::deque<MsfSecond> msf;
    struct Candidate {Epoch epoch;std::uint64_t sample=0;bool confirmed=false;};
    std::array<Candidate,6> candidates{};
    static constexpr std::array<std::string_view,6> names{"WWVB AM","DCF77 AM","MSF","JJY AM","MIKES","MIKES"};
    Impl(Callback callback,double hz,Channel channel):announce(std::move(callback)),carrier(hz),
        mikes(channel==Channel::mikes),wwvb(channel==Channel::discover||channel==Channel::shared60),
        jjy_enabled(wwvb||channel==Channel::jjy40),dcf_enabled(channel==Channel::discover||channel==Channel::dcf77||mikes) {
        if(!std::isfinite(hz)||hz<100||hz>3500)throw std::invalid_argument("LF time beat carrier must be between 100 and 3500 Hz");
        step=std::polar(1.,-2*std::numbers::pi*hz/rate);
        for(unsigned f=0;f<frequencies;++f) {
            // At the edges of the supported audio range avoid negative
            // frequencies and the Nyquist image.
            beat_hz[f]=std::clamp(hz+60.*(int(f)-int(frequencies/2)),50.,3950.);
            const double offset=beat_hz[f]-hz;
            for(unsigned p=0;p<pieces;++p)
                rotations[f][p]=std::polar(1.,-2*std::numbers::pi*offset*(p*piece_samples)/rate);
        }
    }
    void invalidate() {
        low_start.reset();high_start.reset();msf_start.reset();
        negative.clear();positive.clear();msf.clear();candidates={};
        initialized=false;pending=0;
    }
    void confirm(unsigned source,Epoch epoch,std::uint64_t sample) {
        auto& old=candidates[source];
        const bool confirmed=epoch&&old.epoch&&*epoch==*old.epoch+60000&&sample>old.sample&&near(sample-old.sample,minute,640);
        if(confirmed) {
            if(announce)announce(carrier,names[source],*epoch,sample);
        }
        old={epoch,sample,confirmed};
    }
    std::string status() const {
        // A noise maximum is guaranteed to win the bin search. Only show
        // a beat when successive blocks have a stable phase increment.
        // This is a display diagnostic, never a gate on the decoder.
        if(ticks<100)return "searching for LF beat";
        const auto i=selected_frequency;
        if(power[i]<1e-14||std::abs(correlation[i])<.45*power[i])
            return "no steady LF beat · check antenna or filter";
        const auto phase_hz=carrier+std::arg(correlation[i])*(rate/block)/(2*std::numbers::pi);
        const auto hz=phase_hz+std::round((beat_hz[i]-phase_hz)/(rate/block))*(rate/block);
        const auto prefix="LF beat "+std::to_string(static_cast<int>(std::lround(hz)))+" Hz";
        if(!initialized||invalid_ticks>=5)return prefix+" · no pulse contrast";
        const auto pulses=std::min<std::size_t>(60,std::max({negative.size(),positive.size(),msf.size()}));
        const Candidate* latest=nullptr;
        unsigned source=0;
        for(unsigned k=0;k<candidates.size();++k)
            if(candidates[k].epoch&&count-candidates[k].sample<minute+5*second&&
               (!latest||candidates[k].sample>latest->sample)) {latest=&candidates[k];source=k;}
        auto result=prefix+" · "+std::to_string(pulses)+" pulses";
        if(latest)result+=" · "+std::string(names[source])+(latest->confirmed?" 2/2 frames":" 1/2 frames");
        return result;
    }
    void irig(const std::deque<Pulse>& pulses,bool jjy) {
        if(pulses.size()<2||irig_width(pulses.back().width,jjy)!=2||irig_width(pulses[pulses.size()-2].width,jjy)!=2)return;
        const auto end=pulses.back().start;
        if(pulses.size()<61)return;
        Bits bits{};
        const auto offset=pulses.size()-61;
        bool valid=true;
        for(unsigned i=0;i<60;++i) {
            const auto& p=pulses[offset+i];
            bits[i]=irig_width(p.width,jjy);
            if(p.start>end||!near(end-p.start,(60-i)*second,400))valid=false;
        }
        auto utc=valid?decode_irig(bits,jjy):Epoch{};
        if(utc)*utc+=60000;
        confirm(jjy?3:0,utc,end);
    }
    void dcf(std::uint64_t start,bool positive_pulse=false) {
        const auto& pulses=positive_pulse?positive:negative;
        if(pulses.empty()||start<=pulses.back().start||!near(start-pulses.back().start,2*second,400))return;
        if(pulses.size()<59)return;
        Bits bits{};
        const auto offset=pulses.size()-59;
        bool valid=true;
        for(unsigned i=0;i<59;++i) {
            const auto& p=pulses[offset+i];
            bits[i]=dcf_width(p.width);
            if(p.start>start||!near(start-p.start,(60-i)*second,400))valid=false;
        }
        confirm(mikes?(positive_pulse?5:4):1,valid?decode_dcf(bits,mikes):Epoch{},start);
    }
    std::optional<bool> level(std::uint64_t start,unsigned first_ms,unsigned last_ms) const {
        unsigned n=0,yes=0;
        for(const auto& p:points)if(p.center>=start+first_ms*8&&p.center<=start+last_ms*8) {
            if(!p.valid)return {};
            ++n;yes+=p.high;
        }
        if(n<3)return {};
        if(yes*5>=n*4)return true;
        if(yes*5<=n)return false;
        return {};
    }
    MsfSecond msf_second(std::uint64_t start) const {
        const auto front=level(start,25,75),a=level(start,125,175),b=level(start,225,275);
        const auto middle=level(start,350,450),tail=level(start,550,950);
        if(!front||*front||!a||!b||!middle||!tail||!*tail)return {start,-1,-1};
        if(!*a&&!*b&&!*middle)return {start,2,2};
        if(!*middle)return {start,-1,-1};
        return {start,!*a,!*b};
    }
    void msf_boundary(std::uint64_t start) {
        if(msf_start&&start>*msf_start) {
            const auto interval=start-*msf_start;
            if(interval<4800)return; // Bit B can make another falling edge.
            if(!near(interval,second,400))msf.clear();
            else {
                const auto value=msf_second(*msf_start);
                if(value.a==2&&msf.size()>=60) {
                    const auto offset=msf.size()-60;
                    Bits a{},b{};
                    bool valid=msf[offset].a==2;
                    for(unsigned i=1;i<60;++i) {
                        a[i]=msf[offset+i].a;b[i]=msf[offset+i].b;
                        if(!near(value.start-msf[offset+i].start,(60-i)*second,400))valid=false;
                    }
                    confirm(2,valid?decode_msf(a,b):Epoch{},value.start);
                }
                msf.push_back(value);
                if(msf.size()>61)msf.pop_front();
            }
        }
        msf_start=start;
    }
    void transition(bool next,std::uint64_t start) {
        if(next) {
            if(low_start&&start>*low_start) {
                negative.push_back({*low_start,start-*low_start});
                if(negative.size()>62)negative.pop_front();
                if(wwvb)irig(negative,false);
            }
            if(mikes)dcf(start,true);
            low_start.reset();high_start=start;
        } else {
            if(high_start&&start>*high_start) {
                positive.push_back({*high_start,start-*high_start});
                if(positive.size()>62)positive.pop_front();
                if(jjy_enabled)irig(positive,true);
            }
            high_start.reset();
            if(dcf_enabled)dcf(start);
            if(wwvb)msf_boundary(start); // MSF shares the WWVB carrier.
            low_start=start;
        }
    }
    void envelope(double amplitude,bool good) {
        Point p{amplitude,count-block/2,false,false};
        // Percentiles share one bounded envelope history across all formats.
        // Its lower tail includes DCF77's 100 ms reductions even across the
        // omitted second marker, while constant amplitude has no contrast.
        points[ticks%points.size()]=p;
        ++ticks;
        if(ticks<200) {previous=p;return;}
        std::array<double,320> order{};
        const auto n=static_cast<unsigned>(std::min<std::uint64_t>(ticks,points.size()));
        for(unsigned i=0;i<n;++i)order[i]=points[i].amplitude;
        std::nth_element(order.begin(),order.begin()+n/50,order.begin()+n);
        const double low=order[n/50];
        // MIKES can arrive as sparse 100/200 ms positive AM audio beeps.
        // Their high level occupies under 10% of some acquisition windows.
        const auto upper_index=mikes?n*19/20:n*9/10;
        std::nth_element(order.begin(),order.begin()+upper_index,order.begin()+n);
        const double upper=order[upper_index],spread=upper-low;
        // Receiver AGC can compress the modulation substantially. A residual
        // 10% envelope swing is useful when the beat is clean. Pulse timing,
        // code checks and two consecutive frames still gate every announcement.
        good=good&&upper>1e-7&&spread>upper*.10;
        if(!good) {
            ++invalid_ticks;pending=0;
            if(invalid_ticks>=50)invalidate();
        } else {
            invalid_ticks=0;p.valid=true;
            const double midpoint=(low+upper)*.5;
            if(!initialized) {high=amplitude>midpoint;initialized=true;pending=0;}
            const bool next=high?amplitude>low+.45*spread:amplitude>=low+.55*spread;
            p.high=next;
            if(next==high)pending=0;
            else {
                if(!pending||pending_high!=next) {
                    pending=1;pending_high=next;pending_at=p.center;
                    const auto delta=amplitude-previous.amplitude;
                    if(previous.center+block==p.center&&std::abs(delta)>1e-15) {
                        const double part=std::clamp((midpoint-previous.amplitude)/delta,0.,1.);
                        pending_at=previous.center+static_cast<std::uint64_t>(std::llround(part*block));
                    }
                } else if(++pending>=2) {high=next;pending=0;transition(next,pending_at);}
            }
        }
        points[(ticks-1)%points.size()]=p;previous=p;
    }
    void push(std::span<const float> pcm) {
        for(const float input:pcm) {
            const bool good=std::isfinite(input);
            finite=finite&&good;
            sum+=phase*static_cast<double>(good?input:0.f);
            phase*=step;++count;
            ++accumulated;
            if(accumulated%piece_samples==0) {
                pieces_iq[accumulated/piece_samples-1]=sum;
                sum={};
            }
            if(accumulated==block) {
                std::array<double,frequencies> amplitude{};
                for(unsigned f=0;f<frequencies;++f) {
                    std::complex<double> combined{};
                    for(unsigned p=0;p<pieces;++p)combined+=pieces_iq[p]*rotations[f][p];
                    amplitude[f]=std::abs(combined)/block;
                    power[f]+=.035*(amplitude[f]*amplitude[f]-power[f]);
                    combined/=block;
                    correlation[f]+=.035*(combined*std::conj(prior[f])-correlation[f]);
                    prior[f]=combined;
                }
                const auto best=static_cast<unsigned>(std::max_element(power.begin(),power.end())-power.begin());
                // Avoid switching between near-equal bins on noise.
                if(power[best]>1.12*power[selected_frequency])selected_frequency=best;
                envelope(amplitude[selected_frequency],finite);
                accumulated=0;sum={};finite=true;
                const auto magnitude=std::abs(phase);
                if(magnitude>0)phase/=magnitude;
            }
        }
    }
};
LfTimeDecoder::LfTimeDecoder(Callback callback,double hz,Channel channel):impl_(std::make_unique<Impl>(std::move(callback),hz,channel)) {}
LfTimeDecoder::LfTimeDecoder(Callback callback,double hz,bool mikes):
    LfTimeDecoder(std::move(callback),hz,mikes?Channel::mikes:Channel::discover) {}
LfTimeDecoder::~LfTimeDecoder()=default;
void LfTimeDecoder::push(std::span<const float> pcm) {impl_->push(pcm);}
std::string LfTimeDecoder::status() const {return impl_->status();}
}
