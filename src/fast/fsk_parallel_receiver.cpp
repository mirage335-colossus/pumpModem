#include "fsk_parallel.hpp"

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
constexpr unsigned past_bin = first_bin + group_count * center_bin_step;
constexpr unsigned minimum_reference_windows = 4, reference_windows = 8;
constexpr auto coarse_step = audio_rate * 4 / 1000;
constexpr auto fine_step = audio_rate / 1000;
constexpr auto early_span = audio_rate / 2;
constexpr auto clock_fit_radius = audio_rate * 32 / 1000;
constexpr auto cadence_fit_radius = audio_rate * 18 / 1000;
constexpr auto quiet_stride = observation_samples / 2;
constexpr auto minimum_quiet = 6 * audio_rate;
constexpr auto tail_guard = observation_samples;
constexpr auto pcm_limit = 4 * audio_rate;
constexpr unsigned max_missed_cadences = 4;
constexpr unsigned terminal_fold_cells = 8;
constexpr unsigned marker_error_divisor = 16;
constexpr std::array<unsigned,16> payload_reference_cells{
    0,1,2,3,4,5,6,7,20,21,22,23,24,25,26,27};
constexpr std::array<unsigned,12> adaptive_reference_cells{8,9,10,11,12,13,14,15,16,17,18,19};
// Last 24 opening cells excluding every late clock fitting cell.
constexpr std::array<unsigned,16> nonce_reference_cells{
    616,617,618,619,620,621,622,623,624,625,628,630,634,636,638,639};
static_assert(std::ranges::none_of(fit_cells, [](unsigned relative) {
    return std::ranges::find(nonce_reference_cells, late_timing_cell + relative) != nonce_reference_cells.end();
}));
constexpr double window_energy = (3. / 8.) * observation_samples;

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

struct Receiver::Impl {
    enum class State { idle, opening, held, late, nonce, data, quiet, stopped };

    Profile profile;
    IntervalSink sink;
    SymbolObserver symbols;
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
    unsigned next_held = 0, held_errors = 0, good_held_cells = 0;
    Clock clock;
    double initial_period = 1.;

    std::array<float, physical_interval_bits> soft{};
    std::uint64_t group = 0, written_groups = 0;
    unsigned interval_missing = 0;
    std::uint64_t quiet_window = 0, quiet_coverage = 0, quiet_first = 0;
    std::uint64_t continuation_group = 0;

    Impl(Profile p, IntervalSink intervals, SymbolObserver observer, ChannelAssumptions,
         WaveformSettings waveform, std::stop_token token)
        :profile(std::move(p)), sink(std::move(intervals)), symbols(std::move(observer)),
         settings(std::move(waveform)), stop(token) {
        if(!sink || !matches(profile) || profile.sample_rate != audio_rate)
            throw Error("Fast parallel FSK requires the 48 kHz binary bank and an interval sink");
        for(unsigned i = 0; i < hann.size(); ++i)
            hann[i] = .5 - .5 * std::cos(2. * std::numbers::pi * i / hann.size());
        pcm.reserve(pcm_limit);
    }

    std::uint64_t past() const noexcept { return pcm_first + pcm.size(); }
    bool available(std::uint64_t first, std::size_t length) const noexcept {
        return first >= pcm_first && first <= past() && length <= past() - first;
    }
    std::uint64_t window_at(double clock_tick) const noexcept {
        return ticks(clock_tick + observation_samples / 2.);
    }
    std::uint64_t group_cell(std::uint64_t ordinal) const noexcept {
        return first_data_cell + ordinal * cadence_cells;
    }
    bool ready(double clock_tick) const noexcept {
        return available(window_at(clock_tick), observation_samples);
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
        for(unsigned k = first_bin; k < past_bin; ++k)result[k-first_bin] = std::norm(bins[k]);
        return result;
    }

    Scores observe(double at, bool normalize) const {
        const auto bins = powers(window_at(at));
        Scores scores{};
        for(unsigned lane = 0; lane < group_count; ++lane) {
            const auto middle = center_bin(lane) - first_bin;
            double low = 0., high = 0., reference = 0.;
            for(unsigned distance = 1; distance <= bins_per_side; ++distance) {
                low += bins[middle-distance];
                high += bins[middle+distance];
                reference += noise.mean[middle-distance] + noise.mean[middle+distance];
            }
            // Add a private lane floor to keep near-noise observations soft
            // without biasing the hard tone decision.
            const auto floor = normalize ? std::max(1.e-30, .5 * reference) : 1.e-30;
            scores[lane] = static_cast<float>(std::clamp(4. * std::log((high + floor) / (low + floor)), -30., 30.));
        }
        return scores;
    }

    template<std::size_t Count>
    std::optional<Corrections> learn_lanes(const Waveform& waveform, Domain domain, const Clock& timing,
        std::uint64_t first, const std::array<unsigned,Count>& slots) const {
        static_assert(Count%2==0);
        constexpr auto per_fold=Count/2;
        std::array<LaneEvidence<per_fold>,group_count> evidence{};
        for(unsigned i=0; i<slots.size(); ++i) {
            const auto ordinal=first+slots[i];
            const auto at=timing.at(ordinal);
            if(!ready(at) || stop.stop_requested())return {};
            const auto observed=observe(at,true);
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
            opening_last = opening_first + early_span;
            phase = State::opening;
        } else {
            noise.observe(spectrum);
            idle_scan += observation_samples;
            discard(subtract(idle_scan, 4*observation_samples));
        }
        return true;
    }

    bool find_opening() {
        if(!ready(opening_last + fit_cells.back()*cell_samples))return false;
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
            opening_tick = found->midpoint();
            next_held = held_errors = good_held_cells = 0;
            phase = State::held;
            discard(window_at(opening_tick + held_cells.front()*cell_samples));
        }
        return true;
    }

    bool verify_held() {
        const auto ordinal = held_cells[next_held];
        const auto at = opening_tick + ordinal*cell_samples;
        if(!ready(at)) {
            discard(window_at(at));
            return false;
        }
        const auto bad = errors(observe(at, false), expected(*opening, Domain::opening, ordinal));
        held_errors += bad;
        good_held_cells += bad <= 4;
        if(++next_held != held_cells.size()) {
            discard(window_at(opening_tick + held_cells[next_held]*cell_samples));
        } else if(held_errors > 16 || good_held_cells < 5) {
            retry();
        } else {
            phase = State::late;
            discard(window_at(opening_tick + nonce_reference_cells.front()*cell_samples - clock_fit_radius));
        }
        return true;
    }

    bool fit_clock() {
        const auto target = ticks(opening_tick + late_timing_cell*cell_samples);
        if(!ready(target + clock_fit_radius + fit_cells.back()*cell_samples)) {
            discard(window_at(opening_tick + nonce_reference_cells.front()*cell_samples - clock_fit_radius));
            return false;
        }
        const auto fitted = opening_fit(*opening,late_timing_cell,subtract(target,clock_fit_radius),
            target+clock_fit_radius);
        if(!fitted) {retry();return true;}
        // A finite plateau can bias the inferred ppm on this short baseline.
        // Keep the fit inside the declared outer receiver clock envelope.
        const auto rate_low = 1./(1.+max_clock_ppm*1.e-6);
        const auto rate_high = 1./(1.-max_clock_ppm*1.e-6);
        const auto fitted_period = (fitted->midpoint()-opening_tick)/(late_timing_cell*cell_samples);
        clock = {late_timing_cell, fitted->midpoint(), std::clamp(fitted_period, rate_low, rate_high)};
        initial_period = clock.period;
        phase = State::nonce;
        discard(window_at(clock.at(nonce_reference_cells.front())));
        return true;
    }

    bool establish_nonce() {
        if(!ready(clock.at(first_data_cell-1)))return false;
        std::array<Scores,nonce_cells> observations{};
        for(unsigned ordinal = training_cells; ordinal < first_data_cell; ++ordinal) {
            if(stop.stop_requested())return false;
            observations[ordinal-training_cells]=observe(clock.at(ordinal),true);
        }
        const auto decode=[&](const Corrections& corrections) {
            std::array<float,detail::waveform_nonce_bits> weights{};
            for(unsigned ordinal=training_cells; ordinal<first_data_cell; ++ordinal) {
                for(unsigned lane=0; lane<group_count; ++lane) {
                    const auto mask=opening->label(Domain::nonce,ordinal,lane,1);
                    const auto value=corrections[lane].apply(observations[ordinal-training_cells][lane]);
                    weights[(ordinal-training_cells)*group_count+lane]=mask?-value:value;
                }
            }
            return detail::decode_waveform_nonce(weights);
        };
        auto nonce=decode({});
        if(!nonce) {
            if(const auto corrections=learn_lanes(*opening,Domain::opening,clock,0,nonce_reference_cells))
                nonce=decode(*corrections);
        }
        if(stop.stop_requested())return false;
        if(!nonce) {
            retry();
        } else {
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

    std::optional<double> verify_adaptive_timing(std::uint64_t slot, std::uint64_t radius) const {
        constexpr unsigned allowed_errors=29;
        std::array<Labels,terminal_fold_cells> nominated{},held{};
        constexpr auto held_start=timing_cells-terminal_fold_cells;
        for(unsigned i=0; i<terminal_fold_cells; ++i) {
            nominated[i]=expected(*stream,Domain::timing,slot+i);
            held[i]=expected(*stream,Domain::timing,slot+held_start+i);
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
                if(count>allowed_errors)return false;
            }
            return true;
        };
        const auto classify=[&](double at,bool verify_held) {
            const Clock timing{slot,at,clock.period};
            const auto corrections=learn_lanes(*stream,Domain::timing,timing,slot,adaptive_reference_cells);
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
        const auto position = written_groups%cadences_per_interval*data_cells*group_count;
        if(at) {
            const auto slot = group_cell(written_groups);
            const auto period = clock.period*cell_samples;
            const Clock timing{slot,*at,clock.period};
            const auto corrections=learn_lanes(*stream,Domain::timing,timing,slot,payload_reference_cells)
                .value_or(Corrections{});
            for(unsigned k = 0; k < data_cells; ++k) {
                if(stop.stop_requested())return;
                const auto physical = slot+timing_cells+k;
                const auto observed = observe(*at+(timing_cells+k)*period,true);
                for(unsigned lane = 0; lane < group_count; ++lane) {
                    const auto mask = stream->label(Domain::data,physical,lane,1);
                    const auto value=corrections[lane].apply(observed[lane]);
                    soft[position+k*group_count+lane] = mask ? -value : value;
                    if(symbols&&value!=0.F) {
                        try { symbols({value>0.F?1.F:-1.F,0.F}); } catch(...) {}
                    }
                }
            }
            state.symbols += data_cells*group_count;
            state.last_present_signal = ReceivedSignalRange{ticks(*at+timing_cells*period), ticks(*at+cadence_cells*period)};
        } else {
            std::fill_n(soft.begin()+position,data_cells*group_count,0.F);
            ++interval_missing;
        }
        if(++written_groups%cadences_per_interval == 0) {
            ++state.intervals;
            state.erased_intervals += interval_missing == cadences_per_interval;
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
        const auto min_advance = cadence_cells*cell_samples;
        const auto per_cell = std::clamp(clock.period + delta/(16.*min_advance),
            std::max(initial_period-50.e-6,1./(1.+max_clock_ppm*1.e-6)),
            std::min(initial_period+50.e-6,1./(1.-max_clock_ppm*1.e-6)));
        clock = {slot, clock.at(slot)+delta, per_cell};
        state.clock_error_ppm = clock.ppm();
    }

    bool data() {
        const auto slot = group_cell(group);
        if(!cadence_ready(slot,cadence_cells,cadence_fit_radius))return false;
        auto timing = verify_cadence(slot,Domain::timing,cadence_fit_radius);
        const auto terminal = verify_cadence(slot,Domain::terminal,cadence_fit_radius);
        if(!timing && !terminal && !stop.stop_requested())timing=verify_adaptive_timing(slot,cadence_fit_radius);
        if(stop.stop_requested())return false;
        const auto period = clock.period*cell_samples;
        if(timing && !ready(*timing+(cadence_cells-1)*period))return false;
        if(terminal && !timing && group%cadences_per_interval == 0) {
            drain_erasures(group);
            if(stop.stop_requested())return false;
            quiet_first = quiet_window = ticks(*terminal + terminal_cells*cell_samples*clock.period) + tail_guard;
            quiet_coverage = 0;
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

    bool quiet() {
        // Positive continuing timing supersedes an earlier terminal. Raw
        // energy alone only interrupts the independently observed quiet.
        const auto next_slot = group_cell(continuation_group);
        if(cadence_ready(next_slot,timing_cells,cadence_fit_radius+1)) {
            auto continued = verify_cadence(next_slot,Domain::timing,cadence_fit_radius);
            if(!continued && !stop.stop_requested())
                continued=verify_adaptive_timing(next_slot,cadence_fit_radius);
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
        if(active)quiet_coverage = 0;
        else quiet_coverage = quiet_coverage ? quiet_coverage + quiet_stride : observation_samples;
        if(quiet_coverage >= minimum_quiet) {
            completion = quiet_window + observation_samples;
            phase = State::stopped;
            state.physical_complete = true;
        } else if(quiet_window-quiet_first >= 8*audio_rate) {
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
            const auto count = std::min({samples.size()-consumed,std::size_t{2048},pcm_limit-pcm.size()});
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

Receiver::Receiver(Profile p, IntervalSink sink, SymbolObserver symbols, ChannelAssumptions assumptions,
                   WaveformSettings settings, std::stop_token stop)
    :impl_(std::make_unique<Impl>(std::move(p),std::move(sink),std::move(symbols),assumptions,std::move(settings),stop)) {}
Receiver::~Receiver() = default;
std::size_t Receiver::consume(std::span<const float> samples) { return impl_->consume(samples); }
void Receiver::finish() noexcept { impl_->phase = Impl::State::stopped; }
const ModemProgress& Receiver::progress() const noexcept { return impl_->state; }
std::size_t Receiver::workspace_bytes() const noexcept {
    constexpr auto calibration_scratch=sizeof(std::array<LaneEvidence<terminal_fold_cells>, group_count>)+
        2*sizeof(std::array<Labels, terminal_fold_cells>)+3*sizeof(Corrections)+
        sizeof(std::array<Scores, nonce_cells>)+sizeof(std::array<float, detail::waveform_nonce_bits>);
    return sizeof(*this) + sizeof(Impl) + impl_->pcm.capacity()*sizeof(float) +
        impl_->transform.working_bytes() + sizeof(Spectrum) + sizeof(NoiseBins) + calibration_scratch;
}
std::optional<std::uint64_t> Receiver::physical_completion_input_tick() const noexcept { return impl_->completion; }

} // namespace datapump::fast::fsk::parallel
