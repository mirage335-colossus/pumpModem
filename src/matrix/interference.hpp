#pragma once

#include "datapump/matrix/receiver.hpp"
#include "search_fft.hpp"

#include <array>
#include <vector>

namespace datapump::matrix::detail {

// Protect FFT and accumulator ranges before admitting external input.
inline bool valid_matrix_iq(Sample z) {
    return std::abs(z.real()) <= 1.e6f && std::abs(z.imag()) <= 1.e6f;
}

// Long multi-window satellite looks already estimate their background
// per bin. Cascading a time-domain notch biases that estimator.
inline bool uses_satellite_floor(const Profile& p, const Search& s) {
    return p.coded_mfsk && s.satellite_carrier_tracking && !p.fhss.enabled() &&
           !s.mfsk_coherent_symbol && s.mfsk_windows() > 1 && p.mfsk_looks >= 20;
}

// Detector-only windowing. No delay, no padding and no reconstructed samples
// at either end of a capture. The next frame uses only preceding raw IQ.
class LineGuard {
    struct Peak { float bin{}, power{}, skirt{}; };
    struct Track {
        float bin{}, first_bin{}, velocity{}, skirt{};
        unsigned seen{}, misses{};
        Sample pole{}, zero{};
        float gain{}, mix{};
        struct Stage { Sample x{}, y{}; };
        std::array<Stage, 2> stages{};
    };
    static constexpr unsigned capacity = 8;
    const unsigned size_, edge_, confirm_;
    const float spacing_, max_step_, width_budget_, excursion_;
    modem::detail::search_fft::FloatPlan plan_;
    std::vector<Sample> frame_;
    std::vector<float> window_, power_, trend_, sorted_;
    std::array<Track, capacity> tracks_{};
    unsigned used_{};
    InterferenceReport report_{};

    void analyze(std::stop_token stop);
    void tune(Track& t, float width);
public:
    static bool eligible(const Profile& p, const Search& s);
    static std::size_t workspace(const Profile& p, const Search& s);
    LineGuard(const Profile& p, const Search& s, std::size_t longest_tone);
    void reset();
    void condition(std::span<Sample> iq, std::stop_token stop = {});
    const InterferenceReport& report() const { return report_; }
};

} // namespace datapump::matrix::detail
