#pragma once

#include <array>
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

struct Hit {
    float vote = 0;
    unsigned start = 0, polarity = 0;
    float hz = 0;
};

struct Ranked {
    std::array<Hit, choices> hits{};
    unsigned best() const;
    float ratio() const;
};

class Bank {
public:
    explicit Bank(unsigned slot);
    ~Bank();
    Bank(Bank&&) noexcept;
    Bank& operator=(Bank&&) noexcept;
    Bank(const Bank&) = delete;
    Bank& operator=(const Bank&) = delete;

    // Search one bounded contiguous audio interval. Additional calls reuse
    // the same private scratch capacity and refine the same ranked choices.
    void search(std::span<const float> samples, Ranked& out, float hz,
                unsigned stride = 2) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

struct Decision {
    unsigned slot = 0, value = 0;
    double vote = 0, ratio = 0, delay = 0, hz = 0, seconds = 0;
    int polarity = 0, tracked = 0;
    bool strong() const;
    bool weak() const;
    double merit() const;
    static void heading(std::ostream&);
    void print(std::ostream&) const;
};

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
    void reset();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::tunnel::sonate
