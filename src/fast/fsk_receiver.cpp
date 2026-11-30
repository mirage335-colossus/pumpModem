#include "fsk_receiver.hpp"
#include "fsk_compatibility.hpp"
#include "fsk_schedule.hpp"
#include "fsk_spectrum.hpp"
#include "fsk_quiet_threshold.hpp"
#include "fsk_timing_interval.hpp"
#include "fsk_energy_prefix.hpp"
#include "fsk_acquisition_prefix.hpp"
#include "fsk_noise_tail_match.hpp"
#include "ssb_acquisition_workers.hpp"
#include "ssb_quiet.hpp"
#include "datapump/execution.hpp"
#include "datapump/execution_resources.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <deque>
#include <limits>
#include <numbers>
#include <numeric>

namespace datapump::fast::fsk {
namespace {
constexpr double maximum_anchor_age=32.;
constexpr std::size_t maximum_pending_proposals=4096;
constexpr std::size_t acquisition_shared_reservation=64ULL*1024*1024;
constexpr std::size_t initial_sync_symbol=Schedule::preamble_symbols()+group_off_symbols;
constexpr std::size_t acquisition_spectrum_frames=1+
    (initial_sync_symbol+sync_on_symbols-1)*spectrum_hops_per_symbol;
using C=std::complex<double>;
using detail::FskCompatibility;
using detail::FskProjectionBank;
using detail::FskTimingBank;
struct Range {std::uint64_t first,last;};
double mean_power(std::span<const float> input) {
    double sum=0.;for(const auto value:input)sum+=double(value)*value;
    return input.empty()?0.:sum/input.size();
}
// The fixed public tones give an additional OFF witness when adjacent ON
// energy is too weak for the broadband edge test. The basis depends only on
// the pinned block and tone, never on its selected CFO, origin or samples.
// Two quadratures use a conservative upper eigenvalue of their real Gram.
class OffToneWitness {
public:
    using Z=std::complex<long double>;
    OffToneWitness(std::span<const float> samples,std::uint64_t first,std::uint64_t block,
        std::uint32_t rate,const Schedule& schedule,unsigned tones,std::stop_token stop)
        :first_(first),last_(first+samples.size()),tones_(tones) {
        long double abs_sum=0;
        for(const auto sample:samples)abs_sum+=std::abs(static_cast<long double>(sample));
        const auto epsilon=std::numeric_limits<long double>::epsilon();
        const auto coefficient_error=detail::fsk_bounded_rotation_coefficient_error_upper();
        // Includes both prefix endpoints and their subtraction, the input
        // absolute sum, and the rotation component error.
        component_slack_=4*(coefficient_error+(2*samples.size()+8)*epsilon)*abs_sum;
        for(unsigned tone=0;tone<tones&&!stop.stop_requested();++tone) {
            const auto frequency=schedule.tone_frequency(tone);
            image_upper_[tone]=rate/(4.L*std::min<long double>(frequency,rate*.5L-frequency));
            auto& sum=sums_[tone];sum.resize(samples.size()+1);
            for(std::size_t i=0;i<samples.size();++i) {
                if(i%256==0&&stop.stop_requested())return;
                const auto rotation=detail::fsk_bounded_rotation(rate,frequency,double(first-block+i));
                sum[i+1]=sum[i]+static_cast<long double>(samples[i])*Z{rotation.real(),rotation.imag()};
            }
        }
    }
    long double energy_lower(std::uint64_t first,std::uint64_t past,unsigned tone) const {
        const auto count=past-first;
        const auto& sum=sums_[tone];
        const auto z=sum[past-first_]-sum[first-first_];
        const auto real=std::max(0.L,std::abs(z.real())-component_slack_);
        const auto imag=std::max(0.L,std::abs(z.imag())-component_slack_);
        const auto gram_upper=(count+image_upper_[tone])*.5L;
        return ((real*real+imag*imag)/gram_upper)*(1-16*std::numeric_limits<long double>::epsilon());
    }
    bool excess(std::uint64_t first,std::uint64_t past,long double upper) const {
        if(first<first_||past>last_||first>=past)return false;
        for(unsigned tone=0;tone<tones_;++tone) {
            if(energy_lower(first,past,tone)>upper)return true;
        }
        return false;
    }
    std::size_t workspace_bytes() const noexcept {
        std::size_t bytes=sizeof(*this);
        for(const auto& sum:sums_)bytes+=sum.capacity()*sizeof(Z);
        return bytes;
    }
private:
    std::uint64_t first_,last_;
    unsigned tones_;
    long double component_slack_;
    std::array<std::vector<Z>,4> sums_;
    std::array<long double,4> image_upper_{};
};
void display(const SymbolObserver& observer,unsigned tone,unsigned tones) noexcept {
    if(observer)try {observer({float(2.*tone/(tones-1)-1.),0.F});}catch(...) {}
}
struct SpectrumFrame {std::uint64_t first;double noise,raw_power;std::vector<double> powers;};
struct Proposal {std::int64_t origin;double frequency,score;};
std::size_t acquisition_add(std::size_t a,std::size_t b) {
    if(b>std::numeric_limits<std::size_t>::max()-a)throw Error("Fast FSK acquisition workspace exceeds its local address range");
    return a+b;
}
std::size_t acquisition_multiply(std::size_t a,std::size_t b) {
    if(a&&b>std::numeric_limits<std::size_t>::max()/a)throw Error("Fast FSK acquisition workspace exceeds its local address range");
    return a*b;
}
detail::FskReceiveGeometry receive_geometry(const Profile& wire,const std::optional<NativeReceiverInput>& native) {
    // Bare API/simulation/file input is already supplied at the configured
    // profile rate. The canonical receiver applies no capture converter.
    if(!native)return {wire.sample_rate,true};
    const auto& transport=native->transport;
    if(wire.modulation!=ModulationFamily::fsk||transport.kind!=audio::CaptureTransportKind::fixed_nominal_audio||
       transport.raw_rate!=transport.logical_rate||transport.raw_rate<44100||transport.raw_rate>192000||
       transport.raw_zero!=0||transport.logical_zero!=0)
        throw Error("Fast native input requires fixed unconverted FSK capture at 44100..192000 Hz");
    return {transport.raw_rate,true};
}
Profile processing_profile(Profile wire,detail::FskReceiveGeometry geometry) {
    validate(wire);
    if(geometry.unconverted_input)wire.sample_rate=geometry.sample_rate;
    validate(wire);return wire;
}
ReceiverInputModel checked_input_model(ReceiverInputModel model) {
    if(model!=ReceiverInputModel::unknown)
        throw Error("Fast uses one synchronous receiver; ideal timing reference opt-ins are unsupported");
    return ReceiverInputModel::unknown;
}
FskCompatibility prepare_receive_geometry(const Profile& wire,const ChannelAssumptions& assumptions,
    detail::FskReceiveGeometry geometry,bool native_input,std::stop_token stop) {
    if(stop.stop_requested())throw Error("Fast FSK preparation cancelled");
    auto receipt=native_input?detail::fsk_compatibility(wire,assumptions,geometry):
        detail::fsk_waveform_reference(wire,assumptions);
    if(stop.stop_requested())throw Error("Fast FSK preparation cancelled");
    if(receipt.admitted)detail::validate_fsk_operational_work(wire,receipt);
    return receipt;
}
struct TimingPlan {
    struct Variant {std::size_t samples;bool up,down;std::unique_ptr<FskTimingBank> bank;};
    std::vector<Variant> variants;
    TimingPlan(const Profile& p,const FskCompatibility& geometry,double frequency) {
        const auto floor=static_cast<std::size_t>(symbol_samples_floor(p.sample_rate));
        const auto ceil=static_cast<std::size_t>(symbol_samples_ceil(p.sample_rate));
        constexpr std::array shapes{std::pair{false,false},std::pair{true,false},std::pair{false,true}};
        for(const auto count:{floor,ceil}) {
            if(count==ceil&&ceil==floor&&!variants.empty())continue;
            for(const auto& [up,down]:shapes)
                variants.push_back({count,up,down,std::make_unique<FskTimingBank>(p,geometry,count,up,down,frequency)});
        }
    }
    const FskTimingBank& select(std::size_t samples,const Schedule::Position& position) const {
        for(const auto& variant:variants)if(variant.samples==samples&&variant.up==position.ramp_up&&variant.down==position.ramp_down)
            return *variant.bank;
        throw Error("Fast FSK public timing shape is outside its fixed schedule");
    }
    std::size_t workspace_bytes() const noexcept {
        auto total=sizeof(*this)+variants.capacity()*sizeof(Variant);
        for(const auto& variant:variants)total+=variant.bank->workspace_bytes();
        return total;
    }
};
}
std::uint32_t validate_input_format(const Profile& wire,const ChannelAssumptions& assumptions,
    const std::optional<NativeReceiverInput>& native,std::stop_token stop,ReceiverInputModel model) {
    (void)checked_input_model(model);
    const auto geometry=receive_geometry(wire,native);
    (void)processing_profile(wire,geometry);
    const auto receipt=prepare_receive_geometry(wire,assumptions,geometry,native.has_value(),stop);
    if(!receipt.admitted)throw Error(receipt.reason);
    return receipt.sample_rate;
}
struct Receiver::Impl {
    const Profile wire_profile;
    const detail::FskReceiveGeometry receive_input;
    const bool native_capture_input;
    const ReceiverInputModel input_model;
    Profile profile;
    ChannelAssumptions assumptions;
    FskCompatibility compatibility;
    Schedule schedule;
    IntervalSink sink;
    SymbolObserver observer,input_observer;
    std::stop_token stop;
    ModemProgress state;
    detail::FskSpectrumPlan spectrum;
    detail::FskSpectrumScratch spectrum_scratch;
    std::shared_ptr<detail::SsbWorkPool> workers;
    std::size_t stack_bytes=0,peak_workspace=0,input_limit=0;
    bool acquisition_memory_known=false;
    std::uint64_t acquisition_extra_budget=0;
    std::vector<float> input;
    std::uint64_t input_first=0,received=0,fft_hop=0,input_observation=0;
    bool input_closed=false;
    std::size_t first_bin=0,bin_count=0;
    std::size_t first_noise_bin=0;
    std::vector<double> noise_bins;
    std::deque<SpectrumFrame> spectra;
    std::deque<Proposal> proposals;
    std::int64_t origin=0;
    double frequency=0.;
    std::unique_ptr<FskProjectionBank> bank;
    std::unique_ptr<FskProjectionBank> echo_data_bank;
    std::unique_ptr<TimingPlan> timing_bank;
    std::size_t interval=0,group=0;
    std::array<float,physical_interval_bits> soft{};
    bool interval_present=false;
    struct DataObservation {
        std::array<float,data_per_group*8> bits{};
        std::array<double,data_per_group> peak_tone_energy{};
        std::size_t first_bit=0,bit_count=0,symbols=0;
        bool present=false;
        std::uint64_t present_end=0;
    };
    std::size_t output_interval=0,output_group=0;
    std::optional<std::uint64_t> last_verified_sync,quiet_eligible;
    std::optional<detail::FskTimingInterval> timing_interval;
    bool timing_reference_qualified=false,timing_conflict=false;
    struct EchoGeometry {
        FskCompatibility presence;
        std::optional<FskCompatibility> data;
        std::optional<std::size_t> last_trial;
        bool resolve_short_projections=false;
    };
    std::array<std::optional<EchoGeometry>,3> echo_candidates;
    std::optional<FskCompatibility> echo_data_geometry;
    bool resolve_short_projections=false;
    bool clock_quiet_projection=false;
    std::optional<TerminalNoiseMatcher> terminal_noise;
    struct TerminalGroup {std::uint64_t next_symbol,covered_first;};
    std::optional<TerminalGroup> previous_terminal_group;
    struct TerminalReference {
        std::array<double,4> full{},settled{};
    };
    struct TimingRawBlock {std::uint64_t first=0,count=0;};
    std::array<std::uint64_t,2> timing_seen_blocks{
        std::numeric_limits<std::uint64_t>::max(),std::numeric_limits<std::uint64_t>::max()};
    std::vector<double> noise_energy;
    double noise_power=0.,soft_reference=0.;std::size_t noise_observations=0;
    detail::SsbQuietRun quiet;
    struct OffCore {std::vector<double> energies;double raw_power=0.;};
    std::deque<OffCore> off_history;
    struct QuietEpisode {
        std::uint64_t first=0,last=0;
        std::vector<double> means;
        std::array<double,8> off_peak_tone_energy{};
        double raw_reference=0.,winner_reference=0.,wanted=0.,matched_reference=0.;
        double body_winner=0.;std::size_t body_rank=0,groups=0;
    };
    std::optional<QuietEpisode> episode;
    std::optional<double> quiet_ratio_cutoff;
    detail::FskQuietThreshold quiet_threshold;
    detail::FskReferenceAlarmBounds reference_alarm;
    QuietProgress quiet_diagnostics;
    AcquisitionTimingProgress acquisition_diagnostics;


    Impl(Profile wire,IntervalSink callback,ChannelAssumptions declared,SymbolObserver out,SymbolObserver raw,
        std::stop_token cancel,std::optional<NativeReceiverInput> native,ReceiverInputModel model)
        :wire_profile(wire),receive_input(receive_geometry(wire_profile,native)),native_capture_input(native.has_value()),
         input_model(checked_input_model(model)),
         profile(processing_profile(wire_profile,receive_input)),
         assumptions(declared),compatibility(prepare_receive_geometry(wire_profile,declared,receive_input,native_capture_input,cancel)),schedule(profile),
         sink(std::move(callback)),observer(std::move(out)),input_observer(std::move(raw)),stop(cancel),
         spectrum(profile,compatibility,cancel),quiet(profile.sample_rate,1) {
        if(!compatibility.admitted)throw Error(compatibility.reason);
        if(!sink)throw Error("Fast FSK receiver requires an interval sink");
        if(uses_terminal_noise(wire_profile)) {
            try {terminal_noise.emplace(profile.sample_rate);}
            catch(const Error&) {}catch(const std::bad_alloc&) {}
        }
        auto local_wire=wire_profile;
        if(!native_capture_input)local_wire.fsk_minimum_hardware_rate=0;
        if(auto direct=detail::fsk_acoustic_echo_recovery(local_wire,assumptions,compatibility))
            echo_candidates[0]=EchoGeometry{std::move(*direct),{},{},false};
        if(auto data=detail::fsk_acoustic_echo_tiled_data(local_wire,assumptions,compatibility))
            if(auto presence=detail::fsk_acoustic_echo_wide_quiet(local_wire,assumptions,compatibility))
                echo_candidates[1]=EchoGeometry{std::move(*presence),std::move(data),{},false};
        if(auto data=detail::fsk_acoustic_echo_resolved_data(local_wire,assumptions,compatibility))
            if(auto presence=detail::fsk_acoustic_echo_resolved_quiet(local_wire,assumptions,compatibility))
                echo_candidates[2]=EchoGeometry{std::move(*presence),std::move(data),{},true};
        if(stop.stop_requested())throw Error("Fast FSK preparation cancelled");
        spectrum.prepare(spectrum_scratch,stop);
        const auto& p=profile;
        const auto half=(p.fsk_tones-1)*p.fsk_spacing_hz*.5;
        const auto side=compatibility.bucket_half_width*detail::fsk_bucket_bin_hz;
        const auto low=p.carrier_hz-half-side-compatibility.common_frequency_hz-2*spectrum.df();
        const auto high=p.carrier_hz+half+side+compatibility.common_frequency_hz+2*spectrum.df();
        first_bin=static_cast<std::size_t>(std::max(0.,std::floor(low/spectrum.df())));
        const auto last=std::min(spectrum.positive_bin_count()-1,static_cast<std::size_t>(std::ceil(high/spectrum.df())));
        bin_count=last-first_bin+1;
        // Sample the noise median past the central lobe of a held tone.
        // The comparison band does not expand the searched hypotheses.
        const auto noise_guard=std::max(0.,2/compatibility.core_seconds-2*spectrum.df());
        first_noise_bin=static_cast<std::size_t>(std::max(0.,std::floor((low-noise_guard)/spectrum.df())));
        const auto last_noise_bin=static_cast<std::size_t>(std::min(
            double(spectrum.positive_bin_count()-1),std::ceil((high+noise_guard)/spectrum.df())));
        noise_bins.resize(last_noise_bin-first_noise_bin+1);
        // Recent acquisition support and the current two-group quiet episode
        // are bounded independently of received headers or source length.
        // DATA is committed synchronously; there is no historical backfill.
        input_limit=10ULL*p.sample_rate+compatibility.full_count;
        input.reserve(input_limit);
        noise_energy.resize(p.fsk_tones);
        try {
            const auto host=execution::host_resources();
            if(host.hardware_threads&&host.hardware_threads<=std::numeric_limits<unsigned>::max()/2&&host.available_memory_bytes) {
                stack_bytes=execution::worker_stack_bytes();
                const auto common=std::uint64_t(input.capacity()*sizeof(float)+
                    acquisition_spectrum_frames*(sizeof(SpectrumFrame)+bin_count*sizeof(double))+
                    spectrum.workspace_bytes()+spectrum.workspace_bound())+
                    noise_bins.capacity()*sizeof(double)+timing_workspace_bound()+acquisition_shared_reservation+
                    (terminal_noise?terminal_noise->workspace_bytes():0);
                const auto available=*host.available_memory_bytes;
                acquisition_memory_known=true;
                const auto headroom=std::clamp<std::uint64_t>(available/10,512ULL*1024*1024,2048ULL*1024*1024);
                if(available>common+headroom) {
                    for(auto lanes=static_cast<unsigned>(2*host.hardware_threads);lanes>1;--lanes) {
                        if(std::uint64_t(lanes)*(stack_bytes+1024*1024)<=available-common-headroom) {
                            workers=std::make_shared<detail::SsbWorkPool>(lanes);break;
                        }
                    }
                    // The host allocation was resolved once. Fine acquisition
                    // chooses a CFO block within the remaining memory while
                    // retaining the full caller-owned global worker budget.
                    const auto lanes=workers?workers->worker_budget():1;
                    const auto reservation=std::uint64_t(lanes)*(stack_bytes+1024*1024);
                    if(reservation<available-common-headroom)
                        acquisition_extra_budget=available-common-headroom-reservation;
                }
            }
        }catch(const Error&) {}catch(const std::bad_alloc&) {}catch(const std::system_error&) {}
        measure_workspace();
    }
    std::uint64_t timing_plan_workspace_bound() const {
        // Charge one complete CFO plan without relying on weak-cache sharing.
        // Acquisition reserves every block plan and the retained old winner;
        // the two-plan bound below also covers serial post-selection work.
        const auto count=symbol_samples_ceil(profile.sample_rate);
        const auto variants=3ULL*(count!=symbol_samples_floor(profile.sample_rate)?2:1);
        const auto shape=FskTimingBank::shared_weights_upper_bound(profile.sample_rate,count);
        const auto owned=FskTimingBank::owned_workspace_upper_bound(profile,compatibility);
        return sizeof(TimingPlan)+2*variants*sizeof(TimingPlan::Variant)+variants*(shape+owned);
    }
    std::uint64_t timing_workspace_bound() const {
        // The primitive's authoritative bounds include container growth and
        // allocator records. Construction is serial while earlier plans live.
        return 2*timing_plan_workspace_bound()+FskTimingBank::construction_workspace_upper_bound(compatibility);
    }
    void measure_workspace(std::size_t temporary=0) {
        auto total=sizeof(*this)+input.capacity()*sizeof(float)+noise_energy.capacity()*sizeof(double)+
            spectrum.workspace_bytes()+spectrum_scratch.workspace_bytes()+noise_bins.capacity()*sizeof(double)+
            proposals.size()*sizeof(Proposal)+(bank?bank->workspace_bytes():0)+(timing_bank?timing_bank->workspace_bytes():0)+
            (echo_data_bank?echo_data_bank->workspace_bytes():0)+
            (terminal_noise?terminal_noise->workspace_bytes():0)+
            (workers?workers->reserved_bytes(stack_bytes):0);
        for(const auto& frame:spectra)total+=sizeof(frame)+frame.powers.capacity()*sizeof(double);
        for(const auto& core:off_history)total+=sizeof(core)+core.energies.capacity()*sizeof(double);
        if(episode)total+=sizeof(QuietEpisode)+episode->means.capacity()*sizeof(double);
        total+=quiet_threshold.denominator_eigenvalues_lower.capacity()*sizeof(double)+quiet_threshold.reason.capacity()+
            reference_alarm.reason.capacity();
        peak_workspace=std::max(peak_workspace,total+temporary);
    }
    bool prepare_quiet_threshold(const FskProjectionBank& candidate,std::size_t retained_temporary,
                                 bool require_threshold,std::size_t raw_reference_count) {
        std::array<unsigned,sync_on_symbols> tones{};
        for(std::size_t k=0;k<tones.size();++k)tones[k]=unsigned(sync_pattern[k])*profile.fsk_tones/256;
        // Assembly has at most eight 9-column factors and two 72-column
        // blocks. This fixed allowance covers its small local matrices;
        // the returned blocks are charged separately at their live capacity.
        constexpr std::size_t assembly_workspace=64*1024;
        measure_workspace(retained_temporary+assembly_workspace+2*72*72*sizeof(double));
        const auto gram=candidate.projector_sum_gram(tones);
        std::size_t gram_bytes=sizeof(gram);
        for(const auto& block:gram.blocks)gram_bytes+=block.values.capacity()*sizeof(double);
        auto threshold=detail::fsk_quiet_threshold(gram,candidate.rank());
        measure_workspace(retained_temporary+gram_bytes+threshold.workspace_bytes_upper);
        if(!threshold.bounded||!std::isfinite(threshold.ratio_cutoff)||!(threshold.ratio_cutoff>0.)) {
            if(require_threshold)throw Error("Fast FSK acquired geometry has no bounded quiet reference: "+threshold.reason);
            return false;
        }
        auto minimum_group_symbols=schedule.group_symbols(0);
        for(std::size_t g=1;g<schedule.groups_per_interval;++g)
            minimum_group_symbols=std::min(minimum_group_symbols,schedule.group_symbols(g));
        // One extra check covers a calendar window's initial partial group.
        constexpr auto symbols_per_hour=3600*symbol_period_denominator/symbol_period_numerator;
        const auto maximum_checks=group_off_symbols*(1+(symbols_per_hour+minimum_group_symbols-1)/minimum_group_symbols);
        auto alarm=detail::fsk_reference_alarm_bounds(gram,maximum_checks,raw_reference_count);
        measure_workspace(retained_temporary+gram_bytes+threshold.denominator_eigenvalues_lower.capacity()*sizeof(double)+
            threshold.reason.capacity()+alarm.workspace_bytes_upper);
        if(!alarm.bounded||!std::isfinite(alarm.lower_ratio)||!std::isfinite(alarm.upper_ratio)||
           !(alarm.lower_ratio>0.)||!(alarm.upper_ratio>alarm.lower_ratio)) {
            if(require_threshold)throw Error("Fast FSK acquired geometry has no bounded OFF reference alarm: "+alarm.reason);
            return false;
        }
        quiet_ratio_cutoff=threshold.ratio_cutoff;
        quiet_threshold=std::move(threshold);
        reference_alarm=std::move(alarm);
        return true;
    }
    std::optional<std::span<const float>> view(std::int64_t first,std::size_t count) const {
        if(first<0||std::uint64_t(first)<input_first)return {};
        const auto offset=std::uint64_t(first)-input_first;
        if(offset>input.size()||count>input.size()-offset)return {};
        return std::span(input).subspan(static_cast<std::size_t>(offset),count);
    }
    std::int64_t tick_at(std::uint64_t symbol,std::int64_t epoch) const {
        const auto relative=symbol_tick(profile.sample_rate,symbol);
        if(relative>std::uint64_t(std::numeric_limits<std::int64_t>::max())||
           (epoch>0&&relative>std::uint64_t(std::numeric_limits<std::int64_t>::max()-epoch)))
            throw Error("Fast FSK receiver clock exceeds its local range");
        return epoch+static_cast<std::int64_t>(relative);
    }
    std::int64_t tick(std::uint64_t symbol) const {return tick_at(symbol,origin);}
    std::uint64_t group_symbol() const {
        return Schedule::preamble_symbols()+schedule.total_interval_symbols(interval)+schedule.group_start(group);
    }
    std::optional<std::span<const float>> symbol_view(std::uint64_t symbol,std::int64_t correction=0) const {
        const auto first=tick(symbol);
        if((correction>0&&first>std::numeric_limits<std::int64_t>::max()-correction)||
           (correction<0&&first<std::numeric_limits<std::int64_t>::min()-correction))return {};
        return view(first+correction,compatibility.full_count);
    }
    double timing_uncertainty_at(std::uint64_t nominal_tick) const noexcept {
        if(!timing_interval)return std::numeric_limits<double>::infinity();
        try {
            const auto predicted=detail::fsk_timing_predict(*timing_interval,nominal_tick,compatibility.clock_ppm);
            if(!predicted.qualified)return std::numeric_limits<double>::infinity();
            const auto point=static_cast<long double>(nominal_tick)+origin;
            const auto bound=std::max(std::abs(point-predicted.interval.lo),std::abs(predicted.interval.hi-point))/profile.sample_rate;
            auto result=static_cast<double>(bound);
            if(static_cast<long double>(result)<bound)result=std::nextafter(result,std::numeric_limits<double>::infinity());
            return result;
        }catch(...) {return std::numeric_limits<double>::infinity();}
    }
    double timing_uncertainty(std::int64_t input_tick) const noexcept {
        const auto nominal=static_cast<long double>(input_tick)-origin;
        if(nominal<0||nominal>std::numeric_limits<std::uint64_t>::max())return std::numeric_limits<double>::infinity();
        return timing_uncertainty_at(static_cast<std::uint64_t>(nominal));
    }
    bool timing_supported(std::int64_t input_tick) const noexcept {
        return timing_reference_qualified&&!timing_conflict&&
            timing_uncertainty(input_tick)<=compatibility.timing_error_seconds;
    }
    void publish_timing_diagnostic(bool qualified) noexcept {
        if(!qualified) {++quiet_diagnostics.timing_unqualified_publications;return;}
        if(!timing_interval)return;
        const auto& current=*timing_interval;
        const auto lower=current.lo-current.reference_tick,upper=current.hi-current.reference_tick;
        const auto width=current.hi-current.lo;
        const bool first=quiet_diagnostics.timing_qualified_publications++==0;
        const auto publication=quiet_diagnostics.timing_qualified_publications+
            quiet_diagnostics.timing_unqualified_publications;
        if(first||lower>quiet_diagnostics.timing_relative_lower_max) {
            quiet_diagnostics.timing_relative_lower_max=lower;
            quiet_diagnostics.timing_lower_extremum_publication=publication;
            quiet_diagnostics.timing_lower_extremum_reference_tick=current.reference_tick;
            quiet_diagnostics.timing_lower_extremum_observed_tick=received;
        }
        if(first||upper<quiet_diagnostics.timing_relative_upper_min) {
            quiet_diagnostics.timing_relative_upper_min=upper;
            quiet_diagnostics.timing_upper_extremum_publication=publication;
            quiet_diagnostics.timing_upper_extremum_reference_tick=current.reference_tick;
            quiet_diagnostics.timing_upper_extremum_observed_tick=received;
        }
        if(first)quiet_diagnostics.timing_width_min=quiet_diagnostics.timing_width_max=width;
        else {
            quiet_diagnostics.timing_width_min=std::min(quiet_diagnostics.timing_width_min,width);
            quiet_diagnostics.timing_width_max=std::max(quiet_diagnostics.timing_width_max,width);
        }
    }
    bool update_timing_interval(const detail::FskTimingInterval& measured) {
        detail::FskTimingInterval next=measured;
        bool information=!timing_reference_qualified||timing_conflict;
        if(timing_interval&&(timing_reference_qualified||timing_conflict)) {
            const auto previous=detail::fsk_timing_predict(*timing_interval,measured.reference_tick,compatibility.clock_ppm);
            if(!previous.qualified)return false;
            const auto common=detail::fsk_timing_intersect(previous.interval,measured);
            if(!common.qualified) {
                // Conflicting observations never invent a new precise epoch.
                // Preserve both possibilities for a later public word, while
                // the current DATA and physical-null decisions are unsupported.
                timing_interval=detail::FskTimingInterval{std::min(previous.interval.lo,measured.lo),
                    std::max(previous.interval.hi,measured.hi),measured.reference_tick};
                timing_conflict=true;timing_reference_qualified=false;
                ++quiet_diagnostics.timing_conflicts;publish_timing_diagnostic(false);reset_noise_epoch();return false;
            }
            next=common.interval;
            information=information||next.lo>previous.interval.lo||next.hi<previous.interval.hi;
        }
        const auto midpoint=next.lo+(next.hi-next.lo)/2;
        const auto old_point=static_cast<long double>(next.reference_tick)+origin;
        auto point=std::clamp(old_point,next.lo,next.hi);
        const auto old_radius=std::max(point-next.lo,next.hi-point)/profile.sample_rate;
        const auto minimum_radius=(next.hi-next.lo)/(2*profile.sample_rate);
        // Use a new physical constraint to center the full admitted interval.
        // Preserve the point during prediction alone so silence can accrue
        // without a gratuitous change of observation coordinates.
        if((information&&!episode)||(old_radius>compatibility.timing_error_seconds&&minimum_radius<=compatibility.timing_error_seconds))
            point=midpoint;
        const auto epoch=std::round(point-static_cast<long double>(next.reference_tick));
        if(!std::isfinite(epoch)||epoch<std::numeric_limits<std::int64_t>::min()||
           epoch>std::numeric_limits<std::int64_t>::max())return false;
        const auto previous_origin=origin;
        timing_interval=next;origin=static_cast<std::int64_t>(epoch);
        timing_conflict=false;timing_reference_qualified=true;
        ++quiet_diagnostics.timing_updates;
        publish_timing_diagnostic(true);
        // A narrower interval with unchanged coordinates preserves already
        // scored quiet. A moved epoch invalidates the current episode.
        if(origin!=previous_origin)interrupt_quiet();
        return true;
    }
    std::optional<TimingRawBlock> pin_timing_raw_block(std::uint64_t first,std::uint64_t past) {
        const auto stride=32ULL*profile.sample_rate,count=33ULL*profile.sample_rate;
        if(past<first)return {};
        TimingRawBlock block{first/stride*stride,count};
        if(first<block.first||past-block.first>block.count)return {};
        if(std::find(timing_seen_blocks.begin(),timing_seen_blocks.end(),block.first)==timing_seen_blocks.end()) {
            const auto empty=std::find(timing_seen_blocks.begin(),timing_seen_blocks.end(),std::numeric_limits<std::uint64_t>::max());
            if(empty!=timing_seen_blocks.end())*empty=block.first;
            else *std::min_element(timing_seen_blocks.begin(),timing_seen_blocks.end())=block.first;
            ++quiet_diagnostics.timing_reference_blocks;
        }
        quiet_diagnostics.timing_raw_block_first=block.first;
        quiet_diagnostics.timing_raw_block_count=block.count;
        return block;
    }
    bool measure_off_timing(std::size_t first_symbol,std::size_t retained_temporary=0) {
        ++quiet_diagnostics.timing_off_measurements;
        if(!timing_interval)return false;
        const auto reference=symbol_tick(profile.sample_rate,first_symbol);
        const auto duration=symbol_tick(profile.sample_rate,first_symbol+group_off_symbols)-reference;
        const auto prediction=detail::fsk_timing_predict(*timing_interval,reference,compatibility.clock_ppm);
        if(!prediction.qualified)return false;
        const auto low=std::floor(prediction.interval.lo),high=std::ceil(prediction.interval.hi);
        if(low<0||high<low||high>std::numeric_limits<std::int64_t>::max()||
           high-low>2*compatibility.full_count)return false;
        // OFF support is physical, independent of the DATA timing reserve.
        // The canonical ramps are INSIDE adjacent ON symbols. Local clock
        // exposure across this gap is charged without assuming a fixed rate.
        const auto support=static_cast<long double>(profile.sample_rate)*compatibility.input_support_seconds+
            duration*static_cast<long double>(compatibility.clock_ppm)*1.e-6L;
        const auto delayed_support=support+profile.sample_rate*compatibility.delay_ms*.001L;
        if(!std::isfinite(delayed_support)||support<0||delayed_support>std::numeric_limits<std::int64_t>::max()-1)
            return false;
        const auto leading=static_cast<std::uint64_t>(std::ceil(delayed_support))+compatibility.transmit_boundary_samples+1;
        const auto trailing=static_cast<std::uint64_t>(std::ceil(support))+compatibility.transmit_boundary_samples+1;
        const auto span_first=low+leading,span_past=high+duration-trailing;
        const auto calibration_first=high+leading,calibration_past=low+duration-trailing;
        if(span_first<0||span_past<=span_first||calibration_past<=calibration_first||
           span_past-span_first>profile.sample_rate||span_past>std::numeric_limits<std::int64_t>::max())return false;
        const auto first=static_cast<std::uint64_t>(span_first),past=static_cast<std::uint64_t>(span_past);
        const auto raw=view(static_cast<std::int64_t>(first),static_cast<std::size_t>(past-first));
        if(!raw)return false;
        const auto block=pin_timing_raw_block(first,past);if(!block)return false;
        const auto block_first=block->first,block_count=block->count;
        detail::FskEnergyPrefix prefix;
        measure_workspace(retained_temporary+sizeof(prefix)+2*(raw->size()+1)*sizeof(long double));
        if(!prefix.prepare(*raw,first,stop))return false;
        const auto calibration=prefix.energy(static_cast<std::uint64_t>(calibration_first),
            static_cast<std::uint64_t>(calibration_past));
        if(!calibration)return false;
        const auto scale=detail::fsk_timing_simultaneous_white_scale(calibration->upper,
            static_cast<std::uint64_t>(calibration_past-calibration_first),block_count);
        if(!scale.qualified){++quiet_diagnostics.timing_scale_rejections;return false;}
        const std::array<std::uint64_t,4> tone_edges{
            (profile.sample_rate+499)/500,(profile.sample_rate+249)/250,
            (profile.sample_rate+124)/125,(profile.sample_rate+62)/63};
        constexpr auto energy_alpha=.0025L;
        // Count every tone, prescribed length and start in the fixed block.
        // Both ends of candidate gaps draw from that same family.
        const auto tone_limit=detail::fsk_timing_white_quadrature_upper(scale.sigma2_upper,
            block_count*tone_edges.size()*profile.fsk_tones,energy_alpha/2);
        if(!tone_limit)return false;
        measure_workspace(retained_temporary+prefix.workspace_bytes()+sizeof(OffToneWitness)+
            profile.fsk_tones*(raw->size()+1)*sizeof(OffToneWitness::Z));
        const OffToneWitness tone(*raw,first,block_first,profile.sample_rate,schedule,profile.fsk_tones,stop);
        if(stop.stop_requested())return false;
        // The projected threshold assumes a white Gaussian reference.
        // In the common OFF interior, test disjoint tiles for concentration
        // at the same tones. A failure only disables projected contractions;
        // passing this check is not a whiteness certificate.
        const auto tile_count=(calibration_past-calibration_first)/tone_edges.front();
        const auto color_limit=detail::fsk_timing_simultaneous_white_energy_upper(
            scale.sigma2_upper,2*tile_count,block_count);
        long double color_energy=0;
        for(std::uint64_t tile=0;tile<tile_count;++tile) {
            const auto a=static_cast<std::uint64_t>(calibration_first)+tile*tone_edges.front();
            color_energy+=tone.energy_lower(a,a+tone_edges.front(),tile%profile.fsk_tones);
        }
        const bool use_tone=color_limit.qualified&&color_energy<=color_limit.energy_upper;
        struct Limit {std::uint64_t count;detail::FskTimingWhiteEnergyUpper receipt;};
        std::array<Limit,16> limits{};std::size_t limit_count=0;
        const auto threshold=[&](std::uint64_t count)->std::optional<long double> {
            for(std::size_t i=0;i<limit_count;++i)if(limits[i].count==count)return limits[i].receipt.energy_upper;
            if(limit_count==limits.size())return {};
            auto bound=detail::fsk_timing_simultaneous_white_energy_upper(scale.sigma2_upper,count,block_count,energy_alpha/2);
            if(!bound.qualified)return {};
            const auto value=bound.energy_upper;limits[limit_count++]={count,std::move(bound)};return value;
        };
        std::size_t survivors=0,rejected=0;
        long double survivor_lo=std::numeric_limits<long double>::infinity();
        long double survivor_hi=-std::numeric_limits<long double>::infinity();
        const std::array<std::uint64_t,2> edges{
            static_cast<std::uint64_t>(std::ceil(profile.sample_rate*.010L)),
            static_cast<std::uint64_t>(std::ceil(profile.sample_rate*.040L))};
        const auto begin=static_cast<std::int64_t>(low),end=static_cast<std::int64_t>(high);
        for(auto candidate=begin;;++candidate) {
            if((candidate-begin)%256==0&&stop.stop_requested())return false;
            const auto cell_lo=std::max(prediction.interval.lo,static_cast<long double>(candidate)-.5L);
            const auto cell_hi=std::min(prediction.interval.hi,static_cast<long double>(candidate)+.5L);
            if(cell_lo<=cell_hi) {
                const auto core_first=std::ceil(cell_hi+leading),core_past=std::floor(cell_lo+duration-trailing);
                if(core_first<0||core_past<=core_first||core_past>std::numeric_limits<std::uint64_t>::max())return false;
                const auto a=static_cast<std::uint64_t>(core_first),b=static_cast<std::uint64_t>(core_past);
                const auto excess=[&](std::uint64_t x,std::uint64_t y)->std::optional<bool> {
                    const auto energy=prefix.energy(x,y);const auto bound=threshold(y-x);
                    if(!energy||!bound)return {};
                    return energy->lower>*bound;
                };
                bool reject=false;
                for(const auto length:edges) {
                    const auto count=std::min(length,b-a);
                    const auto left=excess(a,a+count),right=excess(b-count,b);
                    if(!left||!right)return false;
                    reject=reject||*left||*right;
                }
                const auto whole=excess(a,b);if(!whole)return false;reject=reject||*whole;
                for(const auto length:tone_edges)if(use_tone&&!reject&&length<=b-a)
                    reject=tone.excess(a,a+length,*tone_limit)||tone.excess(b-length,b,*tone_limit);
                if(reject)++rejected;
                else {++survivors;survivor_lo=std::min(survivor_lo,cell_lo);survivor_hi=std::max(survivor_hi,cell_hi);}
            }
            if(candidate==end)break;
        }
        measure_workspace(retained_temporary+prefix.workspace_bytes()+tone.workspace_bytes()+sizeof(limits));
        quiet_diagnostics.timing_off_guard_samples=leading;
        quiet_diagnostics.timing_off_survivors=survivors;quiet_diagnostics.timing_off_rejected=rejected;
        quiet_diagnostics.timing_off_sigma2_upper=scale.sigma2_upper;
        quiet_diagnostics.timing_off_block_first=block_first;
        quiet_diagnostics.timing_off_block_count=block_count;
        if(!survivors) {
            timing_interval=prediction.interval;timing_conflict=true;timing_reference_qualified=false;
            ++quiet_diagnostics.timing_conflicts;publish_timing_diagnostic(false);reset_noise_epoch();return false;
        }
        const auto group_past_symbol=first_symbol+schedule.group_symbols(group);
        const bool previously_usable=timing_supported(tick(group_past_symbol));
        if(!update_timing_interval({survivor_lo,survivor_hi,reference}))return false;
        if(!previously_usable&&timing_supported(tick(group_past_symbol))) {
            // Current-gap timing selection must not create a quiet reference.
            // Its conservative variance bound may seed positive detection;
            // physical quiet waits for later, a-priori-aligned OFF cores.
            const auto variance=static_cast<double>(scale.sigma2_upper);
            if(std::isfinite(variance)&&variance>=0) {
                noise_power=variance;noise_observations=1;
                std::fill(noise_energy.begin(),noise_energy.end(),variance*bank->rank());
            }
        }
        return true;
    }
    bool try_acoustic_echo_geometry(std::size_t first_symbol,std::size_t past_symbol,
        const detail::FskTimingInterval& prior,const EchoGeometry& alternate,std::size_t retained_temporary) {
        const auto& candidate=alternate.presence;
        const auto reference=symbol_tick(profile.sample_rate,first_symbol);
        const auto predicted=detail::fsk_timing_predict(prior,reference,compatibility.clock_ppm);
        if(!predicted.qualified)return false;

        // Start from the uncontracted incoming timing bound for this group.
        // A newly visible late arrival can invalidate a narrower survey's
        // apparent epoch. Include its possible displacement in both
        // directions and measure the full causal OFF support again.
        if(candidate.projection_rank!=compatibility.projection_rank||
           candidate.bins_per_tone!=compatibility.bins_per_tone||
           candidate.full_count!=compatibility.full_count||
           candidate.common_frequency_hz!=compatibility.common_frequency_hz)return false;
        ++quiet_diagnostics.acoustic_echo_recovery_attempts;
        const auto nominal_diagnostics=quiet_diagnostics;
        const auto nominal_origin=origin;
        const auto nominal_interval=timing_interval;
        const auto nominal_qualified=timing_reference_qualified;
        const auto nominal_conflict=timing_conflict;
        auto nominal_geometry=std::move(compatibility);
        compatibility=candidate;
        const auto extra=std::ceil(candidate.delay_ms*.001L*profile.sample_rate);
        // A provisional startup observation can be a delayed arrival. The
        // earliest arrival can then precede it, up to the causal delay.
        const bool provisional_start=first_symbol==Schedule::preamble_symbols()&&!nominal_qualified;
        timing_interval=detail::FskTimingInterval{std::max(0.L,predicted.interval.lo-extra),
            predicted.interval.hi+(provisional_start?0:extra),reference};
        timing_reference_qualified=false;
        timing_conflict=false;
        const auto restore_nominal=[&] {
            compatibility=std::move(nominal_geometry);
            origin=nominal_origin;
            timing_interval=nominal_interval;
            timing_reference_qualified=nominal_qualified;
            timing_conflict=nominal_conflict;
            quiet_diagnostics=nominal_diagnostics;
            reset_noise_epoch();
        };
        if(!measure_off_timing(first_symbol,retained_temporary)||!timing_supported(tick(past_symbol))||
           !view(tick(first_symbol),compatibility.full_count)) {
            restore_nominal();return false;
        }
        const auto recovered=detail::fsk_timing_predict(*timing_interval,reference,compatibility.clock_ppm);
        if(!recovered.qualified||std::max(0.L,std::floor(recovered.interval.lo)-
           compatibility.transmit_boundary_samples-1)<input_first||
           !acoustic_recovery_word(first_symbol,*timing_interval,candidate,true)) {
            restore_nominal();return false;
        }
        try {
            auto recovered_bank=std::make_unique<FskProjectionBank>(profile,compatibility,frequency);
            auto data_candidate=alternate.data?std::make_unique<FskProjectionBank>(profile,*alternate.data,frequency):nullptr;
            const auto retained=retained_temporary+recovered_bank->workspace_bytes()+
                (data_candidate?data_candidate->workspace_bytes():0);
            measure_workspace(retained);
            const auto raw_count=alternate.resolve_short_projections?compatibility.full_count/4:compatibility.core_count;
            if(alternate.resolve_short_projections&&(compatibility.core_first<raw_count||
               compatibility.core_first+raw_count>compatibility.full_count)) {
                restore_nominal();return false;
            }
            if(!prepare_quiet_threshold(*recovered_bank,retained,false,raw_count)) {
                restore_nominal();return false;
            }
            bank=std::move(recovered_bank);
            echo_data_bank=std::move(data_candidate);
            echo_data_geometry=alternate.data;
            resolve_short_projections=alternate.resolve_short_projections;
            clock_quiet_projection=false;
        }catch(const Error&) {restore_nominal();return false;}
        quiet_diagnostics.acoustic_echo_recovery_ms=candidate.delay_ms;
        interrupt_quiet();
        return true;
    }
    bool recover_acoustic_echo(std::size_t first_symbol,std::size_t past_symbol,
                               detail::FskTimingInterval prior,std::size_t retained_temporary) {
        // An OFF conflict calls for a new physical measurement. Require a
        // current positive public word before trying wider support. Silence
        // and unresolved words cannot enable either retry.
        for(std::size_t i=0;i<echo_candidates.size();++i) {
            auto& alternate=echo_candidates[i];
            if(!alternate||alternate->last_trial==first_symbol)continue;
            alternate->last_trial=first_symbol;
            if(!acoustic_recovery_word(first_symbol,prior,alternate->presence))continue;
            if(!try_acoustic_echo_geometry(first_symbol,past_symbol,prior,*alternate,retained_temporary))continue;
            for(std::size_t used=0;used<=i;++used)echo_candidates[used].reset();
            return true;
        }
        return false;
    }
    struct NoiseView {std::span<const double> energies;double power,reference;};
    double noise_for(unsigned tone,const NoiseView& noise) const {
        const auto rank=double(compatibility.projection_rank);
        return std::max({noise.energies[tone],rank*noise.power*.25,noise.reference*1.e-12,
            std::numeric_limits<double>::min()});
    }
    void mark_present(std::uint64_t end) {
        // Forward quiet eligibility uses the same complete physical support
        // as the certified cores, including native input-converter tails.
        const auto guard=static_cast<std::uint64_t>(compatibility.guard_samples);
        if(end>std::numeric_limits<std::uint64_t>::max()-guard)throw Error("Fast FSK quiet guard overflow");
        quiet_eligible=std::max(quiet_eligible.value_or(0),end+guard);
        quiet.interrupt();episode.reset();
    }
    struct Pattern {
        bool available=false,present=false;
        double strength=0.,signal_energy=0.,wanted=0.,winner=0.,background=0.,raw_energy=0.;
        std::size_t projected_windows=0,resolved_tones=0;
        std::uint64_t projection_sample_products=0;
    };
    static bool strong_acoustic_word(const Pattern& word) noexcept {
        return word.present&&word.resolved_tones>=6&&word.wanted>8*word.background&&word.wanted>.8*word.winner;
    }
    bool acoustic_recovery_word(std::size_t first_symbol,const detail::FskTimingInterval& prior,
                                const FskCompatibility& candidate,bool confirm_origin=false) {
        const auto sync_first=first_symbol+group_off_symbols;
        const auto first=symbol_tick(profile.sample_rate,first_symbol);
        const auto last=symbol_tick(profile.sample_rate,sync_first);
        const auto start=detail::fsk_timing_predict(prior,first,compatibility.clock_ppm);
        const auto end=detail::fsk_timing_predict(prior,last,compatibility.clock_ppm);
        if(!start.qualified||!end.qualified)return false;
        const auto delay=std::ceil(candidate.delay_ms*.001L*profile.sample_rate);
        const auto earlier=confirm_origin?0:delay;
        const bool provisional_start=first_symbol==Schedule::preamble_symbols()&&!timing_reference_qualified;
        const auto later=provisional_start?0:earlier;
        const auto support=std::ceil(candidate.input_support_seconds*profile.sample_rate)+
            candidate.transmit_boundary_samples+1;
        const auto earliest=std::ceil(start.interval.hi+delay+later+support);
        const auto latest=std::floor(end.interval.lo-earlier-support);
        const auto count=symbol_samples_floor(profile.sample_rate);
        if(earliest<0||latest-earliest<count||latest>std::numeric_limits<std::int64_t>::max())return false;

        // Form this nomination reference in the common interior of the
        // candidate OFF gap. Neither edge disagrees merely because the old
        // origin let delayed energy or the next public word leak into it.
        const auto cores=std::min<std::uint64_t>(2,static_cast<std::uint64_t>(latest-earliest)/count);
        const auto offset=static_cast<std::int64_t>(std::floor(earliest+(latest-earliest-cores*count)/2));
        std::array<double,4> reference{};
        double raw_power=0;
        const auto& projection=timing_bank->select(count,public_position(first_symbol));
        for(std::uint64_t core=0;core<cores;++core) {
            const auto raw=view(offset+static_cast<std::int64_t>(core*count),count);if(!raw)return false;
            const auto projected=projection.score(*raw,stop);if(!projected)return false;
            raw_power+=mean_power(*raw)/double(cores);
            for(unsigned tone=0;tone<profile.fsk_tones;++tone)reference[tone]+=(*projected)[tone]/double(cores);
        }
        for(auto& value:reference)value=std::max(value,raw_power*candidate.projection_rank);

        const auto midpoint=symbol_tick(profile.sample_rate,sync_first+sync_on_symbols/2);
        const auto timing=detail::fsk_timing_predict(prior,midpoint,compatibility.clock_ppm);
        if(!timing.qualified)return false;
        const auto lower=timing.interval.lo-midpoint-earlier,upper=timing.interval.hi-midpoint+later;
        if(upper-lower>2*candidate.full_count||lower<std::numeric_limits<std::int64_t>::min()||
           upper>std::numeric_limits<std::int64_t>::max())return false;
        const auto strong_at=[&](std::int64_t center) {
            return strong_acoustic_word(pattern(*timing_bank,center,sync_first,sync_pattern,true,true,
                std::span(reference).first(profile.fsk_tones)));
        };
        if(confirm_origin)return strong_at(origin);
        // These fixed positive probes only nominate a physical OFF fit.
        // Neither the best probe nor failure to find one authorizes absence.
        if(origin>=lower&&origin<=upper&&strong_at(origin))return true;
        constexpr unsigned probes=7;
        for(unsigned i=0;i<probes&&!stop.stop_requested();++i) {
            const auto center=std::llround(std::lerp(lower,upper,i/static_cast<long double>(probes-1)));
            if(center!=origin&&strong_at(center))return true;
        }
        return false;
    }
    std::size_t public_symbol_samples(std::size_t symbol) const {
        return static_cast<std::size_t>(symbol_tick(profile.sample_rate,symbol+1)-symbol_tick(profile.sample_rate,symbol));
    }
    Schedule::Position public_position(std::size_t symbol) const {
        if(symbol<Schedule::preamble_symbols())return schedule.preamble_position(symbol);
        const auto relative=symbol-Schedule::preamble_symbols();
        return schedule.position(relative/schedule.interval_symbols(),relative%schedule.interval_symbols());
    }
    Pattern pattern(const TimingPlan& candidate,std::int64_t candidate_origin,
                    std::size_t first_symbol,std::span<const std::uint8_t> word,bool parallel=false,
                    bool report_resolved_tones=false,std::span<const double> fixed_reference={}) const {
        Pattern result;double wanted=0.,background=0.,winner=0.,raw_energy=0.;
        std::vector<double> reference(profile.fsk_tones);
        unsigned reference_count=0;
        if(!fixed_reference.empty()) {
            std::ranges::copy(fixed_reference,reference.begin());reference_count=1;
        } else if(parallel&&noise_observations) {
            // Positive evidence may use the prior OFF estimate. No ON
            // samples update that noise reference or a quiet certificate.
            reference=noise_energy;reference_count=1;
        } else {
          const auto off_count=parallel?group_off_symbols:leading_off_symbols;
          const auto off_first=parallel?first_symbol-off_count:0;
          for(std::size_t off=0;off<off_count;++off) {
            const auto index=off_first+off;
            const auto start=candidate_origin+static_cast<std::int64_t>(symbol_tick(profile.sample_rate,index));
            const auto count=public_symbol_samples(index);
            const auto raw=view(start,count);if(!raw)return result;
            const auto energies=candidate.select(count,public_position(index)).score(*raw,stop);if(!energies)return result;
            ++result.projected_windows;
            result.projection_sample_products+=std::uint64_t(count)*profile.fsk_tones*compatibility.bins_per_tone;
            for(unsigned tone=0;tone<profile.fsk_tones;++tone)reference[tone]+=(*energies)[tone];
            ++reference_count;
          }
        }
        if(!reference_count)return result;
        for(auto& value:reference)value/=reference_count;
        for(std::size_t k=0;k<word.size();++k) {
            const auto relative=symbol_tick(profile.sample_rate,first_symbol+k);
            if(relative>std::uint64_t(std::numeric_limits<std::int64_t>::max()))return result;
            const auto count=public_symbol_samples(first_symbol+k);
            const auto raw=view(candidate_origin+static_cast<std::int64_t>(relative),count);
            if(!raw)return result;
            const auto tone=static_cast<unsigned>(word[k])*profile.fsk_tones/256;
            const auto& shaped=candidate.select(count,public_position(first_symbol+k));
            const auto energies=shaped.score(*raw,stop,parallel?workers.get():nullptr);if(!energies)return result;
            ++result.projected_windows;
            result.projection_sample_products+=std::uint64_t(count)*profile.fsk_tones*compatibility.bins_per_tone;
            wanted+=(*energies)[tone];winner+=*std::max_element(energies->begin(),energies->end());
            if(report_resolved_tones) {
                double other=0.;
                for(unsigned alternate=0;alternate<profile.fsk_tones;++alternate)
                    if(alternate!=tone)other=std::max(other,(*energies)[alternate]);
                result.resolved_tones+=(*energies)[tone]>std::max(1.1*other,3*reference[tone]);
            }
            raw_energy+=mean_power(*raw)*raw->size();
            background+=reference[tone];
        }
        result.available=true;result.signal_energy=wanted/word.size();result.wanted=wanted;result.winner=winner;
        result.background=background;result.raw_energy=raw_energy;
        const auto contrast=winner>0.?wanted/winner:0.;
        // The canonical ON/OFF envelopes are part of this full real timing
        // model, including asymmetric quadrature cross terms. Its continuous
        // known/raw rank is never a minimum-SNR acquisition gate.
        result.strength=raw_energy>0.?wanted/raw_energy:0.;
        result.present=wanted>3.*background&&contrast>.65;
        return result;
    }
    struct CertifiedPattern {
        Pattern central;
        long double score_lower=0,score_upper=0;
        bool qualified=false,ambiguous=false;
    };
    CertifiedPattern acquisition_pattern(const detail::FskAcquisitionPrefixResult& values,
        std::size_t pair_query,std::size_t reference_query,std::size_t reference_slots,std::size_t word_query,
        std::span<const std::uint8_t> word) const {
        using R=long double;
        struct Bounds {R low=0,high=0;};
        const auto down=[](R x){return std::nextafter(x,-std::numeric_limits<R>::infinity());};
        const auto up=[](R x){return std::nextafter(x,std::numeric_limits<R>::infinity());};
        const auto add=[&](Bounds a,Bounds b){return Bounds{std::max(R(0),down(a.low+b.low)),up(a.high+b.high)};};
        const auto energy=[&](std::size_t query,unsigned tone) {
            const auto at=query*profile.fsk_tones+tone;
            const R x=values.energies[at],e=values.absolute_energy_errors[at];
            return Bounds{std::max(R(0),down(x-e)),up(x+e)};
        };
        std::array<double,256> reference{};
        std::array<Bounds,256> reference_bounds{};
        for(unsigned tone=0;tone<profile.fsk_tones;++tone) {
            // Each half is a complete local OFF reference. If the binary
            // epoch is two slots early, its second half can be genuinely
            // quiet while the first half overlaps the training word.
            for(std::size_t first=0;first<reference_slots;first+=leading_off_symbols) {
                double sum=0.;Bounds total;
                for(std::size_t off=0;off<leading_off_symbols;++off) {
                    const auto query=pair_query+reference_query+first+off;
                    sum+=values.energies[query*profile.fsk_tones+tone];
                    total=add(total,energy(query,tone));
                }
                reference[tone]=std::max(reference[tone],sum/leading_off_symbols);
                reference_bounds[tone].low=std::max(reference_bounds[tone].low,
                    down(total.low/leading_off_symbols));
                reference_bounds[tone].high=std::max(reference_bounds[tone].high,
                    up(total.high/leading_off_symbols));
            }
        }
        CertifiedPattern result;Bounds wanted,background,winner,raw;
        std::array<unsigned,4> observed_tones{};
        std::size_t resolved_symbols=0;
        auto& central=result.central;
        for(std::size_t k=0;k<word.size();++k) {
            const auto query=pair_query+word_query+k;
            const auto tone=unsigned(word[k])*profile.fsk_tones/256;
            const auto first=values.energies.begin()+static_cast<std::ptrdiff_t>(query*profile.fsk_tones);
            central.wanted+=values.energies[query*profile.fsk_tones+tone];
            central.winner+=*std::max_element(first,first+profile.fsk_tones);
            central.background+=reference[tone];central.raw_energy+=values.raw_energies[query];
            wanted=add(wanted,energy(query,tone));background=add(background,reference_bounds[tone]);
            Bounds maximum;
            R other=0.;
            for(unsigned t=0;t<profile.fsk_tones;++t) {
                const auto e=energy(query,t);maximum.low=std::max(maximum.low,e.low);maximum.high=std::max(maximum.high,e.high);
                if(t!=tone)other=std::max(other,e.high);
            }
            const auto resolved=energy(query,tone).low;
            if(resolved>up(1.125L*other)&&resolved>up(4.L*reference_bounds[tone].high)) {
                ++observed_tones[tone];
                ++resolved_symbols;
            }
            winner=add(winner,maximum);
            const R x=values.raw_energies[query],e=values.raw_energy_errors[query];
            raw=add(raw,{std::max(R(0),down(x-e)),up(x+e)});
        }
        central.available=true;central.signal_energy=central.wanted/word.size();
        central.strength=central.raw_energy>0?central.wanted/central.raw_energy:0.;
        central.present=central.wanted>3.*central.background&&central.winner>0&&central.wanted/central.winner>.65;
        // The literal gates retain their statistical meaning. Qualification
        // additionally certifies them against finite numerical error; this is
        // not a new noise/SNR cutoff or an ideal ON signal-model assumption.
        // A strong continuous carrier between two bins can match both
        // in the aggregate. Initial lock needs individually resolved
        // occurrences of two different tones in their public positions.
        const bool tone_changes=word_query!=leading_off_symbols||
            std::count_if(observed_tones.begin(),observed_tones.end(),[](unsigned count){return count>=2;})>=2;
        // A shifted word may match most of the energy while skipping entire
        // positions. At least three quarters of each public word must carry
        // individually resolved evidence at its own candidate position.
        central.present=central.present&&tone_changes&&4*resolved_symbols>=3*word.size();
        result.qualified=central.present&&wanted.low>up(3*background.high)&&
            wanted.low>up(static_cast<R>(.65)*winner.high);
        result.ambiguous=central.present&&!result.qualified;
        result.score_lower=raw.high>0?std::max(R(0),down(wanted.low/raw.high)):0;
        result.score_upper=raw.low>0?up(wanted.high/raw.low):std::numeric_limits<R>::infinity();
        return result;
    }
    void spectral_proposals() {
        const auto hop_tick=[&] {return (fft_hop/spectrum_hops_per_second)*profile.sample_rate+
            (fft_hop%spectrum_hops_per_second*profile.sample_rate+spectrum_hops_per_second-1)/spectrum_hops_per_second;};
        while(!stop.stop_requested()) {
            const auto first=hop_tick();
            const auto raw=view(static_cast<std::int64_t>(first),compatibility.full_count);
            if(!raw)break;
            const auto values=spectrum.analyze(*raw,spectrum_scratch,stop);if(!values)return;
            std::copy_n(values->begin()+first_noise_bin,noise_bins.size(),noise_bins.begin());
            const auto middle=noise_bins.begin()+noise_bins.size()/2;
            std::nth_element(noise_bins.begin(),middle,noise_bins.end());
            const auto noise=std::max(*middle/std::log(2.),std::numeric_limits<double>::min());
            const auto raw_power=mean_power(raw->subspan(compatibility.core_first,compatibility.core_count));
            spectra.push_back({first,noise,raw_power,{values->begin()+first_bin,values->begin()+first_bin+bin_count}});
            if(spectra.size()>acquisition_spectrum_frames)spectra.pop_front();
            if(spectra.size()==acquisition_spectrum_frames) {
                const auto frame_at=[&](std::size_t symbol)->const SpectrumFrame& {
                    return spectra[symbol*spectrum_hops_per_symbol];
                };
                const auto frequency_step=spectrum.df();
                const auto extent=compatibility.common_frequency_hz;
                const auto bins=static_cast<std::size_t>(std::ceil(2*extent/frequency_step));
                for(std::size_t candidate=0;candidate<=bins;++candidate) {
                    const auto offset=bins?std::min(extent,-extent+candidate*frequency_step):0.;
                    const auto sides=static_cast<int>(compatibility.bucket_half_width);
                    const auto bucket_power=[&](const SpectrumFrame& frame,unsigned tone) {
                        const auto frequency=schedule.tone_frequency(tone)+offset;
                        double power=0.;
                        for(int side=-sides;side<=sides;++side) {
                            const auto absolute=std::llround((frequency+side*detail::fsk_bucket_bin_hz)/frequency_step);
                            if(absolute>=std::int64_t(first_bin)&&std::uint64_t(absolute-first_bin)<frame.powers.size())
                                power+=frame.powers[static_cast<std::size_t>(absolute-first_bin)];
                        }
                        return power;
                    };
                    const auto word_score=[&](std::span<const std::uint8_t> word,std::size_t on_first,bool training) {
                        std::array<double,4> off_power{};
                        for(unsigned tone=0;tone<profile.fsk_tones;++tone) {
                            off_power[tone]=.5*(bucket_power(frame_at(on_first-2),tone)+
                                bucket_power(frame_at(on_first-1),tone));
                            if(!training&&initial_sync_off_reference_count(profile.fsk_tones)>leading_off_symbols) {
                                // An early binary alias can put two true OFF
                                // slots at the end of a claimed four-slot gap.
                                // The first half must also support the gap.
                                const auto first_half=.5*(bucket_power(frame_at(on_first-group_off_symbols),tone)+
                                    bucket_power(frame_at(on_first-group_off_symbols+1),tone));
                                off_power[tone]=std::max(off_power[tone],first_half);
                            }
                        }
                        double score=0.,wanted=0.,total=0.,background=0.;
                        std::size_t represented=0;
                        std::array<unsigned,4> tone_slots{};
                        const auto coarse_contrast=profile.fsk_tones==2?.75:.60;
                        for(std::size_t k=0;k<word.size();++k) {
                            const auto& frame=frame_at(on_first+k);
                            const auto tone=unsigned(word[k])*profile.fsk_tones/256;
                            const auto power=bucket_power(frame,tone);
                            const auto ratio=power/frame.noise;
                            const auto above_noise=ratio>4.*(2*sides+1);
                            score+=ratio;represented+=above_noise;
                            wanted+=power;total+=frame.raw_power;background+=off_power[tone];
                            if(training&&above_noise) {
                                double rival=0.;
                                for(unsigned other=0;other<profile.fsk_tones;++other)
                                    if(other!=tone)rival=std::max(rival,bucket_power(frame,other));
                                if(power>=coarse_contrast*rival)++tone_slots[tone];
                            }
                        }
                        // Coarse contrast leaves room for bin offsets and fades.
                        // The fine stage still checks individually resolved slots.
                        const auto tone_changes=!training||
                            std::count_if(tone_slots.begin(),tone_slots.end(),[](unsigned count){return count>=2;})>=2;
                        const auto visible=!training||
                            (represented*4>=3*word.size()&&score>8.*word.size());
                        return tone_changes&&visible&&wanted>1.5*background&&total>0.?wanted/total:0.;
                    };
                    const auto training=word_score(preamble_pattern,leading_off_symbols,true);
                    // A held fading tone can match the coarse SNR and
                    // occasionally the contrast of one public word. Require
                    // the separately observed OFF/sync word before fine work.
                    if(training>0.&&word_score(sync_pattern,initial_sync_symbol,false)>0.) {
                        const auto start=static_cast<std::int64_t>(spectra.front().first);
                        if(proposals.size()>=maximum_pending_proposals)
                            throw Error("Fast FSK acquisition exceeds its bounded proposal workspace");
                        // The noise-normalized score only proposes a public
                        // word. Continuous known/raw energy ranks its timing
                        // peak; a noise-floor artifact must not outrank a
                        // better aligned proposal in a quiet input.
                        proposals.push_back({start,offset,training});
                    }
                }
            }
            ++fft_hop;
        }
    }
    bool verify_neighborhood(std::span<const Proposal> coarse_candidates,
        std::uint64_t& remaining_initial_work,std::size_t retained_temporary=0) {
        if(coarse_candidates.empty())return false;
        const auto extent=compatibility.common_frequency_hz;
        const auto radius=2*spectrum.df();
        constexpr int timing_steps=8;
        const auto step=double(profile.sample_rate)/fine_timing_steps_per_second;
        const auto radius_ticks=static_cast<std::int64_t>(std::llround(timing_steps*step));
        const auto leading_ticks=symbol_tick(profile.sample_rate,leading_off_symbols);
        if(leading_ticks>received||input_first>std::uint64_t(std::numeric_limits<std::int64_t>::max())||
           received-leading_ticks>std::uint64_t(std::numeric_limits<std::int64_t>::max()))return false;
        struct TimingCell {std::int64_t coarse_origin;std::vector<std::int64_t> origins;};
        struct FrequencyCell {std::size_t timing;double low,high;};
        std::vector<TimingCell> timing_cells;
        std::vector<FrequencyCell> frequency_cells;
        std::vector<double> offsets;
        for(const auto& proposal:coarse_candidates) {
            auto cell=std::find_if(timing_cells.begin(),timing_cells.end(),[&](const auto& value) {
                return value.coarse_origin==proposal.origin;
            });
            if(cell==timing_cells.end()) {
                const auto first=std::max(proposal.origin-radius_ticks,static_cast<std::int64_t>(input_first));
                const auto last=std::min(proposal.origin+radius_ticks,static_cast<std::int64_t>(received-leading_ticks));
                if(first>last)continue;
                // Preserve both endpoints when observed leading-OFF support
                // clips a cell; its ordinary half-step coverage must survive.
                TimingCell next{proposal.origin,{first,last}};
                for(int t=-timing_steps;t<=timing_steps;++t) {
                    const auto candidate=proposal.origin+static_cast<std::int64_t>(std::llround(t*step));
                    if(candidate>=first&&candidate<=last)next.origins.push_back(candidate);
                }
                std::sort(next.origins.begin(),next.origins.end());
                next.origins.erase(std::unique(next.origins.begin(),next.origins.end()),next.origins.end());
                timing_cells.push_back(std::move(next));cell=std::prev(timing_cells.end());
            }
            const auto low=std::max(-extent,proposal.frequency-radius),high=std::min(extent,proposal.frequency+radius);
            frequency_cells.push_back({static_cast<std::size_t>(cell-timing_cells.begin()),low,high});
            offsets.push_back(low);
            for(auto k=static_cast<std::int64_t>(std::ceil(low/.25));k*.25<high;++k)offsets.push_back(k*.25);
            if(high!=low)offsets.push_back(high);
        }
        std::sort(offsets.begin(),offsets.end());offsets.erase(std::unique(offsets.begin(),offsets.end()),offsets.end());
        if(offsets.empty())return false;
        std::size_t common_bytes=retained_temporary+offsets.capacity()*sizeof(double)+
            timing_cells.capacity()*sizeof(TimingCell)+frequency_cells.capacity()*sizeof(FrequencyCell);
        for(const auto& cell:timing_cells)common_bytes+=cell.origins.capacity()*sizeof(std::int64_t);
        struct Result {
            double score=0.;std::int64_t origin=0;AcquisitionTimingSample timing;
            std::size_t pattern_calls=0,projected_windows=0;
            std::uint64_t projection_sample_products=0;
            long double lower=0,upper=0;bool ambiguous=false;
        };
        Result winner;double winning_frequency=0.;
        std::unique_ptr<TimingPlan> winning_plan;
        AcquisitionTimingProgress diagnostics;
        diagnostics.coarse_candidates=coarse_candidates.size();
        diagnostics.coarse_origins=timing_cells.size();
        diagnostics.frequency_cells=frequency_cells.size();
        diagnostics.frequency_hypotheses=offsets.size();
        const auto coarse_bounds=std::minmax_element(coarse_candidates.begin(),coarse_candidates.end(),[](const auto& a,const auto& b) {
            return a.origin<b.origin;
        });
        diagnostics.coarse_first_origin=coarse_bounds.first->origin;
        diagnostics.coarse_last_origin=coarse_bounds.second->origin;
        diagnostics.union_first_origin=std::numeric_limits<std::int64_t>::max();
        diagnostics.union_last_origin=std::numeric_limits<std::int64_t>::min();
        struct FineSet {double offset=0;std::vector<std::int64_t> origins;};
        std::size_t origins_upper=0;
        for(const auto& cell:timing_cells)origins_upper=acquisition_add(origins_upper,cell.origins.size());
        auto metadata_upper=acquisition_add(common_bytes,acquisition_multiply(2*offsets.size(),sizeof(FineSet)));
        metadata_upper=acquisition_add(metadata_upper,acquisition_multiply(acquisition_multiply(
            2*offsets.size(),origins_upper),sizeof(std::int64_t)));
        // Fine metadata remains alive through post-selection. Admit it
        // BEFORE materializing every CFO's
        // origins into the already reserved shared allowance. The largest
        // two-group quiet copy and small retained control records coexist in
        // that allowance; no retrospective or ideal-word decoder is present.
        const auto symbol_upper=static_cast<std::size_t>(symbol_samples_ceil(profile.sample_rate));
        const auto quiet_copy=acquisition_multiply(acquisition_multiply(2*maximum_group_symbols,symbol_upper),sizeof(C));
        const auto serial_shared=acquisition_add(quiet_copy,1024*1024);
        if(serial_shared>acquisition_shared_reservation||
           metadata_upper>acquisition_shared_reservation-serial_shared)
            throw Error("Fast FSK public acquisition metadata exceeds its reserved geometry");
        measure_workspace(metadata_upper);
        std::vector<FineSet> fine;
        fine.reserve(offsets.size());
        for(const auto offset:offsets) {
            if(stop.stop_requested())return false;
            FineSet next;next.offset=offset;
            next.origins.reserve(origins_upper);
            const bool quarter_grid=std::floor(offset*4)==offset*4;
            for(std::size_t i=0;i<timing_cells.size();++i) {
                const bool selected=std::any_of(frequency_cells.begin(),frequency_cells.end(),[&](const auto& cell) {
                    return cell.timing==i&&(offset==cell.low||offset==cell.high||
                        (quarter_grid&&offset>cell.low&&offset<cell.high));
                });
                if(selected)next.origins.insert(next.origins.end(),timing_cells[i].origins.begin(),timing_cells[i].origins.end());
            }
            std::sort(next.origins.begin(),next.origins.end());
            next.origins.erase(std::unique(next.origins.begin(),next.origins.end()),next.origins.end());
            if(next.origins.empty())continue;
            diagnostics.evaluated_pairs+=next.origins.size();
            diagnostics.union_first_origin=std::min(diagnostics.union_first_origin,next.origins.front());
            diagnostics.union_last_origin=std::max(diagnostics.union_last_origin,next.origins.back());
            common_bytes=acquisition_add(common_bytes,next.origins.capacity()*sizeof(std::int64_t));
            fine.push_back(std::move(next));
        }
        common_bytes=acquisition_add(common_bytes,fine.capacity()*sizeof(FineSet));
        const auto tone_bins=acquisition_multiply(profile.fsk_tones,compatibility.bins_per_tone);
        diagnostics.tone_bin_pair_evaluations=acquisition_multiply(diagnostics.evaluated_pairs,tone_bins);
        detail::validate_fsk_initial_work(diagnostics.tone_bin_pair_evaluations,compatibility.sample_rate,profile.fsk_tones);
        diagnostics.initial_reference_work_units=detail::fsk_initial_reference_work_units(
            diagnostics.tone_bin_pair_evaluations,compatibility.sample_rate,profile.fsk_tones);
        // One process/acquisition burst may reject several neighborhoods.
        // They share the same service allowance; neither another neighborhood
        // nor a memory-block retry can restart that allowance.
        if(diagnostics.initial_reference_work_units>remaining_initial_work)
            throw Error("Fast FSK acquisition burst exceeds its supported initial work allowance");
        remaining_initial_work-=diagnostics.initial_reference_work_units;
        constexpr std::size_t gap_offset=leading_off_symbols+preamble_on_symbols;
        const auto sync_reference_slots=initial_sync_off_reference_count(profile.fsk_tones);
        const auto sync_offset=gap_offset+sync_reference_slots;
        const auto queries_per_pair=sync_offset+sync_on_symbols;
        std::array<std::size_t,initial_sync_symbol+sync_on_symbols> query_symbols{};
        for(std::size_t k=0;k<gap_offset;++k)query_symbols[k]=k;
        for(std::size_t k=gap_offset;k<queries_per_pair;++k)
            query_symbols[k]=k+group_off_symbols-sync_reference_slots;
        long double maximum_score_upper=-1,second_score_upper=-1;
        std::size_t maximum_upper_id=0,winner_id=0,pair_id=0;
        const auto observe_upper=[&](long double upper,std::size_t id) {
            if(upper>maximum_score_upper) {second_score_upper=maximum_score_upper;maximum_score_upper=upper;maximum_upper_id=id;}
            else second_score_upper=std::max(second_score_upper,upper);
        };
        std::size_t next_set=0;
        while(next_set<fine.size()) {
            if(stop.stop_requested())return false;
            // The block shares only exact absolute frequencies. Its size is
            // admitted against the one constructor-time host allocation; it
            // never reduces the global worker budget or candidate family.
            auto block_count=acquisition_memory_known?fine.size()-next_set:std::size_t{1};
            bool completed=false;
            while(!completed) {
                if(stop.stop_requested())return false;
                std::size_t pairs=0,maximum_results=0;
                for(std::size_t i=0;i<block_count;++i) {
                    if(stop.stop_requested())return false;
                    pairs=acquisition_add(pairs,fine[next_set+i].origins.size());
                    maximum_results=std::max(maximum_results,fine[next_set+i].origins.size());
                }
                const auto queries_count=acquisition_multiply(pairs,queries_per_pair);
                std::size_t metadata=0;
                try {metadata=detail::FskAcquisitionPrefix::metadata_bound(queries_count,profile.fsk_tones,compatibility.bins_per_tone);}
                catch(const Error&) {
                    if(block_count==1)throw;
                    block_count=std::max(std::size_t{1},block_count/2);continue;
                }
                auto caller_bytes=acquisition_add(common_bytes,acquisition_multiply(2*queries_count,sizeof(detail::FskAcquisitionWindow)));
                caller_bytes=acquisition_add(caller_bytes,acquisition_multiply(2*block_count,sizeof(std::unique_ptr<TimingPlan>)));
                caller_bytes=acquisition_add(caller_bytes,acquisition_multiply(2*maximum_results,sizeof(Result)));
                const auto extra_plans=acquisition_multiply(block_count-1,static_cast<std::size_t>(timing_plan_workspace_bound()));
                const auto minimum_extra=acquisition_add(acquisition_add(caller_bytes,extra_plans),metadata);
                if(acquisition_memory_known&&minimum_extra>acquisition_extra_budget) {
                    if(block_count==1)throw Error("Fast FSK acquisition metadata exceeds the admitted memory allocation");
                    block_count=std::max(std::size_t{1},block_count/2);continue;
                }
                std::vector<std::unique_ptr<TimingPlan>> plans;plans.reserve(block_count);
                std::vector<detail::FskAcquisitionWindow> queries;queries.reserve(queries_count);
                measure_workspace(caller_bytes+metadata+(block_count+1)*timing_plan_workspace_bound()+
                    FskTimingBank::construction_workspace_upper_bound(compatibility));
                for(std::size_t i=0;i<block_count;++i) {
                    if(stop.stop_requested())return false;
                    const auto prepare_started=std::chrono::steady_clock::now();
                    auto candidate=std::make_unique<TimingPlan>(profile,compatibility,fine[next_set+i].offset);
                    diagnostics.plan_preparation_wall_seconds+=std::chrono::duration<double>(
                        std::chrono::steady_clock::now()-prepare_started).count();
                    ++diagnostics.plan_constructions;diagnostics.bank_constructions+=candidate->variants.size();
                    for(const auto candidate_origin:fine[next_set+i].origins)
                    for(const auto symbol:std::span(query_symbols).first(queries_per_pair)) {
                        const auto count=public_symbol_samples(symbol);
                        const auto start=candidate_origin+static_cast<std::int64_t>(symbol_tick(profile.sample_rate,symbol));
                        if(start<0||!view(start,count))throw Error("Fast FSK acquisition lost a required public window");
                        queries.push_back({static_cast<std::uint64_t>(start),&candidate->select(count,public_position(symbol))});
                    }
                    plans.push_back(std::move(candidate));
                }
                if(stop.stop_requested())return false;
                detail::FskAcquisitionPrefix prefix(queries,stop);
                const auto lanes=workers?workers->worker_budget():1;
                const auto work=prefix.workspace_bound(lanes);
                if(!work.qualified)throw Error("Fast FSK acquisition prefix workspace: "+work.reason);
                const auto working_extra=acquisition_add(acquisition_add(caller_bytes,extra_plans),work.peak_bytes);
                if(acquisition_memory_known&&working_extra>acquisition_extra_budget) {
                    if(block_count==1)throw Error("Fast FSK acquisition DSP exceeds the admitted memory allocation");
                    block_count=std::max(std::size_t{1},block_count/2);continue;
                }
                const auto live_bytes=caller_bytes+(block_count+1)*timing_plan_workspace_bound()+work.peak_bytes;
                measure_workspace(live_bytes);
                const auto score_started=std::chrono::steady_clock::now();
                detail::FskAcquisitionPrefixResult values;
                try {values=prefix.measure(input,input_first,stop,workers.get());}
                catch(...) {measure_workspace(live_bytes);throw;}
                diagnostics.candidate_scoring_wall_seconds+=std::chrono::duration<double>(
                    std::chrono::steady_clock::now()-score_started).count();
                measure_workspace(live_bytes);measure_workspace(caller_bytes+(block_count+1)*timing_plan_workspace_bound()+values.workspace_bytes);
                if(!values.complete) {
                    if(stop.stop_requested())return false;
                    throw Error("Fast FSK acquisition prefix failed: "+values.reason);
                }
                const auto expected=acquisition_multiply(queries_count,profile.fsk_tones);
                if(values.energies.size()!=expected||values.absolute_energy_errors.size()!=expected||
                   values.raw_energies.size()!=queries_count||values.raw_energy_errors.size()!=queries_count)
                    throw Error("Fast FSK acquisition prefix returned incomplete public results");
                ++diagnostics.prefix_blocks;diagnostics.prefix_frequency_jobs+=work.frequency_count;
                diagnostics.prefix_unique_queries+=work.unique_queries;
                diagnostics.prefix_endpoint_max=std::max(diagnostics.prefix_endpoint_max,work.endpoint_count);
                diagnostics.prefix_sample_products+=values.frequency_sample_products;
                diagnostics.prefix_edge_products+=values.edge_sample_products;
                diagnostics.prefix_raw_products+=values.raw_sample_products;
                for(const auto error:values.absolute_energy_errors)diagnostics.maximum_energy_error=std::max(diagnostics.maximum_energy_error,error);
                std::size_t query_first=0;std::optional<std::size_t> block_winner;
                for(std::size_t i=0;i<block_count;++i) {
                    const auto& set=fine[next_set+i];std::vector<Result> results(set.origins.size());
                    const auto evaluate=[&](std::size_t index) {
                        auto& entry=results[index];entry.timing.origin=set.origins[index];
                        const auto at=query_first+index*queries_per_pair;
                        const auto train=acquisition_pattern(values,at,0,leading_off_symbols,leading_off_symbols,preamble_pattern);
                        ++entry.pattern_calls;entry.projected_windows+=leading_off_symbols+preamble_on_symbols;
                        for(std::size_t q=0;q<leading_off_symbols+preamble_on_symbols;++q)
                            entry.projection_sample_products+=std::uint64_t(queries[at+q].bank->sample_count())*
                                profile.fsk_tones*compatibility.bins_per_tone;
                        entry.timing.train_available=true;entry.timing.train_present=train.qualified;
                        entry.timing.train_strength=train.central.strength;entry.timing.train_wanted=train.central.wanted;
                        entry.timing.train_raw_energy=train.central.raw_energy;
                        if(!train.central.present)return;
                        const auto check=acquisition_pattern(values,at,gap_offset,sync_reference_slots,sync_offset,sync_pattern);
                        ++entry.pattern_calls;entry.projected_windows+=queries_per_pair-gap_offset;
                        for(std::size_t q=gap_offset;q<queries_per_pair;++q)
                            entry.projection_sample_products+=std::uint64_t(queries[at+q].bank->sample_count())*
                                profile.fsk_tones*compatibility.bins_per_tone;
                        entry.timing.check_available=true;entry.timing.check_present=check.qualified;
                        entry.timing.check_strength=check.central.strength;entry.timing.check_wanted=check.central.wanted;
                        entry.timing.check_raw_energy=check.central.raw_energy;
                        entry.ambiguous=check.central.present&&!(train.qualified&&check.qualified);
                        if(train.qualified&&check.qualified) {
                            entry.score=train.central.strength+check.central.strength;entry.origin=set.origins[index];
                            entry.lower=std::nextafter(train.score_lower+check.score_lower,-std::numeric_limits<long double>::infinity());
                            entry.upper=std::nextafter(train.score_upper+check.score_upper,std::numeric_limits<long double>::infinity());
                        }
                    };
                    bool reduced=true;
                    try {
                        if(workers)reduced=workers->for_each(results.size(),evaluate,stop);
                        else for(std::size_t j=0;j<results.size();++j)evaluate(j);
                    }catch(...) {measure_workspace(live_bytes+results.capacity()*sizeof(Result));throw;}
                    measure_workspace(live_bytes+results.capacity()*sizeof(Result));
                    if(!reduced||stop.stop_requested())return false;
                    for(std::size_t j=0;j<results.size();++j,++pair_id) {
                        const auto& result=results[j];diagnostics.pattern_calls+=result.pattern_calls;
                        diagnostics.projected_windows+=result.projected_windows;diagnostics.projection_sample_products+=result.projection_sample_products;
                        diagnostics.numerical_ambiguous_pairs+=result.ambiguous;
                        if(result.score>0)observe_upper(result.upper,pair_id);
                        if(!(result.score>winner.score))continue;
                        winner=result;winner_id=pair_id;winning_frequency=set.offset;block_winner=i;
                        diagnostics.selected_origin=winner.origin;diagnostics.selected_frequency_hz=set.offset;
                        diagnostics.evaluated_origins=set.origins.size();
                        for(std::size_t cell=0;cell<timing_cells.size();++cell) {
                            const bool selected=std::any_of(frequency_cells.begin(),frequency_cells.end(),[&](const auto& f) {
                                return f.timing==cell&&(set.offset==f.low||set.offset==f.high||
                                    (std::floor(set.offset*4)==set.offset*4&&set.offset>f.low&&set.offset<f.high));
                            });
                            if(selected&&std::binary_search(timing_cells[cell].origins.begin(),timing_cells[cell].origins.end(),winner.origin)) {
                                diagnostics.coarse_origin=timing_cells[cell].coarse_origin;break;
                            }
                        }
                        const auto count=std::min(results.size(),diagnostics.samples.size());
                        const auto first=std::min(j>count/2?j-count/2:0,results.size()-count);
                        diagnostics.count=count;diagnostics.first_origin=set.origins[first];diagnostics.last_origin=set.origins[first+count-1];
                        for(std::size_t k=0;k<count;++k)diagnostics.samples[k]=results[first+k].timing;
                    }
                    query_first+=set.origins.size()*queries_per_pair;
                }
                if(block_winner)winning_plan=std::move(plans[*block_winner]);
                diagnostics.projected_tones=std::uint64_t(diagnostics.projected_windows)*profile.fsk_tones;
                completed=true;next_set+=block_count;
            }
        }
        if(winner.score>0) {
            diagnostics.winner_score_lower=std::max(0.,std::nextafter(static_cast<double>(winner.lower),
                -std::numeric_limits<double>::infinity()));
            diagnostics.winner_score_upper=std::nextafter(static_cast<double>(winner.upper),
                std::numeric_limits<double>::infinity());
        }
        const auto competing=maximum_upper_id==winner_id?second_score_upper:maximum_score_upper;
        diagnostics.competing_score_upper=competing>0?std::nextafter(static_cast<double>(competing),
            std::numeric_limits<double>::infinity()):0.;
        diagnostics.winner_numerically_separated=winner.score>0&&winner.lower>competing;
        acquisition_diagnostics=diagnostics;
        if(!winning_plan)return false;
        const auto post_selection_started=std::chrono::steady_clock::now();
        origin=winner.origin;frequency=winning_frequency;timing_bank=std::move(winning_plan);
        bank=std::make_unique<FskProjectionBank>(profile,compatibility,frequency);
        if(compatibility.clock_tracked_data) {
            auto local_wire=wire_profile;
            if(!native_capture_input)local_wire.fsk_minimum_hardware_rate=0;
            auto presence=detail::fsk_clock_holdover_quiet(local_wire,assumptions,compatibility);
            if(!presence)throw Error("Fast FSK preflight lost its independent clock-holdover quiet projection");
            echo_data_geometry=compatibility;
            echo_data_bank=std::move(bank);
            compatibility=std::move(*presence);
            bank=std::make_unique<FskProjectionBank>(profile,compatibility,frequency);
            clock_quiet_projection=true;
        }
        const auto retained_scratch=common_bytes;
        measure_workspace(retained_scratch);
        // Preserve the independently observed leading OFF reference before
        // acquisition history is released. The first recurring sync must not
        // depend on samples that the streaming retention rule has discarded.
        std::fill(noise_energy.begin(),noise_energy.end(),0.);noise_power=0.;noise_observations=0;
        for(std::size_t off=0;off<leading_off_symbols;++off) {
            const auto raw=symbol_view(off);if(!raw)throw Error("Fast FSK acquisition lost its leading OFF support");
            const auto reference=bank->score(*raw,stop);if(!reference)return false;
            noise_power+=mean_power(raw->subspan(compatibility.core_first,compatibility.core_count));
            for(unsigned tone=0;tone<profile.fsk_tones;++tone)noise_energy[tone]+=(*reference)[tone];
            ++noise_observations;
        }
        noise_power/=noise_observations;
        for(auto& value:noise_energy)value/=noise_observations;
        // This immutable statistic belongs to the selected certified bank,
        // not to a timing/CFO proposal or to candidate quiet observations.
        state.acquired=true;state.carrier_error_hz=frequency;
        // Acquisition accuracy remains a separately qualified initial receipt.
        // Include its public observation aperture in subsequent clock exposure
        // by referencing the leading-OFF epoch, not the latest presence word.
        // An observed arrival can be any path. Include an earlier epoch
        // through the maximum differential delay before using causal guards.
        const auto path_ticks=std::ceil(compatibility.delay_ms*.001L*profile.sample_rate);
        timing_interval=detail::FskTimingInterval{std::max(0.L,diagnostics.union_first_origin-path_ticks),
            static_cast<long double>(diagnostics.union_last_origin),0};
        // Current physical OFF constraints replace this provisional search
        // envelope before it can authorize DATA or physical absence.
        timing_reference_qualified=false;
        publish_timing_diagnostic(false);
        const auto provisional=*timing_interval;
        measure_off_timing(Schedule::preamble_symbols(),retained_scratch);
        if(!timing_conflict||!recover_acoustic_echo(Schedule::preamble_symbols(),
            Schedule::preamble_symbols()+schedule.group_symbols(0),provisional,retained_scratch))
            prepare_quiet_threshold(*bank,retained_scratch,true,
                clock_quiet_projection?compatibility.full_count/4:compatibility.core_count);
        soft_reference=pattern(*timing_bank,origin,Schedule::preamble_symbols()+group_off_symbols,sync_pattern).signal_energy;
        last_verified_sync=static_cast<std::uint64_t>(tick(Schedule::preamble_symbols()+group_off_symbols+sync_on_symbols));
        mark_present(*last_verified_sync);measure_workspace();
        acquisition_diagnostics.post_selection_wall_seconds=std::chrono::duration<double>(
            std::chrono::steady_clock::now()-post_selection_started).count();
        return true;
    }
    void acquire() {
        auto remaining_initial_work=detail::fsk_initial_work_limit;
        spectral_proposals();
        while(!proposals.empty()&&!stop.stop_requested()) {
            const auto neighborhood_end=proposals.front().origin+static_cast<std::int64_t>(compatibility.full_count);
            // Observe a whole symbol of neighboring public-word proposals.
            // All their fine cells compete before any timing epoch commits;
            // a merely passing high-FFT-score cell must not hide a neighbor.
            const auto needed=neighborhood_end+static_cast<std::int64_t>(symbol_tick(profile.sample_rate,
                Schedule::preamble_symbols()+group_off_symbols+sync_on_symbols))+
                static_cast<std::int64_t>(compatibility.full_count/8);
            if(needed>static_cast<std::int64_t>(received))break;
            const auto end=std::find_if(proposals.begin(),proposals.end(),[&](const auto& candidate) {
                return candidate.origin>neighborhood_end;
            });
            std::vector<Proposal> candidates(proposals.begin(),end);
            std::stable_sort(candidates.begin(),candidates.end(),[](const auto& a,const auto& b){return a.score>b.score;});
            measure_workspace(candidates.capacity()*sizeof(Proposal));
            if(verify_neighborhood(candidates,remaining_initial_work,candidates.capacity()*sizeof(Proposal))) {
                proposals.clear();spectra.clear();return;
            }
            proposals.erase(proposals.begin(),end);
        }
    }
    void interrupt_quiet() {quiet.interrupt();episode.reset();previous_terminal_group.reset();}
    bool off_departure(const std::vector<double>& energies,double raw_power) {
        if(off_history.size()<8)return false;
        double raw=0.,reference=0.,current=0.;
        for(const auto& core:off_history) {
            raw+=core.raw_power/8;
            for(const auto value:sync_pattern)reference+=core.energies[unsigned(value)*profile.fsk_tones/256]/8;
        }
        for(const auto value:sync_pattern)current+=energies[unsigned(value)*profile.fsk_tones/256];
        quiet_diagnostics.off_raw_ratio=raw>0.?raw_power/raw:0.;
        quiet_diagnostics.off_color_ratio=reference>0.?current/reference:0.;
        const bool raw_departure=raw>0.&&(raw_power>2*raw||raw_power<.5*raw);
        const bool color_departure=reference>0.&&(current>reference_alarm.upper_ratio*reference||
            current<reference_alarm.lower_ratio*reference);
        if(raw_departure||color_departure) {
            quiet_diagnostics.off_raw_departures+=raw_departure;quiet_diagnostics.off_color_departures+=color_departure;
            quiet_diagnostics.last_departure_group=quiet_diagnostics.groups;
            quiet_diagnostics.last_departure_raw_ratio=quiet_diagnostics.off_raw_ratio;
            quiet_diagnostics.last_departure_color_ratio=quiet_diagnostics.off_color_ratio;
        }
        return raw_departure||color_departure;
    }
    void remember_off(std::vector<double> energies,double raw_power) {
        if(!std::isfinite(raw_power)||raw_power<0.||
            !std::ranges::all_of(energies,[](double x){return std::isfinite(x)&&x>=0.;}))return;
        off_history.push_back({std::move(energies),raw_power});
        if(off_history.size()>8)off_history.pop_front();
    }
    void update_noise(const OffCore& core) {
        const auto weight=noise_observations?std::min(.25,1./(noise_observations+1)):1.;
        noise_power=(1-weight)*noise_power+weight*core.raw_power;
        for(unsigned tone=0;tone<profile.fsk_tones;++tone)
            noise_energy[tone]=(1-weight)*noise_energy[tone]+weight*core.energies[tone];
        ++noise_observations;
    }
    void reset_noise_epoch() {
        interrupt_quiet();off_history.clear();
        noise_power=0.;noise_observations=0;soft_reference=0.;
        std::fill(noise_energy.begin(),noise_energy.end(),0.);
    }
    void advance_group() {
        ++group;
        if(group==schedule.groups_per_interval) {
            group=0;++interval;
        }
    }
    void quarantine_group(std::size_t first_symbol,std::size_t past_symbol) {
        const auto erased=empty_data(interval,first_symbol+group_off_symbols+sync_on_symbols,past_symbol);
        state.symbols+=erased.symbols;
        commit_data(interval,group,erased,false);
        ++quiet_diagnostics.quarantined_groups;
        quiet_diagnostics.last_quarantined_interval=interval;quiet_diagnostics.last_quarantined_group=group;
        ++quiet_diagnostics.groups;advance_group();
    }
    void erase_unavailable_group(std::size_t first_symbol,std::size_t past_symbol) {
        // Lost local history is an explicit erasure, never physical absence.
        // Preserve the timing envelope for a future supported public group.
        timing_reference_qualified=false;timing_conflict=true;publish_timing_diagnostic(false);reset_noise_epoch();
        const auto erased=empty_data(interval,first_symbol+group_off_symbols+sync_on_symbols,past_symbol);
        state.symbols+=erased.symbols;
        commit_data(interval,group,erased,false);
        ++quiet_diagnostics.erased_data_groups;++quiet_diagnostics.history_lost_groups;
        ++quiet_diagnostics.groups;advance_group();
    }
    void begin_episode(std::uint64_t first) {
        if(episode)return;
        if(off_history.size()!=8||!quiet_ratio_cutoff){++quiet_diagnostics.reference_not_ready;return;}
        QuietEpisode candidate;candidate.first=candidate.last=first;
        candidate.means.assign(profile.fsk_tones,0.);
        for(std::size_t index=0;index<off_history.size();++index) {
            const auto& core=off_history[index];
            candidate.raw_reference+=core.raw_power/8;
            const auto winner=*std::max_element(core.energies.begin(),core.energies.end());
            candidate.off_peak_tone_energy[index]=winner;
            candidate.winner_reference+=winner/8;
            for(unsigned tone=0;tone<profile.fsk_tones;++tone)candidate.means[tone]+=core.energies[tone]/8;
        }
        if(!(candidate.raw_reference>0.&&candidate.winner_reference>0.)){++quiet_diagnostics.invalid_reference;return;}
        for(const auto value:sync_pattern)candidate.matched_reference+=candidate.means[unsigned(value)*profile.fsk_tones/256];
        if(!(candidate.matched_reference>0.&&std::isfinite(candidate.matched_reference))){++quiet_diagnostics.invalid_reference;return;}
        episode=std::move(candidate);
        ++quiet_diagnostics.episodes_started;
    }
    DataObservation empty_data(std::size_t ordinal,std::uint64_t first_symbol,std::uint64_t past_symbol) const {
        DataObservation result;
        const auto local=static_cast<std::size_t>(first_symbol-Schedule::preamble_symbols()-
            schedule.total_interval_symbols(ordinal));
        result.first_bit=schedule.position(ordinal,local).index*schedule.bits_per_symbol;
        result.symbols=static_cast<std::size_t>(past_symbol-first_symbol);
        result.bit_count=std::min<std::size_t>(result.symbols*schedule.bits_per_symbol,physical_interval_bits-result.first_bit);
        return result;
    }
    std::optional<DataObservation> score_data(std::uint64_t data_first,std::uint64_t past_symbol,
        const NoiseView& noise,const FskProjectionBank& projection,std::size_t retained_temporary,
        std::int64_t displacement,bool report_symbols,long double noise_gap=0.) {
        DataObservation result;
        const auto rank=double(projection.rank());
        const auto x=std::log(profile.fsk_tones/1.e-6);
        const auto threshold=rank+2*std::sqrt(rank*x)+2*x;
        for(auto symbol=data_first;symbol<past_symbol;++symbol) {
            const auto raw=symbol_view(symbol,displacement);if(!raw)return {};
            const auto energies=projection.score(*raw,stop,workers.get());if(!energies)return {};
            const auto maximum=*std::max_element(energies->begin(),energies->end());
            result.peak_tone_energy[result.symbols++]=maximum;
            std::vector<double> metrics(profile.fsk_tones);
            unsigned selected_tone=0;double best=-std::numeric_limits<double>::infinity();
            for(unsigned tone=0;tone<profile.fsk_tones;++tone) {
                // This relative floor only bounds high-SNR arithmetic before
                // LLR saturation. It introduces no absolute signal threshold,
                // and exact all-zero observations still produce zero LLRs.
                const auto reference=std::max(noise_for(tone,noise),maximum*1.e-12);
                metrics[tone]=((*energies)[tone]-reference)/reference;
                if(metrics[tone]>best){best=metrics[tone];selected_tone=tone;}
                if((*energies)[tone]>std::max(threshold*noise.power,threshold/rank*noise_for(tone,noise))) {
                    result.present=true;result.present_end=static_cast<std::uint64_t>(tick(symbol+1)+displacement);
                }
            }
            const auto local=static_cast<std::size_t>(symbol-Schedule::preamble_symbols()-schedule.total_interval_symbols(interval));
            const auto position=schedule.position(interval,local);
            const auto bit_offset=position.index*schedule.bits_per_symbol;
            if(symbol==data_first)result.first_bit=bit_offset;
            const auto available_bits=static_cast<unsigned>(std::min<std::size_t>(schedule.bits_per_symbol,soft.size()-bit_offset));
            const auto suffix=schedule.bits_per_symbol-available_bits;
            for(unsigned bit=0;bit<available_bits;++bit) {
                double zero=-std::numeric_limits<double>::infinity(),one=zero;
                double zero_energy=0.,one_energy=0.;
                for(unsigned tone=0;tone<profile.fsk_tones;++tone) {
                    if(suffix&&(tone_to_label(tone)&((1U<<suffix)-1)))continue;
                    const bool label=(tone_to_label(tone)>>(schedule.bits_per_symbol-1-bit))&1;
                    auto& selected=label?one:zero;
                    auto& energy=label?one_energy:zero_energy;
                    selected=std::max(selected,metrics[tone]);
                    energy=std::max(energy,(*energies)[tone]);
                }
                const bool ambiguous=noise_gap>0&&
                    std::abs(std::sqrt(static_cast<long double>(one_energy))-
                             std::sqrt(static_cast<long double>(zero_energy)))<=noise_gap;
                result.bits[result.bit_count++]=ambiguous?0.F:
                    static_cast<float>(std::clamp(one-zero,-12.,12.));
            }
            if(report_symbols) {display(observer,selected_tone,profile.fsk_tones);++state.symbols;}
            measure_workspace(retained_temporary+(energies->capacity()+metrics.capacity())*sizeof(double));
        }
        return result;
    }
    Pattern guarded_sync(std::uint64_t first,std::int64_t displacement,std::span<const double> noise) {
        Pattern sync;
        for(std::size_t k=0;k<sync_on_symbols;++k) {
            const auto raw=symbol_view(first+k,displacement);if(!raw)return {};
            const auto powers=echo_data_bank->score(*raw,stop,workers.get());if(!powers)return {};
            const auto tone=unsigned(sync_pattern[k])*profile.fsk_tones/256;
            const auto wanted=(*powers)[tone];
            double other=0.;
            for(unsigned alternate=0;alternate<profile.fsk_tones;++alternate)
                if(alternate!=tone)other=std::max(other,(*powers)[alternate]);
            sync.wanted+=wanted;sync.winner+=std::max(wanted,other);
            sync.background+=noise[tone];
            sync.resolved_tones+=wanted>std::max(1.05*other,8*noise[tone]);
        }
        sync.available=true;sync.signal_energy=sync.wanted/sync_on_symbols;
        sync.present=sync.wanted>16*sync.background&&sync.wanted>.9*sync.winner;
        return sync;
    }
    std::optional<long double> short_projection_gap(std::uint64_t first,std::uint64_t past,
        double common_noise,std::size_t retained_temporary) {
        // The calibrated white-noise allowance covers every fixed tone and
        // integer start in the same block. Keep the measured matched-tone
        // scale too, so coloring can increase the empirical term. This
        // comparison qualifies positive bit confidence only.
        const auto middle=tick(first+group_off_symbols/2);
        const auto raw=view(middle,compatibility.full_count);if(!raw)return {};
        const auto pad=static_cast<std::int64_t>(std::ceil(compatibility.timing_error_seconds*profile.sample_rate))+2;
        const auto earliest=tick(first)-pad;
        if(earliest<0||echo_data_bank->rank()!=2)return {};
        const auto block=pin_timing_raw_block(static_cast<std::uint64_t>(earliest),
            static_cast<std::uint64_t>(tick(past)+pad));
        if(!block)return {};
        detail::FskEnergyPrefix calibration;
        const auto reference=static_cast<std::uint64_t>(middle);
        if(!calibration.prepare(*raw,reference,stop))return {};
        measure_workspace(retained_temporary+calibration.workspace_bytes());
        const auto energy=calibration.energy(reference,reference+raw->size());if(!energy)return {};
        const auto scale=detail::fsk_timing_simultaneous_white_scale(energy->upper,raw->size(),block->count);
        if(!scale.qualified)return {};
        const auto noise=detail::fsk_timing_white_quadrature_upper(scale.sigma2_upper,block->count*profile.fsk_tones,.0025L);
        if(!noise)return {};
        const auto allowance=std::max(*noise,8.L*common_noise);
        return std::nextafter(2*std::sqrt(allowance),std::numeric_limits<long double>::infinity());
    }
    std::optional<DataObservation> score_echo_data(std::uint64_t first_symbol,std::uint64_t past_symbol,
        std::size_t retained_temporary) {
        const auto sync_first=first_symbol+group_off_symbols;
        const auto data_first=sync_first+sync_on_symbols;
        const auto first=symbol_tick(profile.sample_rate,first_symbol);
        const auto past=symbol_tick(profile.sample_rate,past_symbol);
        const auto reference=first+(past-first)/2;
        const auto hull=detail::fsk_timing_predict(*timing_interval,reference,compatibility.clock_ppm);
        if(!hull.qualified)return {};
        const auto lower=hull.interval.lo-reference,upper=hull.interval.hi-reference;
        const auto within_group=static_cast<long double>(past-reference)*compatibility.clock_ppm*1.e-6L;
        // Cover the entire physical clock interval at the group midpoint.
        // Reserve a sample for integer rounding and the full within-group
        // clock excursion before choosing the number of DATA apertures.
        const auto radius=static_cast<long double>(echo_data_geometry->timing_error_seconds)*
            profile.sample_rate-within_group-1.L;
        if(!(radius>0))return {};
        constexpr unsigned maximum_apertures=8;
        const auto count=std::max(1.L,std::ceil((upper-lower)/(2*radius)));
        if(count>maximum_apertures)return {};
        const auto apertures=static_cast<unsigned>(count);

        // Only the middle OFF symbols are clear of both adjacent ON words
        // for the narrower DATA bank at the quiet bank's clock center.
        // These scales affect positive evidence alone. Physical absence
        // keeps its own bank, independent prior reference and clock bounds.
        constexpr auto reference_cores=group_off_symbols-2;
        std::array<double,4> positive_noise{};
        double raw_noise=0.;
        for(std::size_t k=1;k+1<group_off_symbols;++k) {
            const auto raw=symbol_view(first_symbol+k);
            if(!raw)return {};
            const auto powers=echo_data_bank->score(*raw,stop,workers.get());
            if(!powers)return {};
            for(unsigned tone=0;tone<profile.fsk_tones;++tone)
                positive_noise[tone]+=(*powers)[tone]/double(reference_cores);
            raw_noise+=mean_power(raw->subspan(echo_data_geometry->core_first,echo_data_geometry->core_count))/
                double(reference_cores);
        }
        // The finite-aperture certificate compares raw tone energies. Its
        // overlapping buckets must share one likelihood scale. Dividing by
        // separate estimates from two OFF cores can invert the energy order
        // even for a very strong signal in a small amount of white noise.
        const auto common_noise=std::max(double(echo_data_bank->rank())*raw_noise,
            *std::max_element(positive_noise.begin(),positive_noise.end()));
        positive_noise.fill(common_noise);
        const auto noise_gap=resolve_short_projections?
            short_projection_gap(first_symbol,past_symbol,common_noise,retained_temporary):std::optional<long double>(0.);
        if(!noise_gap)return {};
        auto data=empty_data(interval,data_first,past_symbol);
        for(unsigned aperture=0;aperture<apertures;++aperture) {
            const auto selected=std::llround(std::lerp(lower,upper,(aperture+.5L)/apertures));
            const auto displacement=selected-origin;
            const auto sync=resolve_short_projections?guarded_sync(sync_first,displacement,positive_noise):
                pattern(*timing_bank,selected,sync_first,sync_pattern,true,/*report_resolved_tones=*/true);
            if(!sync.available)return {};
            const auto candidate=score_data(data_first,past_symbol,{positive_noise,raw_noise,sync.signal_energy},
                *echo_data_bank,retained_temporary+sizeof(data)+sizeof(positive_noise),displacement,false,*noise_gap);
            if(!candidate)return {};
            const auto word_present=strong_acoustic_word(sync);
            if(word_present) {
                data.present=true;
                data.present_end=std::max(data.present_end,static_cast<std::uint64_t>(tick_at(data_first,selected)));
            }
            if(candidate->present) {
                // Any narrow aperture with strong DATA energy can veto
                // quiet, including when the apertures disagree on bits.
                data.present=true;
                data.present_end=std::max(data.present_end,candidate->present_end);
            }
            for(std::size_t bit=0;bit<data.bit_count;++bit) {
                const auto evidence=candidate->bits[bit];
                const auto next=word_present&&candidate->present&&std::abs(evidence)>=2.5?evidence:0.F;
                auto& accepted=data.bits[bit];
                if(!aperture)accepted=next;
                else if((accepted>0&&next>0)||(accepted<0&&next<0))
                    accepted=std::copysign(std::min(std::abs(accepted),std::abs(next)),accepted);
                else accepted=0.F;
            }
        }
        return data;
    }
    void display_echo_data(const DataObservation& data) {
        const auto stride=schedule.bits_per_symbol;
        for(std::size_t i=0;i+stride<=data.bit_count;i+=stride) {
            unsigned label=0;bool valid=true;
            for(unsigned bit=0;bit<stride;++bit) {
                const auto value=data.bits[i+bit];
                label=(label<<1)|(value>0);
                valid=valid&&value!=0;
            }
            if(valid)display(observer,label_to_tone(label),profile.fsk_tones);
        }
    }
    void commit_data(std::size_t ordinal,std::size_t public_group,const DataObservation& data,bool positive) {
        if(ordinal!=output_interval||public_group!=output_group)
            throw Error("Fast FSK synchronous DATA lost its fixed public order");
        std::copy_n(data.bits.begin(),data.bit_count,soft.begin()+static_cast<std::ptrdiff_t>(data.first_bit));
        interval_present=interval_present||positive||data.present;
        if(++output_group==schedule.groups_per_interval) {
            sink(soft);++state.intervals;if(!interval_present)++state.erased_intervals;
            soft.fill(0.);interval_present=false;output_group=0;++output_interval;
        }
    }
    bool match_terminal_noise(std::uint64_t symbol) {
        const auto reference=symbol_tick(profile.sample_rate,symbol);
        const auto timing=detail::fsk_timing_predict(*timing_interval,reference,compatibility.clock_ppm);
        if(!timing.qualified)return false;
        // Search locally for the repeated terminal word. Its arrival does
        // not retime the FSK carrier or its physical completion interval.
        const auto tolerance=std::ceil(profile.sample_rate*.00875L);
        const auto first=std::floor(timing.interval.lo-tolerance);
        const auto last=std::ceil(timing.interval.hi+tolerance);
        const auto pad=terminal_noise->support_padding();
        if(first<pad||last-first>terminal_noise->maximum_start_span()||
           last>std::numeric_limits<std::int64_t>::max()-2*pad-terminal_noise->template_samples())return false;
        const auto start=static_cast<std::int64_t>(first)-static_cast<std::int64_t>(pad);
        const auto last_start=static_cast<std::size_t>(last-first)+pad;
        const auto raw=view(start,last_start+terminal_noise->template_samples()+pad);
        return raw&&terminal_noise->match(*raw,pad,last_start,stop);
    }
    std::optional<TerminalReference> measure_terminal_reference(std::uint64_t first) {
        if(!terminal_noise||!timing_interval)return {};
        const auto start=detail::fsk_timing_predict(*timing_interval,symbol_tick(profile.sample_rate,first),compatibility.clock_ppm);
        const auto finish=detail::fsk_timing_predict(*timing_interval,symbol_tick(profile.sample_rate,first+group_off_symbols),
            compatibility.clock_ppm);
        if(!start.qualified||!finish.qualified)return {};
        const auto pad=terminal_noise->fsk_filter_padding();
        const auto support=std::ceil(compatibility.input_support_seconds*profile.sample_rate)+
            compatibility.transmit_boundary_samples+1;
        const auto lo=std::ceil(start.interval.hi+support+compatibility.delay_ms*.001L*profile.sample_rate)+pad;
        const auto hi=std::floor(finish.interval.lo-support)-pad;
        const auto length=compatibility.full_count;
        if(lo<pad||hi-lo<length||hi>std::numeric_limits<std::int64_t>::max())return {};
        const auto slots=std::min<std::size_t>(2,static_cast<std::size_t>(hi-lo)/length);
        const auto place=static_cast<std::int64_t>(std::floor(lo+(hi-lo-slots*length)/2));
        const auto raw=view(place-static_cast<std::int64_t>(pad),slots*length+2*pad);
        if(!raw)return {};
        std::vector<float> filtered(slots*length);
        measure_workspace(filtered.capacity()*sizeof(float));
        if(!terminal_noise->filter_fsk(*raw,filtered,stop))return {};
        const auto& full=timing_bank->select(length,public_position(first));
        const auto& guarded=echo_data_bank?*echo_data_bank:*bank;
        TerminalReference reference;
        for(std::size_t slot=0;slot<slots;++slot) {
            const auto pcm=std::span(filtered).subspan(slot*length,length);
            const auto full_power=full.score(pcm,stop);
            const auto settled_power=guarded.score(raw->subspan(pad+slot*length,length),stop);
            if(!full_power||!settled_power)return {};
            for(unsigned tone=0;tone<profile.fsk_tones;++tone) {
                reference.full[tone]=std::max(reference.full[tone],(*full_power)[tone]);
                reference.settled[tone]=std::max(reference.settled[tone],(*settled_power)[tone]);
            }
        }
        return reference;
    }
    bool terminal_symbols_absent(std::uint64_t first,std::uint64_t past) {
        // Measure the current FSK-band reference in the independently
        // guarded public OFF region. A gain change scales this observation
        // along with valid DATA, while the separate normalized veto below
        // also checks the scored symbol's own noise and signal scale.
        const auto noise=measure_terminal_reference(first-group_off_symbols);
        if(!noise)return false;
        const auto first_tick=symbol_tick(profile.sample_rate,first);
        const auto last_tick=symbol_tick(profile.sample_rate,past);
        const auto middle=first_tick+(last_tick-first_tick)/2;
        const auto bound=detail::fsk_timing_predict(*timing_interval,middle,compatibility.clock_ppm);
        if(!bound.qualified)return false;
        const auto drift=(last_tick-middle)*static_cast<long double>(compatibility.clock_ppm)*1.e-6L;
        const auto lower=bound.interval.lo-middle;
        const auto upper=bound.interval.hi-middle;
        const auto low=std::floor(lower-drift);
        const auto high=std::ceil(upper+drift);
        const auto aperture=echo_data_geometry?echo_data_geometry->timing_error_seconds:compatibility.timing_error_seconds;
        const auto radius=aperture*profile.sample_rate-drift-1.L;
        if(!(radius>0.)||low<std::numeric_limits<std::int64_t>::min()||
           high>std::numeric_limits<std::int64_t>::max())return false;
        constexpr unsigned max_centers=8;
        const auto covering=std::max(1.L,std::ceil((upper-lower)/(2*radius)));
        if(covering>max_centers)return false;
        const auto centers=static_cast<unsigned>(covering);
        const auto projected_first=tick_at(first,static_cast<std::int64_t>(low));
        const auto projected_past=tick_at(past,static_cast<std::int64_t>(high));
        const auto pad=terminal_noise->fsk_filter_padding();
        if(projected_first<static_cast<std::int64_t>(pad)||projected_past<=projected_first)return false;
        const auto count=static_cast<std::size_t>(projected_past-projected_first)+1;
        const auto raw=view(projected_first-static_cast<std::int64_t>(pad),count+2*pad);
        if(!raw)return false;
        std::vector<float> filtered(count);
        measure_workspace(filtered.capacity()*sizeof(float));
        if(!terminal_noise->filter_fsk(*raw,filtered,stop))return false;

        const auto full_limit=25 * *std::max_element(noise->full.begin(),noise->full.end());
        const auto settled_limit=25 * *std::max_element(noise->settled.begin(),noise->settled.end());
        const auto& guarded=echo_data_bank?*echo_data_bank:*bank;
        for(unsigned i=0;i<centers;++i) {
            if(stop.stop_requested())return false;
            const auto center=std::llround(std::lerp(lower,upper,(i+.5L)/centers));
            double wanted=0.,winner=0.,reference=0.;
            for(auto symbol=first;symbol<past;++symbol) {
                const auto n=public_symbol_samples(symbol);
                const auto offset=static_cast<std::size_t>(tick_at(symbol,center)-projected_first);
                const auto pcm=std::span(filtered).subspan(offset,n);
                const auto powers=timing_bank->select(n,public_position(symbol)).score(pcm,stop);
                if(!powers)return false;
                // The causal settled aperture remains on the original PCM.
                // Only the additional full-symbol veto uses the centered FIR,
                // whose halo would otherwise cross the settled-core guard.
                const auto settled=guarded.score(raw->subspan(pad+offset,compatibility.full_count),stop);
                if(!settled)return false;
                const auto largest=*std::max_element(powers->begin(),powers->end());
                if(largest>.08*n*mean_power(pcm)||largest>full_limit||
                   *std::max_element(settled->begin(),settled->end())>settled_limit)return false;
                const auto j=symbol-first;
                if(j<sync_on_symbols) {
                    const auto tone=unsigned(sync_pattern[j])*profile.fsk_tones/256;
                    wanted+=(*powers)[tone];winner+=largest;reference+=noise->full[tone];
                }
            }
            if(wanted>3*reference&&wanted>.65*winner)return false;
        }
        return true;
    }
    bool process_terminal_group(std::uint64_t first,std::uint64_t past) {
        if(!terminal_noise||!timing_interval||!timing_reference_qualified||timing_conflict||
           !state.intervals)return false;
        if(!match_terminal_noise(first+3)||!match_terminal_noise(past-2))return false;
        if(!terminal_symbols_absent(first+group_off_symbols,past)) {
            ++quiet_diagnostics.terminal_noise_vetoes;interrupt_quiet();return false;
        }
        // Leave the first recognized group's OFF interval out of the
        // credited run. It can still contain DATA echoes from the preceding
        // group before the first independently tested signal windows.
        const auto first_observed=first+(previous_terminal_group?0:group_off_symbols);
        const auto start=detail::fsk_timing_predict(*timing_interval,symbol_tick(profile.sample_rate,first_observed),
            compatibility.clock_ppm);
        const auto finish=detail::fsk_timing_predict(*timing_interval,symbol_tick(profile.sample_rate,past),compatibility.clock_ppm);
        if(!start.qualified||!finish.qualified||finish.interval.lo>std::numeric_limits<std::int64_t>::max())return false;
        const auto begin=static_cast<std::uint64_t>(std::max(0.L,std::ceil(start.interval.hi)));
        const auto end=static_cast<std::uint64_t>(std::max(0.L,std::floor(finish.interval.lo)));
        if(begin>=end)return false;
        if(!previous_terminal_group)interrupt_quiet();
        const auto previous=std::exchange(previous_terminal_group,TerminalGroup{past,begin});
        // Two consecutive scored groups cover the internal boundary for
        // the full clock interval. Append only the overlapping raw suffix.
        if(previous&&previous->next_symbol==first) {
            auto from=std::max(previous->covered_first,quiet_eligible.value_or(0));
            if(const auto ledger=quiet.observed_run()) {
                if(ledger->past_last>=end)from=end;
                else if(ledger->past_last>=from)from=ledger->past_last;
                else quiet.interrupt();
            }
            if(from<end) {
                const auto raw=view(static_cast<std::int64_t>(from),static_cast<std::size_t>(end-from));
                if(!raw) {interrupt_quiet();return false;}
                std::vector<C> samples(raw->begin(),raw->end());
                measure_workspace(samples.capacity()*sizeof(C));
                if(quiet.observe({from,1,samples},{from,end},detail::SsbPublicPresence::absent))state.physical_complete=true;
                ++quiet_diagnostics.accepted_episodes;
                quiet_diagnostics.longest_ledger_ticks=std::max(quiet_diagnostics.longest_ledger_ticks,quiet.elapsed_input_ticks());
            }
        }
        const auto erased=empty_data(interval,first+group_off_symbols+sync_on_symbols,past);
        commit_data(interval,group,erased,false);
        ++quiet_diagnostics.groups;
        ++quiet_diagnostics.terminal_noise_groups;
        advance_group();
        return true;
    }
    void process_group() {
        const auto first_symbol=group_symbol();
        const auto past_symbol=first_symbol+schedule.group_symbols(group);
        auto first=tick(first_symbol),past=tick(past_symbol);
        const auto padding=static_cast<std::int64_t>(std::ceil(profile.sample_rate*compatibility.timing_error_seconds))+
            static_cast<std::int64_t>(compatibility.transmit_boundary_samples)+2;
        auto required=static_cast<long double>(past)+padding;
        if(timing_interval) {
            const auto first_prediction=detail::fsk_timing_predict(*timing_interval,
                symbol_tick(profile.sample_rate,first_symbol),compatibility.clock_ppm);
            if(first_prediction.qualified) {
                const auto earliest=std::max(0.L,std::floor(first_prediction.interval.lo)-compatibility.transmit_boundary_samples-1);
                if(earliest<input_first) {
                    erase_unavailable_group(first_symbol,past_symbol);return;
                }
            }
            const auto prediction=detail::fsk_timing_predict(*timing_interval,
                symbol_tick(profile.sample_rate,past_symbol),compatibility.clock_ppm);
            if(prediction.qualified)required=std::max(required,std::ceil(prediction.interval.hi)+compatibility.transmit_boundary_samples+2);
        }
        const auto filter_support=terminal_noise?terminal_noise->fsk_filter_padding():0;
        if(required<0||required>std::numeric_limits<std::int64_t>::max()||
           !view(static_cast<std::int64_t>(required),compatibility.full_count/128+1+filter_support))return;
        if(process_terminal_group(first_symbol,past_symbol))return;
        if(previous_terminal_group)interrupt_quiet();
        // The entire burst is measured at the PRE-update origin. Every core
        // is compared with the SAME eight prior cores before any current
        // burst value can alter tracking, detection scales or quiet history.
        const bool prior_timing_valid=timing_supported(past);
        std::array<OffCore,group_off_symbols> burst;
        std::size_t departures=0,burst_bytes=sizeof(burst);
        bool opening_departure=false;
        const bool long_off_power_reference=resolve_short_projections||clock_quiet_projection;
        for(std::size_t off=0;off<group_off_symbols;++off) {
            const auto raw=symbol_view(first_symbol+off);if(!raw)return;
            auto energies=bank->score(*raw,stop,workers.get());if(!energies)return;
            const auto raw_count=long_off_power_reference?compatibility.full_count/4:compatibility.core_count;
            const auto raw_first=long_off_power_reference&&off>=group_off_symbols/2?
                compatibility.core_first-raw_count:compatibility.core_first;
            burst[off]={std::move(*energies),mean_power(raw->subspan(raw_first,raw_count))};
            burst_bytes+=burst[off].energies.capacity()*sizeof(double);
            if(prior_timing_valid&&off_departure(burst[off].energies,burst[off].raw_power)) {
                ++departures;
                opening_departure|=off==0;
            }
        }
        measure_workspace(burst_bytes);
        if(departures) {
            reset_noise_epoch();
            // A newly visible echo can contaminate the opening OFF core.
            // Multiple departing cores still quarantine this noise epoch.
            if(departures==1&&opening_departure&&timing_interval&&
               recover_acoustic_echo(first_symbol,past_symbol,*timing_interval,burst_bytes))return;
            ++quiet_diagnostics.off_departures;
            quiet_diagnostics.last_group_first=static_cast<std::uint64_t>(std::max<std::int64_t>(0,first));
            quiet_diagnostics.last_group_past=static_cast<std::uint64_t>(std::max<std::int64_t>(0,past));
            // No core in a confirmed change's group seeds its own replacement
            // reference; its fixed DATA positions are explicitly erased.
            quarantine_group(first_symbol,past_symbol);return;
        }
        if(prior_timing_valid)for(const auto& core:burst)update_noise(core);
        const auto previous_timing=timing_interval;
        const auto previous_conflicts=quiet_diagnostics.timing_conflicts;
        measure_off_timing(first_symbol,burst_bytes);
        if(previous_timing&&quiet_diagnostics.timing_conflicts>previous_conflicts&&
           recover_acoustic_echo(first_symbol,past_symbol,*previous_timing,burst_bytes)) {
            // These OFF cores belong to the old geometry. Let the same
            // uncommitted group restart with the recovered bank.
            return;
        }
        auto sync=pattern(*timing_bank,origin,first_symbol+group_off_symbols,sync_pattern,true);
        if(!sync.available)return;
        if(stop.stop_requested())return;
        first=tick(first_symbol);past=tick(past_symbol);
        if(sync.present) {
            // Presence is independent of timing precision. In particular a
            // zero clock bound gives no reason to move the acquired epoch.
            // Only current physical timing constraints may contract the
            // prediction. Positive presence alone never restarts precision.
            soft_reference=soft_reference?(.75*soft_reference+.25*sync.signal_energy):sync.signal_energy;
            last_verified_sync=static_cast<std::uint64_t>(tick(first_symbol+group_off_symbols+sync_on_symbols));
            mark_present(*last_verified_sync);
        }
        const auto support=view(first,static_cast<std::size_t>(past-first));
        if(!support) {
            if(first>=0&&static_cast<std::uint64_t>(first)<input_first)
                erase_unavailable_group(first_symbol,past_symbol);
            return;
        }
        const bool timing_valid=timing_supported(past);
        quiet_diagnostics.last_group_first=static_cast<std::uint64_t>(std::max<std::int64_t>(0,first));
        quiet_diagnostics.last_group_past=static_cast<std::uint64_t>(std::max<std::int64_t>(0,past));
        quiet_diagnostics.sync_wanted_background=sync.background>0.?sync.wanted/sync.background:0.;
        quiet_diagnostics.sync_wanted_winner=sync.winner>0.?sync.wanted/sync.winner:0.;
        quiet_diagnostics.sync_present+=sync.present;
        quiet_diagnostics.stale_timing+=!timing_valid;
        if(!timing_valid) {
            // Timing may recover on later incoming OFF/sync words. This
            // group's DATA cannot refine that fit or score physical quiet.
            interrupt_quiet();
            const auto erased=empty_data(interval,first_symbol+group_off_symbols+sync_on_symbols,past_symbol);
            state.symbols+=erased.symbols;
            commit_data(interval,group,erased,false);
            ++quiet_diagnostics.erased_data_groups;
            ++quiet_diagnostics.groups;
            advance_group();
            return;
        }
        bool present=sync.present,ambiguous=!noise_observations;
        double known_sum=0.;
        for(std::size_t k=0;k<sync_on_symbols;++k) {
            const auto raw=symbol_view(first_symbol+group_off_symbols+k);if(!raw)return;
            const auto tone=unsigned(sync_pattern[k])*profile.fsk_tones/256;
            const auto energy=bank->score_tone(*raw,tone,stop);if(!energy)return;
            known_sum+=*energy;
        }

        std::uint64_t present_end=0;bool present_end_valid=false;
        if(sync.present&&last_verified_sync){present_end=*last_verified_sync;present_end_valid=true;}
        const auto data=score_data(first_symbol+group_off_symbols+sync_on_symbols,past_symbol,
            {noise_energy,noise_power,soft_reference},*bank,burst_bytes,0,!echo_data_bank);
        if(!data)return;
        const DataObservation* decoded=&*data;
        std::optional<DataObservation> echo_decoded;
        if(echo_data_bank) {
            echo_decoded=score_echo_data(first_symbol,past_symbol,burst_bytes+sizeof(data));
            if(!echo_decoded) {
                ambiguous=true;
                echo_decoded=empty_data(interval,first_symbol+group_off_symbols+sync_on_symbols,past_symbol);
            }
            decoded=&*echo_decoded;
            state.symbols+=decoded->symbols;
            display_echo_data(*decoded);
        }
        const bool data_present=data->present||decoded->present;
        if(data_present) {
            present=true;present_end=std::max({present_end,data->present_end,decoded->present_end});present_end_valid=true;
        }
        commit_data(interval,group,*decoded,present);
        const auto scored_first=std::max<std::uint64_t>(static_cast<std::uint64_t>(std::max<std::int64_t>(0,first)),quiet_eligible.value_or(0));
        if(present) {if(present_end_valid)mark_present(present_end);}
        else if(scored_first<static_cast<std::uint64_t>(past)) {
            const auto actual=view(static_cast<std::int64_t>(scored_first),static_cast<std::size_t>(past-scored_first));
            const bool exact_zero=actual&&std::ranges::all_of(*actual,[](float value){return value==0.F;});
            if(exact_zero&&timing_valid) {
                episode.reset();std::vector<C> observed(actual->size());
                if(quiet.observe({scored_first,1,observed},{scored_first,static_cast<std::uint64_t>(past)},
                    detail::SsbPublicPresence::absent))state.physical_complete=true;
                ++quiet_diagnostics.exact_zero_units;
                quiet_diagnostics.longest_ledger_ticks=std::max(quiet_diagnostics.longest_ledger_ticks,quiet.elapsed_input_ticks());
                measure_workspace(burst_bytes+observed.capacity()*sizeof(C));
            } else if(ambiguous||!actual)interrupt_quiet();
            else {
                begin_episode(scored_first);
                if(episode) {
                    if(episode->groups&&episode->last!=scored_first){++quiet_diagnostics.discontinuities;interrupt_quiet();}
                    else {
                        episode->wanted+=known_sum;
                        for(std::size_t k=0;k<data->symbols;++k) {
                            const auto winner=data->peak_tone_energy[k];
                            episode->body_winner+=winner;
                            episode->body_rank+=std::ranges::count_if(episode->off_peak_tone_energy,
                                [winner](double reference){return winner>reference;});
                        }
                        ++episode->groups;episode->last=static_cast<std::uint64_t>(past);
                        const auto actual_power=mean_power(*actual);
                        quiet_diagnostics.raw_ratio=actual_power/episode->raw_reference;
                        quiet_diagnostics.body_ratio=episode->body_winner/
                            (episode->groups*data_per_group*episode->winner_reference);
                        const bool raw_veto=actual_power>3*episode->raw_reference;
                        // Equal-size bank projections use the same score in OFF and DATA.
                        // Of C(40,8) assignments of the eight OFF ranks, 706237 have
                        // at least 197 strictly ordered pairs under a continuous fixed-
                        // geometry IID null. Ties can only reduce this one-sided statistic.
                        static_assert(data_per_group==16&&physical_interval_bits%(2*data_per_group)==0);
                        const bool body_veto=episode->groups==2&&episode->body_rank>=197;
                        if(raw_veto||body_veto) {
                            quiet_diagnostics.raw_vetoes+=raw_veto;quiet_diagnostics.body_vetoes+=body_veto;
                            interrupt_quiet();
                        }
                        else if(episode->groups==2) {
                            const auto reference_sum=2*episode->matched_reference;
                            const auto ratio=episode->wanted/reference_sum;
                            quiet_diagnostics.wanted=episode->wanted;quiet_diagnostics.matched_reference=reference_sum;
                            quiet_diagnostics.ratio=ratio;quiet_diagnostics.last_episode_ticks=episode->last-episode->first;
                            if(std::isfinite(ratio)&&ratio<=*quiet_ratio_cutoff) {
                                const auto covered=view(static_cast<std::int64_t>(episode->first),
                                    static_cast<std::size_t>(episode->last-episode->first));
                                if(!covered)throw Error("Fast FSK quiet episode lost observed samples");
                                std::vector<C> observed;observed.reserve(covered->size());
                                for(const auto value:*covered)observed.emplace_back(value,0.);
                                if(quiet.observe({episode->first,1,observed},{episode->first,episode->last},
                                    detail::SsbPublicPresence::absent))state.physical_complete=true;
                                ++quiet_diagnostics.accepted_episodes;
                                quiet_diagnostics.longest_ledger_ticks=std::max(quiet_diagnostics.longest_ledger_ticks,quiet.elapsed_input_ticks());
                                measure_workspace(burst_bytes+observed.capacity()*sizeof(C));episode.reset();
                            } else {++quiet_diagnostics.ratio_vetoes;interrupt_quiet();}
                        }
                    }
                }
            }
        }
        // No current-group core enters this group's frozen quiet denominator.
        // Rebuilding can support positive detection before all eight PRIOR
        // cores exist; physical quiet still waits for that complete reference.
        if(prior_timing_valid&&!timing_conflict)for(auto& core:burst)remember_off(std::move(core.energies),core.raw_power);
        ++quiet_diagnostics.groups;quiet_diagnostics.data_present+=data_present;
        if(present)state.last_present_signal=ReceivedSignalRange{static_cast<std::uint64_t>(std::max<std::int64_t>(0,first)),static_cast<std::uint64_t>(past)};
        advance_group();
    }
    void process() {
        if(!state.acquired)acquire();
        if(state.acquired)while(!stop.stop_requested()&&!state.physical_complete) {
            const auto previous_group=group,previous_interval=interval;
            const auto previous_delay=compatibility.delay_ms;
            process_group();
            if(group==previous_group&&interval==previous_interval&&compatibility.delay_ms==previous_delay)break;
        }
        std::uint64_t keep=received>8ULL*profile.sample_rate?received-8ULL*profile.sample_rate:0;
        if(state.acquired) {
            const auto current=tick(group_symbol());
            if(current>0) {
                const auto pad=static_cast<std::uint64_t>(std::ceil(2*profile.sample_rate*compatibility.timing_error_seconds))+
                    2*compatibility.transmit_boundary_samples+4;
                keep=std::min<std::uint64_t>(received,std::uint64_t(current)>pad?std::uint64_t(current)-pad:0);
                if(timing_interval) {
                    const auto predicted=detail::fsk_timing_predict(*timing_interval,
                        symbol_tick(profile.sample_rate,group_symbol()),compatibility.clock_ppm);
                    if(predicted.qualified) {
                        // Preserve the extra leading support of a pending
                        // echo retry for this uncommitted group only.
                        double delay=0.;
                        for(const auto& candidate:echo_candidates)if(candidate)
                            delay=std::max(delay,candidate->presence.delay_ms);
                        const auto extra=std::ceil(delay*.001L*profile.sample_rate);
                        const auto lower=std::floor(predicted.interval.lo)-extra-compatibility.transmit_boundary_samples-1;
                        const auto earliest=lower>0&&lower<=std::numeric_limits<std::uint64_t>::max()?
                            static_cast<std::uint64_t>(lower):0;
                        keep=std::min(keep,earliest);
                    }
                }
                if(episode)keep=std::min(keep,episode->first);
                if(previous_terminal_group)keep=std::min(keep,previous_terminal_group->covered_first);
            }
        }
        if(keep>input_first) {
            const auto count=static_cast<std::size_t>(std::min<std::uint64_t>(keep-input_first,input.size()));
            input.erase(input.begin(),input.begin()+static_cast<std::ptrdiff_t>(count));input_first+=count;
        }
        measure_workspace();
    }
    std::size_t consume(std::span<const float> samples) {
        if(input_closed)return 0;
        std::size_t consumed=0;
        while(consumed<samples.size()&&!stop.stop_requested()&&!state.physical_complete) {
            const auto count=std::min<std::size_t>(2048,samples.size()-consumed);
            if(input.size()>input_limit||count>input_limit-input.size())
                throw Error("Fast FSK input exceeds its bounded public timing history");
            const auto block=samples.subspan(consumed,count);
            for(std::size_t i=0;i<block.size();++i) {
                const auto value=block[i];
                if(!std::isfinite(value))throw Error("Non-finite Fast FSK PCM input");
                constexpr auto observations_per_period_numerator=symbol_period_numerator/2;
                const auto numerator=observations_per_period_numerator*profile.sample_rate;
                const auto observation_tick=(input_observation/symbol_period_denominator)*numerator+
                    (input_observation%symbol_period_denominator*numerator+symbol_period_denominator-1)/symbol_period_denominator;
                if(received+i==observation_tick) {
                    if(input_observer)try {input_observer({value,0.F});}catch(...) {}
                    ++input_observation;
                }
            }
            input.insert(input.end(),block.begin(),block.end());received+=count;consumed+=count;
            process();
        }
        return consumed;
    }
};
Receiver::Receiver(Profile p,IntervalSink sink,ChannelAssumptions a,SymbolObserver observer,SymbolObserver raw,
                   std::stop_token stop,std::optional<NativeReceiverInput> native,ReceiverInputModel model)
    :impl_(std::make_unique<Impl>(p,std::move(sink),a,std::move(observer),std::move(raw),stop,native,model)) {}
Receiver::~Receiver()=default;
Receiver::Receiver(Receiver&&) noexcept=default;
Receiver& Receiver::operator=(Receiver&&) noexcept=default;
std::size_t Receiver::consume(std::span<const float> input){return impl_->consume(input);}
void Receiver::finish() noexcept {impl_->input_closed=true;}
const ModemProgress& Receiver::progress() const noexcept{return impl_->state;}
std::size_t Receiver::workspace_bytes() const noexcept{return impl_->peak_workspace;}
std::uint32_t Receiver::input_sample_rate() const noexcept{return impl_->profile.sample_rate;}
std::optional<std::uint64_t> Receiver::physical_completion_input_tick() const noexcept{return impl_->quiet.completion_tick();}
std::int64_t Receiver::timing_origin_input_tick() const noexcept{return impl_->origin;}
unsigned Receiver::worker_budget() const noexcept{return impl_->workers?impl_->workers->worker_budget():1;}
unsigned Receiver::started_helpers() const{return impl_->workers?impl_->workers->started_helpers():0;}
const AcquisitionTimingProgress& Receiver::acquisition_timing_progress() const noexcept{return impl_->acquisition_diagnostics;}
QuietProgress Receiver::quiet_progress() const {
    auto result=impl_->quiet_diagnostics;
    result.received_tick=impl_->received;result.prior_off_count=impl_->off_history.size();
    result.noise_observations=impl_->noise_observations;
    result.episode_groups=impl_->episode?impl_->episode->groups:0;
    result.last_verified_sync_tick=impl_->last_verified_sync.value_or(0);
    result.quiet_eligible_tick=impl_->quiet_eligible.value_or(0);
    result.ledger_ticks=impl_->quiet.elapsed_input_ticks();result.cutoff=impl_->quiet_ratio_cutoff.value_or(0.);
    result.reference_lower_ratio=impl_->reference_alarm.lower_ratio;result.reference_upper_ratio=impl_->reference_alarm.upper_ratio;
    result.reference_per_tail_budget=impl_->reference_alarm.per_tail_budget;
    result.reference_checks_per_hour=impl_->reference_alarm.maximum_checks_per_nominal_public_hour;
    result.timing_anchor_epoch=impl_->origin;
    if(impl_->timing_interval) {
        const auto midpoint=impl_->timing_interval->lo+(impl_->timing_interval->hi-impl_->timing_interval->lo)/2;
        result.timing_anchor_input_tick=midpoint>=0&&midpoint<=std::numeric_limits<std::uint64_t>::max()?
            static_cast<std::uint64_t>(std::round(midpoint)):0;
        result.timing_interval_lo=impl_->timing_interval->lo;
        result.timing_interval_hi=impl_->timing_interval->hi;
        result.timing_reference_nominal_tick=impl_->timing_interval->reference_tick;
    }
    result.timing_reference_qualified=impl_->timing_reference_qualified;
    result.timing_conflict=impl_->timing_conflict;
    result.input_model=impl_->input_model;
    result.timing_reference_model_assumed=false;
    result.timing_budget_seconds=impl_->compatibility.timing_error_seconds;
    result.declared_clock_ppm=impl_->compatibility.clock_ppm;
    if(impl_->received<=std::uint64_t(std::numeric_limits<std::int64_t>::max()))
        result.timing_uncertainty_seconds=impl_->timing_uncertainty(static_cast<std::int64_t>(impl_->received));
    else result.timing_uncertainty_seconds=std::numeric_limits<double>::infinity();
    if(impl_->state.acquired) {
        const auto symbol=impl_->group_symbol()+impl_->schedule.group_symbols(impl_->group);
        const auto past=impl_->tick(symbol);
        const auto padding=static_cast<std::int64_t>(std::ceil(impl_->profile.sample_rate*impl_->compatibility.timing_error_seconds))+
            static_cast<std::int64_t>(impl_->compatibility.transmit_boundary_samples)+2;
        if(past>=0)result.next_required_tick=static_cast<std::uint64_t>(past+padding)+impl_->compatibility.full_count/128+1;
    }
    return result;
}
std::uint64_t end_silence_samples(const Profile& p) {
    validate(p);
    // A nonempty two-sided core already requires D<T/2. Use that whole
    // envelope here; the actual certificate can admit a narrower subset.
    constexpr double maximum_clock=.001,maximum_delay=symbol_period/2;
    const auto timing_base=p.fsk_tones==4?detail::fsk_four_tone_timing_base_candidates.front():
        detail::fsk_timing_base_candidates.front();
    // The peer wire clock and LOCAL working rate may differ. Bound both
    // roundings using the public minimum working rate, without guessing the
    // eventual device format or narrowing the remote TX route set.
    const auto working_rounding=1./fsk_public_minimum_hardware_rate;
    const auto transmit_rounding=1./(p.sample_rate*(1.-maximum_clock))+working_rounding;
    const auto ramp=ramp_seconds/(1.-maximum_clock);
    const auto guard=2*maximum_delay+symbol_period+2*ramp+
        2*(timing_base+maximum_anchor_age*maximum_clock+working_rounding+transmit_rounding);
    // Allow one quarantined group and two groups to rebuild the OFF
    // reference, then round six seconds of scored absence up to two-group units.
    // Leave additional whole units for interrupted scoring in a noisy tail.
    constexpr auto unit_symbols=2*maximum_group_symbols;
    constexpr auto unit_numerator=unit_symbols*symbol_period_numerator;
    constexpr auto required_numerator=detail::physical_quiet_seconds*symbol_period_denominator;
    constexpr auto quiet_units=(required_numerator+unit_numerator-1)/unit_numerator;
    constexpr auto tail_symbols=3*maximum_group_symbols+(quiet_units+6)*unit_symbols;
    return static_cast<std::uint64_t>(std::ceil(p.sample_rate*(tail_symbols*symbol_period+guard)/(1.-maximum_clock)));
}
} // namespace datapump::fast::fsk
