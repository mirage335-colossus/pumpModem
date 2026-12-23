#include "datapump/legacy/rbu.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <utility>

namespace datapump::legacy {
namespace {
constexpr std::uint64_t rate=8000,slot=800,minute_samples=60*rate;
constexpr std::uint64_t frame_tolerance=minute_samples/4000; // 250 ppm over one minute
constexpr std::size_t window=640,history=1024,power_window=16;
constexpr unsigned frequency_trials=13;
using Complex=std::complex<double>;
struct Frame {std::int64_t utc_ms;std::uint64_t boundary;};
}

struct RbuDecoder::Impl {
    Announce announce;
    double carrier;
    std::array<std::array<std::array<Complex,window>,4>,frequency_trials> references{};
    std::array<float,history> audio{};
    std::array<double,power_window> power{};
    std::array<int,600> bits{};
    std::uint64_t samples=0,last_edge=0,origin=0;
    double energy=0,peak=0;
    unsigned quiet=0,recent=0,recent_count=0,index=600;
    std::optional<Frame> previous;

    Impl(Announce out,double frequency):announce(std::move(out)),carrier(frequency) {
        if(!std::isfinite(carrier)||carrier<500||carrier>3400)
            throw std::invalid_argument("RBU beat carrier must be between 500 and 3400 Hz");
        // An 80 ms coherent integration has its first null at 12.5 Hz
        // of beat-frequency error. Search nearby offsets instead of
        // requiring exact operator tuning.
        for(unsigned f=0;f<frequency_trials;++f) {
            const double error=10.*(static_cast<int>(f)-static_cast<int>(frequency_trials/2));
            for(unsigned side=0;side<4;++side) {
                const double offset=side<2?100.:312.5;
                const double frequency_hz=carrier+error+(side%2?offset:-offset);
                for(std::size_t i=0;i<window;++i)
                    references[f][side][i]=std::polar(1.,-2*std::numbers::pi*frequency_hz*i/rate);
            }
        }
    }
    void invalidate() {index=600;recent=recent_count=0;previous.reset();}
    static unsigned field(const std::array<int,600>& b,unsigned lane,unsigned first,
                          std::initializer_list<unsigned> weights) {
        unsigned value=0;
        for(unsigned weight:weights) {
            value+=weight*static_cast<unsigned>(b[10*first+lane]);
            ++first;
        }
        return value;
    }
    bool parity(unsigned lane,unsigned first,unsigned last,unsigned check) const {
        int sum=bits[10*check+1];
        for(unsigned i=first;i<=last;++i)sum^=bits[10*i+lane];
        return sum==0;
    }
    std::optional<std::int64_t> calendar() const {
        for(unsigned s=0;s<60;++s) {
            if(bits[10*s]<0||bits[10*s]>1||bits[10*s+1]<0||bits[10*s+1]>1)return {};
            for(unsigned j=2;j<10;++j)
                if(bits[10*s+j]!=(j==9||(s==59&&j>=7)?1:0))return {};
        }
        if(bits[0]!=1||bits[1]!=1)return {};
        for(unsigned s:{1,2,8,9,10,16,17,24})if(bits[10*s]!=0)return {};
        for(unsigned s=34;s<=48;++s)if(bits[10*s+1]!=0)return {};
        for(unsigned s:{17,51,52,59})if(bits[10*s+1]!=0)return {};
        if(!parity(1,18,25,49)||!parity(1,26,33,50)||!parity(0,18,24,53)||
           !parity(0,25,32,54)||!parity(0,33,40,55)||!parity(0,41,46,56)||
           !parity(0,47,52,57)||!parity(0,53,59,58))return {};
        const unsigned y=field(bits,0,25,{80,40,20,10,8,4,2,1});
        const unsigned mo=field(bits,0,33,{10,8,4,2,1});
        const unsigned dw=field(bits,0,38,{4,2,1});
        const unsigned d=field(bits,0,41,{20,10,8,4,2,1});
        const unsigned h=field(bits,0,47,{20,10,8,4,2,1});
        const unsigned m=field(bits,0,53,{40,20,10,8,4,2,1});
        const unsigned offset=field(bits,0,19,{10,8,4,2,1});
        const unsigned tjd=field(bits,1,18,{8000,4000,2000,1000,800,400,200,100,80,40,20,10,8,4,2,1});
        // Reject illegal BCD digits even when the weighted total is in range.
        if(field(bits,0,29,{8,4,2,1})>9||field(bits,0,34,{8,4,2,1})>9||
           field(bits,0,43,{8,4,2,1})>9||field(bits,0,49,{8,4,2,1})>9||
           field(bits,0,56,{8,4,2,1})>9||field(bits,0,20,{8,4,2,1})>9||
           field(bits,1,18,{8,4,2,1})>9||field(bits,1,22,{8,4,2,1})>9||
           field(bits,1,26,{8,4,2,1})>9||field(bits,1,30,{8,4,2,1})>9||
           y>99||h>23||m>59||offset>14||dw<1||dw>7)return {};
        using namespace std::chrono;
        const year_month_day date{year(static_cast<int>(2000+y)),month(mo),day(d)};
        if(!date.ok())return {};
        const sys_days day_start{date};
        if(weekday(day_start).iso_encoding()!=dw)return {};
        // The transmitted TJD and calendar date describe the same civil day.
        const auto mjd=(day_start.time_since_epoch().count()+40587)%10000;
        if(tjd!=static_cast<unsigned>(mjd))return {};
        const auto local=day_start+hours(h)+minutes(m);
        const int signed_offset=bits[180]?-static_cast<int>(offset):static_cast<int>(offset);
        if(signed_offset< -12||signed_offset>14)return {};
        return duration_cast<milliseconds>((local-hours(signed_offset)).time_since_epoch()).count();
    }
    void bit(int value,std::uint64_t start) {
        if(index<600) {
            const auto expected=origin+index*slot;
            const auto error=start>expected?start-expected:expected-start;
            if(error>frame_tolerance)invalidate();
            else {
                bits[index++]=value;
                if(index==600) {
                    if(const auto utc=calendar()) {
                        // Capture and transmitter clocks need not have the
                        // same sample rate. Anchor UTC to the observed final
                        // gap recovery, rather than extrapolating 60 nominal
                        // seconds from the first symbol of this frame.
                        const Frame frame{*utc,start+slot};
                        if(previous&&frame.utc_ms-previous->utc_ms==60000&&
                           frame.boundary>=previous->boundary+minute_samples-frame_tolerance&&
                           frame.boundary<=previous->boundary+minute_samples+frame_tolerance&&announce)
                            announce(carrier,TimeSource::rbu,frame.utc_ms,frame.boundary);
                        previous=frame;
                    } else previous.reset();
                }
            }
        }
        recent=((recent<<1)|static_cast<unsigned>(value))&1023;
        recent_count=std::min(10u,recent_count+1);
        // Five fixed zeros precede the minute's five consecutive ones.
        if(recent_count==10&&recent==31&&start>=slot) {
            origin=start-slot;bits.fill(-1);bits[0]=bits[1]=1;index=2;
        }
    }
    void recovered(std::uint64_t edge) {
        if(last_edge) {
            const auto elapsed=edge-last_edge;
            if(elapsed<slot-24||elapsed>slot+24)invalidate();
        }
        last_edge=edge;
        if(edge<slot||samples-edge>16||samples<window+80)return;
        // The modulation of the preceding tenth occupies -90 to -10 ms.
        const auto first=edge-720;
        double total=0;
        for(std::size_t i=0;i<window;++i) {
            const double x=audio[(first+i)%history];total+=x*x;
        }
        std::array<double,4> side_power{};
        std::array<double,2> best{};
        for(const auto& reference:references) {
            std::array<double,4> power_at{};
            for(unsigned j=0;j<4;++j) {
                Complex sum{};
                for(std::size_t i=0;i<window;++i)sum+=double(audio[(first+i)%history])*reference[j][i];
                power_at[j]=std::norm(sum);
            }
            for(unsigned symbol=0;symbol<2;++symbol) {
                // The unmodulated carrier is much stronger than either
                // sideband. A wrong offset can put one trial sideband on
                // that carrier. Require energy on both sides when ranking.
                const double power=2*std::min(power_at[2*symbol],power_at[2*symbol+1]);
                if(power>best[symbol]) {
                    best[symbol]=power;
                    side_power[2*symbol]=power_at[2*symbol];
                    side_power[2*symbol+1]=power_at[2*symbol+1];
                }
            }
        }
        const double zero=best[0],one=best[1];
        const auto chosen=one>zero?1:0;
        const auto a=side_power[chosen*2],b=side_power[chosen*2+1];
        if(total<1e-7||std::max(zero,one)<4*std::min(zero,one)||
           std::max(zero,one)<.025*window*total||std::min(a,b)<.2*std::max(a,b)) {
            invalidate();return;
        }
        bit(chosen,edge-slot);
    }
    void push(std::span<const float> pcm) {
        for(float sample:pcm) {
            if(!std::isfinite(sample)) {invalidate();sample=0;last_edge=0;}
            audio[samples%history]=sample;
            const auto p=samples%power_window;
            energy+=double(sample)*sample-power[p];power[p]=double(sample)*sample;
            ++samples;
            if(samples%8)continue;
            const double mean=std::max(0.,energy/power_window);
            peak=std::max(mean,peak*.99998);
            const bool low=peak>1e-8&&mean<.20*peak;
            if(low)++quiet;
            else if(quiet) {
                if(quiet>=2&&quiet<=8&&samples>=3)recovered(samples-3);
                else if(quiet>8) {invalidate();last_edge=0;}
                quiet=0;
            }
        }
    }
};
RbuDecoder::RbuDecoder(Announce announce,double carrier_hz):impl_(std::make_unique<Impl>(std::move(announce),carrier_hz)) {}
RbuDecoder::~RbuDecoder()=default;
void RbuDecoder::push(std::span<const float> pcm) {impl_->push(pcm);}
}
