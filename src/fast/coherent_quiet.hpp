#pragma once

#include <array>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <limits>
#include <optional>
#include <span>
#include <stop_token>
#include <string_view>

namespace datapump::fast::detail {

inline constexpr std::size_t coherent_quiet_words=8;
inline constexpr std::size_t coherent_quiet_word_symbols=16;
inline constexpr std::size_t coherent_quiet_filter_taps=21;
inline constexpr unsigned coherent_quiet_maximum_symbol_offset=4096;

// All coordinates are local public waveform coordinates. The timing cell is
// common to every word. Feedback-generated samples are deliberately excluded.
struct CoherentQuietWord {
    double first_symbol_offset=0.;
    std::size_t count=coherent_quiet_word_symbols,filter_taps=1;
    // Distinct actual public symbol locations. Classic fragments combine
    // four four-symbol pilots; no DATA symbols fill the gaps.
    std::array<unsigned,coherent_quiet_word_symbols> symbol_offsets{0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
    std::array<std::complex<double>,coherent_quiet_word_symbols> known{};
    std::array<std::complex<double>,coherent_quiet_filter_taps> weights{{1.}};
};
struct CoherentQuietCell {
    double center_low=0.,center_high=0.;
    double period_low=0.,period_high=0.;
    // Common residual carrier after the canonical input mixer, in radians
    // per processing input sample. This is not a DATA-tracker point estimate.
    double frequency_low=0.,frequency_high=0.;
};
struct CoherentQuietHistory {
    // Same circular layout as the canonical receiver's filtered ring. Valid
    // integer ticks are max(0,past_last-size)..past_last-1; no zero padding.
    std::span<const std::complex<double>> ring;
    std::uint64_t past_last_tick=0;
};
struct CoherentQuietLimits {
    std::size_t maximum_cells=65536;
    unsigned maximum_depth=24;
};
struct CoherentQuietPositiveWord {
    bool present=false;
    double source_end_offset=0.;
    std::uint64_t physical_past_last_tick=0;
};
enum class CoherentQuietPresence {pending,present,absent,unscored};
struct CoherentQuietEvidence {
    CoherentQuietPresence presence=CoherentQuietPresence::unscored;
    std::uint64_t required_first_tick=0,required_past_last_tick=0;
    std::size_t evaluated_cells=0,workspace_bytes=0;
    std::size_t prepared_geometries=0,interpolation_samples=0,filter_macs=0,carrier_tables=0;
    std::size_t identity_projection_reuses=0,negative_leaf_cells=0;
    double negative_parameter_fraction=0.,largest_negative_leaf_mean_upper=0.;
    double smallest_negative_center_width=0.,largest_negative_center_width=0.;
    double maximum_sampled_mean=0.,maximum_mean_upper=0.,maximum_fragment_upper=0.;
    bool fully_observed=false,exact_zero=false;
    // On a positive unit this hull retains every cell not certified negative,
    // including unvisited cells when a bound expires. It is never a best fit.
    bool has_compatible_cell_hull=false;
    // Every initial cell is either certified negative or represented in the
    // retained hull. A numerical failure may leave a partial diagnostic hull;
    // that hull is never a timing-transport receipt.
    bool family_partition_complete=false;
    CoherentQuietCell compatible_cell_hull{};
    // Actual retained leaf at the high timing boundary, for the current
    // bounded clock-locality investigation; it is not an extra hypothesis.
    CoherentQuietCell highest_retained_cell{};
    std::uint64_t latest_present_tick=0;
    std::array<CoherentQuietPositiveWord,coherent_quiet_words> positive_words{};
    // Actual sampled evidence of nonabsence is weaker than strong presence.
    // The point never supplies a timing hull or physical-absence credit.
    bool has_nonabsence_point=false;
    CoherentQuietCell nonabsence_point{};
    std::array<CoherentQuietPositiveWord,coherent_quiet_words> nonabsence_words{};
    std::string_view reason;
};

enum class CoherentQuietExhaustedBudget {none,cells,depth,storage};
// Internal result tags carried by reason; no received text selects this state.
// Operating callers discard the exhausted unit without replay, timing refresh
// or physical-absence credit from its retained/unvisited cells.
CoherentQuietExhaustedBudget coherent_quiet_exhausted_budget(const CoherentQuietEvidence&) noexcept;

enum class CoherentQuietTimingReceipt {unscored,compatible,contradiction};
// Validate the inference boundary, independently of source/physical freshness.
// A partial diagnostic hull, a point-only call or cancellation cannot transport
// timing; an observed point excluded by a complete family is a contradiction.
CoherentQuietTimingReceipt coherent_quiet_timing_receipt(const CoherentQuietEvidence& family,
    const CoherentQuietEvidence& checked_point,bool cancelled=false) noexcept;

class SsbWorkPool;
class CoherentQuietCurve;
struct CoherentQuietCurveCacheView {
    const CoherentQuietCurve* raw=nullptr;
    const CoherentQuietCurve* filtered=nullptr;
    CoherentQuietWord word;
    std::uint64_t reference_tick=0;
    long double low=0,high=0;
};
struct CoherentQuietCurveCacheProgress {
    std::size_t prepared=0,reused=0,unavailable=0;
    std::uint64_t required_first_tick=0,required_past_last_tick=0;
    bool pending=false,stale=false;
};

// Synchronous private component seam. The provider borrows the immutable
// input/cache owned by its caller; neither it nor the supplied cache view may
// escape the family call. A missing bound is unscored, never an affine-negative
// fallback. The canonical operating entry point below does not use this seam.
// Initial center is t(0), and initial period endpoints bound the FULL
// instantaneous derivative. Descendant periods may constrain a unit secant;
// every provider target must remain inside that initial endpoint/FF/cubic
// hull. This also preserves the fully observed exact-zero certificate.
struct CoherentQuietComponentBounds {
    void* context=nullptr;
    std::optional<double> (*upper)(void*,std::size_t,CoherentQuietCell,
        const CoherentQuietCurveCacheView&)=nullptr;
};
// Immutable public-fragment curves are shared by successive rolling units.
// Keys use actual source identities, rather than each unit's moving midpoint.
class CoherentQuietCurveCache {
public:
    explicit CoherentQuietCurveCache(double nominal_period,std::shared_ptr<SsbWorkPool> workers={},
        double future_source_extent=0.,std::size_t byte_budget=std::numeric_limits<std::size_t>::max());
    ~CoherentQuietCurveCache();
    CoherentQuietCurveCache(CoherentQuietCurveCache&&) noexcept;
    CoherentQuietCurveCache& operator=(CoherentQuietCurveCache&&) noexcept;
    void prepare(CoherentQuietHistory,std::span<const CoherentQuietWord,coherent_quiet_words>,
        std::uint64_t reference_tick,CoherentQuietCell,std::optional<std::uint64_t> source_reference,
        std::stop_token={});
    std::optional<double> upper(std::size_t word,CoherentQuietCell) const;
    std::optional<CoherentQuietCurveCacheView> diagnostic_view(std::size_t word,CoherentQuietCell) const;
    std::size_t workspace_bytes() const noexcept;
    const CoherentQuietCurveCacheProgress& progress() const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Only fully covered cells can establish absence. Derivative and arithmetic
// bounds cover the actual cubic interpolant between sample points; exhausted
// work, unavailable history and nonfinite inputs remain unscored/pending.
CoherentQuietEvidence coherent_quiet_family(CoherentQuietHistory,
    std::span<const CoherentQuietWord,coherent_quiet_words>,
    std::uint64_t reference_tick,CoherentQuietCell,CoherentQuietLimits={},std::stop_token={},
    CoherentQuietCurveCache* cache=nullptr,std::optional<std::uint64_t> source_reference={});

CoherentQuietEvidence coherent_quiet_component_family(CoherentQuietHistory,
    std::span<const CoherentQuietWord,coherent_quiet_words>,std::uint64_t reference_tick,
    CoherentQuietCell,CoherentQuietComponentBounds,CoherentQuietLimits={},std::stop_token={},
    CoherentQuietCurveCache* cache=nullptr,std::optional<std::uint64_t> source_reference={});

// This measured point can veto quiet only. No negative decision or interval
// narrowing escapes this API; the full admitted family remains authoritative.
CoherentQuietEvidence coherent_quiet_point_presence(CoherentQuietHistory,
    std::span<const CoherentQuietWord,coherent_quiet_words>,std::uint64_t reference_tick,
    CoherentQuietCell point,std::stop_token={});

} // namespace datapump::fast::detail
