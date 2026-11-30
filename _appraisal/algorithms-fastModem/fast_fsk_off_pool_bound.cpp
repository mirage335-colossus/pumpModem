// Pure existing-calendar discriminator: no PCM, projector bank, receiver,
// random draw, timing search or enlarged history. See the retained OFF note.
#include "datapump/fast/profile.hpp"
#include "fast/fsk_compatibility.hpp"
#include "fast/fsk_schedule.hpp"
#include "fast/fsk_timing_interval.hpp"
#include "fast_coherent_clock_interval.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using namespace datapump::fast;
namespace ci=datapump::fast::appraisal::clock_interval;
using R=ci::R;
using I=ci::Interval;
using ci::point;
constexpr std::uint32_t fs=48000;
constexpr std::uint64_t block_samples=33ULL*fs,history_samples=32ULL*fs;
constexpr std::uint64_t edge_samples=40ULL*fs/1000;
constexpr std::uint64_t observation_lookahead=8ULL*fs/25; // Existing maximum2T hull.
constexpr std::array<int,4> offsets_ms{-40,-20,20,40};
std::size_t assertions=0,rows=0;
void require(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
    ++assertions;
}
I positive(I value) {
    require(std::isfinite(value.lo)&&std::isfinite(value.hi)&&value.hi>=0,
        "positive interval became invalid");
    value.lo=std::max(R(0),value.lo);return value;
}
I log_unit(R y) {
    require(y>=1&&y<=2,"log series range reduction failed");
    if(y==1)return point(0);
    const I t=(point(y)-point(1))/(point(y)+point(1)),t2=positive(t*t);
    I term=t,sum=point(0);
    for(unsigned k=0;k<64;++k) {
        sum=sum+term/point(2*k+1);term=positive(term*t2);
    }
    const I remainder=point(2)*term/(point(129)*(point(1)-t2));
    return point(2)*sum+I{0,remainder.hi};
}
I log_point(R x) {
    require(std::isfinite(x)&&x>0,"log input is not positive finite");
    int exponent=0;
    const R mantissa=std::frexp(x,&exponent)*2;
    --exponent;
    return log_unit(mantissa)+point(exponent)*log_unit(2);
}
I log_interval(I x) {
    require(x.lo>0&&x.lo<=x.hi,"log interval contains a nonpositive value");
    return {log_point(x.lo).lo,log_point(x.hi).hi};
}

// For a>=0, e^-a <= (1+a/M)^-M. M=2^20 needs only20 squarings;
// interval propagation includes every rounding error. This is a conservative
// probability bound, not an assumed libm exp error or an exact-tail evaluator.
R exp_negative_upper(R a) {
    require(std::isfinite(a)&&a>=0,"exponential bound input is invalid");
    if(a==0)return 1;
    I value=positive(point(1)/(point(1)+point(a)/point(1048576)));
    for(unsigned k=0;k<20;++k)value=positive(value*value);
    return std::min(R(1),value.hi);
}
struct PowerBounds {R lower=0,upper=1;};
PowerBounds noncentral_power(unsigned rank,I lambda,R cutoff) {
    require(rank>0&&rank%2==0&&lambda.lo>=0&&lambda.lo<=lambda.hi&&cutoff>0,
        "invalid conditional chi-square reference");
    PowerBounds result;
    const I difference=point(rank)+lambda-point(cutoff);
    if(difference.lo>0) {
        // P(X<=r+lambda-d) <= exp[-d²/(4(r+2lambda))].
        const I exponent=positive(difference*difference/
            (point(4)*(point(rank)+point(2)*lambda)));
        result.lower=std::max(R(0),std::nextafter(1-exp_negative_upper(exponent.lo),
            -std::numeric_limits<R>::infinity()));
    }
    if(cutoff>rank+lambda.hi) {
        // Approximate optimizer is ONLY a proposal. Any0<t<1/2 is valid;
        // the complete log-MGF evaluation below is outward enclosed.
        const R root=std::sqrt(R(rank)*rank+4*lambda.hi*cutoff);
        const R w=2*cutoff/(rank+root);
        const R t=(1-1/w)/2;
        if(std::isfinite(t)&&t>0&&t<.5L) {
            const I denominator=point(1)-point(2)*point(t);
            const I log_bound=-point(t)*point(cutoff)-point(rank/2)*log_interval(denominator)+
                point(lambda.hi)*point(t)/denominator;
            if(log_bound.hi<0)result.upper=exp_negative_upper(-log_bound.hi);
        }
    }
    require(result.lower>=0&&result.upper<=1&&result.lower<=result.upper,
        "conditional power enclosures crossed");
    return result;
}
struct Threshold {R cutoff=0,h_upper=0,central_tail_upper=1;};
Threshold threshold(unsigned rank,std::uint64_t hypotheses) {
    require(hypotheses>0,"empty pooled operator family");
    const I alpha=point(1)/point(400);
    const I allocated=alpha/point(hypotheses);
    const I h=log_interval(point(1)/point(allocated.lo));
    const R root=ci::sqrt_upper((point(rank)*point(h.hi)).hi);
    const I cutoff=point(rank)+point(2)*point(root)+point(2)*point(h.hi);
    return {cutoff.hi,h.hi,allocated.lo};
}

enum class Side {right,left};
const char* name(Side side) {return side==Side::right?"right_known_tone":"left_all_four_tones";}
struct Edge {std::uint64_t tick=0,gap_ticks=0;};
struct Window {std::int64_t first=0,past=0;};
struct Shape {Side side;std::vector<Edge> edges;std::vector<Window> windows;std::uint64_t anchor_count=0;};
Window window_at_reference(const Edge& edge,std::uint64_t reference,Side side,
                          std::uint64_t guard,R clock_ppm) {
    // One common anchor corridor propagates to every historical edge. No
    // independent clock draws or fitted constant clock rate are introduced.
    const auto predicted=detail::fsk_timing_predict({-.5L,.5L,reference},edge.tick,clock_ppm);
    require(predicted.qualified,"canonical variable-clock interval is unavailable");
    if(side==Side::right) {
        const R past=std::floor(predicted.interval.lo-guard);
        return {static_cast<std::int64_t>(past)-static_cast<std::int64_t>(edge_samples),
                static_cast<std::int64_t>(past)};
    }
    const R first=std::ceil(predicted.interval.hi+guard);
    return {static_cast<std::int64_t>(first),
            static_cast<std::int64_t>(first)+static_cast<std::int64_t>(edge_samples)};
}
std::uint64_t finite_anchor_count(const std::vector<Window>& windows) {
    // Count exactly the integer anchors in[0,N] for which EVERY retained
    // window lies in the fixed raw block. Identical operators across shapes
    // may be counted repeatedly; that only enlarges the finite union bound.
    std::int64_t low=0,high=static_cast<std::int64_t>(block_samples);
    for(const auto& window:windows) {
        low=std::max(low,-window.first);
        high=std::min(high,static_cast<std::int64_t>(block_samples)-window.past);
    }
    require(low<=high,"pooled shape has no anchor inside the fixed block");
    return static_cast<std::uint64_t>(high-low)+1;
}
std::vector<Shape> shapes(const fsk::Schedule& schedule,std::uint64_t guard) {
    std::vector<Edge> right{{fsk::symbol_tick(fs,fsk::leading_off_symbols),
        fsk::symbol_tick(fs,fsk::leading_off_symbols)}},left;
    for(std::size_t group=0;group<schedule.groups_per_interval;++group) {
        const auto first=fsk::Schedule::preamble_symbols()+schedule.group_start(group);
        const auto l=fsk::symbol_tick(fs,first);
        const auto r=fsk::symbol_tick(fs,first+fsk::group_off_symbols);
        const auto duration=r-l;
        if(l+observation_lookahead<=history_samples)left.push_back({l,duration});
        if(r+observation_lookahead<=history_samples)right.push_back({r,duration});
        if(l+observation_lookahead>history_samples)break;
    }
    require(right.size()==8&&left.size()==7,"predeclared public boundary counts changed");
    std::vector<Shape> result;
    for(const auto side:{Side::right,Side::left}) {
        const auto& edges=side==Side::right?right:left;
        for(std::size_t count=1;count<=edges.size();++count) {
            Shape shape{side,{edges.begin(),edges.begin()+count},{},0};
            for(const auto& edge:shape.edges)
                shape.windows.push_back(window_at_reference(edge,shape.edges.back().tick,side,guard,0));
            for(std::size_t j=1;j<shape.windows.size();++j)
                require(shape.windows[j-1].past<=shape.windows[j].first,
                    "pooled white-noise edge slices overlap");
            shape.anchor_count=finite_anchor_count(shape.windows);
            result.push_back(std::move(shape));
        }
    }
    return result;
}
std::uint64_t exposed_samples(const Window& relative,std::uint64_t anchor,
    const Edge& edge,Side side,std::int64_t offset,std::uint64_t settle) {
    const auto first=static_cast<std::int64_t>(anchor)+offset+relative.first;
    const auto past=static_cast<std::int64_t>(anchor)+offset+relative.past;
    const auto boundary=static_cast<std::int64_t>(edge.tick);
    const auto lo=side==Side::right?std::max(first,boundary+static_cast<std::int64_t>(settle)):first;
    const auto hi=side==Side::left?std::min(past,boundary-static_cast<std::int64_t>(settle)):past;
    return hi<=lo?0:static_cast<std::uint64_t>(hi-lo);
}
void math_controls() {
    ci::require_nearest();
    const auto log2=log_point(2);
    require(log2.lo<=std::log(2.L)&&log2.hi>=std::log(2.L),"log enclosure missed independent libm check");
    for(const R x:{0.L,.25L,1.L,10.L,100.L})
        require(exp_negative_upper(x)>=std::exp(-x),"rational exponential bound missed oracle");
    for(const unsigned rank:{2U,8U,16U,56U}) {
        const auto q=threshold(rank,1000);
        const auto zero=noncentral_power(rank,point(0),q.cutoff);
        require(zero.lower==0&&zero.upper<=q.central_tail_upper*1.01L,
            "zero-signal edge gained a high-power rejection claim");
        const auto strong=noncentral_power(rank,point(10000),q.cutoff);
        require(strong.lower>.999L,"strong conditional reference failed basic power control");
    }
    // A variable clock can change sign between edges. A 100ppm path integral
    // remains inside the SAME anchored Lipschitz corridor; this is a geometry
    // control, not an added100ppm waveform/sensitivity case.
    const std::uint64_t reference=30ULL*fs,target=2ULL*fs;
    const auto corridor=detail::fsk_timing_predict({R(reference),R(reference),reference},target,100);
    require(corridor.qualified,"clock-corridor control was unavailable");
    for(const int first:{-100,100})for(const int second:{-100,100}) {
        const R path=target-(14.L*fs*first+14.L*fs*second)/1000000;
        require(corridor.interval.lo<=path&&path<=corridor.interval.hi,
            "common variable-clock path escaped historical corridor");
    }
}
}

int main() try {
    if(fsk_modes().size()!=7)
        throw std::runtime_error("The historical Fast FSK OFF family appraisal requires revision b64fb966");
    math_controls();
    auto profile=capacity_profile(Channel::acoustic_short);
    apply_fsk_mode(profile,"4-62.5spacing_6.25rate-FSK");
    require(profile.sample_rate==fs,"predeclared nominal sample rate changed");
    const ChannelAssumptions none;
    const auto receipt=detail::fsk_compatibility(profile,none,detail::FskReceiveGeometry{fs,true});
    require(receipt.admitted,receipt.reason.c_str());
    require(receipt.clock_ppm==0&&receipt.doppler_hz==0&&receipt.delay_ms==0&&
        receipt.phase_variance_rate==0&&receipt.common_frequency_hz==0,
        "None discriminator acquired an undeclared physical effect");
    const auto support=R(fs)*(receipt.delay_ms*.001L+receipt.input_support_seconds);
    const auto guard=static_cast<std::uint64_t>(std::ceil(support))+receipt.transmit_boundary_samples+1;
    constexpr std::uint64_t historical_ramp_milliseconds=2;
    const auto ramp=historical_ramp_milliseconds*fs/1000;
    const fsk::Schedule schedule(profile);
    const auto family=shapes(schedule,guard);
    std::uint64_t public_count=0;
    for(const auto& shape:family)public_count+=shape.anchor_count;
    const auto conservative_count=(block_samples+1)*(block_samples+1);
    require(public_count<=conservative_count,"old N² does not dominate the explicitly counted pooled family");
    const auto first_data=fsk::symbol_tick(fs,fsk::Schedule::preamble_symbols()+
        fsk::group_off_symbols+fsk::sync_on_symbols);
    std::cout<<std::setprecision(20)
        <<"existing_calendar_OFF_pool theoretical_only=1 PCM_calls=0 receiver_instances=0"
        <<" mode=4-62.5spacing_6.25rate-FSK Fs="<<fs<<" snr_2500_db=-10 CN0_hz=250"
        <<" edge_window_ms=40 history_seconds=32 raw_block_seconds=33 clock_ppm=0"
        <<" raw_scale=perfectly_known_optimistic alpha_pooled_test=.0025 alpha_scale_used=0"
        <<" physical_guard_samples="<<guard<<" ramp_samples="<<ramp
        <<" DATA_timing_radius_samples="<<std::ceil(receipt.timing_error_seconds*fs)
        <<" public_family_H="<<public_count<<" conservative_comparison_H="<<conservative_count
        <<" searched_tones_right=1 left_joint_tone_span=4 searched_CFOs=1"
        <<" offset_probes_are_not_searched_shapes=1 phase_coherent_across_edges=0\n";
    for(const auto& shape:family) {
        const auto count=shape.edges.size();
        const auto rank=static_cast<unsigned>(count*(shape.side==Side::right?2:8));
        const auto anchor=shape.edges.back().tick;
        const auto publication=anchor+observation_lookahead;
        require(publication<=history_samples,"pooled discriminator exceeded32-second deadline");
        for(const int offset_ms:offsets_ms)for(const bool settled:{false,true}) {
            std::uint64_t total=0,largest=0;
            for(std::size_t j=0;j<count;++j) {
                const auto exposed=exposed_samples(shape.windows[j],anchor,shape.edges[j],shape.side,
                    static_cast<std::int64_t>(offset_ms)*fs/1000,settled?guard+ramp:0);
                require(exposed<=edge_samples,"edge exposure exceeded its tested window");
                total+=exposed;largest=std::max(largest,exposed);
            }
            // 2*(C/N0)/Fs =500/48000 =1/96. This is FULL nominal
            // constant-power exposure captured by P, an optimistic reference,
            // NOT a realization-level lower bound or actual finite-tone energy.
            const I lambda=positive(point(total)/point(96));
            const I missing=positive(point(total-largest)/point(96));
            for(const bool conservative:{false,true}) {
                const auto H=conservative?conservative_count:public_count;
                const auto q=threshold(rank,H);
                const auto power=noncentral_power(rank,lambda,q.cutoff);
                const auto dropped=noncentral_power(rank,missing,q.cutoff);
                std::cout<<"pool side="<<name(shape.side)<<" K="<<count<<" rank="<<rank
                    <<" offset_ms="<<offset_ms<<" exposure="<<(settled?"settled_nominal":"abrupt_nominal")
                    <<" family="<<(conservative?"dominating_N_squared":"enumerated_public")
                    <<" anchor_cells_for_shape="<<shape.anchor_count<<" H="<<H
                    <<" h_upper="<<q.h_upper<<" cutoff="<<q.cutoff
                    <<" central_tail_upper="<<q.central_tail_upper
                    <<" exposed_samples="<<total<<" lambda_reference_lower="<<lambda.lo
                    <<" lambda_reference_upper="<<lambda.hi
                    <<" conditional_power_lower="<<power.lower<<" conditional_power_upper="<<power.upper
                    <<" one_edge_missing_lambda_upper="<<missing.hi
                    <<" one_edge_missing_power_lower="<<dropped.lower
                    <<" one_edge_missing_power_upper="<<dropped.upper
                    <<" zero_edge_fade_power_upper="<<q.central_tail_upper
                    <<" publication_seconds="<<R(publication)/fs
                    <<" oldest_DATA_age_seconds="<<R(publication>first_data?publication-first_data:0)/fs
                    <<" diagnostic_95_percent="<<(power.lower>=.95L?"sufficient_conditional":
                        (power.upper<.95L?"excluded_for_this_reference":"bounds_inconclusive"))
                    <<" tone0_fade_right_information="<<(shape.side==Side::right?"none":"not_inferred")
                    <<" full_hull_contraction=not_proved physical_quiet_credit=0\n";
                ++rows;
            }
        }
    }
    require(rows==240,"predeclared bounded row count changed");
    std::cout<<"assertions="<<assertions<<" rows="<<rows
        <<" numerical_method=outward_elementary_LM_and_noncentral_Chernoff_bounds"
        <<" exact_CDF_claim=0 finite_projector_binding=not_instantiated"
        <<" colored_noise_covariance=unqualified diffuse_energy_floor=unqualified"
        <<" observed_waveform_failure_preserved=seed503_unknown_width3840_noDATA_noCompletion\n";
    return 0;
}catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
