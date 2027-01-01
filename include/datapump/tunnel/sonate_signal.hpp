#pragma once

#include <array>
#include <complex>
#include <memory>
#include <ostream>
#include <span>

#include "datapump/types.hpp"

namespace datapump::tunnel::sonate {

inline constexpr unsigned slots = 96;
inline constexpr unsigned field_size = 96;
inline constexpr unsigned choices = 256;
inline constexpr unsigned sample_rate = 12000;
inline constexpr unsigned width = 80;
inline constexpr unsigned skip = 10;
inline constexpr unsigned training = 10 * width - skip;
inline constexpr unsigned extent = field_size * width - skip;

// Public, fixed field choice and absolute scheduled coordinate. This is an
// analog modem field, not an AX.25 parser or variable-length packet decoder.
Bytes field(unsigned slot, unsigned value);
// The paired marker occupies the seven chips after the three-character
// prefix. Each of the two protected bytes then uses 43 characters.
Bytes paired_field(unsigned slot, unsigned first, unsigned second);
// Experimental four-lane field, carrying four independently selected bytes
// in the same fixed 96-character envelope.
Bytes rapid_field(unsigned slot, const std::array<unsigned,4>& values);

struct Hit {
    float vote = 0;
    unsigned start = 0, polarity = 0;
    float hz = 0;
};

struct Ranked {
    std::array<Hit, choices> hits{};
    unsigned best() const;
    float ratio() const;
    // Distance to the runner-up in standard deviations of this lane's bank.
    float separation() const;
};

class Bank {
public:
    // Coherently recombined IF retains the first harmonic of the
    // regenerated RF phase. Audio and separate-sideband banks use Bell 202.
    enum class Waveform { bell, coherent_if };
    explicit Bank(unsigned slot);
    Bank(unsigned slot,Waveform);
    ~Bank();
    Bank(Bank&&) noexcept;
    Bank& operator=(Bank&&) noexcept;
    Bank(const Bank&) = delete;
    Bank& operator=(const Bank&) = delete;

    // Search one bounded contiguous audio interval. Additional calls reuse
    // the same private scratch capacity and refine the same ranked choices.
    void search(std::span<const float> samples, Ranked& out, float hz,
                unsigned stride = 2) const;
    // Search both independent 43-character lanes in one common timing/tone
    // window. The second lane uses noncoherent energy to discard its unknown
    // carrier phase at the boundary.
    void search_pair(std::span<const float> samples,
                     std::array<Ranked, 2>& out, float hz,
                     unsigned stride = 2, Hit* shared_timing = nullptr,
                     float* strongest_competitor = nullptr,
                     bool pilot_only = false) const;
    void search_rapid(std::span<const float> samples,
                      std::array<Ranked,4>& out, float hz,
                      unsigned stride = 2, Hit* shared_timing = nullptr,
                      float* strongest_competitor = nullptr,
                      bool pilot_only = false) const;
    // Complex upper and conjugated lower modulation sidebands at 12 kHz.
    // Both use the same timing, Bell 202 offset, NRZI state and byte trial.
    // The caller removes the outer RF center/drift before this search.
    // Unknown sideband phases remain independent. Sum their correlation
    // powers with 2300/(2*6000) per-side bandwidth normalization, retaining
    // approximately the real full-band noise scale used by the pilot gates.
    void search_sidebands(std::span<const std::complex<float>> upper,
                          std::span<const std::complex<float>> lower,
                          std::array<Ranked,4>& out, float hz,
                          unsigned stride = 2, Hit* shared_timing = nullptr,
                          float* strongest_competitor = nullptr,
                          bool pilot_only = false) const;

private:
    friend class Detector;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

struct Decision {
    unsigned slot = 0, value = 0;
    double vote = 0, ratio = 0, delay = 0, hz = 0, seconds = 0;
    int polarity = 0, tracked = 0;
    bool paired = false;
    double pilot_ratio = 0;
    double pilot_score = 0;
    float separation = 0;
    bool marker_ok() const {return !paired||pilot_ratio>=1.20;}
    bool strong() const;
    bool weak() const;
    double merit() const;
    static void heading(std::ostream&);
    void print(std::ostream&) const;
};

class PilotReuse;
class Detector {
public:
    Detector();
    ~Detector();
    Detector(Detector&&) noexcept;
    Detector& operator=(Detector&&) noexcept;
    Detector(const Detector&) = delete;
    Detector& operator=(const Detector&) = delete;

    // relative_start is the UTC of x[0] relative to this slot's public
    // boundary. Tracking is local assistance and never changes coordinates.
    Decision decide(unsigned slot, std::span<const float> x,
                    double relative_start, double center = 1.49,
                    double half = .16, double nominal = -14.,
                    bool track = true, double score_scale = 1.);
    std::array<Decision, 2> decide_pair(unsigned slot, std::span<const float> x,
                    double relative_start, double center = 1.59,
                    double half = .26, double nominal = -14.,
                    bool track = true, double score_scale = 1., PilotReuse* reuse = nullptr);
    std::array<Decision,4> decide_rapid(unsigned slot, std::span<const float> x,
                    double relative_start, double center = 1.59,
                    double half = .26, double nominal = -14.,
                    bool track = true, double score_scale = 1., PilotReuse* reuse = nullptr);
    // Cold pilot only, with one worker per field supplied by the caller.
    // No data decisions or tracking state enter this clock observation.
    Decision rapid_marker(unsigned slot,std::span<const float> x,double relative_start);
    void reset();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::tunnel::sonate
