#pragma once
#include "frequency_history.hpp"
#include "datapump/legacy/frequency_fit.hpp"
#include <bit>

namespace datapump::gui::legacy_ui {

// A less ambitious question than the joint fit: is a useful RF correction
// supported even allowing the entire declared audio-clock error? Only the
// six WWV USB dials participate. A fading line may corroborate a result but
// never supplies a coherent beat or votes twice for the same frequency.
struct RfCrossCheck {
    using Beat=legacy::detail::Beat;
    using TimePoint=FrequencyHistory::TimePoint;
    struct Witness {
        unsigned hz=0;
        double offset=0,error=0;
        TimePoint measured{};
        std::uint64_t segment=0;
        std::optional<int> phase_us;
        bool variable=false;
        bool line_variable=false;
        unsigned short_seconds=0;
        double short_offset=0;
    };
    struct Row {
        unsigned bit,hz;
        FrequencyHistory::Summary lock;
        std::uint64_t segment;
    };
    struct Result {
        unsigned selected=0,witness=0;
        double shift=0,witness_offset=0,witness_error=0;
        bool phase_pair=false,rf_limited=false,spacing_limited=false;
        legacy::detail::ShiftRange range{};
        TimePoint measured{};
    };
    static constexpr unsigned capacity=6;
    std::array<Row,capacity> rows{};
    unsigned count=0;
    void add(unsigned bit,unsigned hz,const FrequencyHistory& history,std::uint64_t segment) {
        // Allow 0.02 ppm of inter-visit scatter plus the coherent fit
        // floor. Never feed this relaxed summary back into a clock fit.
        if(count<capacity)rows[count++]={bit,hz,history.summarize(.015+hz*2e-8,true),segment};
    }

    std::optional<Result> resolve(const std::array<Witness,capacity>& witnesses,
                                  double audio_limit,double rf_limit,double current) const {
        if(!count||audio_limit<=0||audio_limit>50)return {};
        // A fading lower dial can confirm that the *present* setting
        // is consistent with both paths. It cannot determine a step.
        // Keep the entire interval from the longer anchor alone.
        if(count==1) {
            const auto& a=rows[0];
            if(!a.lock.stable||!a.lock.measured||a.lock.seconds<8||a.hz<5000000)return {};
            const Witness* anchor=nullptr;
            const Witness* other=nullptr;
            for(const auto& w:witnesses)if(w.hz&&w.phase_us&&w.error>0&&w.error<=.25) {
                if(w.hz==a.hz&&w.segment==a.segment)anchor=&w;
                else if(w.hz!=a.hz) {
                    if(other)return {};
                    other=&w;
                }
            }
            if(!anchor||!other||other->hz+2500000>a.hz||other->short_seconds<5||
               std::abs(other->short_offset-other->offset)>.075||
               std::abs(a.lock.value-1000-anchor->offset)>anchor->error||
               std::abs(std::remainder(double(*anchor->phase_us)-*other->phase_us,1e6))>50000)return {};
            const double dial=a.hz-1000.,radius=.25+.001025*audio_limit;
            const double center=1000-a.lock.value;
            if(std::abs(center-current*dial*1e-6)>radius||
               std::abs(other->offset+current*(other->hz-1000.)*1e-6)>radius||
               std::abs(other->offset+center*(other->hz-1000.)/dial)>.15)return {};
            Result r;
            r.range={(center-radius)*1e6/dial,(center+radius)*1e6/dial};
            if(r.range.low_ppm< -rf_limit||r.range.high_ppm>rf_limit)return {};
            r.rf_limited=true;
            r.spacing_limited=anchor->variable&&other->variable&&anchor->line_variable&&other->line_variable;
            r.selected=a.bit;r.shift=current;
            r.witness=other->hz;r.witness_offset=other->offset;r.witness_error=other->error;
            r.measured=std::min({*a.lock.measured,anchor->measured,other->measured});
            return r;
        }
        std::optional<Result> best;
        int votes=0;
        bool tie=false;
        // At most 63 subsets. A tie between different largest clusters
        // remains ambiguous, even when one happens to be closer to zero.
        for(unsigned mask=1;mask<(1u<<count);++mask) {
            const auto n=std::popcount(mask);
            if(n<votes||n<2||2*n<=int(count))continue;
            std::array<Beat,capacity> beats{};
            unsigned used=0,high=0,low=30000000,confirmed=0,repeated=0;
            Result r;
            std::optional<int> phase;
            unsigned identified=0,variable=0;
            double smallest=1e6,largest=-1e6;
            r.measured=TimePoint::max();
            for(unsigned i=0;i<count;++i)if(mask&(1u<<i)) {
                const auto& [bit,hz,s,segment]=rows[i];
                if(!s.stable||!s.measured)break;
                beats[used++]={double(hz-1000),1000.,s.value};
                high=std::max(high,hz);low=std::min(low,hz);
                r.selected|=bit;r.measured=std::min(r.measured,*s.measured);
                // Identification needs a correctly shaped time cue plus
                // a stable spectral center on the very same tune. The
                // latter checks against phase slips, not a second RF vote.
                for(const auto& w:witnesses)if(w.hz==hz&&w.segment==segment&&w.phase_us&&
                        w.error>0&&w.error<=.25&&std::abs(s.value-1000-w.offset)<=w.error) {
                    if(!phase)phase=w.phase_us;
                    if(std::abs(std::remainder(double(*phase)-*w.phase_us,1e6))<=50000) {
                        ++identified;
                        variable+=w.variable&&w.line_variable;
                        const double ppm=(1000.-s.value)*1e6/(hz-1000);
                        smallest=std::min(smallest,ppm);largest=std::max(largest,ppm);
                        r.measured=std::min(r.measured,w.measured);
                    }
                }
                repeated+=s.visits>=2;
                confirmed+=s.visits>=2||s.seconds>=16;
            }
            if(int(used)!=n||high<5000000||high-low<2500000)continue;
            const std::span<const Beat> group(beats.data(),used);
            const auto fit=legacy::detail::shift_range(group,.15,audio_limit);
            auto stress=legacy::detail::shift_range(group,.25,audio_limit);
            if(!fit||!stress||stress->low_ppm< -rf_limit||stress->high_ppm>rf_limit||
               fit->high_ppm-fit->low_ppm>.081||stress->high_ppm-stress->low_ppm>.121)continue;
            double center=(fit->low_ppm+fit->high_ppm)/2;
            // A fixed ppm test over-penalizes the low bands. For two
            // identified signals also test the RF settings that keep
            // BOTH beat residuals within 0.15 Hz for EVERY permitted
            // audio clock. This is an intersection over clocks, unlike
            // shift_range (one possible shared clock suffices there).
            r.phase_pair=n==2&&identified==2&&largest-smallest<=.025;
            if(n==2&&identified==2&&!r.phase_pair) {
                auto robust=*fit;
                for(const auto& b:group) {
                    const double hz=b.nominal_hz-b.observed_hz;
                    const double room=.15-b.observed_hz*audio_limit*1e-6;
                    robust.low_ppm=std::max(robust.low_ppm,(hz-room)*1e6/b.dial_hz);
                    robust.high_ppm=std::min(robust.high_ppm,(hz+room)*1e6/b.dial_hz);
                }
                if(robust.low_ppm<=robust.high_ppm) {
                    center=(robust.low_ppm+robust.high_ppm)/2;
                    r.phase_pair=true;
                }
            }
            // Otherwise require independent repeat visits to BOTH
            // or corroboration by a distinct, higher-leverage fading line.
            // Check all eligible witnesses. A split cannot settle a pair.
            if(n==2&&!r.phase_pair&&repeated<2) {
                // An excluded coherent outlier cannot come back as a
                // supporting line. In a larger pool require identified
                // channels or repeat visits for a two-row majority.
                if(count!=2)continue;
                unsigned total=0,support=0;
                for(const auto& w:witnesses) {
                    if(w.hz<=high||w.hz<10000000||w.error<=0||w.error>.4)continue;
                    ++total;
                    const double expected=-(w.hz-1000.)*center*1e-6;
                    if(std::abs(w.offset-expected)>w.error+.001*audio_limit)continue;
                    ++support;
                    // Intersect the stress interval with the supporting
                    // line, allowing at least the same path error and
                    // the entire baseband range. Never treat it as a
                    // third phase-coherent measurement.
                    const double radius=std::max(.25,w.error)+.001*audio_limit;
                    const double factor=1e6/(w.hz-1000.);
                    stress->low_ppm=std::max(stress->low_ppm,(-w.offset-radius)*factor);
                    stress->high_ppm=std::min(stress->high_ppm,(-w.offset+radius)*factor);
                    r.witness=w.hz;r.witness_offset=w.offset;r.witness_error=w.error;
                    r.measured=std::min(r.measured,w.measured);
                }
                if(support*2<=total)continue;
            }
            if(n>=3&&confirmed<2)continue;
            // Even matching second markers cannot exclude a common path
            // error. Avoid a step if the active setting is still plausible.
            const double edge=std::clamp(current,stress->low_ppm,stress->high_ppm);
            const double limit=current+1.5*(edge-current);
            r.shift=std::clamp(center,std::min(current,limit),std::max(current,limit));
            r.rf_limited=(r.phase_pair||(n>=3&&identified>=2))&&edge==current;
            r.spacing_limited=r.rf_limited&&variable>=2;
            r.range=*stress;
            if(n==votes)tie=true;
            else {best=r;votes=n;tie=false;}
        }
        if(!best||tie||(!best->rf_limited&&std::abs(best->shift-current)<.005))return {};
        return best;
    }
};
}
