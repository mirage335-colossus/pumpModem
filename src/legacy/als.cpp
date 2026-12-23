#include "datapump/legacy/als.hpp"
#include "datapump/legacy/lf_time.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <utility>

namespace datapump::legacy {
namespace {
constexpr std::uint64_t rate=8000,block=40;
constexpr double interval=static_cast<double>(block)/rate;
struct Pulse {std::uint64_t onset;int bit;double error;};
struct Calendar {std::uint64_t onset;std::int64_t utc;};
// A phase triangle has +40, -40 and +40 rad/s slopes over 25, 50,
// and 25 ms. A binary one repeats it. The time tick crosses zero
// halfway through the first triangle, 50 ms after its beginning.
double triangle(double t) {
    if(t<=0||t>=.1)return 0.;
    if(t<.025)return 40*t;
    if(t<.075)return 2.-40*t;
    return -4.+40*t;
}
double waveform(double t,bool one) {return triangle(t)+(one?triangle(t-.1):0.);}
std::array<double,41> slope(bool one,double offset) {
    std::array<double,41> out{};
    for(unsigned i=0;i<out.size();++i) {
        const double t=i*interval-offset;
        out[i]=(waveform(t+interval/2,one)-waveform(t-interval/2,one))/interval;
    }
    return out;
}
}

struct AlsDecoder::Impl {
    Announce announce;
    double carrier;
    std::complex<double> oscillator{1.,0.},step,sum{},previous{};
    double input_power=0.;
    std::uint64_t samples=0,last_candidate=0;
    unsigned position=0,retained=0;
    std::array<double,61> history{};
    std::array<bool,61> usable{};
    // A half-block template keeps a waveform whose onset is midway between
    // observations from straddling every triangle edge in the same way.
    std::array<std::array<double,41>,4> models{
        slope(false,0.),slope(true,0.),slope(false,interval/2),slope(true,interval/2)};
    std::optional<Pulse> candidate,last;
    std::optional<Calendar> previous_calendar;
    std::optional<std::uint64_t> minute;
    std::array<int,59> bits{};
    bool have_previous=false,finite=true;

    Impl(Announce out,double hz):announce(std::move(out)),carrier(hz) {
        if(!std::isfinite(hz)||hz<200||hz>3500)
            throw std::invalid_argument("ALS162 beat carrier must be between 200 and 3500 Hz");
        step=std::polar(1.,-2*std::numbers::pi*carrier/rate);
        bits.fill(-1);
    }
    void lose() {
        retained=0;have_previous=false;candidate.reset();last.reset();
        minute.reset();previous_calendar.reset();
    }
    void calendar(std::uint64_t tick) {
        const auto utc=detail::decode_dcf_time(bits);
        if(!utc) {previous_calendar.reset();return;}
        const Calendar current{tick,*utc};
        if(previous_calendar&&current.utc-previous_calendar->utc==60000&&
           current.onset>=previous_calendar->onset+60*rate-240&&
           current.onset<=previous_calendar->onset+60*rate+240&&announce)
            announce(carrier,TimeSource::als,*utc,tick);
        previous_calendar=current;
    }
    void pulse(const Pulse& found) {
        const auto tick=found.onset+rate/20; // the triangle's first zero crossing
        if(last) {
            if(found.onset<=last->onset+rate/2)return;
            const auto gap=found.onset-last->onset;
            if(gap>=2*rate-240&&gap<=2*rate+240) {
                if(minute&&tick>=*minute+60*rate-240&&tick<=*minute+60*rate+240)
                    calendar(tick);
                else previous_calendar.reset();
                minute=tick;bits.fill(-1);bits[0]=found.bit;
            } else if(gap<rate-240||gap>rate+240) {
                minute.reset();previous_calendar.reset();
            }
        }
        if(minute) {
            const auto elapsed=tick-*minute;
            const auto second=static_cast<unsigned>((elapsed+rate/2)/rate);
            const auto expected=static_cast<std::uint64_t>(second)*rate;
            const auto error=elapsed>expected?elapsed-expected:expected-elapsed;
            if(second>58||error>240) {minute.reset();previous_calendar.reset();}
            else bits[second]=found.bit;
        }
        last=found;
    }
    std::optional<Pulse> match() const {
        if(retained<history.size()||samples<rate/4)return std::nullopt;
        const auto at=[&](unsigned i){return history[(position+i)%history.size()];};
        for(unsigned i=0;i<history.size();++i)if(!usable[(position+i)%history.size()])return std::nullopt;
        // Endpoints straddle the adjacent auxiliary-data interval. The
        // interior of the documented quiet interval is independent of it.
        double base=0.;for(unsigned i=1;i<20;++i)base+=at(i);base/=19;
        if(std::abs(base)>2*std::numbers::pi*40)return std::nullopt;
        double noise=0.;for(unsigned i=1;i<20;++i)noise+=(at(i)-base)*(at(i)-base);
        noise/=19;
        if(noise>100)return std::nullopt; // the preceding 100 ms must be unmodulated
        double best=1e100;int value=-1;std::uint64_t offset=0;
        for(unsigned hypothesis=0;hypothesis<models.size();++hypothesis) {
            const auto& model=models[hypothesis];
            double cross=0.,norm=0.;
            for(unsigned i=0;i+1<model.size();++i) {cross+=(at(20+i)-base)*model[i];norm+=model[i]*model[i];}
            const double scale=cross/norm;
            if(std::abs(scale)<.65||std::abs(scale)>1.45)continue;
            double error=0.;
            for(unsigned i=0;i+1<model.size();++i) {
                const double difference=at(20+i)-base-scale*model[i];
                error+=difference*difference;
            }
            error/=model.size()-1;
            if(error<best) {
                best=error;value=static_cast<int>(hypothesis%2);
                offset=hypothesis>=2?block/2:0;
            }
        }
        if(value<0||best>100)return std::nullopt;
        // The newest derivative is centered one 5 ms block before samples.
        return Pulse{samples-block-rate/5+offset,value,best+noise};
    }
    void observe() {
        const double coherent=input_power>1e-15?std::norm(sum)/(block*input_power):0.;
        const bool good=finite&&std::norm(sum)>1e-8&&coherent>.12;
        if(!good)lose();
        if(have_previous) {
            history[position]=std::arg(sum*std::conj(previous))/interval;
            usable[position]=good;
            position=(position+1)%history.size();retained=std::min<unsigned>(retained+1,history.size());
            if(const auto found=match()) {
                if(!candidate||found->onset>candidate->onset+rate/2) {
                    if(candidate)pulse(*candidate);
                    candidate=*found;
                } else if(found->error<candidate->error)candidate=*found;
                last_candidate=samples;
            }
            if(candidate&&samples-last_candidate>rate/20) {pulse(*candidate);candidate.reset();}
        }
        previous=sum;have_previous=good;sum={};input_power=0.;finite=true;
    }
    void push(std::span<const float> pcm) {
        for(float sample:pcm) {
            if(!std::isfinite(sample)) {lose();finite=false;}
            else {sum+=static_cast<double>(sample)*oscillator;input_power+=static_cast<double>(sample)*sample;}
            oscillator*=step;
            ++samples;
            if(samples%block==0)observe();
            if(samples%4096==0)oscillator/=std::abs(oscillator);
        }
    }
};
AlsDecoder::AlsDecoder(Announce out,double carrier):impl_(std::make_unique<Impl>(std::move(out),carrier)) {}
AlsDecoder::~AlsDecoder()=default;
void AlsDecoder::push(std::span<const float> pcm) {impl_->push(pcm);}
}
