#pragma once

#include "noise-cover.hpp"

#include <cstddef>
#include <span>

namespace matrix_detector_mockup {

// Upper bound on future receive samples consulted for any residual sample.
// The caller also accounts for any receive-filter support before this stage.
inline constexpr std::size_t cover_cancellation_lookahead_samples = 2047;

struct CoverCancellationReport {
    unsigned fitted_windows{};
    unsigned rejected_windows{};
    double predicted_suppression_db{}; // Receive energy reduction over all searched samples.
    int acquisition_delay_samples{}; // Dominant integer lag in the first admitted group.
    std::size_t lookahead_samples{};
};

// The spans share a nominal calendar, with the keyed reference zero outside
// its scheduled support. Fits use only receive samples and that independent
// reference. Ungated samples keep their original values. Returns false for
// invalid inputs; acquisition without any admitted fits is a valid result.
bool cancel_received_cover(std::span<IqSample> received, std::span<const IqSample> reference,
                           CoverCancellationReport& report);

} // namespace matrix_detector_mockup
