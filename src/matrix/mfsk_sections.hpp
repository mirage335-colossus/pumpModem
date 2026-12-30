#pragma once

#include "datapump/matrix/receiver.hpp"

#include <complex>
#include <memory>
#include <span>
#include <vector>

namespace datapump::matrix::detail {

// One rolling set of physical spectra. All start times, clock trials, keys,
// interleave layouts and CPU/device scorers consume the same output row.
class MfskSections {
    using Phasor = std::complex<double>;
    const unsigned positions_, looks_, length_, bands_;
    const bool guarded_;
    const unsigned step_, width_;
    const bool coherent_;
    const float scale_;
    std::vector<Sample> delayed_;
    std::vector<Phasor> rotations_, sums_;
    std::vector<float> history_;
    std::vector<double> energy_, excess_, gain_;

    std::unique_ptr<MfskSections> shorter_;
    MfskSections(const Profile& p, const Search& s, unsigned n);
    void normalize(std::span<float> power, double floor) const;
    void section_power(std::span<float> power, std::uint64_t next) const;
    void track();
public:
    static double projection_work(const Profile& p, const Search& s);
    static std::size_t workspace(const Profile& p, const Search& s);
    MfskSections(const Profile& p, const Search& s);
    void reset();
    void observe(std::span<const Sample> fft, unsigned low, unsigned spacing, std::uint64_t next);
    void combine(std::span<float> power, std::uint64_t next) const;
};

} // namespace datapump::matrix::detail
