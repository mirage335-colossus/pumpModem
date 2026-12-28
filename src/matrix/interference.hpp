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

// Weight a normalized, twofold zero-padded DATA spectrum before
// overlapping placements or multiple search windows share this look.
struct SpectralGuard {
    static constexpr unsigned capacity=256;
    std::array<float,capacity> mean{};
    float occupancy{}, competition{}, typical{};
    unsigned count{};
    std::array<float,64> levels{};
    unsigned cursor{};
    void weight(std::span<Sample> fft, unsigned edge, unsigned looks, float energy, bool learn);
};

// Narrow spread histories can separate a weak held tone from nearby
// interference more finely than a single look. One shared estimate in
// physical frequency order, independent of the message, key and clock.
class LongToneGuard {
    static constexpr unsigned positions = 64, max_bands = 9;
    using Powers = std::array<float, positions * max_bands>;
    using View = std::array<std::array<Sample, 3>, positions>;
    const unsigned count_, looks_, stride_, length_, bands_;
    std::array<View,8> views_{};
    std::vector<float> history_;
    std::array<double, positions * max_bands> sums_{};
    Powers partial_{}, mean_{}, pending_{}, inverse_{};
    unsigned observations_{};
    bool active_{};

    static std::size_t samples(const Profile& p);
    void learn();
public:
    static bool eligible(const Profile& p, const Search& s);
    static std::size_t workspace(const Profile& p, const Search& s);
    explicit LongToneGuard(const Profile& p);
    void reset();
    bool warming() const { return observations_ < 3; }
    void observe(std::span<const Sample> fft, unsigned low, unsigned step,
                 std::uint64_t next, std::uint64_t first_complete);
    bool refine(std::span<float> power, bool include_edges) const;
};

// Detector-only windowing. No delay, no padding and no reconstructed samples
// at either end of a capture. All decisions use the same preceding stream
// regardless of read boundaries. No state here is per search hypothesis.
class LineGuard {
    struct Peak { float bin{}, power{}, skirt{}, instantaneous{}; };
    struct Track {
        float bin{}, first_bin{}, velocity{}, skirt{};
        unsigned seen{}, misses{};
        Sample pole{}, zero{};
        float gain{}, mix{}, width{};
        struct Stage { Sample x{}, y{}; };
        std::array<Stage, 2> stages{};
    };
    static constexpr unsigned group_threshold = 8;
    static constexpr unsigned capacity = 24;
    static constexpr unsigned dense_capacity = 32;
    struct Tooth {
        Track filter{};
        int index{};
        Sample phase{};
    };
    struct Sweep {
        Track filter{};
        Sample step{1,0};
        float bin{}, velocity{}, start{};
        unsigned coherent{}, moving{}, coast{};
    };
    const unsigned size_, edge_, confirm_;
    const unsigned fine_, tile_, dense_confirm_;
    const float min_motion_, spacing_, max_step_, width_budget_, min_travel_, excursion_;
    modem::detail::search_fft::FloatPlan plan_;
    std::vector<Sample> frame_;
    std::vector<float> window_, power_, trend_, sorted_;
    std::array<Track, capacity> tracks_{};
    std::array<Sample, capacity> line_phase_{};
    std::array<Tooth,dense_capacity> teeth_{};
    Sweep sweep_{};
    std::vector<Sample> fine_frame_, short_frame_, previous_;
    std::vector<float> hann_, magnitudes_;
    unsigned fine_used_{}, dense_count_{}, credit_{}, pulse_hold_{};
    const bool sub9_;
    bool moving_group_{};
    float pulse_level_{};
    unsigned used_{};
    InterferenceReport report_{};

    void analyze(std::stop_token stop);
    void analyze_dense(std::stop_token stop);
    void analyze_motion(std::stop_token stop);
    void share_bandwidth();
    static Sample reject(Track& line, Sample input, float fade);
    void tune(Track& t, float width, bool moving_group = false);
public:
    static bool eligible(const Profile& p, const Search& s);
    static std::size_t workspace(const Profile& p, const Search& s);
    LineGuard(const Profile& p, const Search& s, std::size_t longest_tone);
    void reset();
    void condition(std::span<Sample> iq, std::stop_token stop = {});
    const InterferenceReport& report() const { return report_; }
};

} // namespace datapump::matrix::detail
