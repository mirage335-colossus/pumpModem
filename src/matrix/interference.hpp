#pragma once

#include "datapump/matrix/receiver.hpp"
#include "search_fft.hpp"

#include <array>
#include <cmath>
#include <functional>
#include <vector>

namespace datapump::matrix::detail {

// Keep the streaming conditioner and the downstream projector on the
// same batch geometry, including backlogged or simulated input.
std::size_t receive_batch_samples(const Profile&, bool grouped_calendar);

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

// Long, noncoherent holds use the delayed background of each physical
// position. A wide linear satellite search sums 2*side+1 bins of a
// twofold-padded FFT. Count only the disjoint, unpadded subset on one
// aperture (at least side bins), never *positions* whose apertures overlap.
// This is a noise-scatter scale for deciding when to normalize, not the
// admission threshold or a claim that filtered noise is independent.
inline bool mfsk_colored_background(float low,float median,float high,unsigned looks,unsigned bins) {
    if (!(median>0 && high<1.e5f*median)) return false;
    const float ratio=1.f+4.f/std::sqrt(float(looks)*bins);
    return high>ratio*median || (bins>1 && low*ratio<median);
}

// Estimate missing receive bandwidth in physical frequency order before
// guard weighting or any keyed permutation. All offsets of the same FFT
// share the observations, but each aperture has its own availability.
struct MfskPassband {
    static constexpr unsigned capacity = 256, block = 8, lifetime = 8 * block;
    std::array<float, capacity> power{};
    unsigned count{}, age{};
    struct Edge {
        std::array<std::uint8_t,64> lost{};
        unsigned width{}, partial{};
        bool broad{};
    };

    // Reject dominant tones as training samples without mistaking one
    // bright burst for a reopened band. Reset on silence or old history.
    enum class Update { pending, ready, reset };
    Update observe(std::span<const Sample> fft, unsigned edge);
    std::uint64_t missing(unsigned positions, unsigned step, int first, unsigned side, Edge* edge = nullptr) const;
    static bool neutralize(std::span<float> row, std::uint64_t mask, const Edge* edge = nullptr);
};

// Weight a normalized, twofold zero-padded DATA spectrum before
// overlapping placements or multiple search windows share this look.
struct SpectralGuard {
    static constexpr unsigned capacity=256;
    // The noise scale may change while the line history stays useful.
    std::uint64_t missing{};
    std::array<float,capacity> mean{};
    float occupancy{}, competition{}, typical{};
    unsigned count{};
    std::array<float,64> levels{};
    unsigned cursor{};
    void set_missing(std::uint64_t mask);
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

// One detector per physical stream. A confirmed track can protect its own
// opening before projection, without rescoring any historical hypotheses.
class LineGuard {
    struct Peak { float bin{}, power{}, skirt{}, instantaneous{}; };
    struct Track {
        float bin{}, first_bin{}, velocity{}, skirt{};
        unsigned seen{}, misses{};
        float measured{};
        unsigned coherent_pairs{};
        bool acquired{};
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
    const bool sub9_, coded_mfsk_;
    bool moving_group_{};
    float pulse_level_{};
    unsigned used_{};
    InterferenceReport report_{};

    // The causal pass already treats confirmed lines, sweeps and impulses.
    // Only missing leading sections of newly confirmed tracks are eligible
    // for additional work. Frame locations are in the short detector grid.
    struct Mark { float bin{}, width{}; };
    static constexpr unsigned slots = capacity + dense_capacity;
    struct Aperture {
        std::array<Mark,slots> marks{};
        std::uint64_t matched{};
        float available{}, max_sweep{};
        unsigned treated{};
        bool ready{};
    };
    static_assert(slots<=64);
    using Sink = std::function<void(std::span<const Sample>,std::span<const Sample>)>;
    const std::size_t delay_, transfer_;
    const bool keep_original_;
    std::vector<Sample> held_, original_;
    std::vector<Aperture> apertures_;
    std::array<Track,slots> leading_{};
    std::size_t head_{}, pending_{}, current_{};
    void remember();
    void filter_opening(std::span<Sample> frame, const Aperture& aperture);
    void release(std::size_t n, std::stop_token, const Sink&);

    void analyze(std::stop_token stop);
    void analyze_dense(std::stop_token stop);
    void analyze_motion(std::stop_token stop);
    void share_bandwidth();
    static Sample reject(Track& line, Sample input, float fade);
    void tune(Track& t, float width, bool moving_group = false);
public:
    static bool eligible(const Profile& p, const Search& s);
    static std::size_t lookahead_bytes(const Profile& p, const Search& s,
                                       std::size_t longest_tone = 0, bool keep_original = false);
    static std::size_t workspace(const Profile& p, const Search& s,
                                 std::size_t longest_tone = 0, bool keep_original = false);
    LineGuard(const Profile& p, const Search& s, std::size_t longest_tone, bool keep_original = false);
    void reset();
    void condition(std::span<Sample> iq, std::stop_token stop = {});
    void stream(std::span<const Sample>, bool drain, std::stop_token, const Sink&);
    std::size_t pending() const { return pending_; }
    const InterferenceReport& report() const { return report_; }
};

} // namespace datapump::matrix::detail
