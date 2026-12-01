#include "fsk_active_acquisition.hpp"

#include "fsk_active_data.hpp"
#include "fsk_active_geometry.hpp"
#include "fsk_active_word.hpp"
#include "fsk_schedule.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>
#include <vector>

namespace datapump::fast::fsk::active {
namespace {

using Complex=std::complex<double>;
constexpr double tau=2.*std::numbers::pi;
constexpr unsigned maximum_tones=4;
constexpr unsigned slot=data_samples_per_symbol;
constexpr auto opening_symbols=Schedule::preamble_symbols();
static_assert(slot==symbol_samples_rounded(acquisition_analysis_rate));

constexpr unsigned stride=slot/16;
constexpr unsigned core=3*slot/4;
constexpr unsigned core_offset=(slot-core)/2;
constexpr unsigned history_samples=4096;
constexpr unsigned snapshot_history=history_samples/stride;
constexpr unsigned maximum_frequencies=17;
constexpr unsigned renewal_radius=slot/4;
constexpr unsigned settling_carrier_block=2*slot;
constexpr unsigned settling_carrier_aperture=4*settling_carrier_block;
constexpr unsigned settling_carrier_parts=4;
constexpr unsigned settling_carrier_part_blocks=32;
constexpr unsigned settling_carrier_long_blocks=settling_carrier_parts*settling_carrier_part_blocks;
constexpr unsigned settling_carrier_history=settling_carrier_long_blocks+history_samples/settling_carrier_block+2;
constexpr double maximum_clock_ppm=1000.;
constexpr double maximum_carrier_offset_hz=4.;
constexpr double frequency_step_hz=.5;
constexpr double settling_phase_per_hz=tau*settling_carrier_block/acquisition_analysis_rate;
constexpr double settling_minimum_coherence=.35;
constexpr auto binary_settling_ticks=[] {
    constexpr auto tones=public_word_for(2);
    constexpr auto cycle=active_group_symbols;
    std::size_t last=0,gap=0;
    for(std::size_t i=1;i<2*cycle;++i) {
        const auto symbol=i%cycle;
        if(symbol==0||symbol>=tones.size()||tones[symbol-1]!=1||tones[symbol]!=1)continue;
        if(last)gap=std::max(gap,i-last);
        last=i;
    }
    // The second or later tone in each upper-tone run has a full upper
    // aperture after one slot of causal memory. Cover the longest gap
    // between such slots, plus edges for the aperture, stride and clock.
    return static_cast<unsigned>((gap+2)*slot);
}();
// Each admitted peak cluster takes at least one complete slot to form. Its
// word and bounded clock/window expansion occupy fewer than this many slots.
constexpr unsigned maximum_pending=public_word.size()+4;
static_assert(history_samples>(opening_symbols+public_word.size()+5)*slot+settling_carrier_aperture);
static_assert(maximum_frequencies==2*maximum_carrier_offset_hz/frequency_step_hz+1);
static_assert(settling_phase_per_hz*maximum_carrier_offset_hz<std::numbers::pi);
static_assert(core+stride+2<slot*(1.-maximum_clock_ppm*1.e-6));
static_assert(binary_settling_ticks<history_samples);

struct ToneSnapshot {
    std::array<std::array<double,maximum_tones>,maximum_frequencies> tones{};
    double power{};
    unsigned binary_low_ticks{};
    std::uint64_t binary_lower_count{},binary_upper_count{};
};

struct Peak {
    std::uint64_t hint{}, deadline{};
    double strength{},contrast{},score{},carrier_offset{};
};

std::uint64_t clock_displacement(std::uint64_t elapsed,double ppm) {
    if(elapsed==0||ppm==0.)return 0;
    constexpr auto infinity=std::numeric_limits<long double>::infinity();
    auto ticks=static_cast<long double>(elapsed);
    if constexpr(std::numeric_limits<long double>::digits<64)
        ticks=std::nextafter(ticks,infinity);
    const auto rate=std::nextafter(static_cast<long double>(ppm)/1000000.L,infinity);
    const auto denominator=std::nextafter(1.L-rate,-infinity);
    const auto numerator=std::nextafter(ticks*rate,infinity);
    // The validated maximum clock is 0.1%, so even the largest elapsed
    // counter has a displacement well inside the same integer type.
    return static_cast<std::uint64_t>(std::ceil(std::nextafter(numerator/denominator,infinity)));
}

struct FrequencyGrid {
    std::array<double,maximum_frequencies+1> values{};
    unsigned count=0;
};

struct SettlingBlock {
    Complex sum{};
    double power{};
    std::uint64_t ordinal=std::numeric_limits<std::uint64_t>::max();

    double coherence() const {
        return power>0.?std::norm(sum)/(power*settling_carrier_block):0.;
    }
};

struct SettlingSlope {
    double tone_delta;
    double coherence;
};

FrequencyGrid frequency_grid(double half_span,std::optional<double> finer={}) {
    FrequencyGrid grid;
    const auto half=static_cast<int>(std::ceil(half_span/frequency_step_hz));
    for(int bin=-half;bin<=half;++bin) {
        const auto value=std::clamp(bin*frequency_step_hz,-half_span,half_span);
        if(grid.count&&value<=grid.values[grid.count-1])continue;
        grid.values[grid.count++]=value;
    }
    const auto scored=std::span(grid.values).first(grid.count);
    if(finer&&std::abs(*finer)<=half_span&&std::ranges::find(scored,*finer)==scored.end())
        grid.values[grid.count++]=*finer;
    return grid;
}

std::optional<StartupCarrierEstimate> carrier_from_phase(double tone_delta,double coherence,
        std::uint64_t first,std::uint64_t past,const AcquisitionConfig& config) {
    const auto settling_tone_hz=config.center_hz+tone_offset_hz(0,config.tone_count);
    const auto suggested_offset=tone_delta*config.center_hz/settling_tone_hz;
    if(!std::isfinite(suggested_offset)||std::abs(suggested_offset)>config.carrier_half_span_hz)return {};
    return StartupCarrierEstimate{suggested_offset,1+tone_delta/settling_tone_hz,coherence,first,past};
}

std::optional<StartupCarrierEstimate> estimate_settling_carrier(std::span<const Complex> earlier,
        std::uint64_t first,const AcquisitionConfig& config) {
    if(earlier.size()!=settling_carrier_aperture||config.carrier_half_span_hz==0.)return {};
    // De-rotate the lowest catalog tone. The block separation gives an
    // unambiguous phase difference for the full configured carrier range.
    auto phase=Complex{1.};
    const auto step=std::polar(1.,-tau*tone_offset_hz(0,config.tone_count)/acquisition_analysis_rate);
    std::array<Complex,4> sums{};
    double coherence=1.;
    for(unsigned j=0;j<sums.size();++j) {
        double power=0.;
        for(const auto sample:earlier.subspan(j*settling_carrier_block,settling_carrier_block)) {
            sums[j]+=phase*sample;
            phase*=step;
            power+=std::norm(sample);
        }
        if(!(power>0.))return {};
        coherence=std::min(coherence,std::norm(sums[j])/(power*settling_carrier_block));
    }
    if(coherence<settling_minimum_coherence)return {};
    const auto first_increment=std::arg(sums[1]*std::conj(sums[0]));
    const auto second_increment=std::arg(sums[3]*std::conj(sums[2]));
    if(std::abs(first_increment-second_increment)>.3)return {};
    const auto tone_delta=(first_increment+second_increment)/(2*settling_phase_per_hz);
    return carrier_from_phase(tone_delta,coherence,first,first+earlier.size(),config);
}

bool valid_capture_rate(unsigned rate) {
    return rate>=fsk_public_minimum_hardware_rate&&rate<=192000;
}

bool valid_center(double center_hz,unsigned rate) {
    return std::isfinite(center_hz)&&center_hz>=1000.&&center_hz<.45*rate;
}

long double fractional_carrier_cycles(std::uint64_t tick,double hertz,unsigned rate) {
    auto advance=static_cast<long double>(hertz)/rate;
    long double cycles=0.L;
    for(;tick;tick>>=1) {
        if(tick&1U)cycles=std::remainder(cycles+advance,1.L);
        advance=std::remainder(2.L*advance,1.L);
    }
    return cycles;
}

void check_config(const AcquisitionConfig& config,bool verifier) {
    if(!valid_capture_rate(config.sample_rate)||!valid_center(config.center_hz,config.sample_rate)||
       !supported_tone_count(config.tone_count)||
       !std::isfinite(config.delay_support_ms)||config.delay_support_ms<0.||
       config.delay_support_ms>1000.*symbol_period*(config.tone_count==2?1:maximum_data_memory)||
       !std::isfinite(config.carrier_half_span_hz)||config.carrier_half_span_hz<0.||
       config.carrier_half_span_hz>maximum_carrier_offset_hz||
       !std::isfinite(config.clock_bound_ppm)||config.clock_bound_ppm<0.||
       config.clock_bound_ppm>maximum_clock_ppm||
       config.following_symbols>fsk::active_startup_maximum_following_symbols||!verifier)
        throw Error("Invalid active Fast FSK acquisition bounds");
}

}

FskAnalysisStream::FskAnalysisStream(unsigned sample_rate,double center_hz):
    rate_(sample_rate),center_hz_(center_hz) {
    if(!valid_capture_rate(rate_)||!valid_center(center_hz_,rate_))
        throw Error("Invalid active Fast FSK sample rate or carrier");
    mixer_step_=std::polar(1.,-tau*center_hz_/rate_);
    boundary_=next_boundary();
}

std::uint64_t FskAnalysisStream::next_boundary() const {
    // Integer sample boundaries keep native 44.1 and 48 kHz paths on the
    // same physical time grid throughout a long capture.
    const auto whole=ticks_/acquisition_analysis_rate;
    const auto rest=ticks_%acquisition_analysis_rate+1;
    if(whole>(std::numeric_limits<std::uint64_t>::max()-rate_)/rate_)
        throw Error("Fast FSK input clock exceeds its counter");
    return whole*rate_+(rest*rate_+acquisition_analysis_rate-1)/acquisition_analysis_rate;
}

std::size_t FskAnalysisStream::consume(std::span<const float> pcm,const Observe& observe,std::stop_token stop) {
    if(!observe)throw Error("Active Fast FSK input requires a sample observer");
    std::size_t consumed=0;
    for(const auto sample:pcm) {
        if(stop.stop_requested())break;
        if(!std::isfinite(sample))throw Error("Nonfinite active Fast FSK input sample");
        if(raw_count_%4096==0) {
            if(std::trunc(center_hz_)==center_hz_)
                mixer_=std::polar(1.,-tau*center_hz_*double(raw_count_%rate_)/rate_);
            else mixer_=std::polar(1.,-tau*static_cast<double>(fractional_carrier_cycles(raw_count_,center_hz_,rate_)));
        }
        sum_+=mixer_*static_cast<double>(sample);
        mixer_*=mixer_step_;
        ++raw_count_;
        ++consumed;
        if(raw_count_!=boundary_)continue;
        const auto value=sum_/double(boundary_-previous_boundary_);
        sum_=Complex{};
        previous_boundary_=boundary_;
        const auto tick=ticks_++;
        boundary_=next_boundary();
        if(!observe(tick,value))break;
    }
    return consumed;
}

struct PositiveFskAcquisition::Impl {
    AcquisitionConfig config;
    Verify verify;
    FskAnalysisStream converter;
    const unsigned delay,drift,following_ticks,following_drift;
    const std::array<unsigned,opening_symbols> first_word;
    unsigned frequencies=0;
    std::array<double,maximum_frequencies> offsets{};
    std::array<std::array<Complex,maximum_tones>,maximum_frequencies> phasors{},rotations{},correlation{};
    std::array<std::array<std::array<Complex,maximum_tones>,maximum_frequencies>,core> correlation_history{};
    std::array<double,core> power_history{};
    double recent_power{};
    std::array<ToneSnapshot,snapshot_history> snapshots{};
    std::vector<Complex> history;
    std::vector<SettlingBlock> settling;
    const Complex settling_step=std::polar(1.,-tau*tone_offset_hz(0,config.tone_count)/acquisition_analysis_rate);
    Complex settling_phase{1.},settling_sum{};
    double settling_power{};
    unsigned binary_low_ticks{};
    std::uint64_t binary_lower_count{},binary_upper_count{};
    std::vector<Complex> support;
    std::optional<Peak> proposal;
    std::vector<Peak> pending;
    std::size_t pending_first=0,pending_count=0;
    std::uint64_t tested=0,baseband_ticks=0,first_support_tick=0;
    bool verified=false;

    Impl(AcquisitionConfig c,Verify v):
        config(c),verify(std::move(v)),converter(config.sample_rate,config.center_hz),
        delay(static_cast<unsigned>(std::ceil(config.delay_support_ms*acquisition_analysis_rate/1000.))),
        drift(static_cast<unsigned>(clock_displacement((opening_symbols+public_word.size())*slot,config.clock_bound_ppm))),
        following_ticks(config.following_symbols*slot),
        following_drift(static_cast<unsigned>(clock_displacement(following_ticks,config.clock_bound_ppm))),
        first_word(active_opening_word(config.tone_count)),
        history(history_samples+following_ticks+following_drift),
        settling(settling_carrier_history+(following_ticks+following_drift+settling_carrier_block-1)/settling_carrier_block),
        pending(maximum_pending+config.following_symbols+(following_drift+slot-1)/slot) {
        const auto grid=frequency_grid(config.carrier_half_span_hz);
        frequencies=grid.count;
        for(unsigned f=0;f<frequencies;++f) {
            const auto frequency=grid.values[f];
            offsets[f]=frequency;
            for(unsigned tone=0;tone<config.tone_count;++tone) {
                phasors[f][tone]=Complex(1.);
                rotations[f][tone]=std::polar(1.,-tau*(tone_offset_hz(tone,config.tone_count)+frequency)/acquisition_analysis_rate);
            }
        }
        support.reserve(history.size());
    }

    std::size_t consume(std::span<const float> pcm,std::stop_token stop) {
        if(verified)return 0;
        return converter.consume(pcm,[&](auto tick,Complex value) {
            push(tick,value,stop);
            return !verified;
        },stop);
    }

    void track_settling(std::uint64_t tick,Complex value,double power) {
        settling_sum+=settling_phase*value;
        settling_power+=power;
        if(tick%settling_carrier_block+1<settling_carrier_block) {
            settling_phase*=settling_step;
            return;
        }
        const auto ordinal=tick/settling_carrier_block;
        settling[ordinal%settling.size()]={settling_sum,settling_power,ordinal};
        // Both lowest tones make whole baseband cycles per two-slot block.
        settling_phase=Complex{1.};
        settling_sum=Complex{};
        settling_power=0.;
    }

    std::optional<SettlingSlope> settling_part(std::uint64_t first) const {
        constexpr double center=(settling_carrier_part_blocks-1)*.5;
        const auto past=first+settling_carrier_part_blocks;
        const auto maximum_increment=settling_phase_per_hz*config.carrier_half_span_hz+0.35;
        auto coherence=1.;
        double phase=0.,axis_power=0.,slope_product=0.;
        Complex previous{};
        for(auto i=first;i<past;++i) {
            const auto& observation=settling[i%settling.size()];
            if(observation.ordinal!=i)return {};
            const auto coherent=observation.coherence();
            if(!(coherent>=settling_minimum_coherence))return {};
            coherence=std::min(coherence,coherent);
            if(i!=first) {
                const auto increment=std::arg(observation.sum*std::conj(previous));
                if(std::abs(increment)>maximum_increment)return {};
                phase+=increment;
            }
            previous=observation.sum;
            const auto offset=double(i-first)-center;
            slope_product+=offset*phase;
            axis_power+=offset*offset;
        }
        const auto tone_delta=slope_product/(axis_power*settling_phase_per_hz);
        return SettlingSlope{tone_delta,coherence};
    }

    std::optional<StartupCarrierEstimate> settling_carrier_before(std::uint64_t before_preamble) const {
        const auto past=before_preamble/settling_carrier_block;
        if(past<settling_carrier_long_blocks||config.carrier_half_span_hz==0.)return {};
        const auto first=past-settling_carrier_long_blocks;
        std::array<double,settling_carrier_parts> slopes;
        slopes.fill(std::numeric_limits<double>::infinity());
        unsigned count=0;
        double coherence=1.;
        // Unwrap and fit each disjoint portion independently. The median
        // tolerates one incoherent or unusually moving portion without
        // letting a phase step corrupt a common unwrapped slope.
        for(auto i=first;i<past;i+=settling_carrier_part_blocks) {
            if(const auto fit=settling_part(i)) {
                slopes[count++]=fit->tone_delta;
                coherence=std::min(coherence,fit->coherence);
            }
        }
        if(count<settling_carrier_parts-1)return {};
        std::ranges::sort(slopes);
        const auto delta=(slopes[(count-1)/2]+slopes[count/2])*.5;
        return carrier_from_phase(delta,coherence,first*settling_carrier_block,
            past*settling_carrier_block,config);
    }

    void track_binary_lower(ToneSnapshot& window) {
        double lower=0.,upper=0.;
        for(unsigned i=0;i<frequencies;++i) {
            lower=std::max(lower,window.tones[i][0]);
            upper=std::max(upper,window.tones[i][1]);
        }
        const auto has_lower=lower>=settling_minimum_coherence*window.power&&lower>required_multiple*upper;
        if(has_lower)
            binary_low_ticks=binary_low_ticks?std::min(binary_settling_ticks,binary_low_ticks+stride):core;
        else binary_low_ticks=0;
        window.binary_low_ticks=binary_low_ticks;
        if(config.binary_settling_with_gaps) {
            const auto has_upper=upper>=settling_minimum_coherence*window.power&&upper>required_multiple*lower;
            binary_lower_count+=has_lower;
            binary_upper_count+=has_upper;
            window.binary_lower_count=binary_lower_count;
            window.binary_upper_count=binary_upper_count;
        }
    }

    bool observed_binary_settling(std::uint64_t tick) const {
        const auto end=before_opening(tick)/stride*stride;
        if(end<core)return false;
        const auto at=(end-core)/stride;
        const auto& newest=snapshots[at%snapshot_history];
        if(!config.binary_settling_with_gaps)
            return end>=binary_settling_ticks&&newest.binary_low_ticks>=binary_settling_ticks;

        // A complete recurring calendar covers known upper-tone runs.
        // Retain positive lower evidence while allowing diffuse fades to
        // leave some apertures unclassified. This prunes nominations only.
        constexpr auto window=active_group_symbols*slot/stride;
        constexpr auto maximum_upper=slot/(2*stride);
        if(at<window||baseband_ticks-(at-window)*stride>=history_samples)return false;
        const auto& oldest=snapshots[(at-window)%snapshot_history];
        const auto lower=newest.binary_lower_count-oldest.binary_lower_count;
        const auto upper=newest.binary_upper_count-oldest.binary_upper_count;
        return 4*lower>=3*window&&upper<=maximum_upper;
    }

    std::uint64_t before_opening(std::uint64_t hint) const {
        const auto margin=delay+renewal_radius+drift+1;
        return hint>margin?hint-margin:0;
    }

    void push(std::uint64_t tick,Complex value,std::stop_token stop) {
        const auto index=tick%core;
        auto& old=correlation_history[index];
        for(unsigned f=0;f<frequencies;++f)for(unsigned tone=0;tone<config.tone_count;++tone) {
            if(tick%4096==0) {
                const auto frequency=tone_offset_hz(tone,config.tone_count)+offsets[f];
                const auto cycles=std::remainder(static_cast<long double>(tick)*frequency/
                    acquisition_analysis_rate,1.L);
                phasors[f][tone]=std::polar(1.,-tau*static_cast<double>(cycles));
            }
            const auto next=phasors[f][tone]*value;
            correlation[f][tone]+=next-old[f][tone];
            old[f][tone]=next;
            phasors[f][tone]*=rotations[f][tone];
        }
        const auto power=std::norm(value);
        track_settling(tick,value,power);
        recent_power+=power-power_history[index];
        power_history[index]=power;
        history[tick%history.size()]=value;
        baseband_ticks=tick+1;
        if(baseband_ticks<core||baseband_ticks%stride)return;

        const auto first=baseband_ticks-core;
        auto& window=snapshots[(first/stride)%snapshot_history];
        window.power=std::max(0.,recent_power);
        for(unsigned f=0;f<frequencies;++f)for(unsigned tone=0;tone<config.tone_count;++tone)
            window.tones[f][tone]=std::norm(correlation[f][tone])/core;
        if(config.tone_count==2)track_binary_lower(window);
        survey(first);
        advance(stop);
    }

    void survey(std::uint64_t current_window) {
        constexpr auto required=(opening_symbols-1)*slot+core_offset;
        if(current_window<required)return;
        const auto first=current_window-required;
        if(config.tone_count==2&&!observed_binary_settling(first))return;
        Peak best;
        best.hint=first;
        for(unsigned f=0;f<frequencies;++f) {
            double wanted=0.,alternatives=0.,energy=0.;
            unsigned resolved=0;
            for(unsigned i=0;i<first_word.size();++i) {
                const auto at=first+i*slot+core_offset;
                const auto& measurement=snapshots[(at/stride)%snapshot_history];
                const auto scores=std::span(measurement.tones[f]).first(config.tone_count);
                const auto strongest=*std::ranges::max_element(scores);
                const auto selected=scores[first_word[i]];
                wanted+=selected;
                alternatives+=strongest;
                energy+=measurement.power;
                resolved+=selected>=.9*strongest;
            }
            if(!(energy>0.&&alternatives>0.))continue;
            const auto strength=wanted/energy;
            const auto contrast=wanted/alternatives;
            // A positive nomination only. The following known-word
            // verification has its own independent bounds. A quiet or
            // unidentified capture never creates an epoch here.
            if(strength<.12||contrast<.68||resolved<2*first_word.size()/3)continue;
            const auto score=strength*contrast;
            if(score>best.score) {
                best.strength=strength;
                best.contrast=contrast;
                best.score=score;
                best.carrier_offset=offsets[f];
            }
        }
        if(!(best.score>0.)||(proposal&&best.score<=proposal->score))return;
        best.deadline=proposal?proposal->deadline:baseband_ticks+slot;
        proposal=best;
    }

    void advance(std::stop_token stop) {
        if(proposal&&proposal->deadline<=baseband_ticks) {
            if(pending_count==pending.size())throw Error("Fast FSK positive acquisition exceeded bounded proposals");
            pending[(pending_first+pending_count)%pending.size()]=*proposal;
            ++pending_count;
            proposal.reset();
        }
        // Wait for the latest permitted alignment's entire following
        // word, with clock and interpolation support. Include earlier
        // arrivals because the nomination can favor a stronger echo.
        const auto radius=renewal_radius+drift;
        while(pending_count&&!verified&&!stop.stop_requested()) {
            const auto& peak=pending[pending_first];
            const auto public_hint=peak.hint+first_word.size()*slot;
            const auto past=public_hint+public_word.size()*slot+following_ticks+following_drift+radius+drift+2;
            // Clusters close in arrival order. An earlier candidate has the
            // earliest required sample, even when confirmation spans a fade.
            if(past>baseband_ticks)break;
            const auto before_preamble=before_opening(peak.hint);
            const auto first=before_preamble>=settling_carrier_aperture?
                before_preamble-settling_carrier_aperture:before_preamble;
            if(baseband_ticks-first>history.size())
                throw Error("Fast FSK positive acquisition lost its bounded observed support");
            support.clear();
            for(auto tick=first;tick<baseband_ticks;++tick)support.push_back(history[tick%history.size()]);
            auto clock=settling_carrier_before(before_preamble);
            if(!clock) {
                const auto earlier=std::span(support).first(static_cast<std::size_t>(before_preamble-first));
                clock=estimate_settling_carrier(earlier,first,config);
            }
            ++tested;
            verified=verify({peak.hint,public_hint,first,public_hint-delay-radius,public_hint+radius,
                support,clock?clock->carrier_hz:peak.carrier_offset,config.carrier_half_span_hz,
                peak.strength,peak.contrast,clock});
            if(verified)first_support_tick=first;
            pending_first=(pending_first+1)%pending.size();
            --pending_count;
        }
    }
};

PositiveFskAcquisition::PositiveFskAcquisition(AcquisitionConfig config,Verify verify) {
    check_config(config,static_cast<bool>(verify));
    impl_=std::make_unique<Impl>(config,std::move(verify));
}
PositiveFskAcquisition::~PositiveFskAcquisition()=default;
PositiveFskAcquisition::PositiveFskAcquisition(PositiveFskAcquisition&&) noexcept=default;
PositiveFskAcquisition& PositiveFskAcquisition::operator=(PositiveFskAcquisition&&) noexcept=default;
std::size_t PositiveFskAcquisition::consume(std::span<const float> pcm,std::stop_token stop) {
    return impl_->consume(pcm,stop);
}
std::optional<AnalysisSupport> PositiveFskAcquisition::retained_support() const noexcept {
    if(!impl_->verified)return {};
    return AnalysisSupport{impl_->first_support_tick,impl_->support};
}
std::size_t PositiveFskAcquisition::consume_tracking(std::span<const float> pcm,
        const FskAnalysisStream::Observe& observe,std::stop_token stop) {
    if(!impl_->verified)throw Error("Active Fast FSK tracking requires a verified acquisition proposal");
    return impl_->converter.consume(pcm,observe,stop);
}
bool PositiveFskAcquisition::acquired() const noexcept {return impl_->verified;}
std::uint64_t PositiveFskAcquisition::raw_samples_consumed() const noexcept {return impl_->converter.raw_samples_consumed();}
std::uint64_t PositiveFskAcquisition::baseband_count() const noexcept {return impl_->converter.baseband_count();}
std::uint64_t PositiveFskAcquisition::proposals_tested() const noexcept {return impl_->tested;}
std::size_t PositiveFskAcquisition::workspace_bytes() const noexcept {
    return sizeof(*this)+sizeof(Impl)+
        (impl_->history.capacity()+impl_->support.capacity())*sizeof(Complex)+
        impl_->settling.capacity()*sizeof(SettlingBlock)+impl_->pending.capacity()*sizeof(Peak);
}

namespace {

struct PilotWindow {
    std::array<double,maximum_tones> tones{};
    double power{};
};

void pilot_windows(std::span<const Complex> samples,double offset,unsigned tone_count,std::span<PilotWindow> output) {
    std::array<Complex,maximum_tones> oscillator{},advance{},correlation{};
    for(unsigned tone=0;tone<tone_count;++tone) {
        oscillator[tone]=1.;
        advance[tone]=std::polar(1.,-tau*(tone_offset_hz(tone,tone_count)+offset)/acquisition_analysis_rate);
    }
    std::array<std::array<Complex,maximum_tones>,core> history{};
    double power=0.;
    for(std::size_t i=0;i<samples.size();++i) {
        auto& previous=history[i%core];
        for(unsigned tone=0;tone<tone_count;++tone) {
            const auto value=oscillator[tone]*samples[i];
            oscillator[tone]*=advance[tone];
            correlation[tone]+=value-previous[tone];
            previous[tone]=value;
        }
        power+=std::norm(samples[i]);
        if(i>=core)power-=std::norm(samples[i-core]);
        if(i+1<core)continue;
        auto& window=output[i+1-core];
        window.power=std::max(0.,power);
        for(unsigned tone=0;tone<tone_count;++tone)
            window.tones[tone]=std::norm(correlation[tone])/core;
    }
}

struct PositiveScore {
    double wanted=0.,best=0.,power=0.;
    unsigned count=0,resolved=0;

    void add(const PilotWindow& window,unsigned tone,unsigned tone_count) {
        const auto strongest=*std::ranges::max_element(std::span(window.tones).first(tone_count));
        const auto selected=window.tones[tone];
        wanted+=selected;
        best+=strongest;
        power+=window.power;
        ++count;
        resolved+=selected>=.9*strongest;
    }
    bool matches(unsigned minimum) const {
        return count>=minimum&&best>0.&&power>0.&&wanted>=.12*power&&wanted>=.72*best&&
               3*resolved>=2*count;
    }
};

}

std::optional<PositivePilotProposal> propose_positive_pilot(AnalysisSupport support,
        TrackingRange possible,const PositivePilotConfig& config,std::stop_token stop) {
    constexpr auto ticks=public_word.size()*slot;
    constexpr auto largest=std::numeric_limits<std::uint64_t>::max();
    if(stop.stop_requested()||possible.upper<possible.lower||!supported_tone_count(config.tone_count)||
       !std::isfinite(config.center_hz)||config.center_hz<1000.||
       config.maximum_path_ticks>maximum_data_memory*slot||
       !std::isfinite(config.carrier_half_span_hz)||config.carrier_half_span_hz<0.||
       config.carrier_half_span_hz>maximum_carrier_offset_hz||!std::isfinite(config.suggested_carrier_hz)||
       !std::isfinite(config.carrier_search_center_hz)||std::abs(config.carrier_search_center_hz)>maximum_carrier_offset_hz||
       !std::isfinite(config.clock_bound_ppm)||config.clock_bound_ppm<0.||
       config.clock_bound_ppm>maximum_clock_ppm||possible.upper>largest-ticks-config.maximum_path_ticks)
        return {};
    const auto drift=clock_displacement(ticks,config.clock_bound_ppm)+1;
    const auto apparent_past=possible.upper+config.maximum_path_ticks;
    // The earliest word can finish before the latest word's last path
    // finishes. Only their common, wholly observed interior is read. The
    // one-sample guard also covers a raw-to-analysis bundle at each edge.
    const auto first=apparent_past+drift;
    const auto past=possible.lower+ticks-drift;
    if(first<support.first_tick||first>=past||past-support.first_tick>support.samples.size()||past-first<core)
        return {};
    const auto common=support.samples.subspan(static_cast<std::size_t>(first-support.first_tick),
        static_cast<std::size_t>(past-first));
    if(!std::ranges::all_of(common,[](auto sample) {
        return std::isfinite(sample.real())&&std::isfinite(sample.imag());
    }))return {};

    std::vector<PilotWindow> windows(common.size()-core+1);
    const auto frequencies=frequency_grid(config.carrier_half_span_hz,
        config.suggested_carrier_hz-config.carrier_search_center_hz);
    auto first_witness=largest,last_witness=std::uint64_t{};
    std::uint64_t best_start=0;
    double best_metric=0.,best_strength=0.,best_contrast=0.,best_frequency=0.;
    const auto known=public_word_for(config.tone_count);
    for(unsigned f=0;f<frequencies.count;++f) {
        if(stop.stop_requested())return {};
        const auto offset=frequencies.values[f]+config.carrier_search_center_hz;
        pilot_windows(common,offset,config.tone_count,windows);
        for(auto start=possible.lower;start<=apparent_past;++start) {
            PositiveScore training,check;
            for(unsigned symbol=0;symbol<public_word.size();++symbol) {
                const auto at=start+symbol*slot+core_offset;
                if(at<first||at>past-core)continue;
                // Spread unused test positions across the known word so
                // a wide common aperture can clip either edge safely.
                auto& score=symbol%4==3?check:training;
                score.add(windows[at-first],known[symbol],config.tone_count);
            }
            if(!training.matches(11)||!check.matches(3))continue;
            first_witness=std::min(first_witness,start);
            last_witness=std::max(last_witness,start);
            const auto strength=training.wanted/training.power;
            const auto contrast=training.wanted/training.best;
            const auto metric=strength*contrast;
            const auto nearer=std::abs(offset-config.suggested_carrier_hz)<
                std::abs(best_frequency-config.suggested_carrier_hz);
            if(metric>best_metric||(metric==best_metric&&nearer)) {
                best_metric=metric;
                best_start=start;
                best_strength=strength;
                best_contrast=contrast;
                best_frequency=offset;
            }
        }
    }
    if(stop.stop_requested()||first_witness==largest)return {};

    // The measured word can be carried by any path, with a dominant late
    // one shifting the apparent word by the entire support. Charge both
    // directions for the clipped 3/4-slot projection and clock motion.
    const auto aperture=renewal_radius+drift;
    const auto earlier=config.maximum_path_ticks+aperture;
    const auto lower=std::max(possible.lower,first_witness>earlier?first_witness-earlier:0);
    const auto upper=std::min(possible.upper,last_witness+aperture);
    if(lower>upper)return {};
    return PositivePilotProposal{possible,{lower,upper},best_start,best_frequency,1+best_frequency/config.center_hz,
        best_strength,best_contrast,{first,common}};
}

std::optional<double> recurring_carrier_hz(AnalysisSupport support,TrackingRange previous,
        TrackingRange current,double clock_ppm,double previous_offset_hz,std::stop_token stop) {
    constexpr auto word_ticks=public_word.size()*slot;
    constexpr auto group_ticks=active_group_symbols*slot;
    // At an even group length both nominal tone plans repeat in the same phase.
    static_assert(active_group_symbols%2==0);
    constexpr auto maximum=std::numeric_limits<std::uint64_t>::max();
    constexpr unsigned segments=4;
    constexpr double minimum_coherence=.5, maximum_phase_disagreement=.18, near_best=.02;
    if(stop.stop_requested()||previous.lower>previous.upper||current.lower>current.upper||
       previous.upper>maximum-word_ticks||current.upper>maximum-word_ticks||
       current.upper<previous.lower||support.samples.size()>maximum-support.first_tick||
       !std::isfinite(clock_ppm)||clock_ppm<0.||clock_ppm>maximum_clock_ppm||
       !std::isfinite(previous_offset_hz)||std::abs(previous_offset_hz)>2.*maximum_carrier_offset_hz)return {};

    // Pitch/clock scaling changes the common lag. Each observed sample in
    // both words must still follow the unknown preceding DATA's full path.
    const auto group_guard=clock_displacement(group_ticks,clock_ppm)+1;
    const auto word_guard=clock_displacement(word_ticks,clock_ppm)+2;
    const auto possible_first=current.lower>previous.upper?current.lower-previous.upper-1:0;
    const auto possible_last=std::min(current.upper-previous.lower,group_ticks+group_guard)+1;
    const auto lower=std::max(possible_first,group_ticks-group_guard);
    const auto upper=std::min(possible_last,group_ticks+group_guard);
    if(upper<lower)return {};
    const auto far=upper+1; // Linear interpolation reads the next actual sample.
    const auto raw_past=support.first_tick+support.samples.size();
    const auto late_first=current.upper+slot+word_guard;
    const auto late_past=current.lower+word_ticks-word_guard;
    if(raw_past<far||late_past<far)return {};
    const auto first=std::max({support.first_tick,previous.upper+slot+word_guard,
        late_first>lower?late_first-lower:0});
    const auto past=std::min({raw_past-far,previous.lower+word_ticks-word_guard,late_past-far});
    if(past<first||past-first<segments*slot)return {};

    struct Proposal {double lag, score, residual_hz;};
    std::vector<Proposal> accepted;
    const auto trials=8*(upper-lower);
    for(std::uint64_t step=0;step<=trials;++step) {
        if(stop.stop_requested())return {};
        const auto delay=lower+step/8;
        const auto fraction=double(step%8)/8.;
        std::array<Complex,segments> phasors{};
        for(unsigned part=0;part<segments;++part) {
            Complex dot{};
            double earlier_power=0.,later_power=0.;
            const auto begin=first+(past-first)*part/segments;
            const auto end=first+(past-first)*(part+1)/segments;
            // Keep the interpolation halo for adjacent sections disjoint.
            for(auto at=begin;at+1<end;++at) {
                const auto i=static_cast<std::size_t>(at-support.first_tick);
                const auto old=support.samples[i];
                const auto base=support.samples[i+delay];
                const auto late=base+(support.samples[i+delay+1]-base)*fraction;
                dot+=late*std::conj(old);
                earlier_power+=std::norm(old);
                later_power+=std::norm(late);
            }
            if(earlier_power>0.&&later_power>0.)
                phasors[part]=dot/std::sqrt(earlier_power*later_power);
        }
        Complex sum{};
        for(const auto phasor:phasors)sum+=phasor;
        const auto phase=std::arg(sum);
        const auto score=std::abs(sum)/segments;
        if(!(score>=minimum_coherence)||!std::ranges::all_of(phasors,[&](auto value) {
            return std::abs(value)>=minimum_coherence&&
                std::abs(std::arg(value*std::conj(sum)))<=maximum_phase_disagreement;
        }))continue;
        const auto lag=double(delay)+fraction;
        const auto seconds=lag/acquisition_analysis_rate;
        const auto local_phase=std::remainder(phase-tau*previous_offset_hz*seconds,tau);
        // Adjacent known words give modulo-1/lag frequency. A quarter-cycle
        // change is only a local nomination; it cannot remove other aliases.
        if(std::abs(local_phase)>tau/4.)continue;
        accepted.push_back({lag,score,previous_offset_hz+local_phase/(tau*seconds)});
    }
    if(accepted.empty())return {};
    const auto best=std::ranges::max_element(accepted,{},&Proposal::score);
    if(std::ranges::any_of(accepted,[&](const auto& proposal) {
        return proposal.score>=best->score-near_best&&
            tau*best->lag/acquisition_analysis_rate*std::abs(proposal.residual_hz-best->residual_hz)>maximum_phase_disagreement;
    }))return {};
    return best->residual_hz;
}

std::optional<TrackingRange> positive_tracking_range(std::uint64_t lock_lower,std::uint64_t lock_upper,
        std::uint64_t elapsed_analysis_ticks,double declared_clock_ppm,std::uint64_t path_displacement_ticks) {
    if(lock_upper<lock_lower||!std::isfinite(declared_clock_ppm)||declared_clock_ppm<0.||
       declared_clock_ppm>maximum_clock_ppm)return {};
    constexpr auto maximum=std::numeric_limits<std::uint64_t>::max();
    // Clock is a relative rate bound on the acquired grid. A slow clock
    // permits a slightly larger late displacement than linear scaling.
    const auto drift_ticks=clock_displacement(elapsed_analysis_ticks,declared_clock_ppm);
    if(path_displacement_ticks>maximum-drift_ticks||lock_upper>maximum-elapsed_analysis_ticks)return {};
    const auto radius=drift_ticks+path_displacement_ticks;
    const auto later=lock_upper+elapsed_analysis_ticks;
    if(later>maximum-radius)return {};
    const auto earlier=lock_lower+elapsed_analysis_ticks;
    return TrackingRange{earlier>radius?earlier-radius:0,later+radius};
}

}
