#include "fsk_parallel.hpp"
#include "held_lock_confidence.hpp"

#include "short_tile_transform.hpp"

#include <algorithm>
#include <array>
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
constexpr unsigned bins_per_side = center_bin_step / 2;
constexpr unsigned first_bin = center_bin(0) - bins_per_side;
constexpr unsigned minimum_reference_windows = 4, reference_windows = 8;
constexpr auto coarse_step = audio_rate * 4 / 1000;
constexpr auto fine_step = audio_rate / 1000;
constexpr auto early_span = audio_rate / 2;
constexpr auto mild_early_span = audio_rate;
constexpr auto clock_fit_radius = audio_rate * 32 / 1000;
constexpr auto cadence_fit_radius = audio_rate * 18 / 1000;
constexpr auto quiet_stride = observation_samples / 2;
constexpr auto minimum_quiet = 6 * audio_rate;
constexpr unsigned bank_tone_activity_windows = 1 + cell_samples / observation_samples;
constexpr auto tail_guard = observation_samples;
constexpr auto pcm_limit = 4 * audio_rate;
constexpr auto single_pcm_limit = (single_marker_cells+single_data_cells+3)*cell_samples;
constexpr unsigned max_missed_cadences = 4;
constexpr unsigned terminal_fold_cells = 8;
constexpr unsigned marker_error_divisor = 16;
constexpr unsigned adaptive_marker_errors = 29;
constexpr auto samples_per_ms = audio_rate / 1000;
constexpr auto wide_window_offset = 8*samples_per_ms;
constexpr std::array<int,5> nonce_phase_ms{0,-2,2,-4,4};
constexpr auto nonce_phase_radius_ms = 4;
constexpr auto wide_nonce_edges = wide_window_offset + nonce_phase_radius_ms*samples_per_ms;
constexpr auto wide_late_lookback = clock_fit_radius + wide_nonce_edges + samples_per_ms;
constexpr unsigned nonce_phase_first = 600, nonce_phase_fold_cells = 8;
constexpr unsigned single_opening_cells=96;
constexpr unsigned single_held_start=192, single_held_end=384;
constexpr unsigned single_marker_fold=single_marker_cells/2;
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
constexpr std::array<unsigned,16> payload_reference_cells{
    0,1,2,3,4,5,6,7,20,21,22,23,24,25,26,27};
constexpr std::array<unsigned,12> adaptive_reference_cells{8,9,10,11,12,13,14,15,16,17,18,19};
// Last 24 opening cells excluding every late clock fitting cell.
constexpr std::array<unsigned,16> nonce_reference_cells{
    616,617,618,619,620,621,622,623,624,625,628,630,634,636,638,639};
static_assert(std::ranges::none_of(fit_cells, [](unsigned relative) {
    return std::ranges::find(nonce_reference_cells, late_timing_cell + relative) != nonce_reference_cells.end();
}));
static_assert(nonce_phase_first > held_cells.back());
static_assert(nonce_phase_first+2*nonce_phase_fold_cells == nonce_reference_cells.front());
static_assert(nonce_reference_cells.front() < late_timing_cell+fit_cells.front());
static_assert(mild_early_span+(fit_cells.back()+1)*cell_samples < pcm_limit);
static_assert((first_data_cell-nonce_phase_first+1)*cell_samples+2*wide_late_lookback < pcm_limit);
constexpr double window_energy = (3. / 8.) * observation_samples;

enum class Aperture { narrow, wide };

double bank_tone_contrast(const NoiseBins& bins) {
    double tone=0., guard=0.;
    for(unsigned lane=0;lane<group_count;++lane) {
        const auto middle=bins_per_side+lane*center_bin_step;
        guard+=bins[middle];
        // Each legal tone is two bins from the center. A Hann aperture
        // places its main lobe at that bin and the two adjacent bins.
        for(unsigned distance=1;distance<=bins_per_side;++distance)
            (distance<=3?tone:guard)+=bins[middle-distance]+bins[middle+distance];
    }
    return tone/std::max(guard,1.e-16*window_energy);
}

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

std::uint64_t ticks(double instant) noexcept {
    return static_cast<std::uint64_t>(std::max(0., std::floor(instant + .5)));
}

std::uint64_t subtract(std::uint64_t tick, std::uint64_t amount) noexcept {
    return tick > amount ? tick - amount : 0;
}

Labels expected(const Waveform& waveform, Domain domain, std::uint64_t cell) {
    Labels result{};
    for(unsigned lane = 0; lane < result.size(); ++lane)result[lane] = waveform.label(domain, cell, lane, 1);
    return result;
}

unsigned errors(const Scores& observed, const Labels& wanted) {
    unsigned count = 0;
    for(unsigned lane = 0; lane < wanted.size(); ++lane)
        count += unsigned(observed[lane] > 0.F) != wanted[lane];
    return count;
}

struct LaneCorrection {
    float bias = 0.F;
    std::array<float,2> weight{1.F,1.F};

    float apply(float raw) const noexcept {
        const auto centered = raw - bias;
        return std::clamp(centered * weight[centered > 0.F], -30.F, 30.F);
    }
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
LaneCorrection calibrate_lane(const LaneEvidence<Count>& evidence) {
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
    enum class State { idle, opening, held, late, nonce, data, quiet, stopped };

    Profile profile;
    const Schedule schedule;
    const bool mild_spread;
    IntervalSink sink;
    SymbolObserver symbols, preamble_observer;
    WaveformSettings settings;
    std::stop_token stop;
    Transform transform;
    std::array<double, observation_samples> hann{};
    std::vector<float> pcm;
    std::uint64_t pcm_first = 0, submitted_past = 0, idle_scan = 0;
    ReferenceNoise noise;
    ModemProgress state;
    State phase = State::idle;
    std::optional<Waveform> opening, stream;
    std::optional<std::uint64_t> completion;

    std::uint64_t opening_first = 0, opening_last = 0;
    double opening_tick = 0.;
    unsigned next_held = 0, held_errors = 0;
    static constexpr std::array bank_held_clock_ppm{
        -max_clock_ppm, -.5*max_clock_ppm, 0., .5*max_clock_ppm, max_clock_ppm};
    struct BankHeldScore {unsigned errors=0, good_cells=0;};
    std::array<BankHeldScore,bank_held_clock_ppm.size()> bank_held_scores{};
    unsigned single_nonce_next=0;
    std::array<float,detail::waveform_nonce_bits> single_nonce_weights{};
    std::optional<double> single_pending_timing;
    Clock clock;
    double initial_period = 1.;

    std::array<float, physical_interval_bits> soft{};
    std::uint64_t group = 0, written_groups = 0;
    unsigned interval_missing = 0;
    std::uint64_t quiet_window = 0, quiet_coverage = 0, quiet_first = 0;
    std::uint64_t continuation_group = 0;
    double bank_tone_limit = 0.;
    unsigned bank_tone_windows = 0;
    detail::HeldLockConfidence single_continuation_confidence;

    Impl(Profile p, IntervalSink intervals, SymbolObserver observer, SymbolObserver preamble,
         ChannelAssumptions assumptions,
         WaveformSettings waveform, std::stop_token token)
        :profile(std::move(p)), schedule(profile),
         mild_spread(!schedule.single&&supports_mild_spread_recovery(assumptions)),
         sink(std::move(intervals)), symbols(std::move(observer)), preamble_observer(std::move(preamble)),
         settings(std::move(waveform)), stop(token) {
        if(!sink || !uses_bank(profile) || profile.sample_rate != audio_rate)
            throw Error("Fast 125 Hz FSK requires fixed 48 kHz audio and an interval sink");
        for(unsigned i = 0; i < hann.size(); ++i)
            hann[i] = .5 - .5 * std::cos(2. * std::numbers::pi * i / hann.size());
        pcm.reserve(capture_limit());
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
    std::size_t capture_limit() const noexcept {return schedule.single?single_pcm_limit:pcm_limit;}
    unsigned late_reference_first() const noexcept {
        return schedule.single?schedule.late_timing():mild_spread?nonce_phase_first:nonce_reference_cells.front();
    }
    std::uint64_t late_reference_start() const noexcept {
        const auto lookback = mild_spread ? wide_late_lookback : clock_fit_radius;
        return window_at(opening_tick+late_reference_first()*cell_samples-lookback);
    }
    bool ready(double clock_tick) const noexcept {
        return available(window_at(clock_tick), observation_samples);
    }
    double bank_held_tick(unsigned ordinal,double ppm) const noexcept {
        return opening_tick+ordinal*cell_samples*(1.+ppm*1.e-6);
    }
    bool ready(double clock_tick, Aperture aperture) const noexcept {
        if(aperture == Aperture::narrow)return ready(clock_tick);
        return ready(clock_tick-wide_window_offset) && ready(clock_tick+wide_window_offset);
    }
    void discard(std::uint64_t until) {
        until = std::clamp(until, pcm_first, past());
        if(until == pcm_first)return;
        pcm.erase(pcm.begin(), pcm.begin() + (until - pcm_first));
        pcm_first = until;
    }

    NoiseBins powers(std::uint64_t first) const {
        Spectrum bins{};
        const auto offset = first - pcm_first;
        for(unsigned n = 0; n < hann.size(); ++n)bins[n] = hann[n] * pcm[offset+n];
        transform.apply(bins, false);
        NoiseBins result{};
        const auto begin=schedule.single?single_carrier_bin-bins_per_side:first_bin;
        const auto count=schedule.groups()*center_bin_step;
        for(unsigned i=0;i<count;++i)result[i]=std::norm(bins[begin+i]);
        return result;
    }

    Scores observe(double at, bool normalize, Aperture aperture = Aperture::narrow) const {
        const auto wide = aperture == Aperture::wide;
        auto bins = powers(window_at(wide ? at-wide_window_offset : at));
        if(wide) {
            // Two offset Hann powers retain the 31.25 Hz bin grid and the
            // 32 ms coherent length of either transform.
            const auto late = powers(window_at(at+wide_window_offset));
            for(unsigned bin = 0; bin < bins.size(); ++bin)bins[bin] += late[bin];
        }
        Scores scores{};
        for(unsigned lane = 0; lane < schedule.groups(); ++lane) {
            const auto middle = bins_per_side+lane*center_bin_step;
            double low = 0., high = 0., reference = 0.;
            for(unsigned distance = 1; distance <= bins_per_side; ++distance) {
                low += bins[middle-distance];
                high += bins[middle+distance];
                reference += noise.mean[middle-distance] + noise.mean[middle+distance];
            }
            // Add a private lane floor to keep near-noise observations soft
            // without biasing the hard tone decision.
            const auto floor = normalize ? std::max(1.e-30, (wide ? 1. : .5) * reference) : 1.e-30;
            scores[lane] = static_cast<float>(std::clamp(4. * std::log((high + floor) / (low + floor)), -30., 30.));
        }
        return scores;
    }

    void publish_preamble(const Scores& scores) const {
        if(!preamble_observer)return;
        for(unsigned lane=0;lane<schedule.groups();++lane) {
            try {preamble_observer({scores[lane]/30.F,0.F});} catch(...) {}
        }
    }

    template<std::size_t Count>
    std::optional<Corrections> learn_lanes(const Waveform& waveform, Domain domain, const Clock& timing,
        std::uint64_t first, const std::array<unsigned,Count>& slots, Aperture aperture = Aperture::narrow) const {
        static_assert(Count%2==0);
        constexpr auto per_fold=Count/2;
        std::array<LaneEvidence<per_fold>,group_count> evidence{};
        for(unsigned i=0; i<slots.size(); ++i) {
            const auto ordinal=first+slots[i];
            const auto at=timing.at(ordinal);
            if(!ready(at,aperture) || stop.stop_requested())return {};
            const auto observed=observe(at,true,aperture);
            const auto labels=expected(waveform,domain,ordinal);
            for(unsigned lane=0; lane<group_count; ++lane) {
                evidence[lane].scores[i/per_fold][i%per_fold]=observed[lane];
                evidence[lane].labels[i/per_fold][i%per_fold]=labels[lane];
            }
        }
        Corrections corrections;
        for(unsigned lane=0; lane<group_count; ++lane)corrections[lane]=calibrate_lane(evidence[lane]);
        return corrections;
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
        if(schedule.single) {
            // A single lane needs more time, not a weaker addressed test.
            // Up to 14 wrong bits in 96 admit a wrong address with probability
            // below 2^-39 per tested offset before the independent held cells.
            std::array<unsigned,single_opening_cells> labels{};
            for(unsigned i=0;i<labels.size();++i)labels[i]=waveform.label(Domain::opening,anchor+i+1,0,1);
            const auto match=[&](auto tick) {
                unsigned bad=0;
                for(unsigned i=0;i<labels.size();++i) {
                    const auto value=observe(tick+(i+1)*cell_samples,false).front();
                    bad+=value==0.F||unsigned(value>0.F)!=labels[i];
                    if(bad>14)return false;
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
        // Allow a bounded label error fraction as well as one wholly
        // missed fit cell. For independent wrong labels this accepts
        // 14/224 with probability <2^-151 per retained observation set.
        constexpr auto allowed_errors = (fit_cells.size()-1)*group_count/marker_error_divisor;
        const auto match = [&](std::uint64_t tick) {
            unsigned total = 0, worst = 0;
            for(unsigned k = 0; k < fit_cells.size(); ++k) {
                const auto bad = errors(observe(tick + fit_cells[k]*cell_samples, false), refs[k]);
                total += bad;
                worst = std::max(worst, bad);
                // A missing opening observation may erase one cell. It
                // cannot authorize either of the independent held folds.
                if(total - worst > allowed_errors)return false;
            }
            return total - worst <= allowed_errors;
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
        phase = State::idle;
        idle_scan = past();
        discard(idle_scan);
    }

    bool idle() {
        if(!available(idle_scan, observation_samples)) {
            discard(subtract(idle_scan, 4*observation_samples));
            return false;
        }
        const auto spectrum = powers(idle_scan);
        const auto power = std::accumulate(spectrum.begin(), spectrum.end(), 0.);
        // An onset proposes an opening; it never identifies a waveform or
        // moves the timing calendar without the addressed label checks.
        if(noise.ready() && power > 4. * std::max(noise.band_power, 1.e-12)) {
            noise.freeze();
            opening_first = std::max(pcm_first, subtract(idle_scan, 4*observation_samples));
            // A transient can lead real acoustic playback by more than
            // half a second. Keep the mild-spread initial search bounded
            // to one second and still require the independent opening fit.
            opening_last = opening_first + (mild_spread||schedule.single ? mild_early_span : early_span);
            phase = State::opening;
        } else {
            noise.observe(spectrum);
            idle_scan += observation_samples;
            discard(subtract(idle_scan, 4*observation_samples));
        }
        return true;
    }

    void tighten_quiet_reference(const Fit& fit) {
        // An earlier transient can bias the onset noise reference. If the
        // confirmed opening leaves room for an independent estimate, use
        // eight actual windows ending one whole cell before its earliest fit.
        constexpr auto reference_span = reference_windows*observation_samples;
        constexpr auto guard = cell_samples;
        if(fit.first < idle_scan || fit.first-idle_scan < reference_span+guard)return;
        const auto first = fit.first-guard-reference_span;
        if(!available(first,reference_span))return;
        ReferenceNoise recent;
        for(unsigned window=0;window<reference_windows;++window) {
            if(stop.stop_requested())return;
            recent.observe(powers(first+window*observation_samples));
        }
        recent.freeze();
        for(unsigned bin=0;bin<noise.upper.size();++bin)
            noise.upper[bin] = std::min(noise.upper[bin],recent.upper[bin]);
    }

    bool find_opening() {
        const auto last_offset=schedule.single?single_opening_cells:fit_cells.back();
        if(!ready(opening_last + last_offset*cell_samples))return false;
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
            retry();
        } else {
            if(mild_spread)tighten_quiet_reference(*found);
            if(stop.stop_requested())return false;
            opening_tick = found->midpoint();
            if(preamble_observer)publish_preamble(observe(opening_tick,true));
            next_held = held_errors = 0;
            bank_held_scores.fill({});
            phase = State::held;
            discard(window_at(schedule.single?opening_tick+single_held_start*cell_samples:
                bank_held_tick(held_cells.front(),bank_held_clock_ppm.front())));
        }
        return true;
    }

    bool verify_held() {
        if(schedule.single) {
            const auto slot=single_held_start+next_held;
            const auto at=opening_tick+slot*cell_samples;
            if(!ready(at)) {
                discard(window_at(at));
                return false;
            }
            const auto scores=observe(at,false);
            publish_preamble(scores);
            const auto value=scores.front();
            held_errors+=value==0.F||unsigned(value>0.F)!=opening->label(Domain::opening,slot,0,1);
            if(held_errors>24)retry();
            else if(slot+1==single_held_end) {
                phase=State::late;
                discard(late_reference_start());
            } else {
                ++next_held;
                discard(window_at(at+cell_samples));
            }
            return true;
        }
        const auto ordinal = held_cells[next_held];
        if(!ready(bank_held_tick(ordinal,bank_held_clock_ppm.back()))) {
            discard(window_at(bank_held_tick(ordinal,bank_held_clock_ppm.front())));
            return false;
        }
        const auto labels=expected(*opening,Domain::opening,ordinal);
        for(std::size_t i=0;i<bank_held_scores.size();++i) {
            const auto scores=observe(bank_held_tick(ordinal,bank_held_clock_ppm[i]),false);
            if(bank_held_clock_ppm[i]==0.)publish_preamble(scores);
            const auto bad=errors(scores,labels);
            auto& score=bank_held_scores[i];
            score.errors+=bad;
            score.good_cells+=bad<=4;
        }
        // A single clock hypothesis must account for all six held cells.
        // Even at the mild-spread 20/192 limit the five-branch union bound
        // stays below 2^-100 for independent uniformly wrong binary labels.
        const unsigned allowed_errors = mild_spread ? 20 : 16;
        if(++next_held != held_cells.size()) {
            discard(window_at(bank_held_tick(held_cells[next_held],bank_held_clock_ppm.front())));
        } else if(std::ranges::none_of(bank_held_scores,[&](const auto& score) {
            return score.errors<=allowed_errors&&score.good_cells>=5;
        })) {
            retry();
        } else {
            phase = State::late;
            discard(late_reference_start());
        }
        return true;
    }

    bool fit_clock() {
        const auto anchor=schedule.late_timing();
        const auto target = ticks(opening_tick + anchor*cell_samples);
        const auto last_offset=schedule.single?single_opening_cells:fit_cells.back();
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
        const auto extra = mild_spread ? wide_nonce_edges : 0;
        single_nonce_next=0;
        discard(window_at(clock.at(schedule.single?training_cells:late_reference_first())-extra));
        return true;
    }

    std::optional<detail::WireNonce> decode_nonce(const Clock& timing, Aperture aperture) const {
        if(!ready(timing.at(training_cells),aperture) || !ready(timing.at(first_data_cell-1),aperture))
            return {};
        std::array<Scores,nonce_cells> observations{};
        for(unsigned ordinal = training_cells; ordinal < first_data_cell; ++ordinal) {
            if(stop.stop_requested())return {};
            observations[ordinal-training_cells]=observe(timing.at(ordinal),true,aperture);
        }
        const auto decode=[&](const Corrections& corrections) -> std::optional<detail::WireNonce> {
            std::array<float,detail::waveform_nonce_bits> weights{};
            for(unsigned ordinal=training_cells; ordinal<first_data_cell; ++ordinal) {
                for(unsigned lane=0; lane<group_count; ++lane) {
                    const auto mask=opening->label(Domain::nonce,ordinal,lane,1);
                    const auto value=corrections[lane].apply(observations[ordinal-training_cells][lane]);
                    weights[(ordinal-training_cells)*group_count+lane]=mask?-value:value;
                }
            }
            if(aperture == Aperture::wide)return detail::decode_parallel_fsk_nonce(weights,stop);
            return detail::decode_waveform_nonce(weights);
        };
        if(const auto nonce=decode({}))return nonce;
        if(const auto corrections=learn_lanes(*opening,Domain::opening,timing,0,nonce_reference_cells,aperture))
            return decode(*corrections);
        return {};
    }

    std::optional<NoncePhase> measure_nonce_phase(const Clock& timing) const {
        const auto corrections=learn_lanes(*opening,Domain::opening,timing,0,nonce_reference_cells,Aperture::wide);
        if(!corrections)return {};
        NoncePhase result{timing,0,0.};
        // These two addressed folds are separate from the opening gates,
        // clock fit, and lane calibration. A wrong address passes both
        // 29/256 gates with probability below 2^-257 per phase candidate.
        for(unsigned fold=0;fold<2;++fold) {
            unsigned errors=0;
            for(unsigned cell=0;cell<nonce_phase_fold_cells;++cell) {
                const auto slot=nonce_phase_first+fold*nonce_phase_fold_cells+cell;
                if(!ready(timing.at(slot),Aperture::wide) || stop.stop_requested())return {};
                const auto observed=observe(timing.at(slot),true,Aperture::wide);
                const auto labels=expected(*opening,Domain::opening,slot);
                for(unsigned lane=0;lane<group_count;++lane) {
                    const auto value=(*corrections)[lane].apply(observed[lane]);
                    errors+=value==0.F || unsigned(value>0.F)!=labels[lane];
                    result.log_loss+=std::log1p(std::exp((labels[lane]?-value:value)/4.));
                }
            }
            if(errors>adaptive_marker_errors)return {};
            result.errors+=errors;
        }
        return result;
    }

    std::optional<detail::WireNonce> recover_wide_nonce(Clock& selected) const {
        std::array<NoncePhase,nonce_phase_ms.size()> ranked{};
        unsigned qualified=0;
        for(const auto offset_ms:nonce_phase_ms) {
            auto timing=clock;
            timing.tick+=offset_ms*double(samples_per_ms);
            if(const auto candidate=measure_nonce_phase(timing))ranked[qualified++]=*candidate;
        }
        auto candidates=std::span(ranked).first(qualified);
        std::ranges::stable_sort(candidates,[](const auto& a,const auto& b) {
            return std::pair{a.errors,a.log_loss}<std::pair{b.errors,b.log_loss};
        });
        std::optional<detail::WireNonce> nonce;
        for(const auto& candidate:candidates) {
            if(stop.stop_requested())return {};
            const auto decoded=decode_nonce(candidate.timing,Aperture::wide);
            if(!decoded)continue;
            if(nonce && *nonce!=*decoded)return {};
            if(!nonce) {
                nonce=decoded;
                selected=candidate.timing;
            }
        }
        return nonce;
    }

    bool establish_nonce() {
        if(schedule.single) {
            if(single_nonce_next<single_nonce_weights.size()) {
                const auto slot=training_cells+single_nonce_next;
                const auto at=clock.at(slot);
                if(!ready(at))return false;
                const auto value=observe(at,true).front();
                const auto mask=opening->label(Domain::nonce,slot,0,1);
                single_nonce_weights[single_nonce_next++]=mask?-value:value;
                discard(window_at(single_nonce_next<single_nonce_weights.size()?clock.at(slot+1):
                    clock.at(schedule.first_data())-cadence_fit_radius));
                return true;
            }
            const auto nonce=detail::decode_parallel_fsk_nonce(single_nonce_weights,stop);
            if(stop.stop_requested())return false;
            if(!nonce)retry();
            else {
                stream=opening->with_nonce(*nonce);
                opening.reset();
                state.acquired=true;
                state.clock_error_ppm=clock.ppm();
                phase=State::data;
            }
            return true;
        }
        const auto extra = mild_spread ? wide_nonce_edges : 0;
        if(!ready(clock.at(first_data_cell-1)+extra))return false;
        auto selected=clock;
        auto nonce=decode_nonce(clock,Aperture::narrow);
        if(!nonce && mild_spread && !stop.stop_requested())nonce=recover_wide_nonce(selected);
        if(stop.stop_requested())return false;
        if(!nonce) {
            retry();
        } else {
            clock=selected;
            stream = opening->with_nonce(*nonce);
            opening.reset();
            state.acquired = true;
            state.clock_error_ppm = clock.ppm();
            phase = State::data;
            discard(window_at(clock.at(first_data_cell)-cadence_fit_radius));
        }
        return true;
    }

    bool cadence_ready(std::uint64_t ordinal, unsigned cells, unsigned extra) const noexcept {
        return ready(clock.at(ordinal+cells-1)+extra);
    }

    std::optional<double> verify_cadence(std::uint64_t slot, Domain domain, std::uint64_t radius) const {
        if(schedule.single) {
            std::array<unsigned,single_marker_cells> word{};
            for(unsigned i=0;i<word.size();++i)word[i]=stream->label(domain,slot+i,0,1);
            const auto period=clock.period*cell_samples;
            const auto pred=clock.at(slot);
            const auto start=ticks(pred);
            const auto match=[&](double at,unsigned offset) {
                unsigned bad=0;
                for(unsigned i=offset;i<offset+single_marker_fold;++i) {
                    const auto instant=at+i*period;
                    if(!ready(instant)||stop.stop_requested())return false;
                    const auto value=observe(instant,false).front();
                    bad+=value==0.F||unsigned(value>0.F)!=word[i];
                    if(bad>single_marker_allowed_errors)return false;
                }
                return true;
            };
            // The second 64-bit fold is disjoint from every fit sample.
            // A wrong address passes both 8-error checks with probability
            // below 2^-59 before the bounded timing-candidate count.
            if(match(pred,0)&&match(pred,single_marker_fold))return pred;
            const auto rough=scan(subtract(start,radius),start+radius,coarse_step,
                [&](auto at){return match(at,0);});
            if(rough&&match(rough->midpoint(),single_marker_fold))return rough->midpoint();
            return {};
        }
        std::array<Labels, terminal_fold_cells> nominated{}, held{};
        for(unsigned i = 0; i < terminal_fold_cells; ++i) {
            nominated[i] = expected(*stream, domain, slot+i);
            held[i] = expected(*stream, domain, slot+timing_cells-terminal_fold_cells+i);
        }
        // The nominated and held sets independently accept at most
        // 16/256 errors, below 2^-172 per set for independent wrong labels.
        constexpr auto allowed_errors = terminal_fold_cells*group_count/marker_error_divisor;
        const auto period = clock.period * cell_samples;
        const auto pred = clock.at(slot);
        const auto start = ticks(pred);
        const auto match = [&](double at, unsigned offset, const auto& words) {
            unsigned bad = 0;
            for(unsigned i = 0; i < words.size(); ++i) {
                const auto observation = at+(offset+i)*period;
                if(!ready(observation))return false;
                bad += errors(observe(observation,false),words[i]);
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
        if(match(at,timing_cells-terminal_fold_cells,held))return at;
        if(direct && match(pred,timing_cells-terminal_fold_cells,held))return pred;
        return {};
    }

    std::optional<double> verify_adaptive_marker(std::uint64_t slot, Domain domain, std::uint64_t radius) const {
        if(schedule.single)return {};
        std::array<Labels,terminal_fold_cells> nominated{},held{};
        constexpr auto held_start=timing_cells-terminal_fold_cells;
        for(unsigned i=0; i<terminal_fold_cells; ++i) {
            nominated[i]=expected(*stream,domain,slot+i);
            held[i]=expected(*stream,domain,slot+held_start+i);
        }
        const auto pred=clock.at(slot);
        const auto start=ticks(pred);
        const auto compare=[&](const Clock& timing,const Corrections& corrections,unsigned offset,const auto& words) {
            unsigned count=0;
            for(unsigned i=0; i<words.size(); ++i) {
                const auto at=timing.at(slot+offset+i);
                if(!ready(at) || stop.stop_requested())return false;
                const auto observed=observe(at,true);
                for(unsigned lane=0; lane<group_count; ++lane) {
                    const auto value=corrections[lane].apply(observed[lane]);
                    count+=value==0.F || unsigned(value>0.F)!=words[i][lane];
                }
                if(count>adaptive_marker_errors)return false;
            }
            return true;
        };
        const auto classify=[&](double at,bool verify_held) {
            const Clock timing{slot,at,clock.period};
            const auto corrections=learn_lanes(*stream,domain,timing,slot,adaptive_reference_cells);
            if(!corrections || !compare(timing,*corrections,0,nominated))return false;
            // The two 256-label folds are excluded from adaptive training.
            // An independent wrong word of at most 29 errors has probability
            // below 2^-128 per fold before the finite tap search.
            return !verify_held || compare(timing,*corrections,held_start,held);
        };
        const auto rough=scan(subtract(start,radius),start+radius,coarse_step,
            [&](auto at){return classify(at,false);});
        if(rough && classify(rough->midpoint(),true))return rough->midpoint();
        if(classify(pred,true))return pred;
        return {};
    }

    void write_group(std::optional<double> at) {
        const auto count=schedule.data_size()*schedule.groups();
        const auto position=written_groups%schedule.interval_cadences()*count;
        if(at) {
            const auto slot = group_cell(written_groups);
            const auto period = clock.period*cell_samples;
            const Clock timing{slot,*at,clock.period};
            const auto corrections=schedule.single?Corrections{}:
                learn_lanes(*stream,Domain::timing,timing,slot,payload_reference_cells).value_or(Corrections{});
            for(unsigned k = 0; k < schedule.data_size(); ++k) {
                if(stop.stop_requested())return;
                const auto physical=slot+schedule.marker_size()+k;
                const auto observed=observe(*at+(schedule.marker_size()+k)*period,true);
                for(unsigned lane = 0; lane < schedule.groups(); ++lane) {
                    const auto mask = stream->label(Domain::data,physical,lane,1);
                    const auto value=corrections[lane].apply(observed[lane]);
                    soft[position+k*schedule.groups()+lane]=mask?-value:value;
                    if(symbols&&value!=0.F) {
                        try { symbols({value>0.F?1.F:-1.F,0.F}); } catch(...) {}
                    }
                }
            }
            state.symbols+=count;
            state.last_present_signal=ReceivedSignalRange{ticks(*at+schedule.marker_size()*period),
                ticks(*at+schedule.cadence_size()*period)};
        } else {
            std::fill_n(soft.begin()+position,count,0.F);
            ++interval_missing;
        }
        if(++written_groups%schedule.interval_cadences()==0) {
            ++state.intervals;
            state.erased_intervals+=interval_missing==schedule.interval_cadences();
            sink(soft);
            interval_missing = 0;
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

    bool data() {
        const auto slot = group_cell(group);
        // After a missed marker, the first discard can stop at the current
        // end of input, before the next search window. Drop that intervening
        // DATA as it arrives so it cannot crowd out the following cadence.
        if(schedule.single)
            discard(window_at(double(subtract(ticks(clock.at(slot)),cadence_fit_radius))));
        const auto score_cells=schedule.single?schedule.marker_size():schedule.cadence_size();
        if(!cadence_ready(slot,score_cells,cadence_fit_radius))return false;
        const bool interval_boundary=group%schedule.interval_cadences()==0;
        const auto pending=single_pending_timing.has_value();
        auto timing=pending?single_pending_timing:verify_cadence(slot,Domain::timing,cadence_fit_radius);
        auto terminal=pending?std::optional<double>{}:verify_cadence(slot,Domain::terminal,cadence_fit_radius);
        if(!timing && !terminal && !stop.stop_requested())
            timing=verify_adaptive_marker(slot,Domain::timing,cadence_fit_radius);
        // The adaptive terminal uses the same narrow aperture as adaptive timing.
        if(!schedule.single && interval_boundary && !timing && !terminal && !stop.stop_requested())
            terminal=verify_adaptive_marker(slot,Domain::terminal,cadence_fit_radius);
        if(stop.stop_requested())return false;
        const auto period = clock.period*cell_samples;
        if(timing&&!ready(*timing+(schedule.cadence_size()-1)*period)) {
            if(schedule.single&&!terminal)single_pending_timing=timing;
            return false;
        }
        single_pending_timing.reset();
        if(terminal && !timing && interval_boundary) {
            drain_erasures(group);
            if(stop.stop_requested())return false;
            quiet_first=quiet_window=ticks(*terminal+schedule.marker_size()*cell_samples*clock.period)+tail_guard;
            quiet_coverage = 0;
            // Six tone bins and five guard bins per lane have a white-noise
            // power ratio of 6/5. Allow 6 dB above this or the measured
            // startup maximum before nominating unknown-tone activity.
            bank_tone_limit=6./5.;
            for(unsigned i=0;i<noise.populated;++i)
                bank_tone_limit=std::max(bank_tone_limit,bank_tone_contrast(noise.measurements[i]));
            bank_tone_limit*=4.;
            bank_tone_windows=0;
            continuation_group = group + 1;
            phase = State::quiet;
            discard(quiet_window);
        } else {
            if(timing && !terminal) {
                drain_erasures(group);
                if(stop.stop_requested())return false;
                write_group(timing);
                update_clock(slot,*timing);
            }
            ++group;
            if(group-written_groups > max_missed_cadences) {
                phase = State::stopped;
                state.failure = "Fast parallel FSK lost addressed timing";
            } else {
                discard(window_at(clock.at(group_cell(group))-cadence_fit_radius));
            }
        }
        return true;
    }

    bool single_group_background(std::uint64_t first,std::uint64_t end) const {
        if(end<=first||end-first<minimum_quiet||!available(first,end-first))return false;
        // A different nonce can miss every addressed word. Even a steady
        // legal tone can be ongoing DATA, so unexplained power stays pending.
        const auto band_power=[](const NoiseBins& bins) {
            return std::accumulate(bins.begin(),bins.begin()+center_bin_step,0.);
        };
        double reference_max=center_bin_step*1.e-16*window_energy;
        for(unsigned i=0;i<noise.populated;++i)
            reference_max=std::max(reference_max,band_power(noise.measurements[i]));
        unsigned held=0, above_reference=0;
        const auto last=end-observation_samples;
        for(auto tick=first;;tick=std::min(tick+quiet_stride,last)) {
            if(stop.stop_requested())return false;
            const auto bins=powers(tick);
            for(unsigned i=0;i<center_bin_step;++i)
                if(bins[i]>noise.upper[i])return false;
            if((tick-first)%observation_samples==0) {
                ++held;
                above_reference+=band_power(bins)>reference_max;
            }
            if(tick==last)break;
        }
        // A weak continuation can stay below every individual peak veto.
        // For exchangeable baseline and held powers, the probability that
        // the top k ranks contain no baseline observations is the chance
        // of drawing all baseline ranks from the remaining positions.
        // This separate veto accounts for the finite startup reference.
        double probability=1.;
        const auto total=held+noise.populated;
        for(unsigned i=0;i<noise.populated;++i)
            probability*=double(total-above_reference-i)/(total-i);
        return probability>.01;
    }

    bool single_group_quiet() {
        const auto slot=group_cell(continuation_group);
        const auto prediction=clock.at(slot);
        const auto first=subtract(ticks(prediction),cadence_fit_radius);
        const auto last=ticks(prediction)+cadence_fit_radius;
        discard(window_at(static_cast<double>(first)));
        if(!cadence_ready(slot,single_marker_cells,cadence_fit_radius+1))return false;

        if(verify_cadence(slot,Domain::timing,cadence_fit_radius)) {
            single_continuation_confidence.abandon_attempt();
            group=continuation_group;
            phase=State::data;
            return true;
        }
        if(stop.stop_requested())return false;

        std::array<unsigned,single_marker_cells> held{};
        for(unsigned i=0;i<held.size();++i)held[i]=stream->label(Domain::timing,slot+i,0,1);
        const auto period=clock.period*cell_samples;
        constexpr auto lock_accuracy=1.-double(single_marker_allowed_errors)/single_marker_fold;
        const auto excluded=[&](double at) {
            auto confidence=single_continuation_confidence;
            for(unsigned i=0;i<held.size();++i) {
                const auto instant=at+i*period;
                if(stop.stop_requested()||!ready(instant))return false;
                const auto value=observe(instant,false).front();
                const auto tick=window_at(instant);
                const bool correct=value!=0.F&&unsigned(value>0.F)==held[i];
                if(!confidence.observe(tick,tick+observation_samples,correct))return false;
            }
            return confidence.upper_mean().value_or(1.)<lock_accuracy;
        };
        // The servo tests the prediction and a coarse grid. A selected
        // coarse interval can also propose any midpoint of that grid. Check
        // all of those fixed hypotheses. Choosing one negative hypothesis
        // would not exclude continuation at another timing alignment.
        bool absent=excluded(prediction);
        for(auto tick=first;absent&&tick<=last;tick+=coarse_step/2)
            absent=excluded(static_cast<double>(tick));
        if(stop.stop_requested())return false;
        // Unlike positive continuation, this decision ends the receive
        // attempt. A later terminal cannot reuse the allocated risk.
        phase=State::stopped;
        if(!absent) {
            state.failure="Fast single-group FSK continuation confidence is inconclusive";
        } else {
            const auto end=window_at(clock.at(slot+single_marker_cells-1)+cadence_fit_radius+1)+observation_samples;
            if(single_group_background(window_at(static_cast<double>(first)),end)) {
                completion=end;
                state.physical_complete=true;
            } else if(!stop.stop_requested())state.failure="Fast single-group FSK continuing activity remains unclassified";
        }
        return true;
    }

    bool quiet() {
        if(schedule.single)return single_group_quiet();
        // Positive continuing timing supersedes an earlier terminal. Raw
        // energy alone only interrupts the independently observed quiet.
        const auto next_slot = group_cell(continuation_group);
        if(cadence_ready(next_slot,schedule.marker_size(),cadence_fit_radius+1)) {
            auto continued = verify_cadence(next_slot,Domain::timing,cadence_fit_radius);
            if(!continued && !stop.stop_requested())
                continued=verify_adaptive_marker(next_slot,Domain::timing,cadence_fit_radius);
            if(stop.stop_requested())return false;
            if(continued) {
                if(continuation_group-written_groups > max_missed_cadences) {
                    phase = State::stopped;
                    state.failure = "Fast parallel FSK resumed beyond the timing reserve";
                } else {
                    group = continuation_group;
                    phase = State::data;
                    quiet_coverage = 0;
                }
                return true;
            }
            ++continuation_group;
        }
        if(!available(quiet_window, observation_samples))return false;
        const auto bins = powers(quiet_window);
        bool active = false;
        for(unsigned bin = 0; bin < bins.size(); ++bin)active |= bins[bin] > noise.upper[bin];
        // A foreign nonce can miss every addressed marker. Look for pooled
        // energy in legal tone bands across more than one symbol of disjoint
        // PCM apertures, even when no individual bin exceeds its raw veto.
        const bool tone_rich=bank_tone_contrast(bins)>bank_tone_limit;
        if((quiet_window-quiet_first)%observation_samples==0) {
            if(tone_rich)
                bank_tone_windows=std::min(bank_tone_windows+1,bank_tone_activity_windows);
            else bank_tone_windows=0;
        }
        if(active||(tone_rich&&bank_tone_windows>=bank_tone_activity_windows))quiet_coverage = 0;
        else quiet_coverage = quiet_coverage ? quiet_coverage + quiet_stride : observation_samples;
        if(quiet_coverage >= minimum_quiet && !tone_rich && !bank_tone_windows) {
            completion = quiet_window + observation_samples;
            phase = State::stopped;
            state.physical_complete = true;
        } else if(quiet_window-quiet_first >= quiet_observation_seconds*audio_rate) {
            phase = State::stopped;
            state.failure = "Fast parallel FSK terminal had no six-second observed quiet";
        }
        quiet_window += quiet_stride;
        discard(std::min(quiet_window,window_at(clock.at(group_cell(continuation_group))-cadence_fit_radius)));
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
        case State::quiet:return quiet();
        case State::stopped:return false;
        }
        return false;
    }

    std::size_t consume(std::span<const float> samples) {
        if(phase == State::stopped || stop.stop_requested())return 0;
        submitted_past = past()+samples.size();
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
            pcm.insert(pcm.end(),fresh.begin(),fresh.end());
            consumed += count;
            while(!stop.stop_requested() && advance()) {}
        }
        return consumed;
    }
};

Receiver::Receiver(Profile p, IntervalSink sink, SymbolObserver symbols, SymbolObserver preamble,
                   ChannelAssumptions assumptions,
                   WaveformSettings settings, std::stop_token stop)
    :impl_(std::make_unique<Impl>(std::move(p),std::move(sink),std::move(symbols),std::move(preamble),
        assumptions,std::move(settings),stop)) {}
Receiver::~Receiver() = default;
std::size_t Receiver::consume(std::span<const float> samples) { return impl_->consume(samples); }
void Receiver::finish() noexcept { impl_->phase = Impl::State::stopped; }
const ModemProgress& Receiver::progress() const noexcept { return impl_->state; }
std::size_t Receiver::workspace_bytes() const noexcept {
    constexpr auto calibration_scratch=sizeof(std::array<LaneEvidence<terminal_fold_cells>, group_count>)+
        2*sizeof(std::array<Labels, terminal_fold_cells>)+3*sizeof(Corrections)+
        sizeof(std::array<Scores, nonce_cells>)+sizeof(std::array<float, detail::waveform_nonce_bits>)+
        sizeof(std::array<NoncePhase,nonce_phase_ms.size()>);
    // The fixed-width RS decoder reserves its 255 by 256 solver and
    // polynomial scratch on each call. Trials are sequential.
    constexpr auto nonce_scratch=72U*1024;
    return sizeof(*this) + sizeof(Impl) + impl_->pcm.capacity()*sizeof(float) +
        impl_->transform.working_bytes() + sizeof(Spectrum) + 2*sizeof(NoiseBins) +
        std::max(sizeof(ReferenceNoise),calibration_scratch + nonce_scratch);
}
std::optional<std::uint64_t> Receiver::physical_completion_input_tick() const noexcept { return impl_->completion; }

} // namespace datapump::fast::fsk::parallel
