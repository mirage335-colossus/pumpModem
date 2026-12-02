#pragma once

#include "search_fft.hpp"

#include <array>
#include <complex>
#include <numbers>
#include <span>

namespace datapump::fast::acoustic_ofdm {

template<std::size_t RadixTwoSize>
class ThreePlaneTileTransform {
public:
    static constexpr std::size_t radix_two_size = RadixTwoSize;
    static constexpr std::size_t size = 3 * radix_two_size;
    using Complex = std::complex<double>;

    ThreePlaneTileTransform() {
        for (std::size_t bin = 0; bin < size; ++bin) {
            const auto angle = -2. * std::numbers::pi * bin / size;
            weights_[bin] = std::polar(1., angle);
        }
    }

    void apply(std::span<Complex, size> values, bool inverse) const {
        std::array<std::array<Complex, radix_two_size>, 3> planes;
        for (std::size_t plane = 0; plane < planes.size(); ++plane) {
            auto& samples = planes[plane];
            for (std::size_t index = 0; index < samples.size(); ++index)
                samples[index] = values[planes.size() * index + plane];
            modem::detail::search_fft::fft(samples, inverse, plan_);
        }
        for (std::size_t bin = 0; bin < size; ++bin) {
            const auto index = bin % radix_two_size;
            const auto first = inverse ? std::conj(weights_[bin]) : weights_[bin];
            const auto second = inverse ? std::conj(weights_[(2 * bin) % size]) : weights_[(2 * bin) % size];
            const auto value = planes[0][index] + first * planes[1][index] + second * planes[2][index];
            values[bin] = inverse ? value / 3. : value;
        }
    }

    std::size_t working_bytes() const noexcept {
        return sizeof(weights_) + size * sizeof(Complex) + plan_.working_bytes();
    }

private:
    modem::detail::search_fft::DoublePlan plan_{radix_two_size};
    std::array<Complex, size> weights_{};
};

using ShortTileTransform=ThreePlaneTileTransform<256>;

}
