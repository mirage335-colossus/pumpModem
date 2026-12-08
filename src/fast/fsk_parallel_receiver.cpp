#include "fsk_parallel.hpp"
#include "completion.hpp"

#include "short_tile_transform.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <utility>
#include <vector>

namespace datapump::fast::fsk::parallel {
namespace {

using Waveform = detail::WaveformContext;
using Domain = detail::WaveformDomain;
using Transform = acoustic_ofdm::ThreePlaneTileTransform<512>;
using Spectrum = std::array<std::complex<double>, observation_samples>;
using Labels = std::array<unsigned, group_count>;
using Scores = std::array<float, group_count>;
using NoiseBins = std::array<double, group_count * center_bin_step>;
static_assert(observation_samples == Transform::size);
constexpr unsigned minimum_reference_windows = 4, reference_windows = 8;
constexpr auto coarse_step = audio_rate * 4 / 1000;
constexpr auto fine_step = audio_rate / 1000;
constexpr auto onset_search_radius = audio_rate;
constexpr auto clock_fit_radius = audio_rate * 32 / 1000;
constexpr auto cadence_fit_radius = audio_rate * 18 / 1000;
constexpr auto quiet_stride = observation_samples / 2;
constexpr unsigned bank_tone_activity_windows = 1 + cell_samples / observation_samples;
constexpr unsigned bank_sustained_tone_windows = 4 * cell_samples / observation_samples;
constexpr auto pcm_limit = 4 * audio_rate;
constexpr auto nonce_diversity_pcm_limit = 5 * audio_rate;
constexpr auto diverse_pcm_limit = 16 * audio_rate;
constexpr auto single_pcm_limit = (single_marker_cells+single_data_cells+3)*cell_samples;
constexpr unsigned single_background_windows = 2*single_marker_cells;
constexpr unsigned tone_hold_phases = cell_samples/quiet_stride;
static_assert(cell_samples%quiet_stride==0);
constexpr unsigned terminal_fold_cells = 8;
constexpr unsigned diverse_fold_cells = 18;
constexpr unsigned adaptive_marker_errors = 29;
constexpr unsigned short_error_divisor = 8;
constexpr unsigned diverse_error_divisor = 5;
constexpr auto samples_per_ms = audio_rate / 1000;
constexpr auto wide_window_offset = 8*samples_per_ms;
constexpr std::array<int,5> nonce_phase_ms{0,-2,2,-4,4};
constexpr std::array<int,9> expanded_nonce_phase_ms{0,-2,2,-4,4,-6,6,-8,8};
constexpr auto nonce_phase_radius_ms = 4;
constexpr auto nonce_phase_radius = nonce_phase_radius_ms*samples_per_ms;
constexpr auto wide_nonce_edges = wide_window_offset + nonce_phase_radius;
static_assert(expanded_nonce_phase_ms.back()*samples_per_ms<=wide_nonce_edges);
constexpr auto wide_late_lookback = clock_fit_radius + wide_nonce_edges + samples_per_ms;
constexpr unsigned nonce_phase_first = 600, nonce_phase_fold_cells = 8;
constexpr unsigned diverse_nonce_phase_first = 564;
constexpr unsigned single_opening_cells=96;
constexpr unsigned single_held_start=192, single_held_end=384;
constexpr unsigned single_marker_allowed_errors=8;
static_assert(single_held_end<single_late_timing_cell);
static_assert(single_late_timing_cell+single_opening_cells<training_cells);
// Both apertures are contained in a 64 ms FSK cell. The 48 ms aperture
// leaves 8 ms on either side. Reserve 4 ms for the proposed shift and a
// further 2 ms for clock and phase error before allowing differential delay.
constexpr auto wide_delay_ms =
    (cell_samples-observation_samples)/(2*samples_per_ms) -
    wide_window_offset/samples_per_ms - nonce_phase_radius_ms - 2;
// With B = 2 sigma, a 6 Hz width retains at least 0.818 real channel
// correlation over 32 ms by cos(x) >= 1 - x*x/2. Each look is still 32 ms.
// At 7.2 Hz, the finite-second-moment bound keeps real correlation
// above 0.934 across the 16 ms separation of the two FFT centers.
constexpr double wide_doppler_hz = 7.2;
constexpr double core_spread_reserve = 1.2;
// Reserve the whole searched translation and 2 ms of phase error inside
// the unused halves of the cell before charging the declared delay spread.
constexpr double core_delay_ms =
    (cell_samples-observation_samples)/(2*samples_per_ms) - nonce_phase_radius_ms - 2;
// Additional addressed opening observations interleave the existing six.
// They are scored forward, before any local late-clock or nonce search.
constexpr std::array<unsigned,12> short_held_cells{80,81,160,161,240,241,320,321,400,401,480,481};
static_assert(short_held_cells.back()==held_cells.back());
// These 22 forward cells are disjoint from opening/clock fits and both
// independent nonce-phase folds. They replace, rather than weaken, the
// original short-bank six-cell held authorization at the lower budget.
constexpr std::array<unsigned,22> diverse_held_cells{
    80,81,82,160,161,162,240,241,242,320,321,322,400,401,402,480,481,482,483,560,561,562};
static_assert(diverse_held_cells.back()<diverse_nonce_phase_first);
static_assert(diverse_nonce_phase_first+2*diverse_fold_cells<=nonce_phase_first);
constexpr std::array<unsigned,16> payload_reference_cells{
    0,1,2,3,4,5,6,7,20,21,22,23,24,25,26,27};
constexpr std::array<unsigned,12> adaptive_reference_cells{8,9,10,11,12,13,14,15,16,17,18,19};
constexpr std::array<unsigned,36> diverse_payload_reference_cells{
    0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,
    30,31,32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47};
constexpr std::array<unsigned,12> diverse_adaptive_reference_cells{18,19,20,21,22,23,24,25,26,27,28,29};
// Last 24 opening cells excluding every late clock fitting cell.
constexpr std::array<unsigned,16> nonce_reference_cells{
    616,617,618,619,620,621,622,623,624,625,628,630,634,636,638,639};
static_assert(std::ranges::none_of(fit_cells, [](unsigned relative) {
    return std::ranges::find(nonce_reference_cells, late_timing_cell + relative) != nonce_reference_cells.end();
}));
static_assert(nonce_phase_first > held_cells.back());
static_assert(nonce_phase_first+2*nonce_phase_fold_cells == nonce_reference_cells.front());
static_assert(nonce_reference_cells.front() < late_timing_cell+fit_cells.front());
static_assert(2*onset_search_radius+(fit_cells.back()+1)*cell_samples < pcm_limit);
static_assert(2*onset_search_radius+(single_opening_cells+1)*cell_samples < single_pcm_limit);
static_assert((first_data_cell-nonce_phase_first+1)*cell_samples+2*wide_late_lookback < pcm_limit);
static_assert((training_cells+bulk_nonce_observations*nonce_cells-nonce_phase_first+1)*cell_samples+
    2*wide_late_lookback<nonce_diversity_pcm_limit);
static_assert(cadence_cells*cell_samples+2*(cadence_fit_radius+wide_nonce_edges)+observation_samples<pcm_limit);
static_assert((training_cells+diverse_nonce_cells-diverse_nonce_phase_first+1)*cell_samples+
    2*wide_late_lookback<diverse_pcm_limit);
static_assert((diverse_timing_cells+diverse_data_cells)*cell_samples+
    2*(cadence_fit_radius+wide_nonce_edges)+observation_samples<diverse_pcm_limit);
constexpr double window_energy = (3. / 8.) * observation_samples;

enum class Aperture { narrow, wide, tone_core };

// A 32 ms Hann keeps the nominal tone and its inner adjacent bin useful
// for slower Doppler while excluding three bins nearer the adjacent pair.
// Charge a 20% spread reserve, three RMS about the tone, and worst admitted
// clock shift at the highest tone. Two thirds of a bin gives roughly 2.6 dB
// reduction at the main bin alone. Diffuse tails extend beyond this design
// bound. The receiver tries the full band first.
bool supports_core_nonce(const ChannelAssumptions& assumptions) noexcept {
    constexpr auto maximum_clock_shift=tone_bin(group_count-1,1)*bin_hz*max_clock_ppm*1.e-6;
    const auto modeled_spread=1.5*core_spread_reserve*assumptions.doppler_hz*assumptions.margin;
    return modeled_spread+maximum_clock_shift<=bin_hz*2./3.&&
        core_spread_reserve*assumptions.delay_ms*assumptions.margin<=core_delay_ms;
}

double body_look_bound(const ChannelAssumptions& assumptions) noexcept {
    // Preserve the mild receiver's phase, delay and correlation reserves
    // when using a shorter separation between the two DATA observations.
    // The finite-second-moment correlation bound depends on Doppler times
    // separation, so keep that product at or below the existing mild limit.
    const auto delay=core_spread_reserve*assumptions.delay_ms*assumptions.margin;
    const auto delay_allowance=(core_delay_ms-delay)*samples_per_ms;
    const auto doppler=core_spread_reserve*assumptions.doppler_hz*assumptions.margin;
    const auto correlation_allowance=wide_window_offset*wide_doppler_hz/std::max(wide_doppler_hz,doppler);
    return std::max(0.,std::min(delay_allowance,correlation_allowance));
}

unsigned expanded_nonce_phase_limit_ms(const ChannelAssumptions& assumptions) noexcept {
    const auto delay=core_spread_reserve*assumptions.delay_ms*assumptions.margin;
    // A centered 32 ms Hann leaves 16 ms on each side of a 64 ms
    // cell. Reserve the declared padded delay and 2 ms of timing error.
    constexpr auto maximum=expanded_nonce_phase_ms.back();
    constexpr auto available=core_delay_ms+nonce_phase_radius_ms;
    return static_cast<unsigned>(std::clamp(available-delay,0.,double(maximum)));
}

double bank_tone_contrast(const NoiseBins& bins,unsigned groups) {
    double tone=0., guard=0.;
    for(unsigned lane=0;lane<groups;++lane) {
        const auto middle=bins_per_side+lane*center_bin_step;
        guard+=bins[middle];
        // Each legal tone is two bins from the center. A Hann aperture
        // places its main lobe at that bin and the two adjacent bins.
        for(unsigned distance=1;distance<=bins_per_side;++distance)
            (distance<=3?tone:guard)+=bins[middle-distance]+bins[middle+distance];
    }
    return tone/std::max(guard,1.e-16*window_energy);
}

class ToneHoldDetector {
    enum class Tone : std::uint8_t { uncertain, low, high };
    struct Lane {
        Tone previous{};
        std::uint32_t holds=0, transitions=0;
    };
    struct Phase {
        std::array<Lane,group_count> lanes{};
        bool locked=false;
    };
    std::array<Phase,tone_hold_phases> phases_{};
    std::array<Tone,group_count> previous_aperture_{};
    unsigned next_phase_=0;

public:
    bool observe(const NoiseBins& bins, const NoiseBins& noise, unsigned groups) {
        // Two adjacent 32 ms Hann apertures overlap by 16 ms. Their 48 ms
        // union fits inside a 64 ms cell at the nearest quarter-cell phase.
        // A usable blind phase sustains both the current winning tone on the
        // pair and actual label changes between consecutive held cells.
        auto& phase=phases_[next_phase_];
        phase.locked=false;
        for(unsigned lane=0;lane<groups;++lane) {
            const auto middle=bins_per_side+lane*center_bin_step;
            const auto low=bins[middle-3]+bins[middle-2]+bins[middle-1];
            const auto high=bins[middle+1]+bins[middle+2]+bins[middle+3];
            const int side=high>low?1:-1;
            const auto reference=noise[middle+side]+noise[middle+2*side]+noise[middle+3*side];
            const auto winner=std::max(low,high);
            const bool strong=winner>4.*std::min(low,high)&&
                winner>5.*std::max(reference,3.e-16*window_energy);
            const auto tone=strong?(high>low?Tone::high:Tone::low):Tone::uncertain;
            const auto held=tone==previous_aperture_[lane]?tone:Tone::uncertain;
            previous_aperture_[lane]=tone;

            auto& history=phase.lanes[lane];
            const bool hold=held!=Tone::uncertain;
            const bool changed=hold&&history.previous!=Tone::uncertain&&held!=history.previous;
            history.previous=held;
            history.holds=(history.holds<<1)|hold;
            history.transitions=(history.transitions<<1)|changed;
            // A 32-cell history allows eight uncertain cells and still
            // requires six observed transitions in one lane at one phase.
            // This detects sustained symbol structure, while CW keeps only
            // the raw-activity veto. It is not a calibrated error rate.
            phase.locked|=std::popcount(history.holds)>=24&&std::popcount(history.transitions)>=6;
        }
        next_phase_=(next_phase_+1)%phases_.size();
        return std::ranges::any_of(phases_,[](const Phase& candidate){return candidate.locked;});
    }
};

struct ReferenceNoise {
    std::array<NoiseBins, reference_windows> measurements{};
    NoiseBins mean{};
    NoiseBins upper{};
    unsigned populated = 0, next = 0;
    double band_power = 0.;

    void observe(const NoiseBins& powers) {
        if(populated < reference_windows)++populated;
        measurements[next] = powers;
        next = (next + 1) % reference_windows;
        mean.fill(0.);
        band_power = 0.;
        for(unsigned row = 0; row < populated; ++row)
            for(unsigned k = 0; k < mean.size(); ++k)
                mean[k] += measurements[row][k];
        for(auto& power : mean) {
            power /= populated;
            band_power += power;
        }
    }

    bool ready() const noexcept { return populated >= minimum_reference_windows; }

    void freeze() {
        // Account for the uncertainty of each occupied-bin noise reference
        // before applying the finite-window activity veto. Independent complex
        // Gaussian FFT power has an exponential law; the lower-tail Chernoff
        // bound for the mean of n such measurements is exp(n*(log u+1-u)).
        constexpr double probability = 0.01;
        const auto target = std::log(probability / mean.size()) / populated;
        double lower = 0., upper_fraction = 1.;
        for(unsigned i = 0; i < 32; ++i) {
            const auto fraction = std::midpoint(lower, upper_fraction);
            if(std::log(fraction) + 1. - fraction < target)lower = fraction;
            else upper_fraction = fraction;
        }
        constexpr double compared_windows = 8. * audio_rate / quiet_stride;
        constexpr double quiet_false_activity = 1.e-4;
        const auto multiplier = std::log(compared_windows * mean.size() / quiet_false_activity) / lower;
        // Floor powers well below one LSB of the normal hardware paths.
        // A true zero microphone reference still vetoes a visible tone.
        for(unsigned bin = 0; bin < mean.size(); ++bin)
            upper[bin] = multiplier * std::max(mean[bin], 1.e-16 * window_energy);
    }
    void reset() noexcept { *this = {}; }
};

struct Fit {
    std::uint64_t first = 0, last = 0;
    double midpoint() const noexcept { return std::midpoint(double(first), double(last)); }
};

struct Clock {
    std::uint64_t cell = 0;
    double tick = 0., period = 1.;
    double at(std::uint64_t ordinal) const noexcept {
        const auto distance = ordinal >= cell ? double(ordinal - cell) : -double(cell - ordinal);
        return tick + distance * cell_samples * period;
    }
    double ppm() const noexcept { return (1. / period - 1.) * 1.e6; }
};

struct NoncePhase {
    Clock timing;
    unsigned errors;
    double log_loss;
};

struct NonceRecovery {
    std::optional<detail::WireNonce> nonce;
    bool conflicting = false;
};

std::uint64_t ticks(double instant) noexcept {
    return static_cast<std::uint64_t>(std::max(0., std::floor(instant + .5)));
}

std::uint64_t subtract(std::uint64_t tick, std::uint64_t amount) noexcept {
    return tick > amount ? tick - amount : 0;
}

Labels expected(const Waveform& waveform, Domain domain, std::uint64_t cell,unsigned groups=group_count) {
    Labels result{};
    for(unsigned lane=0;lane<groups;++lane)result[lane]=waveform.label(domain,cell,lane,1);
    return result;
}

unsigned errors(const Scores& observed, const Labels& wanted) {
    unsigned count = 0;
    for(unsigned lane = 0; lane < wanted.size(); ++lane)
        count += unsigned(observed[lane] > 0.F) != wanted[lane];
    return count;
}

unsigned strongest_errors(const Scores& observed, const Labels& wanted, unsigned retained) {
    std::array<unsigned,group_count> lanes{};
    std::iota(lanes.begin(),lanes.end(),0U);
    // Selection depends only on the received magnitude. None of the
    // expected signs can influence membership in this test.
    const auto stronger = [&](unsigned a,unsigned b) {
        return std::abs(observed[a])>std::abs(observed[b]);
    };
    std::nth_element(lanes.begin(),lanes.begin()+retained,lanes.end(),stronger);
    unsigned count=0;
    for(const auto lane:std::span(lanes).first(retained))
        count+=observed[lane]==0.F||unsigned(observed[lane]>0.F)!=wanted[lane];
    return count;
}

struct LaneCorrection {
    float bias = 0.F;
    std::array<float,2> weight{1.F,1.F};

    float apply(float raw) const noexcept {
        const auto centered = raw - bias;
        return std::clamp(centered * weight[centered > 0.F], -30.F, 30.F);
    }
    bool erased() const noexcept {return weight[0]==0.F&&weight[1]==0.F;}
};

using Corrections = std::array<LaneCorrection, group_count>;

template<std::size_t Count>
struct LaneEvidence {
    using Fold = std::array<float,Count>;
    std::array<Fold,2> scores{};
    std::array<std::array<unsigned,Count>,2> labels{};
};

template<std::size_t Count>
std::optional<float> lane_bias(const LaneEvidence<Count>& evidence, unsigned fold) {
    std::array<typename LaneEvidence<Count>::Fold,2> classes{};
    std::array<unsigned,2> counts{};
    for(unsigned i=0; i<Count; ++i) {
        const auto bit=evidence.labels[fold][i];
        classes[bit][counts[bit]++]=evidence.scores[fold][i];
    }
    if(counts[0]<2 || counts[1]<2)return {};
    std::array<float,2> median{};
    for(unsigned bit=0; bit<2; ++bit) {
        auto values=std::span(classes[bit]).first(counts[bit]);
        std::ranges::sort(values);
        median[bit]=std::midpoint(values[(values.size()-1)/2],values[values.size()/2]);
    }
    if(median[1]<=median[0])return {};
    const auto balance=2.F*counts[0]*counts[1]/Count;
    // Two neutral pseudo-observations shrink an uncertain offset.
    return std::midpoint(median[0],median[1])*balance/(balance+2.F);
}

template<std::size_t Count>
LaneCorrection calibrate_lane(const LaneEvidence<Count>& evidence,bool erase_unreliable) {
    LaneCorrection result;
    const std::array bias{lane_bias(evidence,0),lane_bias(evidence,1)};
    const auto comparable=bias[0] && bias[1] && std::signbit(*bias[0])==std::signbit(*bias[1]);
    std::array<unsigned,2> shifted{},plain{};
    if(comparable)for(unsigned fold=0; fold<2; ++fold)for(unsigned i=0; i<Count; ++i) {
        const auto label=bool(evidence.labels[fold][i]);
        const auto observed=evidence.scores[fold][i];
        shifted[fold]+=(observed>*bias[1-fold])!=label;
        plain[fold]+=(observed>0.F)!=label;
    }
    const auto use_bias=comparable && shifted[0]<=plain[0] && shifted[1]<=plain[1] &&
        shifted[0]+shifted[1]<plain[0]+plain[1];
    if(use_bias)result.bias=std::midpoint(*bias[0],*bias[1]);

    std::array<unsigned,2> evaluated{},wrong{};
    for(unsigned fold=0; fold<2; ++fold)for(unsigned i=0; i<Count; ++i) {
        const auto threshold=use_bias ? *bias[1-fold] : 0.F;
        const auto prediction=unsigned(evidence.scores[fold][i]>threshold);
        ++evaluated[prediction];
        wrong[prediction]+=prediction!=evidence.labels[fold][i];
    }
    if(erase_unreliable&&wrong[0]+wrong[1]>Count/2) {
        result.weight={0.F,0.F};
        return result;
    }
    // Compare the Jeffreys-smoothed posterior log odds with those of a
    // zero-error label on the same sample support. Sparse classes retain
    // the original weight, and confidence can only decrease.
    for(unsigned bit=0; bit<2; ++bit) {
        const auto n=evaluated[bit], e=wrong[bit];
        if(n<4)continue;
        const auto odds=std::log((n-e+.5)/(e+.5));
        result.weight[bit]=static_cast<float>(std::clamp(odds/std::log((n+.5)/.5),0.,1.));
    }
    return result;
}

} // namespace

bool supports_mild_spread_recovery(const ChannelAssumptions& a) noexcept {
    return a.delay_ms*a.margin<=wide_delay_ms && a.doppler_hz*a.margin<=wide_doppler_hz;
}

struct Receiver::Impl {
    enum class State { idle, opening, held, late, nonce, data, stopped };

    Profile profile;
    const Schedule schedule;
    const bool mild_spread;
    const bool short_bank;
    const bool core_nonce;
    const unsigned expanded_nonce_phase_ms_limit;
    const double body_look;
    IntervalSink sink;
    SymbolObserver symbols, input_observer, preamble_observer, scatter_observer;
    WaveformSettings settings;
    std::stop_token stop;
    Transform transform;
    std::array<double, observation_samples> hann{};
    std::vector<float> pcm;
    std::uint64_t pcm_first = 0, submitted_past = 0, idle_scan = 0;
    ReferenceNoise noise;
    NoiseBins tail_sum{};
    unsigned tail_count=0;
    double tail_band_max=0.;
    ModemProgress state;
    State phase = State::idle;
    std::optional<Waveform> opening, stream;
    std::optional<std::uint64_t> completion;

    std::uint64_t opening_first = 0, opening_last = 0;
    bool tape_opening = false;
    double opening_tick = 0.;
    std::array<float,observation_samples> preview_pcm{};
    std::uint64_t next_preview_tick=0;
    std::optional<std::uint64_t> preview_tick;
    std::size_t preview_fill=0;
    unsigned next_held = 0;
    Labels narrow_held_errors{};
    static constexpr std::array bank_held_clock_ppm{
        -max_clock_ppm, -.5*max_clock_ppm, 0., .5*max_clock_ppm, max_clock_ppm};
    struct BankHeldScore {unsigned errors=0, good_cells=0;};
    std::array<BankHeldScore,bank_held_clock_ppm.size()> bank_held_scores{};
    std::array<BankHeldScore,bank_held_clock_ppm.size()> short_held_scores{};
    unsigned narrow_nonce_next=0;
    std::array<float,detail::extended_waveform_nonce_bits> narrow_nonce_weights{};
    std::optional<double> pending_timing;
    Clock clock;
    double initial_period = 1.;

    std::array<float, physical_interval_bits> soft{};
    std::uint64_t group = 0, written_groups = 0;
    unsigned interval_missing = 0;
    bool lock_started=false;
    std::uint64_t lock_first_group{};
    double lock_first_tick{};
    detail::CompletionWatch completion_watch{audio_rate};
    std::uint64_t verified_past = 0;
    std::optional<std::uint64_t> absence_window;
    bool disjoint_window = true;
    ToneHoldDetector tone_hold;
    double bank_tone_reference = 0.;
    unsigned bank_tone_windows = 0, bank_sustained_windows = 0;
    double single_band_reference = 0.;
    std::array<bool,single_background_windows> single_band_history{};
    unsigned single_band_count = 0, single_band_next = 0, single_band_above = 0;

    Impl(Profile p, IntervalSink intervals, SymbolObserver observer, SymbolObserver input, SymbolObserver preamble,
         SymbolObserver scatter,
         ChannelAssumptions assumptions,
         WaveformSettings waveform, std::stop_token token)
        :profile(std::move(p)), schedule(profile),
         mild_spread(!schedule.narrow()&&supports_mild_spread_recovery(assumptions)),
         short_bank(!schedule.narrow()&&uses_short_acoustic_waveform(profile)),
         core_nonce(short_bank&&supports_core_nonce(assumptions)),
         expanded_nonce_phase_ms_limit(core_nonce?expanded_nonce_phase_limit_ms(assumptions):0),
         body_look(short_bank&&mild_spread?wide_window_offset:core_nonce?body_look_bound(assumptions):0.),
         sink(std::move(intervals)), symbols(std::move(observer)), input_observer(std::move(input)),
         preamble_observer(std::move(preamble)), scatter_observer(std::move(scatter)),
         settings(std::move(waveform)), stop(token) {
        if(!sink || !uses_bank(profile) || !valid_observations(profile) || profile.sample_rate != audio_rate)
            throw Error("Fast 125 Hz FSK requires fixed 48 kHz audio and an interval sink");
        for(unsigned i = 0; i < hann.size(); ++i)
            hann[i] = .5 - .5 * std::cos(2. * std::numbers::pi * i / hann.size());
        pcm.reserve(capture_limit());
        seed_tape_opening();
    }

    std::uint64_t past() const noexcept { return pcm_first + pcm.size(); }
    bool available(std::uint64_t first, std::size_t length) const noexcept {
        return first >= pcm_first && first <= past() && length <= past() - first;
    }
    std::uint64_t window_at(double clock_tick) const noexcept {
        return ticks(clock_tick + observation_samples / 2.);
    }
    std::uint64_t group_cell(std::uint64_t ordinal) const noexcept {
        return schedule.first_data() + ordinal * schedule.cadence_size();
    }
    std::size_t capture_limit() const noexcept {
        if(schedule.narrow())return single_pcm_limit;
        if(schedule.diverse())return diverse_pcm_limit;
        return schedule.nonce_diversity?nonce_diversity_pcm_limit:pcm_limit;
    }
    unsigned retained_lanes() const noexcept {
        return schedule.diverse()?diverse_short_bank_retained_lanes:short_bank_retained_lanes;
    }
    unsigned error_divisor() const noexcept {return schedule.diverse()?diverse_error_divisor:short_error_divisor;}
    unsigned marker_fold_size() const noexcept {return schedule.diverse()?diverse_fold_cells:terminal_fold_cells;}
    unsigned nonce_phase_start() const noexcept {
        return (schedule.diverse()?diverse_nonce_phase_first:nonce_phase_first)+schedule.preamble_extension;
    }
    unsigned nonce_fold_size() const noexcept {return schedule.diverse()?diverse_fold_cells:nonce_phase_fold_cells;}
    unsigned late_reference_first() const noexcept {
        return schedule.narrow()?schedule.late_timing():
            mild_spread||core_nonce?nonce_phase_start():nonce_reference_cells.front()+schedule.preamble_extension;
    }
    std::uint64_t late_reference_start() const noexcept {
        const auto lookback = clock_fit_radius + nonce_edges() +
            ((mild_spread || core_nonce)?samples_per_ms:0);
        return window_at(opening_tick+late_reference_first()*cell_samples-lookback);
    }
    unsigned nonce_edges() const noexcept {
        return mild_spread ? wide_nonce_edges : expanded_nonce_phase_ms_limit*samples_per_ms;
    }
    std::span<const unsigned> bank_held_cells() const noexcept {
        return schedule.diverse()?std::span<const unsigned>(diverse_held_cells):
            short_bank?std::span<const unsigned>(short_held_cells):std::span<const unsigned>(held_cells);
    }
    // Spread the same number of independent witnesses across the longer
    // opening. Keep the narrow run contiguous for its ordinal-by-ordinal
    // error counter and move all late fit/nonce support together.
    unsigned held_ordinal(unsigned slot) const noexcept {
        return slot+(schedule.narrow()?single_held_start:slot)*schedule.preamble_extension/training_cells;
    }
    bool ready(double clock_tick) const noexcept {
        return available(window_at(clock_tick), observation_samples);
    }
    double bank_held_tick(unsigned ordinal,double ppm) const noexcept {
        return opening_tick+ordinal*cell_samples*(1.+ppm*1.e-6);
    }
    double look_offset() const noexcept {return phase==State::data?body_look:wide_window_offset;}
    bool ready(double clock_tick, Aperture aperture) const noexcept {
        if(aperture != Aperture::wide)return ready(clock_tick);
        const auto extent=look_offset();
        return ready(clock_tick-extent) && ready(clock_tick+extent);
    }
    void discard(std::uint64_t until) {
        until = std::clamp(until, pcm_first, past());
        if(until == pcm_first)return;
        pcm.erase(pcm.begin(), pcm.begin() + (until - pcm_first));
        pcm_first = until;
    }

    NoiseBins powers(std::span<const float, observation_samples> samples) const {
        Spectrum bins{};
        for(unsigned n = 0; n < hann.size(); ++n)bins[n] = hann[n] * samples[n];
        transform.apply(bins, false);
        NoiseBins result{};
        // Read each lane's detector aperture from the shared transform.
        // These apertures can overlap for the denser SSB placement.
        for(unsigned lane=0;lane<schedule.groups();++lane) {
            const auto begin=schedule.center(lane)-bins_per_side;
            for(unsigned i=0;i<center_bin_step;++i)
                result[lane*center_bin_step+i]=std::norm(bins[begin+i]);
        }
        return result;
    }

    NoiseBins powers(std::uint64_t first) const {
        return powers(std::span(pcm).subspan(first-pcm_first).first<observation_samples>());
    }

    void seed_tape_opening() {
        const auto handoff=std::exchange(settings.tape_handoff,{});
        if(!handoff||!settings.epoch||handoff->opening_input_tick>onset_search_radius)return;
        constexpr auto radius=2*cell_samples;
        opening_first=subtract(handoff->opening_input_tick,radius);
        opening_last=handoff->opening_input_tick+radius;
        tape_opening=true;
        phase=State::opening;

        // Timestamp symbols are active audio. Measure the same FFT-bin
        // reference as idle acquisition only on real samples before them.
        const auto windows=std::min<std::size_t>(reference_windows,handoff->ambient_pcm.size()/observation_samples);
        if(windows<minimum_reference_windows)return;
        const auto ambient=std::span(handoff->ambient_pcm).last(windows*observation_samples);
        if(!std::ranges::all_of(ambient,[](float value){return std::isfinite(value);}))return;
        for(std::size_t window=0;window<windows;++window)
            noise.observe(powers(ambient.subspan(window*observation_samples).first<observation_samples>()));
        noise.freeze();
    }

    Scores score_bins(const NoiseBins& bins,bool normalize,Aperture aperture,const SymbolObserver& scatter={}) const {
        constexpr unsigned inner_bins=tone_bin(0,1)-center_bin(0);
        const auto limit=aperture==Aperture::tone_core?inner_bins:bins_per_side;
        Scores scores{};
        for(unsigned lane = 0; lane < schedule.groups(); ++lane) {
            const auto middle = bins_per_side+lane*center_bin_step;
            double low = 0., high = 0., reference = 0.;
            for(unsigned distance = 1; distance <= limit; ++distance) {
                low += bins[middle-distance];
                high += bins[middle+distance];
                reference += noise.mean[middle-distance] + noise.mean[middle+distance];
            }
            // Add a private lane floor to keep near-noise observations soft
            // without biasing the hard tone decision.
            const auto floor = normalize ? std::max(1.e-30, (aperture==Aperture::wide ? 1. : .5) * reference) : 1.e-30;
            scores[lane] = static_cast<float>(std::clamp(4. * std::log((high + floor) / (low + floor)), -30., 30.));
            if(scatter) {
                // Tonal evidence on either side of the pair center provides
                // the horizontal position. The center FFT bin observes
                // power in the gap independently.
                const auto pair_power=low+high;
                const auto center=bins[middle];
                if(pair_power+center>0.) {
                    const auto balance=pair_power>0.?(high-low)/pair_power:0.;
                    try {scatter({static_cast<float>(balance),static_cast<float>(center/(pair_power+center))});}
                    catch(...) {}
                }
            }
        }
        return scores;
    }

    Scores observe(double at, bool normalize, Aperture aperture = Aperture::narrow,
                   const SymbolObserver& scatter={}) const {
        const auto wide = aperture == Aperture::wide;
        const auto extent=look_offset();
        auto bins = powers(window_at(wide ? at-extent : at));
        if(wide) {
            // Two offset Hann powers retain the 31.25 Hz bin grid and the
            // 32 ms coherent length of either transform.
            const auto late = powers(window_at(at+extent));
            for(unsigned bin = 0; bin < bins.size(); ++bin)bins[bin] += late[bin];
        }
        return score_bins(bins,normalize,aperture,scatter);
    }

    void publish_input(const Scores& scores) const {
        if(!input_observer)return;
        for(unsigned lane=0;lane<schedule.groups();++lane) {
            try {input_observer({scores[lane]/30.F,0.F});} catch(...) {}
        }
    }

    void preview_preamble(std::uint64_t first,std::span<const float> samples) {
        if(!preamble_observer||phase==State::idle||phase==State::data)return;
        if(!preview_tick) {
            auto start=std::max(first,next_preview_tick);
            if(opening) {
                const auto nominal=phase==State::nonce?clock.at(0):opening_tick;
                const auto period=(phase==State::nonce?clock.period:1.)*cell_samples;
                const auto origin=nominal+observation_samples/2.;
                const auto ordinal=std::max(0.,std::ceil((start-origin)/period));
                start=ticks(origin+ordinal*period);
            }
            preview_tick=start;
        }
        const auto at=*preview_tick+preview_fill;
        if(at<first||at-first>=samples.size())return;
        const auto offset=static_cast<std::size_t>(at-first);
        const auto count=std::min(preview_pcm.size()-preview_fill,samples.size()-offset);
        std::copy_n(samples.begin()+offset,count,preview_pcm.begin()+preview_fill);
        preview_fill+=count;
        if(preview_fill==preview_pcm.size()) {
            (void)score_bins(powers(preview_pcm),true,Aperture::narrow,preamble_observer);
            preview_fill=0;
            next_preview_tick=*preview_tick+audio_rate/4;
            preview_tick.reset();
        }
    }

    template<std::size_t Count>
    std::optional<Corrections> learn_lanes(const Waveform& waveform, Domain domain, const Clock& timing,
        std::uint64_t first, const std::array<unsigned,Count>& slots, Aperture aperture = Aperture::narrow,
        bool erase_unreliable=false) const {
        static_assert(Count%2==0);
        constexpr auto per_fold=Count/2;
        std::array<LaneEvidence<per_fold>,group_count> evidence{};
        for(unsigned i=0; i<slots.size(); ++i) {
            const auto ordinal=first+slots[i];
            const auto at=timing.at(ordinal);
            if(!ready(at,aperture) || stop.stop_requested())return {};
            const auto observed=observe(at,true,aperture);
            const auto labels=expected(waveform,domain,ordinal,schedule.groups());
            for(unsigned lane=0;lane<schedule.groups();++lane) {
                evidence[lane].scores[i/per_fold][i%per_fold]=observed[lane];
                evidence[lane].labels[i/per_fold][i%per_fold]=labels[lane];
            }
        }
        Corrections corrections;
        for(unsigned lane=0;lane<schedule.groups();++lane)
            corrections[lane]=calibrate_lane(evidence[lane],erase_unreliable);
        return corrections;
    }

    std::optional<Corrections> learn_marker_lanes(const Clock& timing,std::uint64_t slot,
        Domain domain,Aperture aperture=Aperture::narrow) const {
        if(schedule.diverse())return learn_lanes(*stream,domain,timing,slot,diverse_adaptive_reference_cells,aperture);
        return learn_lanes(*stream,domain,timing,slot,adaptive_reference_cells,aperture);
    }
    std::optional<Corrections> learn_payload_lanes(const Clock& timing,std::uint64_t slot,Aperture aperture) const {
        if(schedule.diverse())return learn_lanes(*stream,Domain::timing,timing,slot,
            diverse_payload_reference_cells,aperture,true);
        return learn_lanes(*stream,Domain::timing,timing,slot,payload_reference_cells,aperture,short_bank||schedule.ssb);
    }
    float payload_score_scale(const Clock& timing,std::uint64_t slot,
        const Corrections& corrections,Aperture aperture) const {
        // Tone interference and fading can overstate the power contrast's
        // log odds. Calibrate with timing cells outside the lane fit.
        std::array<double,adaptive_reference_cells.size()*group_count> margins{};
        std::size_t count=0;
        for(const auto offset:adaptive_reference_cells) {
            const auto ordinal=slot+offset;
            const auto at=timing.at(ordinal);
            if(!ready(at,aperture)||stop.stop_requested())return 1.F;
            const auto observed=observe(at,true,aperture);
            const auto labels=expected(*stream,Domain::timing,ordinal);
            for(unsigned lane=0;lane<group_count;++lane) {
                const auto value=corrections[lane].apply(observed[lane]);
                margins[count++]=labels[lane]?value:-value;
            }
        }
        // Minimize the convex binary log loss for the known labels. The
        // bracket can attenuate overconfident metrics and preserves signs.
        double lower=0.,upper=1.;
        for(unsigned i=0;i<10;++i) {
            const auto trial=std::midpoint(lower,upper);
            double improvement=0.;
            for(const auto margin:margins)improvement+=margin/(1.+std::exp(trial*margin));
            if(improvement>0.)lower=trial;
            else upper=trial;
        }
        return static_cast<float>(std::midpoint(lower,upper));
    }
    unsigned bank_errors(double at,const Labels& wanted) const {
        const auto observed=observe(at,short_bank);
        return short_bank?strongest_errors(observed,wanted,retained_lanes()):errors(observed,wanted);
    }
    bool narrow_match(const Scores& observed,const Labels& wanted,Labels& bad,unsigned allowed) const noexcept {
        unsigned passed=0;
        for(unsigned lane=0;lane<schedule.groups();++lane) {
            const auto value=observed[lane];
            bad[lane]+=value==0.F||unsigned(value>0.F)!=wanted[lane];
            passed+=bad[lane]<=allowed;
        }
        // Permit a whole missing SSB pair. Both independently addressed
        // marker folds must retain all other pairs.
        return passed>=(schedule.ssb?schedule.groups()-1:1);
    }

    template<class Scorer>
    std::optional<Fit> scan(std::uint64_t first, std::uint64_t last, unsigned step, Scorer&& score) const {
        std::optional<Fit> best, current;
        for(auto tick = first; tick <= last; tick += step) {
            if(stop.stop_requested())return {};
            if(!score(tick)) {current.reset();continue;}
            if(!current)current = Fit{tick, tick};
            current->last = tick;
            if(!best || current->last-current->first > best->last-best->first)best = current;
        }
        return best;
    }

    std::optional<Fit> opening_fit(const Waveform& waveform, std::uint64_t anchor,
                                   std::uint64_t first, std::uint64_t last) const {
        if(schedule.narrow()) {
            // A single lane needs more time, not a weaker addressed test.
            // Up to 14 wrong bits in 96 admit a wrong address with probability
            // below 2^-39 per tested offset before the independent held cells.
            std::array<Labels,single_opening_cells> labels{};
            for(unsigned i=0;i<labels.size();++i)labels[i]=expected(waveform,Domain::opening,anchor+i+1,schedule.groups());
            const auto match=[&](auto tick) {
                Labels bad{};
                for(unsigned i=0;i<labels.size();++i) {
                    if(!narrow_match(observe(tick+(i+1)*cell_samples,false),labels[i],bad,14))return false;
                }
                return true;
            };
            const auto coarse=scan(first,last,coarse_step,match);
            if(!coarse)return {};
            return scan(std::max(first,subtract(coarse->first,coarse_step*2)),
                std::min(last,coarse->last+coarse_step*2),fine_step,match);
        }
        std::array<Labels, fit_cells.size()> refs{};
        for(unsigned k = 0; k < fit_cells.size(); ++k)refs[k] = expected(waveform, Domain::opening, anchor + fit_cells[k]);
        // At 21/168 errors, the wrong-label binomial tail for a fixed
        // retained set is below 2^-79. Charge up to eight dropped-cell
        // choices separately from the independent held observations.
        const auto allowed=short_bank?opening_checked_cells*retained_lanes()/error_divisor():
            opening_allowed_errors;
        const auto match = [&](std::uint64_t tick) {
            unsigned total = 0, worst = 0;
            for(unsigned k = 0; k < fit_cells.size(); ++k) {
                const auto bad = bank_errors(tick + fit_cells[k]*cell_samples, refs[k]);
                total += bad;
                worst = std::max(worst, bad);
                // A missing opening observation may erase one cell. It
                // cannot authorize either of the independent held folds.
                if(total - worst > allowed)return false;
            }
            return total - worst <= allowed;
        };
        const auto coarse = scan(first,last,coarse_step,match);
        if(!coarse)return {};
        return scan(std::max(first, subtract(coarse->first, coarse_step*2)),
                    std::min(last, coarse->last+coarse_step*2),fine_step,match);
    }

    void retry() {
        opening.reset();
        stream.reset();
        noise.reset();
        state.opening={};
        preview_fill=0;
        preview_tick.reset();
        phase = State::idle;
        idle_scan = past();
        discard(idle_scan);
    }

    bool idle() {
        if(!available(idle_scan, observation_samples)) {
            discard(subtract(idle_scan,onset_search_radius));
            return false;
        }
        const auto spectrum = powers(idle_scan);
        const auto power = std::accumulate(spectrum.begin(), spectrum.end(), 0.);
        // An onset proposes an opening; it never identifies a waveform or
        // moves the timing calendar without the addressed label checks.
        // The Short-style bank sums 352 distinct Hann bins. Even with FFT
        // covariance, a 1.75 ratio has an AWGN proposal bound of 1.1e-8 per
        // window against four independent reference windows.
        const auto onset_ratio=schedule.diverse()?1.5:short_bank?1.75:4.;
        if(noise.ready() && power > onset_ratio * std::max(noise.band_power, 1.e-12)) {
            noise.freeze();
            // A transient may precede the addressed opening, and a diffuse
            // fade may delay the energy rise. Search one second to either
            // side of the live onset at preamble ordinal zero.
            opening_first = std::max(pcm_first, subtract(idle_scan,onset_search_radius));
            opening_last = idle_scan + onset_search_radius;
            phase = State::opening;
        } else {
            noise.observe(spectrum);
            idle_scan += observation_samples;
            discard(subtract(idle_scan,onset_search_radius));
        }
        return true;
    }

    bool qualify_quiet_reference(const Fit& fit) {
        // Do not learn the opening itself as ambient when capture starts on
        // a signal. Keep a full cell between the measured reference and the
        // earliest fit to cover the admitted FSK differential-delay bound.
        constexpr auto windows=5U;
        constexpr auto reference_span=windows*observation_samples;
        constexpr auto guard=cell_samples;
        if(fit.first < reference_span+guard)return false;
        const auto first=fit.first-guard-reference_span;
        if(!available(first,reference_span))return false;
        ReferenceNoise recent;
        for(unsigned window=0;window<windows;++window) {
            if(stop.stop_requested())return false;
            recent.observe(powers(first+window*observation_samples));
        }
        recent.freeze();
        noise=std::move(recent);
        return true;
    }

    bool find_opening() {
        const auto last_offset=schedule.narrow()?single_opening_cells:fit_cells.back();
        if(!ready(opening_last + last_offset*cell_samples))return false;
        const bool proposed_by_tape=std::exchange(tape_opening,false);
        const auto midpoint = std::midpoint(opening_first, opening_last);
        const auto hypotheses = detail::receive_waveforms(profile, settings,
            double(submitted_past-midpoint) / audio_rate);
        // Independent epoch hypotheses are bounded by receive_waveforms.
        // An ambiguous reference is never repaired using data labels.
        std::optional<Fit> found;
        for(const auto& hypothesis : hypotheses) {
            if(stop.stop_requested())return false;
            const auto fit = opening_fit(hypothesis,0,opening_first,opening_last);
            if(!fit)continue;
            if(found) {retry();return true;}
            opening = hypothesis;
            found = fit;
        }
        if(!found) {
            // Waiting for the full fit observes samples beyond the last
            // candidate start. Preserve those untested starts so an earlier
            // transient cannot hide the next onset for any bank geometry.
            idle_scan=opening_last+1;
            // Update the ambient reference before the untested starts.
            // This avoids rescanning a sustained change in noise level.
            constexpr auto reference_span=reference_windows*observation_samples;
            const auto reference_first=subtract(idle_scan,reference_span);
            if(!proposed_by_tape&&idle_scan>=reference_span&&available(reference_first,reference_span)) {
                for(auto tick=reference_first;tick<idle_scan;tick+=observation_samples)
                    noise.observe(powers(tick));
            }
            discard(idle_scan);
            phase=State::idle;
            preview_fill=0;
            preview_tick.reset();
        } else {
            if(!proposed_by_tape&&!qualify_quiet_reference(*found)) {
                retry();
                return true;
            }
            if(stop.stop_requested())return false;
            opening_tick = found->midpoint();
            state.opening.stage=OpeningStage::timing_candidate;
            preview_fill=0;
            preview_tick.reset();
            if(preamble_observer||input_observer)
                publish_input(observe(opening_tick,true,Aperture::narrow,preamble_observer));
            next_held=0;
            narrow_held_errors.fill(0);
            bank_held_scores.fill({});
            short_held_scores.fill({});
            phase = State::held;
            discard(window_at(schedule.narrow()?opening_tick+held_ordinal(single_held_start)*cell_samples:
                bank_held_tick(held_ordinal(bank_held_cells().front()),bank_held_clock_ppm.front())));
        }
        return true;
    }

    bool verify_held() {
        if(schedule.narrow()) {
            const auto slot=single_held_start+next_held;
            const auto ordinal=held_ordinal(slot);
            const auto at=opening_tick+ordinal*cell_samples;
            if(!ready(at)) {
                discard(window_at(at));
                return false;
            }
            const auto scores=observe(at,false,Aperture::narrow,preamble_observer);
            publish_input(scores);
            if(!narrow_match(scores,expected(*opening,Domain::opening,ordinal,schedule.groups()),narrow_held_errors,24))retry();
            else if(slot+1==single_held_end) {
                phase=State::late;
                state.opening.stage=OpeningStage::tracking;
                discard(late_reference_start());
            } else {
                ++next_held;
                discard(window_at(at+cell_samples));
            }
            return true;
        }
        const auto cells=bank_held_cells();
        const auto slot=cells[next_held];
        const auto ordinal=held_ordinal(slot);
        if(!ready(bank_held_tick(ordinal,bank_held_clock_ppm.back()))) {
            discard(window_at(bank_held_tick(ordinal,bank_held_clock_ppm.front())));
            return false;
        }
        const auto labels=expected(*opening,Domain::opening,ordinal);
        const auto primary=std::ranges::find(held_cells,slot)!=held_cells.end();
        const SymbolObserver no_scatter;
        for(std::size_t i=0;i<bank_held_scores.size();++i) {
            const bool display=bank_held_clock_ppm[i]==0.;
            const auto scores=observe(bank_held_tick(ordinal,bank_held_clock_ppm[i]),short_bank,
                Aperture::narrow,display?preamble_observer:no_scatter);
            if(display)publish_input(scores);
            const auto bad=short_bank?strongest_errors(scores,labels,retained_lanes()):errors(scores,labels);
            if(primary) {
                bank_held_scores[i].errors+=bad;
                bank_held_scores[i].good_cells+=bad<=4;
            }
            if(short_bank) {
                short_held_scores[i].errors+=bad;
                short_held_scores[i].good_cells+=bad<=4;
            }
        }
        // A single clock hypothesis must account for all six held cells.
        // For Short, 18/144 gives a wrong-label tail below 2^-68
        // for each clock hypothesis.
        const unsigned allowed_errors = short_bank?held_cells.size()*retained_lanes()/error_divisor():
            mild_spread?20:16;
        if(++next_held != cells.size()) {
            discard(window_at(bank_held_tick(held_ordinal(cells[next_held]),bank_held_clock_ppm.front())));
        } else {
            const bool primary= !schedule.diverse()&&std::ranges::any_of(bank_held_scores,[&](const auto& score) {
                return score.errors<=allowed_errors&&score.good_cells>=5;
            });
            const bool additional=short_bank&&std::ranges::any_of(short_held_scores,[&](const auto& score) {
                const auto count=bank_held_cells().size();
                return score.errors<=count*retained_lanes()/error_divisor()&&
                    (schedule.diverse()||score.good_cells>=10U);
            });
            // Original opening + held tails are 2^-(79.894+68.830).
            // Diverse opening + 22 held cells give 2^-(38.533+114.426).
            // Widening the narrow opening aperture to two seconds adds
            // at most a factor of four in tested phase offsets.
            // Its aggregate check already bounds false addresses; a separate
            // good-cell minimum would reject valid frequency/time diversity.
            if(!primary&&!additional)retry();
            else {
                phase=State::late;
                state.opening.stage=OpeningStage::tracking;
                discard(late_reference_start());
            }
        }
        return true;
    }

    bool fit_clock() {
        const auto anchor=schedule.late_timing();
        const auto target = ticks(opening_tick + anchor*cell_samples);
        const auto last_offset=schedule.narrow()?single_opening_cells:fit_cells.back();
        if(!ready(target + clock_fit_radius + last_offset*cell_samples)) {
            discard(late_reference_start());
            return false;
        }
        const auto fitted = opening_fit(*opening,anchor,subtract(target,clock_fit_radius),
            target+clock_fit_radius);
        if(!fitted) {retry();return true;}
        // A finite plateau can bias the inferred ppm on this short baseline.
        // Keep the fit inside the declared outer receiver clock envelope.
        const auto rate_low = 1./(1.+max_clock_ppm*1.e-6);
        const auto rate_high = 1./(1.-max_clock_ppm*1.e-6);
        const auto fitted_period = (fitted->midpoint()-opening_tick)/(anchor*cell_samples);
        clock = {anchor, fitted->midpoint(), std::clamp(fitted_period, rate_low, rate_high)};
        initial_period = clock.period;
        phase = State::nonce;
        state.opening.clock_error_ppm=clock.ppm();
        preview_fill=0;
        preview_tick.reset();
        const auto extra = nonce_edges();
        narrow_nonce_next=0;
        discard(window_at(clock.at(schedule.narrow()?schedule.training_size():late_reference_first())-extra));
        return true;
    }

    std::optional<detail::WireNonce> decode_nonce(const Clock& timing, Aperture aperture,
                                                  bool extended=false) const {
        const auto first=schedule.training_size();
        if(!ready(timing.at(first),aperture) || !ready(timing.at(schedule.first_data()-1),aperture))
            return {};
        std::array<Scores,diverse_nonce_cells> observations{};
        for(unsigned ordinal=first;ordinal<schedule.first_data();++ordinal) {
            if(stop.stop_requested())return {};
            observations[ordinal-first]=observe(timing.at(ordinal),true,aperture);
        }
        std::optional<Corrections> calibration;
        if(short_bank)
            calibration=learn_lanes(*opening,Domain::opening,timing,schedule.preamble_extension,nonce_reference_cells,aperture,true);
        const auto decode=[&](bool correct) -> std::optional<detail::WireNonce> {
            std::array<float,detail::waveform_nonce_bits> weights{};
            for(unsigned ordinal=first;ordinal<schedule.first_data();++ordinal) {
                for(unsigned lane=0; lane<group_count; ++lane) {
                    const auto bit=schedule.nonce_bit(ordinal-first,lane);
                    if(bit==weights.size()||(short_bank&&calibration&&(*calibration)[lane].erased()))continue;
                    const auto mask=opening->label(Domain::nonce,ordinal,lane,1);
                    auto value=observations[ordinal-first][lane];
                    if(correct)value=(*calibration)[lane].apply(value);
                    if(schedule.nonce_observations()>1)weights[bit]+=mask?-value:value;
                    else weights[bit]=mask?-value:value;
                }
            }
            if(schedule.nonce_observations()>1||aperture != Aperture::narrow||extended)
                return detail::decode_waveform_nonce_gmd(weights,stop);
            return detail::decode_waveform_nonce(weights);
        };
        if(const auto nonce=decode(false))return nonce;
        if(!short_bank)calibration=learn_lanes(*opening,Domain::opening,timing,schedule.preamble_extension,nonce_reference_cells,aperture);
        if(calibration)return decode(true);
        return {};
    }

    std::optional<NoncePhase> measure_nonce_phase(const Clock& timing, Aperture aperture) const {
        const auto corrections=learn_lanes(*opening,Domain::opening,timing,schedule.preamble_extension,nonce_reference_cells,aperture);
        if(!corrections)return {};
        NoncePhase result{timing,0,0.};
        // These two addressed folds are separate from the opening gates,
        // clock fit, and lane calibration. A wrong address passes both
        // 29/256 gates with probability below 2^-257 per phase candidate.
        // The core uses the same received-only lane selection as DATA's
        // independent marker gate. Both 24/192 tests together are below
        // 2^-180 under the independent wrong-address sign model. Diversity
        // uses two disjoint 18-cell folds, each allowing 64/324 wrong labels:
        // together below 2^-190. Neither fold trains lane calibration.
        const bool core=aperture==Aperture::tone_core||schedule.diverse();
        for(unsigned fold=0;fold<2;++fold) {
            unsigned errors=0;
            for(unsigned cell=0;cell<nonce_fold_size();++cell) {
                const auto slot=nonce_phase_start()+fold*nonce_fold_size()+cell;
                if(!ready(timing.at(slot),aperture) || stop.stop_requested())return {};
                auto observed=observe(timing.at(slot),true,aperture);
                const auto labels=expected(*opening,Domain::opening,slot);
                for(unsigned lane=0;lane<group_count;++lane) {
                    const auto value=(*corrections)[lane].apply(observed[lane]);
                    observed[lane]=value;
                    if(!core) {
                        errors+=value==0.F || unsigned(value>0.F)!=labels[lane];
                        result.log_loss+=std::log1p(std::exp((labels[lane]?-value:value)/4.));
                    }
                }
                if(core)errors+=strongest_errors(observed,labels,retained_lanes());
            }
            const auto allowed=core?nonce_fold_size()*retained_lanes()/error_divisor():
                adaptive_marker_errors;
            if(errors>allowed)return {};
            result.errors+=errors;
        }
        return result;
    }

    NonceRecovery recover_nonce(Clock& selected,Aperture aperture,bool expanded=false) const {
        std::array<NoncePhase,expanded_nonce_phase_ms.size()> ranked{};
        unsigned qualified=0;
        const auto phases=expanded?std::span<const int>(expanded_nonce_phase_ms):std::span<const int>(nonce_phase_ms);
        for(const auto offset_ms:phases) {
            if(expanded&&unsigned(std::abs(offset_ms))>expanded_nonce_phase_ms_limit)continue;
            auto timing=clock;
            timing.tick+=offset_ms*double(samples_per_ms);
            if(const auto candidate=measure_nonce_phase(timing,aperture))ranked[qualified++]=*candidate;
        }
        auto candidates=std::span(ranked).first(qualified);
        // Test core candidates in fixed near-zero order. The separate
        // addressed folds authorize the trials without ranking the phase.
        if(aperture==Aperture::wide)std::ranges::stable_sort(candidates,[](const auto& a,const auto& b) {
            return std::pair{a.errors,a.log_loss}<std::pair{b.errors,b.log_loss};
        });
        std::optional<detail::WireNonce> nonce;
        for(const auto& candidate:candidates) {
            if(stop.stop_requested())return {};
            // Independently verified tone-core phase may still benefit
            // from the energy in the full set of bins for nonce decoding.
            const auto decoded=decode_nonce(candidate.timing,expanded?Aperture::narrow:aperture,expanded);
            if(!decoded)continue;
            if(nonce && *nonce!=*decoded)return {std::nullopt,true};
            if(!nonce) {
                nonce=decoded;
                selected=candidate.timing;
            }
        }
        return {nonce};
    }

    static double single_band_power(const NoiseBins& bins) {
        return std::accumulate(bins.begin(),bins.begin()+center_bin_step,0.);
    }

    void begin_data() {
        verified_past=ticks(clock.at(schedule.first_data()));
        completion_watch.arm(verified_past);
        bank_tone_reference=6./5.;
        single_band_reference=center_bin_step*1.e-16*window_energy;
        for(unsigned i=0;i<noise.populated;++i) {
            if(schedule.single)
                single_band_reference=std::max(single_band_reference,single_band_power(noise.measurements[i]));
            else
                bank_tone_reference=std::max(bank_tone_reference,bank_tone_contrast(noise.measurements[i],schedule.groups()));
        }
        phase=State::data;
    }

    void break_lock() noexcept {
        lock_started=false;
        if(state.waveform_timing)state.waveform_timing->locked_samples=0;
    }

    void note_lock(std::uint64_t at_group,double at) noexcept {
        if(!state.waveform_timing)return;
        if(!lock_started||at_group!=lock_first_group+1) {
            lock_started=true;
            lock_first_group=at_group;
            lock_first_tick=at;
            state.waveform_timing->locked_samples=0;
            return;
        }
        lock_first_group=at_group;
        const auto elapsed=std::max(0.,at-lock_first_tick-2.*cadence_fit_radius);
        state.waveform_timing->locked_samples=elapsed>=double(std::numeric_limits<std::uint64_t>::max())?
            std::numeric_limits<std::uint64_t>::max():static_cast<std::uint64_t>(std::floor(elapsed));
    }

    bool establish_nonce() {
        if(schedule.narrow()) {
            if(narrow_nonce_next<schedule.nonce_size()) {
                const auto slot=schedule.training_size()+narrow_nonce_next;
                const auto at=clock.at(slot);
                if(!ready(at))return false;
                const auto observed=observe(at,true);
                for(unsigned lane=0;lane<schedule.groups();++lane) {
                    const auto mask=opening->label(Domain::nonce,slot,lane,1);
                    narrow_nonce_weights[schedule.nonce_bit(narrow_nonce_next,lane)]=mask?-observed[lane]:observed[lane];
                }
                ++narrow_nonce_next;
                discard(window_at(narrow_nonce_next<schedule.nonce_size()?clock.at(slot+1):
                    clock.at(schedule.first_data())-cadence_fit_radius));
                return true;
            }
            const auto count=schedule.nonce_size()*schedule.groups();
            const auto nonce=detail::decode_waveform_nonce_gmd(std::span(narrow_nonce_weights).first(count),stop);
            if(stop.stop_requested())return false;
            if(!nonce)retry();
            else {
                stream=opening->with_nonce(*nonce);
                opening.reset();
                state.acquired=true;
                state.clock_error_ppm=clock.ppm();
                state.waveform_timing=WaveformTiming{stream->epoch(),*nonce,clock.at(0),0};
                begin_data();
            }
            return true;
        }
        const auto extra = nonce_edges();
        if(!ready(clock.at(schedule.first_data()-1)+extra))return false;
        auto selected=clock;
        auto nonce=decode_nonce(clock,Aperture::narrow);
        bool conflicting=false;
        if(!nonce && mild_spread && !stop.stop_requested()) {
            const auto recovered=recover_nonce(selected,Aperture::wide);
            nonce=recovered.nonce;
            conflicting=recovered.conflicting;
        }
        if(!nonce && !conflicting && core_nonce && !stop.stop_requested()) {
            const auto core=recover_nonce(selected,Aperture::tone_core);
            nonce=core.nonce;
            if(!nonce&&!core.conflicting)
                nonce=recover_nonce(selected,Aperture::tone_core,true).nonce;
        }
        if(stop.stop_requested())return false;
        if(!nonce) {
            retry();
        } else {
            clock=selected;
            stream = opening->with_nonce(*nonce);
            opening.reset();
            state.acquired = true;
            state.clock_error_ppm = clock.ppm();
            state.waveform_timing=WaveformTiming{stream->epoch(),*nonce,clock.at(0),0};
            begin_data();
            discard(window_at(clock.at(schedule.first_data())-cadence_fit_radius));
        }
        return true;
    }

    bool cadence_ready(std::uint64_t ordinal, unsigned cells, unsigned extra) const noexcept {
        return ready(clock.at(ordinal+cells-1)+extra);
    }

    std::optional<double> verify_cadence(std::uint64_t slot, Domain domain, std::uint64_t radius) const {
        if(schedule.narrow()) {
            std::array<Labels,single_marker_cells> word{};
            for(unsigned i=0;i<schedule.marker_size();++i)word[i]=expected(*stream,domain,slot+i,schedule.groups());
            const auto period=clock.period*cell_samples;
            const auto pred=clock.at(slot);
            const auto start=ticks(pred);
            const auto fold=schedule.marker_size()/2;
            const auto allowed=schedule.ssb?schedule.marker_size()/10:single_marker_allowed_errors;
            const auto match=[&](double at,unsigned offset) {
                Labels bad{};
                for(unsigned i=offset;i<offset+fold;++i) {
                    const auto instant=at+i*period;
                    if(!ready(instant)||stop.stop_requested())return false;
                    if(!narrow_match(observe(instant,false),word[i],bad,allowed))return false;
                }
                return true;
            };
            // The second fold is disjoint from every fit sample. The one
            // pair requires 56/64 in each fold. The four- and eight-pair
            // banks require 26/32 and 13/16 per retained pair respectively.
            if(match(pred,0)&&match(pred,fold))return pred;
            const auto rough=scan(subtract(start,radius),start+radius,coarse_step,
                [&](auto at){return match(at,0);});
            if(rough&&match(rough->midpoint(),fold))return rough->midpoint();
            return {};
        }
        std::array<Labels, diverse_fold_cells> nominated{}, held{};
        for(unsigned i = 0; i < marker_fold_size(); ++i) {
            nominated[i] = expected(*stream, domain, slot+i);
            held[i] = expected(*stream, domain, slot+schedule.marker_size()-marker_fold_size()+i);
        }
        // Short accepts up to 24/192 wrong labels in each disjoint fold,
        // below 2^-90 per fold. Diversity accepts 64/324 in each disjoint
        // 18-cell fold, below 2^-95 per fold. Bulk uses all 256 labels/16.
        const auto allowed_errors=short_bank?marker_fold_size()*retained_lanes()/error_divisor():
            terminal_fold_cells*group_count/marker_error_divisor;
        const auto period = clock.period * cell_samples;
        const auto pred = clock.at(slot);
        const auto start = ticks(pred);
        const auto match = [&](double at, unsigned offset, const auto& words) {
            unsigned bad = 0;
            for(unsigned i = 0; i < marker_fold_size(); ++i) {
                const auto observation = at+(offset+i)*period;
                if(!ready(observation))return false;
                bad += bank_errors(observation,words[i]);
                if(bad > allowed_errors)return false;
            }
            return true;
        };
        // Ordinary correctly predicted cadences avoid a broad search. If
        // observed transition edges disagree, center a local marker-only fit.
        const auto direct = match(pred,0,nominated);
        const auto rough = scan(subtract(start,radius),start+radius,coarse_step,
            [&](auto start) {return match(start,0,nominated);});
        if(!rough && !direct)return {};
        const auto at = rough ? rough->midpoint() : pred;
        if(match(at,schedule.marker_size()-marker_fold_size(),held))return at;
        if(direct && match(pred,schedule.marker_size()-marker_fold_size(),held))return pred;
        return {};
    }

    std::optional<double> verify_adaptive_marker(std::uint64_t slot, Domain domain, std::uint64_t radius) const {
        if(schedule.narrow())return {};
        std::array<Labels,diverse_fold_cells> nominated{},held{};
        const auto held_start=schedule.marker_size()-marker_fold_size();
        for(unsigned i=0; i<marker_fold_size(); ++i) {
            nominated[i]=expected(*stream,domain,slot+i);
            held[i]=expected(*stream,domain,slot+held_start+i);
        }
        const auto pred=clock.at(slot);
        const auto start=ticks(pred);
        const auto allowed=short_bank?marker_fold_size()*retained_lanes()/error_divisor():
            adaptive_marker_errors;
        const auto compare=[&](const Clock& timing,const Corrections& corrections,unsigned offset,const auto& words) {
            unsigned count=0;
            for(unsigned i=0; i<marker_fold_size(); ++i) {
                const auto at=timing.at(slot+offset+i);
                if(!ready(at) || stop.stop_requested())return false;
                auto observed=observe(at,true);
                for(unsigned lane=0; lane<group_count; ++lane)observed[lane]=corrections[lane].apply(observed[lane]);
                if(short_bank)count+=strongest_errors(observed,words[i],retained_lanes());
                else for(unsigned lane=0; lane<group_count; ++lane)
                    count+=observed[lane]==0.F||unsigned(observed[lane]>0.F)!=words[i][lane];
                if(count>allowed)return false;
            }
            return true;
        };
        const auto classify=[&](double at,bool verify_held) {
            const Clock timing{slot,at,clock.period};
            const auto corrections=learn_marker_lanes(timing,slot,domain);
            if(!corrections || !compare(timing,*corrections,0,nominated))return false;
            // Both verification folds are excluded from adaptive training.
            // Short admits 24/192 and bulk 29/256, with wrong-word
            // probabilities below 2^-90 and 2^-128 per fold, respectively.
            // Diversity uses 64/324 (below 2^-95) in each 18-cell fold.
            return !verify_held || compare(timing,*corrections,held_start,held);
        };
        const auto rough=scan(subtract(start,radius),start+radius,coarse_step,
            [&](auto at){return classify(at,false);});
        if(rough && classify(rough->midpoint(),true))return rough->midpoint();
        if(classify(pred,true))return pred;
        return {};
    }

    bool wide_body_enabled() const noexcept {return body_look>0.;}

    std::optional<Clock> fit_wide_body(const Clock& nominal) const {
        const auto allowed=marker_fold_size()*retained_lanes()/error_divisor();
        const auto errors=[&](const Clock& timing,const Corrections& fitted,unsigned offset) {
            unsigned total=0;
            double loss=0.;
            for(unsigned i=0;i<marker_fold_size();++i) {
                const auto ordinal=timing.cell+offset+i;
                const auto at=timing.at(ordinal);
                if(!ready(at,Aperture::wide)||stop.stop_requested())return std::pair{allowed+1,std::numeric_limits<double>::infinity()};
                auto received=observe(at,true,Aperture::wide);
                const auto wanted=expected(*stream,Domain::timing,ordinal);
                for(unsigned lane=0;lane<group_count;++lane) {
                    auto& value=received[lane];
                    value=fitted[lane].apply(value);
                    // The calibrated score is clipped to ±30. Use its
                    // finite signed log loss only to break hard-error ties
                    // in the added geometry, before the independent fold.
                    if(!mild_spread)loss+=std::log1p(std::exp((wanted[lane]?-value:value)/4.));
                }
                total+=strongest_errors(received,wanted,retained_lanes());
                if(total>allowed)break;
            }
            return std::pair{total,loss};
        };
        auto best=std::pair{allowed+1,std::numeric_limits<double>::infinity()};
        std::optional<Clock> selected;
        Corrections best_fit{};
        // Fit tone balance on the middle cells. Rank bounded phases on
        // the first addressed fold and authorize a single best phase on
        // the last disjoint fold. Neither step reads DATA decisions.
        for(const auto offset:nonce_phase_ms) {
            if(stop.stop_requested())return {};
            auto timing=nominal;
            timing.tick+=offset*double(samples_per_ms);
            if(!ready(timing.at(timing.cell+schedule.cadence_size()-1),Aperture::wide))continue;
            const auto fitted=learn_marker_lanes(timing,timing.cell,Domain::timing,Aperture::wide);
            if(!fitted)continue;
            const auto score=errors(timing,*fitted,0);
            if(score.first<=allowed&&score<best) {
                best=score;
                selected=timing;
                best_fit=*fitted;
            }
        }
        if(selected&&errors(*selected,best_fit,schedule.marker_size()-marker_fold_size()).first<=allowed)return selected;
        return {};
    }

    void write_group(std::optional<double> at) {
        const auto count=schedule.data_size()*schedule.groups();
        const auto first=written_groups%schedule.interval_cadences()*schedule.data_size();
        if(at) {
            const auto slot = group_cell(written_groups);
            const auto period = clock.period*cell_samples;
            const Clock nominal{slot,*at,clock.period};
            const auto wide=wide_body_enabled()?fit_wide_body(nominal):std::nullopt;
            const auto aperture=wide?Aperture::wide:Aperture::narrow;
            const auto timing=wide.value_or(nominal);
            const auto corrections=schedule.single?Corrections{}:
                learn_payload_lanes(timing,slot,aperture).value_or(Corrections{});
            const auto scale=short_bank&&!schedule.diverse()?payload_score_scale(timing,slot,corrections,aperture):1.F;
            for(unsigned k = 0; k < schedule.data_size(); ++k) {
                if(stop.stop_requested())return;
                const auto physical=slot+schedule.marker_size()+k;
                const auto observed=observe(timing.at(physical),true,aperture,scatter_observer);
                for(unsigned lane = 0; lane < schedule.groups(); ++lane) {
                    const auto mask = stream->label(Domain::data,physical,lane,1);
                    const auto value=scale*corrections[lane].apply(observed[lane]);
                    if(schedule.diverse())soft[schedule.data_bit(first+k,lane)]+=mask?-value:value;
                    else soft[schedule.data_bit(first+k,lane)]=mask?-value:value;
                    if(symbols&&value!=0.F) {
                        try { symbols({value>0.F?1.F:-1.F,0.F}); } catch(...) {}
                    }
                }
            }
            state.symbols+=count;
            state.last_present_signal=ReceivedSignalRange{ticks(*at+schedule.marker_size()*period),
                ticks(*at+schedule.cadence_size()*period)};
        } else {
            if(!schedule.diverse())
                for(unsigned k=0;k<schedule.data_size();++k)
                    for(unsigned lane=0;lane<schedule.groups();++lane)
                        soft[schedule.data_bit(first+k,lane)]=0.F;
            ++interval_missing;
        }
        if(++written_groups%schedule.interval_cadences()==0) {
            ++state.intervals;
            state.erased_intervals+=interval_missing==schedule.interval_cadences();
            sink(soft);
            interval_missing = 0;
            if(schedule.diverse())soft.fill(0.F);
        }
    }
    void drain_erasures(std::uint64_t until) {
        while(written_groups < until && !stop.stop_requested())write_group({});
    }

    void update_clock(std::uint64_t slot, double at) {
        // Markers chiefly update the near phase. An affine fit over the
        // opening dominates short plateaus and guards against clock jumps.
        const auto delta = (at-clock.at(slot))/3.;
        const auto min_advance=schedule.cadence_size()*cell_samples;
        const auto per_cell = std::clamp(clock.period + delta/(16.*min_advance),
            std::max(initial_period-50.e-6,1./(1.+max_clock_ppm*1.e-6)),
            std::min(initial_period+50.e-6,1./(1.-max_clock_ppm*1.e-6)));
        clock = {slot, clock.at(slot)+delta, per_cell};
        state.clock_error_ppm = clock.ppm();
    }

    void finish(std::uint64_t end) {
        completion=end;
        phase=State::stopped;
        state.physical_complete=true;
    }

    void begin_absence() {
        // The watch needs observed support. Roundoff near a marker aperture
        // may already have released a few samples preceding the search.
        if(verified_past<pcm_first)completion_watch.arm(pcm_first);
        absence_window=std::max(verified_past,pcm_first);
        disjoint_window=true;
        tone_hold={};
        bank_tone_windows=bank_sustained_windows=0;
        single_band_count=single_band_next=single_band_above=0;
        tail_sum.fill(0.); tail_count=0; tail_band_max=0.;
    }

    void lower_tail_reference(const NoiseBins& bins) {
        if(!disjoint_window)return;
        constexpr unsigned windows=64;
        for(unsigned i=0;i<bins.size();++i)tail_sum[i]+=bins[i];
        if(schedule.single)tail_band_max=std::max(tail_band_max,single_band_power(bins));
        if(++tail_count<windows)return;
        NoiseBins mean{};
        for(unsigned i=0;i<mean.size();++i)mean[i]=tail_sum[i]/windows;
        // Bound the bins, updates and observed quiet apertures over a 90 s
        // horizon under stationary complex-Gaussian FFT noise. These bounds
        // do not establish universal confidence for other noise processes.
        constexpr double updates=1.+static_cast<double>(detail::completion_degraded_seconds)*audio_rate/
            (windows*observation_samples);
        const auto target=std::log(.01/(updates*mean.size()))/windows;
        double lo=0.,hi=1.;
        for(unsigned i=0;i<32;++i) {
            const auto mid=std::midpoint(lo,hi);
            if(std::log(mid)+1.-mid<target)lo=mid;else hi=mid;
        }
        constexpr double compared=static_cast<double>(detail::completion_degraded_seconds)*audio_rate/quiet_stride;
        const auto multiplier=std::log(compared*mean.size()/1.e-4)/lo;
        for(unsigned i=0;i<noise.mean.size();++i) {
            noise.mean[i]=std::min(noise.mean[i],mean[i]);
            noise.upper[i]=std::min(noise.upper[i],multiplier*std::max(mean[i],1.e-16*window_energy));
        }
        if(schedule.single)single_band_reference=std::min(single_band_reference,tail_band_max);
        else bank_tone_reference=std::min(bank_tone_reference,bank_tone_contrast(mean,schedule.groups()));
        tail_sum.fill(0.);tail_count=0;tail_band_max=0.;
    }

    bool single_band_activity(const NoiseBins& bins) {
        if(disjoint_window) {
            if(single_band_count==single_band_history.size())
                single_band_above-=single_band_history[single_band_next];
            else
                ++single_band_count;
            const bool above=single_band_power(bins)>single_band_reference;
            single_band_history[single_band_next]=above;
            single_band_above+=above;
            single_band_next=(single_band_next+1)%single_band_history.size();
        }
        // A weak legal tone may sit below each individual bin threshold.
        // Account for the finite baseline using ranks of disjoint apertures.
        double probability=1.;
        const auto total=single_band_count+noise.populated;
        for(unsigned i=0;i<noise.populated;++i)
            probability*=double(total-single_band_above-i)/(total-i);
        return probability<=.01;
    }

    bool bank_band_activity(const NoiseBins& bins) {
        const auto contrast=bank_tone_contrast(bins,schedule.groups());
        const bool tone_rich=contrast>4.*bank_tone_reference;
        const bool sustained_tone=contrast>2.*bank_tone_reference;
        if(disjoint_window) {
            bank_tone_windows=tone_rich?std::min(bank_tone_windows+1,bank_tone_activity_windows):0;
            bank_sustained_windows=sustained_tone?
                std::min(bank_sustained_windows+1,bank_sustained_tone_windows):0;
        }
        // Keep the acquisition and holdover tone guards even when the
        // addressed words fail. A candidate at the current aperture also
        // vetoes absence while its disjoint-aperture persistence is unknown.
        return sustained_tone||bank_tone_windows>=bank_tone_activity_windows||
            bank_sustained_windows>=bank_sustained_tone_windows;
    }

    void observe_absence() {
        if(!absence_window)return;
        auto& first=*absence_window;
        while(available(first,observation_samples) && !stop.stop_requested()) {
            const auto bins=powers(first);
            using Lock=detail::CompletionWatch::Lock;
            auto evidence=Lock::possible;
            if(noise.ready()) {
                lower_tail_reference(bins);
                const auto count=schedule.groups()*center_bin_step;
                bool peak=false;
                for(unsigned i=0;i<count;++i)peak|=bins[i]>noise.upper[i];
                const bool band=schedule.single?single_band_activity(bins):bank_band_activity(bins);
                if(!peak&&!band)evidence=Lock::unlocked;
            }
            // With no measured reference, these actual apertures still
            // distinguish held tone transitions from unconfirmed lock.
            // They cannot supply evidence for the shorter quiet fallback.
            // A contaminated reference must not suppress physically held
            // tone decisions; the detector still requires tone contrast and
            // sustained transitions before it confirms lock.
            static const NoiseBins no_noise{};
            const bool held=tone_hold.observe(bins,no_noise,schedule.groups());
            if(held)evidence=Lock::locked;
            if(completion_watch.observe(first+observation_samples,evidence)) {
                finish(first+observation_samples);
                return;
            }
            first+=quiet_stride;
            disjoint_window=!disjoint_window;
        }
    }

    bool data() {
        const auto slot=group_cell(group);
        // Round fractional look support outward on the PCM ring.
        const auto body_edges=wide_body_enabled()?std::ceil(nonce_phase_radius+body_look):0.;
        const auto marker_first=window_at(clock.at(slot)-cadence_fit_radius-body_edges);
        discard(std::min(marker_first,absence_window.value_or(verified_past)));

        const bool interval_boundary=group%schedule.interval_cadences()==0;
        if(!pending_timing) {
            const auto search_ready=cadence_ready(slot,schedule.marker_size(),cadence_fit_radius);
            if(!search_ready && (!interval_boundary || !cadence_ready(slot,schedule.marker_size(),0))) {
                observe_absence();
                return false;
            }
            auto timing=verify_cadence(slot,Domain::timing,cadence_fit_radius);
            auto terminal=interval_boundary?verify_cadence(slot,Domain::terminal,cadence_fit_radius):std::nullopt;
            if(!timing && !terminal && !stop.stop_requested())
                timing=verify_adaptive_marker(slot,Domain::timing,cadence_fit_radius);
            if(!schedule.narrow() && interval_boundary && !timing && !terminal && !stop.stop_requested())
                terminal=verify_adaptive_marker(slot,Domain::terminal,cadence_fit_radius);
            if(stop.stop_requested())return false;
            if(terminal && !timing) {
                drain_erasures(group);
                if(stop.stop_requested())return false;
                const auto last=*terminal+(schedule.marker_size()-1)*clock.period*cell_samples;
                finish(window_at(last)+observation_samples);
                return true;
            }
            // Positive held terminal apertures are already measured. Missing
            // or conflicting candidates need the complete local search before
            // becoming absent evidence.
            if(!search_ready) {
                observe_absence();
                return false;
            }
            if(!timing || terminal) {
                break_lock();
                if(!absence_window)begin_absence();
                ++group;
                return true;
            }
            // A verified timing marker is positive evidence from the servo.
            // Leave the following DATA in place until all its apertures arrive.
            const auto last=*timing+(schedule.marker_size()-1)*clock.period*cell_samples;
            const auto marker_past=window_at(last)+observation_samples;
            if(completion_watch.observe(marker_past,detail::CompletionWatch::Lock::locked)) {
                finish(marker_past);
                return true;
            }
            absence_window.reset();
            pending_timing=timing;
        }

        const auto timing=*pending_timing;
        const auto last=timing+(schedule.cadence_size()-1)*clock.period*cell_samples;
        if(!ready(last+body_edges))return false;
        const auto data_past=window_at(last)+observation_samples;
        if(completion_watch.observe(data_past,detail::CompletionWatch::Lock::locked)) {
            finish(data_past);
            return true;
        }
        drain_erasures(group);
        if(stop.stop_requested())return false;
        write_group(timing);
        if(stop.stop_requested())return false;
        note_lock(group,timing);
        verified_past=data_past;
        update_clock(slot,timing);
        pending_timing.reset();
        ++group;
        return true;
    }

    bool advance() {
        switch(phase) {
        case State::idle:return idle();
        case State::opening:return find_opening();
        case State::held:return verify_held();
        case State::late:return fit_clock();
        case State::nonce:return establish_nonce();
        case State::data:return data();
        case State::stopped:return false;
        }
        return false;
    }

    std::size_t consume(std::span<const float> samples) {
        if(phase == State::stopped || stop.stop_requested())return 0;
        const auto first=past();
        submitted_past = first+samples.size();
        std::size_t consumed = 0;
        while(consumed < samples.size() && phase != State::stopped && !stop.stop_requested()) {
            const auto count=std::min({samples.size()-consumed,std::size_t{2048},capture_limit()-pcm.size()});
            if(!count) {
                phase = State::stopped;
                state.failure = "Fast parallel FSK exhausted its capture window";
                break;
            }
            const auto fresh = samples.subspan(consumed,count);
            if(!std::ranges::all_of(fresh,[](float value) {return std::isfinite(value);})) {
                phase = State::stopped;
                state.failure = "Fast parallel FSK observed nonfinite input";
                break;
            }
            preview_preamble(past(),fresh);
            pcm.insert(pcm.end(),fresh.begin(),fresh.end());
            consumed += count;
            while(!stop.stop_requested() && advance()) {}
        }
        if(completion)consumed=std::min<std::uint64_t>(consumed,std::max(first,*completion)-first);
        return consumed;
    }
};

Receiver::Receiver(Profile p, IntervalSink sink, SymbolObserver symbols, SymbolObserver input,
                   ChannelAssumptions assumptions,
                   WaveformSettings settings, std::stop_token stop, SymbolObserver preamble, SymbolObserver scatter)
    :impl_(std::make_unique<Impl>(std::move(p),std::move(sink),std::move(symbols),std::move(input),std::move(preamble),
        std::move(scatter),assumptions,std::move(settings),stop)) {}
Receiver::~Receiver() = default;
std::size_t Receiver::consume(std::span<const float> samples) { return impl_->consume(samples); }
void Receiver::finish() noexcept { impl_->phase = Impl::State::stopped; }
const ModemProgress& Receiver::progress() const noexcept { return impl_->state; }
std::size_t Receiver::workspace_bytes() const noexcept {
    constexpr auto calibration_scratch=sizeof(std::array<LaneEvidence<diverse_fold_cells>, group_count>)+
        2*sizeof(std::array<Labels, diverse_fold_cells>)+3*sizeof(Corrections)+
        sizeof(std::array<Scores, diverse_nonce_cells>)+sizeof(std::array<float, detail::waveform_nonce_bits>)+
        sizeof(std::array<NoncePhase,expanded_nonce_phase_ms.size()>);
    // The fixed-width RS decoder reserves its 255 by 256 solver and
    // polynomial scratch on each call. Trials are sequential.
    constexpr auto nonce_scratch=72U*1024;
    return sizeof(*this) + sizeof(Impl) + impl_->pcm.capacity()*sizeof(float) +
        impl_->transform.working_bytes() + sizeof(Spectrum) + 2*sizeof(NoiseBins) +
        std::max(sizeof(ReferenceNoise),calibration_scratch + nonce_scratch);
}
std::optional<std::uint64_t> Receiver::physical_completion_input_tick() const noexcept { return impl_->completion; }

} // namespace datapump::fast::fsk::parallel
