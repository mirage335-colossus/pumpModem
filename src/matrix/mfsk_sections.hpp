#pragma once

#include "datapump/matrix/receiver.hpp"

#include <complex>
#include <span>
#include <vector>

namespace datapump::matrix::detail {

// One rolling set of physical spectra. All start times, clock trials, keys,
// interleave layouts and CPU/device scorers consume the same output row.
class MfskSections {
    using Phasor = std::complex<double>;
    const unsigned positions_, looks_, length_, bands_, step_, width_;
    const bool coherent_;
    const float scale_;
    std::vector<Sample> delayed_;
    std::vector<Phasor> rotations_, sums_;
    std::vector<float> history_;
    std::vector<double> energy_, excess_, gain_;

    static unsigned bands(const Profile& p, const Search& s, unsigned length);
    void track();
public:
    static std::size_t workspace(const Profile& p, const Search& s);
    MfskSections(const Profile& p, const Search& s);
    void reset();
    void observe(std::span<const Sample> fft, unsigned low, unsigned spacing, std::uint64_t next);
    void combine(std::span<float> power, std::uint64_t next) const;
};

} // namespace datapump::matrix::detail
