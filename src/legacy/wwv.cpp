#include "datapump/legacy/wwv.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <numbers>
#include <optional>
#include <utility>

namespace datapump::legacy {
namespace {
constexpr std::uint64_t rate=8000,cycle=80;
constexpr double peak_decay=.9983347214509387; // exp(-10 ms / 6 s)
struct Pulse {std::uint64_t origin;int value;};
struct Frame {std::uint64_t origin;std::int64_t utc_ms;};
struct HlaFrame {std::uint64_t origin;unsigned day,hour,minute;};
std::optional<std::int64_t> calendar(const std::array<int,60>& bits) {
    for(int i=1;i<60;++i) {
        if(i%10==9) {if(bits[i]!=2)return std::nullopt;}
        else if(bits[i]<0||bits[i]>1)return std::nullopt;
    }
    // Fixed unweighted elements in the present NIST frame. The early
    // control positions 1..3 are kept independent of UTC calendar data.
    constexpr unsigned zero[]={8,14,18,24,27,28,34,42,43,44,45,46,47,48};
    for(auto i:zero)if(bits[i]!=0)return std::nullopt;
    const auto digit=[&](unsigned start,unsigned count) {
        unsigned value=0;
        for(unsigned i=0;i<count;++i)value|=static_cast<unsigned>(bits[start+i])<<i;
        return value;
    };
    const auto year_units=digit(4,4),year_tens=digit(51,4);
    const auto min_units=digit(10,4),min_tens=digit(15,3);
    const auto hour_units=digit(20,4),hour_tens=digit(25,2);
    const auto day_units=digit(30,4),day_tens=digit(35,4),day_hundreds=digit(40,2);
    if(year_units>9||year_tens>9||min_units>9||min_tens>5||
       hour_units>9||hour_tens>2||day_units>9||day_tens>9||day_hundreds>3)return std::nullopt;
    const unsigned y=2000+year_tens*10+year_units;
    const unsigned h=hour_tens*10+hour_units,m=min_tens*10+min_units;
    const unsigned d=day_hundreds*100+day_tens*10+day_units;
    using namespace std::chrono;
    const year yy{static_cast<int>(y)};
    if(h>23||d<1||d>(yy.is_leap()?366u:365u))return std::nullopt;
    const auto date=sys_days(yy/January/1)+days(d-1);
    const year_month_day civil{date};
    // POSIX milliseconds cannot represent 23:59:60. Await a fresh pair
    // of ordinary frames across a possible leap-second minute.
    if(h==23&&m==59&&(bits[2]||bits[3])&&
       ((civil.month()==June&&civil.day()==day(30))||
        (civil.month()==December&&civil.day()==day(31))))return std::nullopt;
    return duration_cast<milliseconds>(date.time_since_epoch()+hours(h)+minutes(m)).count();
}
}

// A peak detector can lose a complete minute to a single static crash or
// AGC step. Fold the common leading edge across a minute, then integrate
// each symbol on both sides of the three possible falling edges. No local
// date, phase of the host clock, or predicted field value enters the fit.
struct WwvDecoder::Matched {
    using IQ=std::complex<double>;
    static constexpr unsigned length=100; // 10 ms projections per second
    std::array<IQ,63*length> history{};
    std::uint64_t count=0;
    std::optional<Frame> prior;
    Announce announce;
    Activity activity;

    Phase cue;
    bool early_cue_reported=false;
    Matched(Announce out,Activity seen,Phase partial)
        :announce(std::move(out)),activity(std::move(seen)),cue(std::move(partial)) {}
    IQ at(std::uint64_t t) const {return history[t%history.size()];}
    // Average the complex subcarrier before taking the magnitude. A pulse
    // on a nearby but unrelated tone loses coherence inside each plateau.
    double level(std::uint64_t t,unsigned first,unsigned end) const {
        // Integrate for up to 80 ms at a time. A phase rotation in a
        // selective fade must not cancel the whole 240 ms decision.
        double total=0;
        for(unsigned i=first;i<end;i+=8) {
            IQ sum{};
            for(unsigned j=i;j<std::min(i+8,end);++j)sum+=at(t+j);
            total+=std::abs(sum);
        }
        return total/(end-first);
    }
    std::optional<unsigned> phase(unsigned first=2,unsigned seconds=60) const {
        // Normalizing each second separately keeps one loud fade recovery
        // or splatter burst from determining the clock of the entire frame.
        std::array<double,length> fold{};
        unsigned good=0;
        for(unsigned s=first;s<first+seconds;++s) {
            const auto t=count-s*length;
            std::array<double,length> row{};
            double sum=0;
            for(unsigned i=0;i<length;++i) {
                row[i]=level(t+i-2,0,5);
                sum+=row[i];
            }
            if(sum<1e-4)continue;
            for(unsigned i=0;i<length;++i)fold[i]+=std::min(4.,row[i]*length/sum);
            ++good;
        }
        if(good*12<seconds*11)return {};
        double best=0;
        unsigned position=0;
        for(unsigned i=0;i<length;++i) {
            double score=0;
            for(unsigned k=0;k<15;++k)
                score+=fold[(i+3+k)%length]-fold[(i+3+length-1-k)%length];
            if(score>best){best=score;position=i;}
        }
        if(best<good*4.)return {};
        return position;
    }
    int symbol(std::uint64_t t) const {
        const double start=level(t,5,18),middle=level(t,23,47);
        const double late=level(t,53,77),floor=level(t,83,97);
        if(start<1e-5)return -1;
        const double cut=.5*(start+floor);
        if(floor<=.58*start) {
            if(middle>=cut)return late<cut?1:2;
            if(late<cut)return 0;
        }
        // During a fade the magnitude of noise biases the quiet windows
        // upward. Re-measure an ambiguous pulse along its own leading
        // phasor. Refuse incoherent starts and unexplained late energy.
        const auto mean=[&](unsigned first,unsigned stop) {
            IQ sum{};
            for(unsigned i=first;i<stop;++i)sum+=at(t+i);
            return sum/double(stop-first);
        };
        const auto ref=mean(5,18);
        if(std::abs(ref)<.75*start)return -1;
        const double off=(mean(83,97)/ref).real();
        const double m=(mean(23,47)/ref).real(),l=(mean(53,77)/ref).real();
        if(std::abs(off)>.58||m<-.45||l<-.45)return -1;
        const auto threshold=.5*(1.+std::max(0.,off));
        if(m<threshold)return l<threshold?0:-1;
        return l<threshold?1:2;
    }
    // The short acquisition path accepts only the three WWV pulse widths.
    // A repeatable one-second envelope alone is not enough: periodic test
    // tones and arbitrary shallow AM can otherwise look like a clock edge.
    int wwv_pulse(std::uint64_t t) const {
        const double start=level(t,5,18),floor=level(t,83,97);
        if(start<1e-5||floor>.58*start)return -1;
        const double cut=.5*(start+floor);
        unsigned high=0;
        for(unsigned i=5;i<97;++i)if(level(t+i,0,5)>=cut)++high;
        if(std::abs(int(high)-17)<=5)return 0;
        if(std::abs(int(high)-47)<=5)return 1;
        if(std::abs(int(high)-77)<=5)return 2;
        return -1;
    }
    std::optional<unsigned> early_phase() const {
        // Two disjoint four-second folds guard against a transient or a
        // single periodic-looking burst. Their common edge is then checked
        // against repeated, correctly shaped WWV pulses across all seconds.
        const auto a=phase(2,4),b=phase(6,4);
        if(!a||!b||std::abs(std::remainder(double(*a)-*b,double(length)))>2)return {};
        const auto first=count-9*length+*b;
        unsigned valid=0,zeros=0,ones=0,markers=0;
        for(unsigned s=0;s<8;++s) {
            const auto t=first+s*length;
            const int shape=wwv_pulse(t);
            if(shape<0||shape!=symbol(t))continue;
            ++valid;
            zeros+=shape==0;ones+=shape==1;markers+=shape==2;
        }
        if(valid<7||zeros<2||ones+markers<1)return {};
        return *b;
    }
    void push(IQ x) {
        history[count%history.size()]=x;
        if(++count%length)return;
        if(cue&&!early_cue_reported&&count>=10*length) {
            if(const auto edge=early_phase()) {
                cue(1,0,(count-2*length+*edge)*cycle);
                early_cue_reported=true;
            }
        }
        if(count<62*length)return;
        if(prior&&count*cycle>prior->origin+123*rate)prior.reset();
        const auto edge=phase();
        if(!edge)return;
        // End at the newest fully received second, irrespective of the
        // capture start. The previous minute must also end in a marker.
        const auto t=count-61*length+*edge;
        // A repeatable leading edge is useful even if the calendar never
        // locks. Demand agreement in separate halves and limit reporting.
        if(cue&&count%(30*length)==2*length) {
            const auto a=phase(2,30),b=phase(32,30);
            if(a&&b&&std::abs(std::remainder(double(*a)-*b,double(length)))<=2)
                cue(1,0,(t+59*length)*cycle);
        }
        if(symbol(t+59*length)!=2||symbol(t-length)!=2)return;
        if(symbol(t+9*length)!=2||symbol(t+19*length)!=2)return;
        const double gap=level(t,5,18);
        if(gap>.30*(level(t-length,5,18)+level(t+length,5,18)))return;
        std::array<int,60> decoded{};
        for(unsigned i=1;i<60;++i)decoded[i]=symbol(t+i*length);
        const auto utc=calendar(decoded);
        if(!utc)return;
        const Frame current{t*cycle,*utc};
        if(prior&&current.origin>=prior->origin+60*rate-400&&
           current.origin<=prior->origin+60*rate+400) {
            const auto step=current.utc_ms-prior->utc_ms;
            if(step==60000) {
                if(announce)announce(100.,TimeSource::wwv,*utc+59000,current.origin+59*rate);
            } else if(cue) {
                // Agreement modulo an hour preserves minute and second,
                // even through midnight. Never pass a disputed date to UTC.
                const unsigned period=(step-60000)%3600000==0?3600:60;
                cue(period,static_cast<unsigned>((*utc/1000+59)%period),current.origin+59*rate);
            }
        } else if(activity)activity(100.,current.origin+59*rate);
        prior=current;
    }
};

struct WwvDecoder::Impl {
    Announce announce;
    Activity activity;
    HlaTime hla;
    double tone;
    std::array<std::complex<double>,cycle> oscillator{};
    std::complex<double> sum{};
    std::complex<double> previous_sum{},rotation{};
    double rotation_power=0;
    std::complex<double> rotation_correction{1.,0.};
    unsigned rotation_count=0;
    bool previous_above=false;
    std::uint64_t samples=0;
    unsigned phase=0;
    double peak=0;
    bool high=false;
    unsigned rising=0,falling=0;
    std::uint64_t start=0,edge=0;
    std::optional<Pulse> last;
    std::optional<Frame> previous;
    std::optional<std::uint64_t> minute;
    std::optional<std::uint64_t> activity_marker;
    unsigned activity_step=0,activity_markers=0;
    std::array<int,60> bits{};
    std::array<int,60> hla_bits{};
    std::optional<std::uint64_t> hla_start;
    std::optional<HlaFrame> hla_previous;
    unsigned hla_index=0;

    Impl(Announce out,Activity observed,HlaTime partial,unsigned harmonic):
        announce(std::move(out)),activity(std::move(observed)),hla(std::move(partial)),tone(100.*harmonic) {
        for(unsigned i=0;i<cycle;++i)
            oscillator[i]=std::polar(1.,-2*std::numbers::pi*((i*harmonic)%cycle)/cycle);
        bits.fill(-1);
    }
    void hla_pulse(const Pulse& current) {
        if(!hla)return;
        const bool adjacent=last&&current.origin>=last->origin+rate-320&&
            current.origin<=last->origin+rate+320;
        if(!adjacent) {
            hla_start.reset();hla_previous.reset();hla_index=0;
        }
        // IRIG-H has consecutive P0 and reference markers at seconds
        // 59 and 0. Unlike WWV, the reference marker itself is present.
        if(adjacent&&last->value==2&&current.value==2) {
            hla_start=current.origin;hla_index=0;
            hla_bits.fill(-1);hla_bits[0]=2;
            return;
        }
        if(!hla_start)return;
        const auto elapsed=current.origin-*hla_start;
        const auto index=static_cast<unsigned>((elapsed+rate/2)/rate);
        if(index!=hla_index+1||index>=60||
           std::abs(static_cast<double>(elapsed)-index*static_cast<double>(rate))>320||
           (index%10==9?current.value!=2:current.value==2)) {
            hla_start.reset();hla_previous.reset();hla_index=0;return;
        }
        hla_index=index;hla_bits[index]=current.value;
        if(index!=59)return;
        // IRIG 200, format H, table 7. Index markers between decimal
        // digits have zero-width codes. Control bits 50..58 are unspecified.
        constexpr unsigned zeros[]={1,2,3,4,5,6,7,8,14,18,24,27,28,34,42,43,44,45,46,47,48};
        for(auto i:zeros)if(hla_bits[i]!=0) {
            hla_start.reset();hla_previous.reset();return;
        }
        const auto digit=[&](unsigned at,unsigned count) {
            unsigned n=0;
            for(unsigned i=0;i<count;++i)n|=static_cast<unsigned>(hla_bits[at+i])<<i;
            return n;
        };
        const unsigned mu=digit(10,4),mt=digit(15,3);
        const unsigned hu=digit(20,4),ht=digit(25,2);
        const unsigned du=digit(30,4),dt=digit(35,4),dh=digit(40,2);
        const unsigned m=mt*10+mu,h=ht*10+hu,d=dh*100+dt*10+du;
        if(mu>9||mt>5||hu>9||h>23||du>9||dt>9||d<1||d>366) {
            hla_start.reset();hla_previous.reset();return;
        }
        // The conventional H frame has no year. Allow either 365 or 366
        // at the year boundary without manufacturing a Gregorian date.
        const HlaFrame frame{*hla_start+240,d,h,m};
        bool next=false;
        if(hla_previous) {
            const auto& p=*hla_previous;
            const unsigned pm=p.hour*60+p.minute,cm=h*60+m;
            next=(p.day==d&&pm+1==cm)||
                ((p.day==365||p.day==366)&&d==1&&pm==1439&&cm==0);
            next=next&&frame.origin>=p.origin+60*rate-400&&
                frame.origin<=p.origin+60*rate+400;
        }
        if(next)hla(100.,d,h,m,frame.origin);
        hla_previous=frame;hla_start.reset();
    }
    void invalidate() {minute.reset();previous.reset();}
    void pulse(std::uint64_t onset,std::uint64_t end) {
        if(onset<240||end<=onset) {invalidate();last.reset();return;}
        // A keying pattern on an unrelated low tone must not count as the
        // 100 Hz subcarrier. Average phase advance over the high plateau.
        if(rotation_count<8||std::abs(rotation)<.85*rotation_power||
           std::abs(std::arg(rotation))>2*std::numbers::pi*3*cycle/rate) {
            invalidate();last.reset();return;
        }
        const double length=static_cast<double>(end-onset)/rate;
        int value=-1;
        if(std::abs(length-.17)<=.055)value=0;
        else if(std::abs(length-.47)<=.055)value=1;
        else if(std::abs(length-.77)<=.055)value=2;
        if(value<0) {invalidate();last.reset();return;}
        const Pulse current{onset-240,value}; // modulation starts at +30 ms
        hla_pulse(current);
        // Detect a coherent sequence of position markers independently of
        // the calendar layout. This is activity evidence only, useful for
        // stations whose BCD field mapping or time scale is unverified.
        if(activity_marker&&last&&current.origin>=last->origin+rate-320&&
           current.origin<=last->origin+rate+320) {
            ++activity_step;
            if(activity_step==10&&value==2) {
                ++activity_markers;
                if(activity_markers>=3&&activity)activity(tone,current.origin);
                activity_marker=current.origin;activity_step=0;
            } else if(activity_step>=10||value==2) {
                activity_marker.reset();activity_step=activity_markers=0;
            }
        } else {
            activity_marker.reset();activity_step=activity_markers=0;
        }
        if(!activity_marker&&value==2) {
            activity_marker=current.origin;activity_step=0;activity_markers=1;
        }
        if(last) {
            const auto elapsed=current.origin-last->origin;
            if(elapsed>=2*rate-320&&elapsed<=2*rate+320&&last->value==2&&value!=2) {
                minute=current.origin-rate;
                bits.fill(-1);
                bits[1]=value;
            } else if(elapsed<rate-320||elapsed>rate+320)invalidate();
        }
        if(minute) {
            const auto elapsed=current.origin-*minute;
            const auto second=static_cast<unsigned>((elapsed+rate/2)/rate);
            const auto expected=static_cast<std::uint64_t>(second)*rate;
            const auto residual=elapsed>expected?elapsed-expected:expected-elapsed;
            if(second<1||second>59||residual>320)invalidate();
            else {
                bits[second]=value;
                if(second==59) {
                    if(const auto utc=calendar(bits)) {
                        const Frame frame{*minute,*utc};
                        if(previous&&frame.utc_ms-previous->utc_ms==60000&&
                           frame.origin>=previous->origin+60*rate-400&&
                           frame.origin<=previous->origin+60*rate+400&&announce)
                            announce(100.,TimeSource::wwv,*utc+59000,current.origin);
                        previous=frame;
                    } else previous.reset();
                    minute.reset();
                }
            }
        }
        last=current;
    }
    void envelope(double amplitude) {
        peak=std::max(amplitude,peak*peak_decay);
        const bool above=peak>1e-5&&amplitude>.60*peak;
        const auto center=samples-cycle/2;
        if(above) {
            falling=0;
            if(!high) {
                if(rising++==0)edge=center;
                if(rising>=2) {
                    high=true;start=edge;rising=0;
                    rotation={};rotation_power=0;rotation_count=0;
                }
            }
        } else {
            rising=0;
            if(high) {
                if(falling++==0)edge=center;
                if(falling>=3) {high=false;falling=0;pulse(start,edge);}
            }
        }
        if(high&&above&&previous_above) {
            const auto delta=sum*std::conj(previous_sum)*rotation_correction;
            rotation+=delta;rotation_power+=std::abs(delta);++rotation_count;
        }
        previous_sum=sum;previous_above=above;
        // A continuous tone or a lost signal cannot preserve partial frame
        // state indefinitely or produce stale clock observations.
        if(high&&center-start>rate) {high=false;rising=falling=0;invalidate();last.reset();}
        if(last&&samples-last->origin>3*rate) {invalidate();last.reset();}
    }
    void push(std::span<const float> pcm,Matched* matched=nullptr) {
        for(const float sample:pcm) {
            sum+=(std::isfinite(sample)?static_cast<double>(sample):0.)*oscillator[phase];
            ++samples;
            if(++phase==cycle) {
                phase=0;
                if(matched)matched->push(sum);
                envelope(2*std::abs(sum)/cycle);
                sum={};
            }
        }
    }
    std::complex<double> push_shifted(std::span<const float> block,double offset) {
        // USB blocks always contain exactly 80 samples. Recenter each
        // quadrature projection using the carrier's measured beat offset,
        // preserving the phase between blocks for the coherence check.
        const auto step=std::polar(1.,-2*std::numbers::pi*offset/rate);
        std::complex<double> correction{1.,0.};
        for(unsigned i=0;i<cycle;++i) {
            const double sample=std::isfinite(block[i])?block[i]:0.;
            sum+=sample*oscillator[i]*correction;
            correction*=step;
        }
        samples+=cycle;
        rotation_correction=std::polar(1.,-2*std::numbers::pi*offset*cycle/rate);
        envelope(2*std::abs(sum)/cycle);
        return std::exchange(sum,{});
    }
};
struct WwvDecoder::Usb {
    std::array<float,cycle> block{};
    std::array<std::complex<double>,cycle> carrier{};
    unsigned used=0;
    std::optional<std::complex<double>> previous;
    double offset=0;
    Usb() {
        for(unsigned i=0;i<cycle;++i)
            carrier[i]=std::polar(1.,-2*std::numbers::pi*((i*10)%cycle)/cycle);
    }
    double track() {
        std::complex<double> value{};
        for(unsigned i=0;i<cycle;++i)
            if(std::isfinite(block[i]))value+=static_cast<double>(block[i])*carrier[i];
        if(previous&&std::abs(value)>1e-4&&std::abs(*previous)>1e-4) {
            const double measured=std::arg(value*std::conj(*previous))*rate/
                (2*std::numbers::pi*cycle);
            if(std::abs(measured)<=25.)offset=.75*offset+.25*measured;
        }
        previous=value;
        return offset;
    }
};
WwvDecoder::WwvDecoder(Announce announce,Activity activity,bool enable_usb,HlaTime hla,Phase cue) {
    // Both USB sidebands carry the same clock. Deduplicate their reports,
    // while leaving each channel's acquisition and rejection state independent.
    struct Reports {
        std::optional<std::int64_t> utc;
        std::optional<std::uint64_t> sample;
        std::optional<std::uint64_t> hla_sample;
    };
    auto reports=std::make_shared<Reports>();
    Announce once=[announce=std::move(announce),reports](double,TimeSource source,
            std::int64_t utc,std::uint64_t sample) {
        if(reports->utc==utc)return;
        reports->utc=utc;
        if(announce)announce(100.,source,utc,sample);
    };
    Activity observed=[activity=std::move(activity),reports](double hz,std::uint64_t sample) {
        if(reports->sample&&sample>=*reports->sample&&sample-*reports->sample<rate/5)return;
        reports->sample=sample;
        if(activity)activity(hz,sample);
    };
    HlaTime partial;
    if(hla)partial=[hla=std::move(hla),reports](double hz,unsigned day,unsigned hour,
            unsigned minute,std::uint64_t sample) {
        if(reports->hla_sample&&sample>=*reports->hla_sample&&
           sample-*reports->hla_sample<rate/5)return;
        reports->hla_sample=sample;
        hla(hz,day,hour,minute,sample);
    };
    impl_=std::make_unique<Impl>(once,observed,partial,1);
    if(enable_usb) {
        usb_lower_=std::make_unique<Impl>(once,observed,partial,9);
        usb_upper_=std::make_unique<Impl>(once,observed,partial,11);
        usb_=std::make_unique<Usb>();
    }
    matched_=std::make_unique<Matched>(once,observed,std::move(cue));
}
WwvDecoder::~WwvDecoder()=default;
void WwvDecoder::push(std::span<const float> pcm) {
    if(!usb_lower_) {impl_->push(pcm,matched_.get());return;}
    // Interleave processing so reports remain in sample order even for a
    // caller submitting a complete recording in one block.
    while(!pcm.empty()) {
        const auto block=pcm.first(std::min<std::size_t>(cycle,pcm.size()));
        impl_->push(block);
        for(float sample:block) {
            usb_->block[usb_->used++]=sample;
            if(usb_->used==cycle) {
                const double offset=usb_->track();
                const auto lower=usb_lower_->push_shifted(usb_->block,offset);
                const auto upper=usb_upper_->push_shifted(usb_->block,offset);
                // The two AM sidebands are conjugates relative to the
                // carrier. Align all three projections at block midpoint.
                const auto ref=*usb_->previous;
                const auto phase=std::arg(ref)-std::numbers::pi*offset*(cycle-1)/rate;
                const auto unit=std::polar(1.,phase);
                matched_->push(std::abs(ref)>1e-4?
                    .5*(upper*std::conj(unit)+std::conj(lower)*unit):std::complex<double>{});
                usb_->used=0;
            }
        }
        pcm=pcm.subspan(block.size());
    }
}
}
