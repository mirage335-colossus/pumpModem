#include "fsk_active_data.hpp"

#include "fsk_active_geometry.hpp"
#include "fsk_schedule.hpp"

#include <algorithm>
#include <bit>
#include <cfenv>
#include <cmath>
#include <limits>
#include <optional>
#include <stdexcept>
#include <vector>

namespace datapump::fast::fsk::active {
namespace {

template<unsigned tones>
constexpr unsigned max_states = 1U << (maximum_data_memory * tone_bits(tones));
constexpr unsigned max_symbols = maximum_data_symbols + maximum_data_memory;
constexpr auto infinity = std::numeric_limits<double>::infinity();
static_assert(std::numeric_limits<double>::is_iec559 && sizeof(double) == 8 &&
              std::numeric_limits<double>::digits == 53);
static_assert(maximum_data_symbols == data_per_group);

bool arithmetic_environment() noexcept {
    if (std::fegetround() != FE_TONEAREST) return false;

    // Exercise the arithmetic of this translation unit on stored binary64
    // operands. FE_TONEAREST alone cannot establish gradual underflow or
    // the rounding and precision settings of every active FP unit.
    volatile double tiny = std::numeric_limits<double>::denorm_min();
    volatile double twice_tiny = tiny + tiny;
    volatile double smallest_normal = std::numeric_limits<double>::min();
    volatile double half = 0.5;
    volatile double output_subnormal = smallest_normal * half;
    if (twice_tiny != 0x1p-1073 || !(twice_tiny > 0.0) || output_subnormal != 0x1p-1023) return false;

    volatile double even = 1.0;
    volatile double odd = 0x1.0000000000001p0;
    volatile double half_ulp = 0x1p-53;
    volatile double rounded_even = even + half_ulp;
    volatile double rounded_odd = odd + half_ulp;
    return rounded_even == 1.0 && rounded_odd == 0x1.0000000000002p0;
}

// Adjacent binary64 value for outward bounds on round-to-nearest operations.
double up(double value) noexcept {
    if (value == 0.0) return std::numeric_limits<double>::denorm_min();
    if (value == infinity) return value;
    const auto bits = std::bit_cast<std::uint64_t>(value);
    return std::bit_cast<double>(value > 0.0 ? bits + 1 : bits - 1);
}

double down(double value) noexcept { return -up(-value); }

struct Bound {
    double lo = 0.0;
    double hi = 0.0;
};

constexpr Bound unreachable{infinity, infinity};

Bound square(Bound value) noexcept {
    const auto low = std::min(std::abs(value.lo), std::abs(value.hi));
    const auto high = std::max(std::abs(value.lo), std::abs(value.hi));
    const auto lower = value.lo <= 0.0 && value.hi >= 0.0 ? 0.0 : down(low * low);
    return {std::max(0.0, lower), up(high * high)};
}

Bound add(Bound left, Bound right) noexcept {
    if (left.lo == infinity || right.lo == infinity) return unreachable;
    return {std::max(0.0, down(left.lo + right.lo)), up(left.hi + right.hi)};
}

Bound minimum(Bound left, Bound right) noexcept {
    return {std::min(left.lo, right.lo), std::min(left.hi, right.hi)};
}

Bound maximum(Bound left, Bound right) noexcept {
    return {std::max(left.lo, right.lo), std::max(left.hi, right.hi)};
}

Bound path_cost(Bound left, Bound right, bool symbol_bounds) noexcept {
    if (symbol_bounds) return {std::max(left.lo, right.lo), std::max(left.hi, right.hi)};
    return add(left, right);
}

Bound residual(double observed, Bound expected, bool invert_phase) noexcept {
    if (invert_phase) return {down(observed + expected.lo), up(observed + expected.hi)};
    return {down(observed - expected.hi), up(observed - expected.lo)};
}

// The slot fraction is the exact supplied binary64 value, nonnegative and
// at most one. Enclose each step of the real affine interpolation separately.
Bound interpolate(double earlier, double later, double fraction) noexcept {
    const auto difference = later - earlier;
    return {down(earlier + down(fraction * down(difference))),
            up(earlier + up(fraction * up(difference)))};
}

template<class Predict>
Bound score(std::span<const std::complex<double>> observed, bool invert_phase,
            Bound budget, Predict predict) noexcept {
    Bound energy;
    for (std::size_t i = 0; i < data_samples_per_symbol; ++i) {
        const auto expected = predict(i);
        energy = add(energy, square(residual(observed[i].real(), expected[0], invert_phase)));
        energy = add(energy, square(residual(observed[i].imag(), expected[1], invert_phase)));
    }
    return {std::max(0.0, down(energy.lo / budget.hi)), up(energy.hi / budget.lo)};
}

Bound branch_score(const DataModel& model, std::span<const std::complex<double>> observed,
                   std::size_t row, double fraction, bool invert_phase, Bound budget) noexcept {
    if (fraction == 0.0 || fraction == 1.0) {
        const auto bank = fraction == 0.0 ? model.branch_templates : model.later_branch_templates;
        const auto predicted = bank.subspan(row, data_samples_per_symbol);
        return score(observed, invert_phase, budget, [&](std::size_t i) {
            return std::array{Bound{predicted[i].real(), predicted[i].real()},
                              Bound{predicted[i].imag(), predicted[i].imag()}};
        });
    }
    const auto early = model.branch_templates.subspan(row, data_samples_per_symbol);
    const auto late = model.later_branch_templates.subspan(row, data_samples_per_symbol);
    return score(observed, invert_phase, budget, [&](std::size_t i) {
        return std::array{interpolate(early[i].real(), late[i].real(), fraction),
                          interpolate(early[i].imag(), late[i].imag(), fraction)};
    });
}

Bound signed_sum(Bound left, Bound right) noexcept {
    return {down(left.lo + right.lo), up(left.hi + right.hi)};
}

Bound scale(Bound value, double factor) noexcept {
    if (factor < 0.0) std::swap(value.lo, value.hi);
    return {down(value.lo * factor), up(value.hi * factor)};
}

Bound positive_quotient(Bound numerator, Bound denominator) noexcept {
    return {std::max(0.0, down(numerator.lo / denominator.hi)), up(numerator.hi / denominator.lo)};
}

Bound complete_slot_budget(double noise, double template_error, Bound energy) noexcept {
    if (template_error == 0.0) return square({noise, noise});
    // For y = g(t + delta) + n, ||delta|| <= e||t|| and ||n|| <= E
    // imply |g|||t|| <= (||y|| + E)/(1-e). The resulting distance
    // allowance about span(t) is R = (E + e||y||)/(1-e).
    const Bound magnitude{std::max(0.0, down(std::sqrt(energy.lo))), up(std::sqrt(energy.hi))};
    const auto numerator = add({noise, noise}, scale(magnitude, template_error));
    const double remaining = 1.0 - template_error;
    return square(positive_quotient(numerator, {down(remaining), up(remaining)}));
}

Bound observation_energy(std::span<const std::complex<double>> observed) noexcept {
    Bound energy;
    for (auto sample : observed) {
        energy = add(energy, square({sample.real(), sample.real()}));
        energy = add(energy, square({sample.imag(), sample.imag()}));
    }
    return energy;
}

template<class Predict>
Bound complex_gain_residual(std::span<const std::complex<double>> observed, Bound energy,
                            Predict predict) noexcept {
    Bound predicted_energy, real, imag;
    bool has_signal = false;
    for (std::size_t i = 0; i < observed.size(); ++i) {
        const auto [t_re, t_im] = predict(i);
        has_signal |= t_re.lo != 0.0 || t_re.hi != 0.0 || t_im.lo != 0.0 || t_im.hi != 0.0;
        predicted_energy = add(predicted_energy, square(t_re));
        predicted_energy = add(predicted_energy, square(t_im));
        const auto y = observed[i];
        real = signed_sum(real, signed_sum(scale(t_re, y.real()), scale(t_im, y.imag())));
        imag = signed_sum(imag, signed_sum(scale(t_re, y.imag()), scale(t_im, -y.real())));
    }
    if (!has_signal) return energy;
    if (predicted_energy.lo == 0.0) return {0.0, energy.hi};
    // min_g ||y - gt||^2 = ||y||^2 - |<t,y>|^2/||t||^2.
    // Multiplying y by the nominal alternating sign does not change the line
    // distance. A weak nonzero template with unbounded gain is still a line.
    const auto correction = positive_quotient(add(square(real), square(imag)), predicted_energy);
    return {std::max(0.0, down(energy.lo - correction.hi)),
            std::max(0.0, up(energy.hi - correction.lo))};
}

// Four independent lanes give the optimizer packed arithmetic without
// changing rounding mode, allowing reduction reassociation, or depending
// on a particular target SIMD instruction set. The rounded sum of 64
// complex samples has at most 1 product + 1 pair combination + 16 lane
// additions + 2 fold additions on any path.
constexpr auto gain_lanes = 4U;
constexpr auto gain_sum_operations = data_samples_per_symbol / gain_lanes + 4;
constexpr double gain_unit_roundoff = 0x1p-53;
static_assert(data_samples_per_symbol % gain_lanes == 0);
static_assert(gain_sum_operations < 100);
// Strict dyadic upper bounds for gamma_{operations} and gamma/(1-gamma).
constexpr auto gain_gamma = (gain_sum_operations + 1) * gain_unit_roundoff;
constexpr auto gain_reverse_gamma = (gain_sum_operations + 2) * gain_unit_roundoff;
// Every sample component is <= 2^40. Even the interpolation difference
// and intermediate sums remain normal or tiny and far from overflow.
// Charge an absolute floor per product/addition (including subnormals),
// allowing a tiny operand amplified by the maximum bounded component.
constexpr auto gain_floor = (8 * data_samples_per_symbol + 8) * 0x1p-979;

struct GainSums {
    double energy{},real{},imag{},difference_energy{};
};

double fold_gain(const std::array<double,gain_lanes>& values) noexcept {
    return (values[0]+values[1])+(values[2]+values[3]);
}

template<bool interpolate_bank>
GainSums gain_centers(std::span<const std::complex<double>> observed,
                      std::span<const std::complex<double>> early,
                      std::span<const std::complex<double>> late,
                      double fraction) noexcept {
    std::array<double,gain_lanes> energy{},real{},imag{},difference_energy{};
    for(std::size_t start=0;start<data_samples_per_symbol;start+=gain_lanes) {
        for(unsigned lane=0;lane<gain_lanes;++lane) {
            const auto i=start+lane;
            const double yr=observed[i].real(),yi=observed[i].imag();
            double tr=early[i].real(),ti=early[i].imag();
            if constexpr(interpolate_bank) {
                const double dr=late[i].real()-tr,di=late[i].imag()-ti;
                tr=tr+fraction*dr;
                ti=ti+fraction*di;
                difference_energy[lane]+=dr*dr+di*di;
            }
            energy[lane]+=tr*tr+ti*ti;
            real[lane]+=tr*yr+ti*yi;
            imag[lane]+=tr*yi-ti*yr;
        }
    }
    return {fold_gain(energy),fold_gain(real),fold_gain(imag),fold_gain(difference_energy)};
}

Bound gain_energy_enclosure(double estimate) noexcept {
    const auto delta=up(up(gain_reverse_gamma*estimate)+gain_floor);
    return {std::max(0.,down(estimate-delta)),up(estimate+delta)};
}

template<bool interpolate_bank>
std::optional<Bound> bounded_gain_residual(std::span<const std::complex<double>> observed, Bound energy,
        std::span<const std::complex<double>> early,std::span<const std::complex<double>> late,double fraction) noexcept {
    const auto sum=gain_centers<interpolate_bank>(observed,early,late,fraction);
    // Preserve the tight original behavior when the absolute floor, rather
    // than relative binary64 roundoff, would control the enclosure.
    if(!(gain_reverse_gamma*sum.energy>gain_floor&&gain_reverse_gamma*energy.hi>gain_floor))return {};
    auto template_energy=gain_energy_enclosure(sum.energy);
    const auto rounded_norm=up(std::sqrt(template_energy.hi));
    double interpolation_error=0.;
    if constexpr(interpolate_bank) {
        // For d = RN(l-e), t = RN(e+RN(f*d)), the norm of t minus the
        // exact affine samples is <= 2u||t|| + 4u f||d|| + a tiny floor.
        // This uses the measured difference energy, so nearby endpoints
        // need not pay their absolute peak or unrelated DATA energy.
        const auto difference_norm=up(std::sqrt(gain_energy_enclosure(sum.difference_energy).hi));
        const auto rounding=up((2.*gain_unit_roundoff)*rounded_norm);
        const auto weighted_difference=up(up((4.*gain_unit_roundoff)*fraction)*difference_norm);
        interpolation_error=up(up(rounding+weighted_difference)+gain_floor);
        const auto exact_lower=std::max(0.,down(down(std::sqrt(template_energy.lo))-interpolation_error));
        const auto exact_upper=up(rounded_norm+interpolation_error);
        template_energy={std::max(0.,down(exact_lower*exact_lower)),up(exact_upper*exact_upper)};
    }
    // A tiny interpolated or exact template may still span a line at
    // unrestricted gain. Delegate it to the original outward arithmetic.
    if(!(template_energy.lo>0.))return {};
    const auto observation_norm=up(std::sqrt(energy.hi));
    if(!(gain_gamma*rounded_norm*observation_norm>gain_floor))return {};
    // Apply the signed dot bound in absolute magnitude. Each real
    // projection's sum of absolute products is <= ||y|| ||t|| by
    // Cauchy-Schwarz; the interpolation perturbation adds ||y|| ||dt||.
    const auto dot_error=up(up(observation_norm*up(up(gain_gamma*rounded_norm)+interpolation_error))+gain_floor);
    const Bound re{down(sum.real-dot_error),up(sum.real+dot_error)};
    const Bound im{down(sum.imag-dot_error),up(sum.imag+dot_error)};
    const auto correction=positive_quotient(add(square(re),square(im)),template_energy);
    return Bound{std::max(0.0,down(energy.lo-correction.hi)),
                 std::max(0.0,up(energy.hi-correction.lo))};
}

Bound template_component(double early, double late, double fraction) noexcept {
    return early == late ? Bound{early, early} : interpolate(early, late, fraction);
}

Bound gain_branch_residual(const DataModel& model, std::span<const std::complex<double>> observed,
                           std::size_t row, double fraction, Bound energy) noexcept {
    if (fraction == 0.0 || fraction == 1.0) {
        const auto bank = fraction == 0.0 ? model.branch_templates : model.later_branch_templates;
        const auto predicted = bank.subspan(row, data_samples_per_symbol);
        if(const auto bounded=bounded_gain_residual<false>(observed,energy,predicted,{},0.))return *bounded;
        return complex_gain_residual(observed, energy, [&](std::size_t i) {
            const auto sample = predicted[i];
            return std::array{Bound{sample.real(), sample.real()}, Bound{sample.imag(), sample.imag()}};
        });
    }
    const auto early = model.branch_templates.subspan(row, data_samples_per_symbol);
    const auto late = model.later_branch_templates.subspan(row, data_samples_per_symbol);
    if(const auto bounded=bounded_gain_residual<true>(observed,energy,early,late,fraction))return *bounded;
    return complex_gain_residual(observed, energy, [&](std::size_t i) {
        return std::array{template_component(early[i].real(), late[i].real(), fraction),
                          template_component(early[i].imag(), late[i].imag(), fraction)};
    });
}

template<unsigned tones>
using StateCosts = std::array<Bound, max_states<tones>>;
template<unsigned tones>
using EdgeCosts = std::array<std::array<Bound, tones>, max_states<tones>>;
using BitCosts = std::array<std::array<Bound, 2>, maximum_data_symbols * 2>;

struct ModelCosts {
    Bound best = unreachable;
    BitCosts bits{};
};

template<unsigned tones>
ModelCosts minimum_costs(const DataModel& model, unsigned symbols, unsigned payload, std::stop_token stop) {
    constexpr auto bits = tone_bits(tones);
    const bool symbol_bounds = !model.symbol_error_radii.empty();
    const unsigned states = 1U << (model.history_symbols * bits);
    unsigned first_state = 0;
    for (const auto tone : model.preceding_tones.last(model.history_symbols))
        first_state = first_state * tones + tone;

    std::vector<EdgeCosts<tones>> edges(symbols);
    std::array<StateCosts<tones>, max_symbols + 1> forward;
    for (auto& row : forward) row.fill(unreachable);
    forward[0][first_state] = {};
    for (unsigned n = 0; n < symbols; ++n) {
        if (stop.stop_requested()) return {};
        const auto radius = symbol_bounds ? model.symbol_error_radii[n] : model.group_error_radius;
        const auto budget = square({radius, radius});
        const auto fraction = model.interpolation_fractions.empty() ? 0.0 : model.interpolation_fractions[n];
        const auto observed = model.observations.subspan(n * data_samples_per_symbol, data_samples_per_symbol);
        const unsigned first_tone = n < payload ? 0U : model.following_tones[n - payload];
        const unsigned end_tone = n < payload ? tones : first_tone + 1U;
        for (unsigned state = 0; state < states; ++state) {
            if (forward[n][state].lo == infinity) continue;
            for (unsigned tone = first_tone; tone < end_tone; ++tone) {
                const auto row = (state * tones + tone) * data_samples_per_symbol;
                auto& edge = edges[n][state][tone];
                edge = branch_score(model, observed, row, fraction, alternates_phase(tones) && n % 2 != 0, budget);
                const auto next = (state * tones + tone) & (states - 1U);
                const auto trail = path_cost(forward[n][state], edge, symbol_bounds);
                forward[n + 1][next] = minimum(forward[n + 1][next], trail);
            }
        }
    }

    ModelCosts result;
    for (unsigned state = 0; state < states; ++state)
        result.best = minimum(result.best, forward[symbols][state]);
    if (result.best.lo > 1.0) return result;
    for (auto& bit : result.bits) bit.fill(unreachable);

    StateCosts<tones> following_costs{};
    for (unsigned n = symbols; n > 0; --n) {
        if (stop.stop_requested()) return {};
        const auto symbol = n - 1;
        const unsigned first_tone = symbol < payload ? 0U : model.following_tones[symbol - payload];
        const unsigned end_tone = symbol < payload ? tones : first_tone + 1U;
        StateCosts<tones> current_costs;
        current_costs.fill(unreachable);
        for (unsigned state = 0; state < states; ++state) {
            if (forward[symbol][state].lo == infinity) continue;
            for (unsigned tone = first_tone; tone < end_tone; ++tone) {
                const auto next = (state * tones + tone) & (states - 1U);
                const auto tail = path_cost(edges[symbol][state][tone], following_costs[next], symbol_bounds);
                current_costs[state] = minimum(current_costs[state], tail);
                if (symbol >= payload) continue;
                const auto complete = path_cost(forward[symbol][state], tail, symbol_bounds);
                const auto gray = tone ^ (tone >> 1U);
                for (unsigned bit = 0; bit < bits; ++bit) {
                    const auto label = (gray >> (bits - 1U - bit)) & 1U;
                    auto& best = result.bits[bits * symbol + bit][label];
                    best = minimum(best, complete);
                }
            }
        }
        following_costs = current_costs;
    }
    return result;
}

constexpr unsigned local_windows = 3;
using WindowCosts = std::array<BitCosts, local_windows>;

struct LocalCosts {
    WindowCosts exact;
    BitCosts soft;
    std::array<double, maximum_data_symbols> soft_minimum_scale{};
};

template<unsigned tones>
std::array<unsigned, 2> slot_tones(unsigned slot, unsigned payload,
                                   std::span<const std::uint8_t> suffix) noexcept {
    if (slot < payload) return {0, tones};
    const unsigned tone = suffix[slot - payload];
    return {tone, tone + 1};
}

template<unsigned tones, bool additive>
std::array<Bound, tones> local_tone_costs(
        std::span<const EdgeCosts<tones>> edges, unsigned target, unsigned begin, unsigned end,
        unsigned payload, unsigned memory, std::span<const std::uint8_t> prefix,
        std::span<const std::uint8_t> suffix) noexcept {
    constexpr auto bits = tone_bits(tones);
    const unsigned states = 1U << (bits * memory);
    const auto known = begin < memory ? static_cast<unsigned>(std::min<std::size_t>(prefix.size(), memory - begin)) : 0U;
    const unsigned known_mask = (1U << (bits * known)) - 1U;
    const auto combine = [](Bound left, Bound right) {
        if constexpr (additive) return add(left, right);
        else return maximum(left, right);
    };
    unsigned known_state = 0;
    for (const auto tone : prefix.last(known)) known_state = known_state * tones + tone;
    StateCosts<tones> before{};
    if (known) {
        for (unsigned state = 0; state < states; ++state) {
            if (((state >> (bits * begin)) & known_mask) != known_state) before[state] = unreachable;
        }
    }
    for (unsigned slot = begin; slot < target; ++slot) {
        StateCosts<tones> next;
        next.fill(unreachable);
        for (unsigned state = 0; state < states; ++state) {
            for (unsigned tone = 0; tone < tones; ++tone) {
                auto& destination = next[(state * tones + tone) & (states - 1U)];
                destination = minimum(destination, combine(before[state], edges[slot][state][tone]));
            }
        }
        before = next;
    }

    StateCosts<tones> after{};
    for (unsigned n = end; n > target + 1; --n) {
        const unsigned slot = n - 1;
        const auto [first_tone, end_tone] = slot_tones<tones>(slot, payload, suffix);
        StateCosts<tones> previous;
        previous.fill(unreachable);
        for (unsigned state = 0; state < states; ++state) {
            for (unsigned tone = first_tone; tone < end_tone; ++tone) {
                const auto next = (state * tones + tone) & (states - 1U);
                previous[state] = minimum(previous[state], combine(edges[slot][state][tone], after[next]));
            }
        }
        after = previous;
    }

    std::array<Bound, tones> result;
    result.fill(unreachable);
    for (unsigned state = 0; state < states; ++state) {
        for (unsigned tone = 0; tone < tones; ++tone) {
            const auto next = (state * tones + tone) & (states - 1U);
            const auto cost = combine(combine(before[state], edges[target][state][tone]), after[next]);
            result[tone] = minimum(result[tone], cost);
        }
    }
    return result;
}

template<unsigned tones>
void local_bit_costs(BitCosts& costs_by_bit, unsigned target, const std::array<Bound, tones>& context) noexcept {
    constexpr auto bits = tone_bits(tones);
    for (unsigned bit = 0; bit < bits; ++bit) {
        auto& costs = costs_by_bit[bits * target + bit];
        costs.fill(unreachable);
        for (unsigned tone = 0; tone < tones; ++tone) {
            const auto label = ((tone ^ (tone >> 1U)) >> (bits - 1U - bit)) & 1U;
            costs[label] = minimum(costs[label], context[tone]);
        }
    }
}

template<unsigned tones>
LocalCosts local_costs(const DataModel& model, unsigned symbols, unsigned payload,
                       bool weight_soft, std::stop_token stop) {
    const unsigned memory = model.history_symbols;
    const unsigned states = 1U << (tone_bits(tones) * memory);
    std::vector<EdgeCosts<tones>> edges(symbols);
    std::vector<EdgeCosts<tones>> weighted(weight_soft ? symbols : 0);
    for (unsigned slot = 0; slot < symbols; ++slot) {
        if (stop.stop_requested()) return {};
        const auto observed = model.observations.subspan(slot * data_samples_per_symbol, data_samples_per_symbol);
        const auto energy = observation_energy(observed);
        const auto budget = complete_slot_budget(model.symbol_error_radii[slot], model.relative_template_error, energy);
        const auto pilot_scale = weight_soft ? model.symbol_soft_scales[slot] : 1.0;
        const auto weight = square({pilot_scale, pilot_scale});
        const auto fraction = model.interpolation_fractions.empty() ? 0.0 : model.interpolation_fractions[slot];
        const auto [first_tone, end_tone] = slot_tones<tones>(slot, payload, model.following_tones);
        for (unsigned state = 0; state < states; ++state) {
            for (unsigned tone = first_tone; tone < end_tone; ++tone) {
                const auto row = (state * tones + tone) * data_samples_per_symbol;
                const auto residual = gain_branch_residual(model, observed, row, fraction, energy);
                edges[slot][state][tone] = positive_quotient(residual, budget);
                if (weight_soft) weighted[slot][state][tone] = positive_quotient(residual, weight);
            }
        }
    }

    LocalCosts result;
    for (unsigned target = 0; target < payload; ++target) {
        if (stop.stop_requested()) return {};
        const std::array starts{target, target, target > memory ? target - memory : 0U};
        const std::array ends{target + 1, std::min(symbols, target + 2), std::min(symbols, target + memory + 1)};
        for (unsigned window = 0; window < local_windows; ++window) {
            const auto context = local_tone_costs<tones, false>(edges, target, starts[window], ends[window], payload,
                                                         memory, model.preceding_tones, model.following_tones);
            local_bit_costs<tones>(result.exact[window], target, context);
        }
        if (weight_soft) {
            // A symbol can affect every observation through target + memory.
            // A shorter prefix may contain only earlier symbols and small fit
            // residuals. Score the observed causal extent as one hypothesis.
            const auto end = std::min(symbols, target + memory + 1);
            const auto soft = local_tone_costs<tones, true>(weighted, target, target, end, payload,
                                                     memory, model.preceding_tones, model.following_tones);
            local_bit_costs<tones>(result.soft, target, soft);
            const auto scales = model.symbol_soft_scales.subspan(target, end - target);
            result.soft_minimum_scale[target] = *std::ranges::min_element(scales);
        }
    }
    return result;
}

bool valid_radius(double value) noexcept {
    // Keep squared budgets away from zero and overflow under normalization.
    return value >= 0x1p-450 && value <= 0x1p450;
}

bool valid_sample(std::complex<double> value) noexcept {
    return std::abs(value.real()) <= 0x1p40 && std::abs(value.imag()) <= 0x1p40;
}

template<unsigned tones>
void validate(const DataModel& model, std::size_t sample_count, std::span<const std::uint8_t> suffix,
              bool local_gain) {
    if (model.tone_count != tones || model.observations.size() != sample_count ||
        model.history_symbols > maximum_data_memory ||
        model.branch_templates.size() != (1ULL << (tone_bits(tones) * (model.history_symbols + 1))) *
            data_samples_per_symbol) {
        throw std::invalid_argument("Invalid active FSK DATA geometry");
    }
    const auto fraction_valid = [](double fraction) { return fraction >= 0.0 && fraction <= 1.0; };
    if (model.later_branch_templates.empty() ? !model.interpolation_fractions.empty() :
        model.later_branch_templates.size() != model.branch_templates.size() ||
        model.interpolation_fractions.size() != sample_count / data_samples_per_symbol ||
        !std::ranges::all_of(model.interpolation_fractions, fraction_valid)) {
        throw std::invalid_argument("Invalid active FSK bracketing bank or slot fraction");
    }
    const auto valid_tone = [](auto tone) { return tone < tones; };
    if ((!local_gain && model.preceding_tones.size() < model.history_symbols) ||
        !std::ranges::all_of(model.preceding_tones, valid_tone) ||
        !std::ranges::equal(model.following_tones, suffix)) {
        throw std::invalid_argument("Invalid active FSK predecessor or suffix");
    }
    if (model.symbol_error_radii.empty() ? !valid_radius(model.group_error_radius) :
        model.symbol_error_radii.size() != sample_count / data_samples_per_symbol ||
        !std::ranges::all_of(model.symbol_error_radii, valid_radius)) {
        throw std::invalid_argument("Invalid active FSK DATA disturbance radius");
    }
    if ((local_gain && (model.symbol_error_radii.empty() ||
                       !(model.relative_template_error >= 0.0 && model.relative_template_error < 1.0))) ||
        (!local_gain && model.relative_template_error != 0.0)) {
        throw std::invalid_argument("Invalid active FSK local gain disturbance allowance");
    }
    if (!model.symbol_soft_scales.empty() &&
        (model.symbol_soft_scales.size() != sample_count / data_samples_per_symbol ||
         !std::ranges::all_of(model.symbol_soft_scales, valid_radius))) {
        throw std::invalid_argument("Invalid active FSK soft evidence scale");
    }
    if (!std::ranges::all_of(model.observations, valid_sample) ||
        !std::ranges::all_of(model.branch_templates, valid_sample) ||
        !std::ranges::all_of(model.later_branch_templates, valid_sample)) {
        throw std::invalid_argument("Invalid active FSK DATA sample scale");
    }
}

struct WindowAgreement {
    unsigned allowed = 3U;
    unsigned definite = 0U;
    std::array<double, 2> opposing{infinity, infinity};
};

struct SoftAgreement {
    unsigned allowed = 3U;
    std::array<double, 2> gap{infinity, infinity};
    std::array<double, 2> stability_l2{infinity, infinity};

    void consider(const std::array<Bound, 2>& labels, double minimum_scale) noexcept {
        for (unsigned value = 0; value < labels.size(); ++value) {
            const auto selected_upper = labels[value].hi;
            const auto opposite_lower = labels[1U - value].lo;
            const auto lower = down(opposite_lower - selected_upper);
            if (!(lower > 0.0)) allowed &= ~(1U << value);
            gap[value] = std::min(gap[value], lower);
            if (lower > 0.0) {
                // Each square-root cost is a distance to a union of fixed
                // path subspaces. Distances are 1-Lipschitz in the weighted
                // norm, which is at most raw L2 divided by minimum_scale.
                const auto selected_distance = up(std::sqrt(selected_upper));
                const auto opposite_distance = down(std::sqrt(opposite_lower));
                const auto distance_gap = down(opposite_distance - selected_distance);
                const auto radius = std::max(0.0, down(distance_gap * (0.5 * minimum_scale)));
                stability_l2[value] = std::min(stability_l2[value], radius);
            }
        }
    }
};

float soft_weight(double magnitude, bool one) noexcept {
    const auto limited = std::min(magnitude, static_cast<double>(maximum_data_soft_magnitude));
    auto value = static_cast<float>(limited);
    if (value > limited) value = std::nextafter(value, 0.0F);
    return one || value == 0.0F ? value : -value;
}

template<unsigned tones>
DataDecision decide_local(std::span<const DataModel> models, unsigned symbols, unsigned payload,
                          double threshold, std::stop_token stop) {
    constexpr auto bits = tone_bits(tones);
    DataDecision decision;
    decision.bit_count = bits * payload;
    const bool weight_soft = std::ranges::all_of(models, [](const auto& model) {
        return !model.symbol_soft_scales.empty();
    });
    std::array<std::array<WindowAgreement, maximum_data_symbols * 2>, local_windows> agreement;
    std::array<SoftAgreement, maximum_data_symbols * 2> soft_agreement;
    for (const auto& model : models) {
        if (stop.stop_requested()) return {};
        validate<tones>(model, symbols * data_samples_per_symbol, models.front().following_tones, true);
        const auto costs = local_costs<tones>(model, symbols, payload, weight_soft, stop);
        if (stop.stop_requested()) return {};
        if (weight_soft) {
            for (unsigned bit = 0; bit < decision.bit_count; ++bit)
                soft_agreement[bit].consider(costs.soft[bit], costs.soft_minimum_scale[bit / bits]);
        }
        bool any_possible = false;
        bool any_definite = false;
        for (unsigned window = 0; window < local_windows; ++window) {
            for (unsigned bit = 0; bit < decision.bit_count; ++bit) {
                const auto& labels = costs.exact[window][bit];
                if (std::min(labels[0].lo, labels[1].lo) > 1.0) continue;
                any_possible = true;
                auto& entry = agreement[window][bit];
                for (unsigned value = 0; value < labels.size(); ++value) {
                    const auto competitor = labels[1U - value].lo;
                    if (competitor <= threshold || labels[value].lo > 1.0)
                        entry.allowed &= ~(1U << value);
                    if (labels[value].hi <= 1.0) {
                        entry.definite |= 1U << value;
                        any_definite = true;
                    }
                    entry.opposing[value] = std::min(entry.opposing[value], competitor);
                }
            }
        }
        decision.possible_models += any_possible;
        decision.confirmed_models += any_definite;
    }

    for (unsigned bit = 0; bit < decision.bit_count; ++bit) {
        unsigned qualified = 0;
        std::array<double, 2> margins{};
        for (unsigned window = 0; window < local_windows; ++window) {
            const auto& entry = agreement[window][bit];
            if (entry.allowed == 0U || entry.allowed == 3U || !(entry.definite & entry.allowed)) continue;
            const bool one = entry.allowed == 2U;
            qualified |= entry.allowed;
            margins[one] = std::max(margins[one], entry.opposing[one]);
        }
        if (qualified == 1U || qualified == 2U) {
            const bool one = qualified == 2U;
            decision.bits[bit] = one ? 1 : -1;
            decision.relative_margin_lower[bit] = down(std::sqrt(margins[one]));
        }
        const auto& soft = soft_agreement[bit];
        if (weight_soft && (soft.allowed == 1U || soft.allowed == 2U) && (qualified == 0U || qualified == soft.allowed)) {
            const bool one = soft.allowed == 2U;
            decision.soft[bit] = soft_weight(soft.gap[one], one);
            if (decision.soft[bit] != 0.0F) decision.soft_stability_l2[bit] = soft.stability_l2[one];
        }
    }
    return decision;
}

template<unsigned tones>
DataDecision decode_configured_data(std::span<const DataModel> models, double multiple, std::stop_token stop,
                                    DataEvidencePolicy policy) {
    const auto count = models.front().observations.size();
    const auto suffix = models.front().following_tones;
    const auto symbols = count / data_samples_per_symbol;
    if (count % data_samples_per_symbol || suffix.size() > maximum_data_memory || symbols <= suffix.size() ||
        symbols - suffix.size() > maximum_data_symbols ||
        std::ranges::any_of(suffix, [](std::uint8_t tone) { return tone >= tones; })) {
        throw std::invalid_argument("Invalid active FSK DATA observation span");
    }
    const auto payload = static_cast<unsigned>(symbols - suffix.size());
    const auto threshold = square({multiple, multiple}).hi;
    if (policy == DataEvidencePolicy::local_complex_gain)
        return decide_local<tones>(models, static_cast<unsigned>(symbols), payload, threshold, stop);
    DataDecision decision;
    decision.bit_count = tone_bits(tones) * payload;
    std::array<unsigned, maximum_data_symbols * 2> allowed;
    allowed.fill(3U);
    std::array<std::array<double, 2>, maximum_data_symbols * 2> opposing{};
    for (auto& bit : opposing) bit.fill(infinity);
    for (const auto& model : models) {
        if (stop.stop_requested()) return {};
        validate<tones>(model, count, suffix, false);
        const auto costs = minimum_costs<tones>(model, static_cast<unsigned>(symbols), payload, stop);
        if (stop.stop_requested()) return {};
        if (costs.best.lo > 1.0) continue;
        ++decision.possible_models;
        if (costs.best.hi <= 1.0) ++decision.confirmed_models;
        for (unsigned bit = 0; bit < decision.bit_count; ++bit) {
            for (unsigned value = 0; value < 2; ++value) {
                const auto competitor = costs.bits[bit][1U - value].lo;
                if (competitor <= threshold || costs.bits[bit][value].lo > 1.0)
                    allowed[bit] &= ~(1U << value);
                opposing[bit][value] = std::min(opposing[bit][value], competitor);
            }
        }
    }
    if (decision.confirmed_models == 0) return decision;
    for (unsigned bit = 0; bit < decision.bit_count; ++bit) {
        if (allowed[bit] == 0U || allowed[bit] == 3U) continue;
        const bool one = allowed[bit] == 2U;
        decision.bits[bit] = one ? 1 : -1;
        decision.relative_margin_lower[bit] = down(std::sqrt(opposing[bit][one]));
    }
    return decision;
}

} // namespace

DataDecision decode_data(std::span<const DataModel> models, double multiple, std::stop_token stop,
                         DataEvidencePolicy policy) {
    if (models.empty() || models.size() > maximum_data_models ||
        !(multiple >= 1.0 && multiple <= 0x1p40) ||
        (policy != DataEvidencePolicy::coherent_group && policy != DataEvidencePolicy::local_complex_gain)) {
        throw std::invalid_argument("Invalid active FSK DATA hypotheses or margin");
    }
    if (!arithmetic_environment()) {
        throw std::invalid_argument("Active FSK DATA bounds require round-to-nearest binary64 with gradual underflow");
    }
    if (models.front().tone_count == 2) return decode_configured_data<2>(models, multiple, stop, policy);
    if (models.front().tone_count == 4) return decode_configured_data<4>(models, multiple, stop, policy);
    throw std::invalid_argument("Invalid active FSK DATA tone count");
}

} // namespace datapump::fast::fsk::active
