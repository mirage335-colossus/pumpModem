#pragma once

#include "fsk_active_acquisition.hpp"
#include "fsk_active_data.hpp"
#include "fsk_active_word.hpp"
#include "fsk_timing_interval.hpp"

#include <cmath>
#include <optional>

namespace datapump::fast::fsk::active {

// Epoch set carried over the public calendar. Only a complete set of
// independently qualified positive timing cells can update it. Dependent
// measurements or an unsupported signal may leave the old set to age.
class TimingServo {
public:
    explicit TimingServo(double clock_ppm):clock_ppm_(clock_ppm) {}

    std::optional<detail::FskTimingInterval> predict(std::uint64_t reference_tick) const {
        if(!epoch_)return {};
        const auto estimate=detail::fsk_timing_predict(*epoch_,reference_tick,clock_ppm_);
        return estimate.qualified?std::optional(estimate.interval):std::nullopt;
    }

    bool observe(const detail::FskTimingInterval& complete_positive_set) {
        if(!std::isfinite(complete_positive_set.lo)||!std::isfinite(complete_positive_set.hi)||
           complete_positive_set.lo<0||complete_positive_set.hi<complete_positive_set.lo||
           (epoch_&&complete_positive_set.reference_tick<epoch_->reference_tick))return false;
        if(!epoch_) {epoch_=complete_positive_set;return true;}
        const auto carried=predict(complete_positive_set.reference_tick);
        if(!carried)return false;
        const auto verified=detail::fsk_timing_intersect(*carried,complete_positive_set);
        if(!verified.qualified)return false;
        epoch_=verified.interval;
        return true;
    }

private:
    double clock_ppm_;
    std::optional<detail::FskTimingInterval> epoch_;
};

inline constexpr auto public_slots=pilot_word_size;
inline constexpr auto group_ticks=(public_slots+maximum_data_symbols)*data_samples_per_symbol;

// Complete conditional envelopes in the 2 kHz observation norm. Each pilot
// observation is within pilot_slot_l2 of the same endpoint response. Between
// endpoints, the physical response can depart from affine interpolation by
// at most interpolation_l2. These allowances include clock, converter and
// channel effects. Observed fit residuals do not establish these bounds.
struct ServoAllowance {
    double pilot_slot_l2{};
    double data_slot_l2{};
    double interpolation_l2{};
    DataEvidencePolicy evidence{DataEvidencePolicy::coherent_group};
    // Adaptive weighting from physically observed public pilot residuals.
    // These weights supply neither a bounded disturbance nor a hard sign.
    bool measured_soft_weights{};
};

// An early observation grid can lead the physical clock by more than a
// slot. When it never follows the earliest arrival, unknown sub-slot epoch
// is absorbed by causal memory, independent of which path is strongest.
struct CausalGrid {
    std::uint64_t first_tick{};
    unsigned memory{};
};

std::optional<CausalGrid> causal_grid(const detail::FskTimingInterval& start,
    const detail::FskTimingInterval& following, unsigned maximum_path_ticks);

struct ServoDecision {
    bool leading_word_consistent{};
    bool following_word_consistent{};
    DataDecision data{};
};

class PilotServo {
public:
    explicit PilotServo(unsigned tone_count=4);

    // A positive pilot has to fit the transmitted word and exclude an
    // unchanging slot behind the same oscillator/clock disturbance bound.
    bool positive_word(AnalysisSupport, CausalGrid, double pilot_slot_l2,std::span<const unsigned> word={}) const;
    bool observed_word(AnalysisSupport, CausalGrid,std::span<const unsigned> word={}) const;

    // Two entire positive pilot words bracket one DATA block. The initial
    // delayed observations of the trailing word also score DATA and are
    // excluded from its fit.
    ServoDecision score(AnalysisSupport, CausalGrid, ServoAllowance, std::stop_token={},
        std::span<const unsigned> first_word={},std::span<const unsigned> following_word={}) const;

private:
    unsigned tone_count_;
    std::optional<WordGeometry> geometry(std::span<const unsigned>,unsigned memory) const;
};

}
