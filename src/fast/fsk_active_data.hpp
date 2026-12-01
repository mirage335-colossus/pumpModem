#pragma once

#include <array>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stop_token>

namespace datapump::fast::fsk::active {

inline constexpr std::size_t data_samples_per_symbol = 64;
inline constexpr std::size_t maximum_data_symbols = 16;
inline constexpr std::size_t maximum_data_memory = 4;
inline constexpr std::size_t maximum_data_models = 8;
inline constexpr float maximum_data_soft_magnitude = 12.0F;

// A bounded hypothesis on the aligned 2 kHz complex baseband grid. Observed
// DATA starts at chip zero, with its first symbol in the same phase convention
// as the template bank. The detector accounts for the nominal phase on
// later symbols. Bank row order is `state * tone_count + next_tone`, where
// state is the oldest-to-newest history in that radix and each row has 64 chips.
// The tone labels are indices prior to Gray mapping.
//
// The absolute error budget must cover every source of model disagreement,
// including noise, fitted response, drift, timing cells and capture filtering.
// Supply a group L2 radius or independently valid L2 radii for each observed
// symbol. When the latter are present they replace the group radius.
// Optional following tones describe a known public suffix after DATA. Its
// observations can resolve delayed DATA without treating the suffix as DATA.
// Optional bracketing banks share the same branch indices and phase reference.
// A fraction in [0,1] for each observed slot selects linear interpolation
// between the two banks. The disturbance budget must include the mismatch
// between this interpolation and the actual response within each slot.
// In local_complex_gain mode, radius entries can instead describe additive
// disturbances before charging relative template error. This optional error
// is an independent L2 bound on template perturbation as a fraction of the
// template L2 norm, before scaling by the unknown complex gain. A known
// predecessor span may be empty or give only the immediately preceding tones.
// Optional positive symbol_soft_scales have one entry per observed slot.
// They are independent pilot L2 scales for FEC weighting only and do not
// affect the complete disturbance allowance. All models must supply them
// for local_complex_gain soft evidence to be available.
struct DataModel {
    std::span<const std::complex<double>> observations;
    std::span<const std::complex<double>> branch_templates;
    std::span<const std::uint8_t> preceding_tones;
    unsigned history_symbols = 0;
    double group_error_radius = 0.0;
    std::span<const double> symbol_error_radii{};
    std::span<const std::uint8_t> following_tones{};
    std::span<const std::complex<double>> later_branch_templates{};
    std::span<const double> interpolation_fractions{};
    double relative_template_error = 0.0;
    std::span<const double> symbol_soft_scales{};
    unsigned tone_count = 4;
};

enum class DataEvidencePolicy {
    coherent_group,
    local_complex_gain,
};

struct DataDecision {
    // +1 is a certified one, -1 a certified zero, and 0 an erasure.
    std::array<std::int8_t, maximum_data_symbols * 2> bits{};
    std::array<double, maximum_data_symbols * 2> relative_margin_lower{};
    std::size_t bit_count = 0;
    // Under local_complex_gain these counts include a model if it permits,
    // respectively definitely fits, any tested local window.
    std::size_t possible_models = 0;
    std::size_t confirmed_models = 0;
    // FEC weights from max-log path separation over the observed causal
    // neighborhood of each target. Positive favors a one, negative favors
    // a zero, and zero means ambiguous or unsupported.
    // Magnitudes are capped and serve as FEC weights only.
    std::array<float, maximum_data_symbols * 2> soft{};
    // Raw observation L2 lower bound on the perturbation needed to change
    // the fixed soft preference. A perturbation strictly below this radius
    // in each model's causal window preserves its metric preference with
    // templates and weights held fixed. Zero for erased soft bits. This
    // does not estimate actual model error or enter any receiver decision.
    std::array<double, maximum_data_symbols * 2> soft_stability_l2{};
};

// Include every alignment/channel hypothesis that may contain the received
// waveform. Given at least one definite fit, a bit is emitted only when all
// surviving models agree and the opposite bit requires more than `multiple`
// times the complete disturbance budget in every such model. This conditional
// DATA certificate provides no physical absence decision.
// local_complex_gain requires per-symbol error radii and fits an arbitrary
// common complex gain within each symbol. It considers one slot, the current
// and next slots, and a history-sized context on both sides. Each certificate
// uses observed samples and allows every unknown history at its left edge.
DataDecision decode_data(std::span<const DataModel> models, double multiple = 4.0,
                         std::stop_token stop = {},
                         DataEvidencePolicy policy = DataEvidencePolicy::coherent_group);

} // namespace datapump::fast::fsk::active
