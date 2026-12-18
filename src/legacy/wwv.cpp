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
}

struct WwvDecoder::Impl {
    Announce announce;
    std::array<std::complex<double>,cycle> oscillator{};
    std::complex<double> sum{};
    std::complex<double> previous_sum{},rotation{};
    double rotation_power=0;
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
    std::array<int,60> bits{};

    explicit Impl(Announce out):announce(std::move(out)) {
        for(unsigned i=0;i<cycle;++i)
            oscillator[i]=std::polar(1.,-2*std::numbers::pi*i/cycle);
        bits.fill(-1);
    }
    void invalidate() {minute.reset();previous.reset();}
    std::optional<std::int64_t> calendar() const {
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
                    if(const auto utc=calendar()) {
                        const Frame frame{*minute,*utc};
                        if(previous&&frame.utc_ms-previous->utc_ms==60000&&
                           frame.origin>=previous->origin+60*rate-400&&
                           frame.origin<=previous->origin+60*rate+400&&announce)
                            announce(100.,"WWV/WWVH",*utc+59000,current.origin);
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
            const auto delta=sum*std::conj(previous_sum);
            rotation+=delta;rotation_power+=std::abs(delta);++rotation_count;
        }
        previous_sum=sum;previous_above=above;
        // A continuous tone or a lost signal cannot preserve partial frame
        // state indefinitely or produce stale clock observations.
        if(high&&center-start>rate) {high=false;rising=falling=0;invalidate();last.reset();}
        if(last&&samples-last->origin>3*rate) {invalidate();last.reset();}
    }
    void push(std::span<const float> pcm) {
        for(const float sample:pcm) {
            sum+=(std::isfinite(sample)?static_cast<double>(sample):0.)*oscillator[phase];
            ++samples;
            if(++phase==cycle) {
                phase=0;
                envelope(2*std::abs(sum)/cycle);
                sum={};
            }
        }
    }
};
WwvDecoder::WwvDecoder(Announce announce):impl_(std::make_unique<Impl>(std::move(announce))) {}
WwvDecoder::~WwvDecoder()=default;
void WwvDecoder::push(std::span<const float> pcm) {impl_->push(pcm);}
}
