#include "fsk_active_acquisition.hpp"

#include "fsk_active_data.hpp"
#include "fsk_active_geometry.hpp"
#include "fsk_active_word.hpp"
#include "fsk_observation.hpp"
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
constexpr unsigned core=tone_observation_samples;
constexpr unsigned core_offset=(slot-core)/2;
constexpr unsigned history_samples=6144;
constexpr unsigned snapshot_history=history_samples/stride;
constexpr unsigned maximum_frequencies=17;
constexpr unsigned renewal_radius=slot/4;
constexpr unsigned opening_radius=slot/2;
constexpr double maximum_clock_ppm=1000.;
constexpr double maximum_carrier_offset_hz=4.;
constexpr double frequency_step_hz=.5;
// Each admitted peak cluster takes at least one complete slot to form. Its
// word and bounded clock/window expansion occupy fewer than this many slots.
constexpr unsigned maximum_pending=pilot_word_size+4;
static_assert(history_samples>(opening_symbols+pilot_word_size+5)*slot);
static_assert(maximum_frequencies==2*maximum_carrier_offset_hz/frequency_step_hz+1);
static_assert(core+stride+2<slot*(1.-maximum_clock_ppm*1.e-6));

struct ToneSnapshot {
    std::array<std::array<double,maximum_tones>,maximum_frequencies> tones{};
    double power{};
};

struct Peak {
    std::uint64_t hint{}, deadline{};
    double strength{},contrast{},score{},carrier_offset{};
    unsigned frequency_index{};
    std::optional<detail::WaveformContext> waveform;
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
    OpeningContexts opening_contexts;
    SymbolObserver preamble_observer;
    struct Opening {detail::WaveformContext waveform; std::array<unsigned,opening_symbols> tones;};
    std::vector<Opening> openings;
    std::uint64_t next_context_refresh{};
    unsigned frequencies=0;
    std::array<double,maximum_frequencies> offsets{};
    std::array<std::array<Complex,maximum_tones>,maximum_frequencies> phasors{},rotations{},correlation{};
    std::array<std::array<std::array<Complex,maximum_tones>,maximum_frequencies>,core> correlation_history{};
    std::array<double,core> power_history{};
    double recent_power{};
    std::array<ToneSnapshot,snapshot_history> snapshots{};
    std::vector<Complex> history;
    std::vector<Complex> support;
    std::optional<Peak> proposal;
    std::vector<Peak> pending;
    std::size_t pending_first=0,pending_count=0;
    std::uint64_t tested=0,baseband_ticks=0,first_support_tick=0;
    bool verified=false;

    Impl(AcquisitionConfig c,Verify v,OpeningContexts contexts,SymbolObserver preamble):
        config(c),verify(std::move(v)),converter(config.sample_rate,config.center_hz),
        delay(static_cast<unsigned>(std::ceil(config.delay_support_ms*acquisition_analysis_rate/1000.))),
        drift(static_cast<unsigned>(clock_displacement((opening_symbols+pilot_word_size)*slot,config.clock_bound_ppm))),
        following_ticks(config.following_symbols*slot),
        following_drift(static_cast<unsigned>(clock_displacement(following_ticks,config.clock_bound_ppm))),
        opening_contexts(std::move(contexts)),preamble_observer(std::move(preamble)),
        history(history_samples+following_ticks+following_drift),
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
        survey(first);
        if(preamble_observer) {
            const auto* candidate=opening_candidate();
            const bool due=candidate?(first-candidate->hint-core_offset)%slot==0:baseband_ticks%(slot/2)==0;
            if(due) {
                // Settling symbols already have real discriminator values,
                // even before the addressed opening gives them a clock.
                const auto frequency=candidate?candidate->frequency_index:frequencies/2;
                observe_tone_scatter(preamble_observer,std::span(window.tones[frequency])
                    .first(config.tone_count),window.power);
            }
        }
        advance(stop);
    }

    const Peak* opening_candidate() const noexcept {
        if(pending_count)return &pending[pending_first];
        return proposal?&*proposal:nullptr;
    }

    void survey(std::uint64_t current_window) {
        constexpr auto required=(opening_symbols-1)*slot+core_offset;
        if(current_window<required)return;
        const auto first=current_window-required;
        if(baseband_ticks>=next_context_refresh) {
            openings.clear();
            if(opening_contexts)for(auto& context:opening_contexts()) {
                auto tones=active_opening_word(context,config.tone_count);
                openings.push_back({std::move(context),tones});
            }
            next_context_refresh=baseband_ticks+acquisition_analysis_rate/2;
        }
        Peak best;
        best.hint=first;
        for(const auto& opening:openings)for(unsigned f=0;f<frequencies;++f) {
            double wanted=0.,alternatives=0.,energy=0.;
            unsigned resolved=0;
            for(unsigned i=0;i<opening.tones.size();++i) {
                const auto at=first+i*slot+core_offset;
                const auto& measurement=snapshots[(at/stride)%snapshot_history];
                const auto scores=std::span(measurement.tones[f]).first(config.tone_count);
                const auto winner=std::ranges::max_element(scores);
                const auto strongest=*winner;
                const auto selected=scores[opening.tones[i]];
                wanted+=selected;
                alternatives+=strongest;
                energy+=measurement.power;
                resolved+=winner==scores.begin()+opening.tones[i];
            }
            if(!(energy>0.&&alternatives>0.))continue;
            const auto strength=wanted/energy;
            const auto contrast=wanted/alternatives;
            // Following, separately addressed symbols verify the proposal.
            if(strength<.12||contrast<.69||resolved<3*opening.tones.size()/4)continue;
            const auto score=strength*contrast;
            if(score>best.score) {
                best.strength=strength;
                best.contrast=contrast;
                best.score=score;
                best.carrier_offset=offsets[f];
                best.frequency_index=f;
                best.waveform=opening.waveform;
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
        const auto radius=opening_radius+drift;
        while(pending_count&&!verified&&!stop.stop_requested()) {
            const auto& peak=pending[pending_first];
            const auto public_hint=peak.hint+opening_symbols*slot;
            const auto past=public_hint+pilot_word_size*slot+following_ticks+following_drift+radius+drift+2;
            // Clusters close in arrival order. An earlier candidate has the
            // earliest required sample, even when confirmation spans a fade.
            if(past>baseband_ticks)break;
            const auto lead=delay+radius+4*slot;
            const auto first=peak.hint>lead?peak.hint-lead:0;
            if(baseband_ticks-first>history.size())
                throw Error("Fast FSK positive acquisition lost its bounded observed support");
            support.clear();
            for(auto tick=first;tick<baseband_ticks;++tick)support.push_back(history[tick%history.size()]);
            const auto opening=active_opening_word(*peak.waveform,config.tone_count);
            const auto offset=refine_word_carrier({first,support},peak.hint,opening,config.tone_count,
                peak.carrier_offset,0.,config.carrier_half_span_hz);
            ++tested;
            verified=verify({peak.hint,public_hint,first,public_hint-delay-radius,public_hint+radius,
                support,offset,config.carrier_half_span_hz,peak.strength,peak.contrast,peak.waveform});
            if(verified)first_support_tick=first;
            pending_first=(pending_first+1)%pending.size();
            --pending_count;
        }
    }
};

PositiveFskAcquisition::PositiveFskAcquisition(AcquisitionConfig config,Verify verify,OpeningContexts contexts,
                                               SymbolObserver preamble) {
    check_config(config,verify&&contexts);
    impl_=std::make_unique<Impl>(config,std::move(verify),std::move(contexts),std::move(preamble));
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
OpeningProgress PositiveFskAcquisition::opening_progress() const noexcept {
    if(const auto* candidate=impl_->opening_candidate())
        return {OpeningStage::timing_candidate,candidate->carrier_offset,{}};
    return {};
}
std::uint64_t PositiveFskAcquisition::raw_samples_consumed() const noexcept {return impl_->converter.raw_samples_consumed();}
std::uint64_t PositiveFskAcquisition::baseband_count() const noexcept {return impl_->converter.baseband_count();}
std::uint64_t PositiveFskAcquisition::proposals_tested() const noexcept {return impl_->tested;}
std::size_t PositiveFskAcquisition::workspace_bytes() const noexcept {
    return sizeof(*this)+sizeof(Impl)+
        (impl_->history.capacity()+impl_->support.capacity())*sizeof(Complex)+
        impl_->openings.capacity()*sizeof(Impl::Opening)+impl_->pending.capacity()*sizeof(Peak);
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
        const auto tones=std::span(window.tones).first(tone_count);
        const auto winner=std::ranges::max_element(tones);
        const auto strongest=*winner;
        const auto selected=window.tones[tone];
        wanted+=selected;
        best+=strongest;
        power+=window.power;
        ++count;
        // An aperture with two similarly strong tones cannot act as a
        // positive match for both choices of a fresh binary reference.
        resolved+=winner==tones.begin()+tone;
    }
    bool matches(unsigned minimum) const {
        return count>=minimum&&best>0.&&power>0.&&wanted>=.12*power&&wanted>=.72*best&&
               3*resolved>=2*count;
    }
};

}

std::optional<PositivePilotProposal> propose_positive_pilot(AnalysisSupport support,
        TrackingRange possible,const PositivePilotConfig& config,std::stop_token stop,std::span<const unsigned> word) {
    const auto known=word;
    constexpr auto longest=std::max(pilot_word_size+active_startup_confirmation_slots,active_terminal_tone_symbols);
    if(known.size()<pilot_word_size||known.size()>longest||
       std::ranges::any_of(known,[&](auto tone){return tone>=config.tone_count;}))return {};
    const auto ticks=known.size()*slot;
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
    double best_energy=0.;
    unsigned best_slots=0;
    for(unsigned f=0;f<frequencies.count;++f) {
        if(stop.stop_requested())return {};
        const auto offset=frequencies.values[f]+config.carrier_search_center_hz;
        pilot_windows(common,offset,config.tone_count,windows);
        for(auto start=possible.lower;start<=apparent_past;++start) {
            PositiveScore training,check;
            for(unsigned symbol=0;symbol<known.size();++symbol) {
                const auto at=start+symbol*slot+core_offset;
                if(at<first||at>past-core)continue;
                // Spread unused test positions across the known word so
                // a wide common aperture can clip either edge safely.
                auto& score=symbol%4==3?check:training;
                score.add(windows[at-first],known[symbol],config.tone_count);
            }
            const auto long_word=known.size()>pilot_word_size;
            if(!training.matches(long_word?known.size()/2:11)||
               !check.matches(long_word?known.size()/6:3))continue;
            if(long_word&&(training.wanted<.80*training.best||check.wanted<.79*check.best||
                training.resolved*4<3*training.count||check.resolved*4<3*check.count))continue;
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
                best_energy=training.wanted+check.wanted;
                best_slots=training.count+check.count;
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
        best_strength,best_contrast,best_energy,best_slots,{first,common}};
}

double refine_word_carrier(AnalysisSupport observed,std::uint64_t first,std::span<const unsigned> word,
        unsigned tones,double coarse,double center,double half_span) noexcept {
    if(first<observed.first_tick||word.size()>opening_symbols||first-observed.first_tick>observed.samples.size()||
       word.size()*slot>observed.samples.size()-(first-observed.first_tick))
        return coarse;
    std::array<Complex,opening_symbols> hits{};
    std::array<double,maximum_tones> energy{};
    for(std::size_t i=0;i<word.size();++i) {
        const auto tone=word[i];
        if(tone>=tones)return coarse;
        const auto local=observed.samples.subspan(first-observed.first_tick+i*slot+core_offset,core);
        const auto step=std::polar(1.,-tau*(tone_offset_hz(tone,tones)+coarse)/acquisition_analysis_rate);
        auto phase=Complex{alternates_phase(tones)&&i%2?-1.:1.,0.};
        for(const auto sample:local) {
            hits[i]+=sample*phase;
            phase*=step;
        }
        energy[tone]+=std::norm(hits[i]);
    }
    double best=coarse,score=-1.;
    for(int step=-12;step<=12;++step) {
        const auto candidate=std::clamp(coarse+.025*step,center-half_span,center+half_span);
        const auto frequency=candidate-coarse;
        std::array<Complex,maximum_tones> sum{};
        auto rotation=Complex{1.};
        const auto advance=std::polar(1.,-tau*frequency*slot/acquisition_analysis_rate);
        for(std::size_t i=0;i<word.size();++i) {
            sum[word[i]]+=hits[i]*rotation;
            rotation*=advance;
        }
        double power=0.;
        for(unsigned tone=0;tone<tones;++tone)
            if(energy[tone]>0.)power+=std::norm(sum[tone])/energy[tone];
        if(power>score) {score=power;best=candidate;}
    }
    return best;
}


}
