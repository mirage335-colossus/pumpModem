#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <stdexcept>
#include <vector>

namespace datapump::tunnel::inverse_test {

// Exact-length, unnormalised forward DFT plan for the Tunnel word geometries.
// The plan is immutable after construction, so callers may share it between
// workers while each transform uses its own caller-owned scratch span.
class Fourier {
public:
    explicit Fourier(unsigned size) : size_(size) {
        if (size_ != 800 && size_ != 880 && size_ != 3200 && size_ != 3520)
            throw std::invalid_argument("unsupported Tunnel Fourier size");
        twiddles_.resize(size_);
        for (std::size_t k = 0; k < size_; ++k) {
            const double angle = -2.0 * std::numbers::pi_v<double> *
                                 static_cast<double>(k) / static_cast<double>(size_);
            twiddles_[k] = {static_cast<float>(std::cos(angle)),
                            static_cast<float>(std::sin(angle))};
        }
    }

    [[nodiscard]] std::size_t workspace() const noexcept { return size_; }

    void transform(std::span<const std::complex<float>> input,
                   std::span<std::complex<float>> output,
                   std::span<std::complex<float>> scratch) const {
        if (input.size() != size_ || output.size() != size_ || scratch.size() < size_)
            throw std::invalid_argument("Tunnel Fourier span has wrong size");
        if (overlaps(input.data(), input.size(), output.data(), output.size()) ||
            overlaps(input.data(), input.size(), scratch.data(), size_) ||
            overlaps(output.data(), output.size(), scratch.data(), size_))
            throw std::invalid_argument("Tunnel Fourier spans must not overlap");
        recurse(input.data(), 1, output.data(), scratch.data(), size_);
    }

private:
    static bool overlaps(const std::complex<float>* a, std::size_t an,
                         const std::complex<float>* b, std::size_t bn) noexcept {
        const auto ab = reinterpret_cast<std::uintptr_t>(a);
        const auto bb = reinterpret_cast<std::uintptr_t>(b);
        const auto ae = ab + an * sizeof(*a);
        const auto be = bb + bn * sizeof(*b);
        return ab < be && bb < ae;
    }

    static std::size_t radix(std::size_t n) noexcept {
        if (n % 2 == 0) return 2;
        if (n % 5 == 0) return 5;
        if (n % 11 == 0) return 11;
        return n;
    }

    void recurse(const std::complex<float>* input, std::size_t stride,
                 std::complex<float>* output, std::complex<float>* scratch,
                 std::size_t n) const {
        if (n == 1) {
            output[0] = input[0];
            return;
        }
        const std::size_t r = radix(n);
        const std::size_t m = n / r;
        for (std::size_t j = 0; j < r; ++j)
            recurse(input + j * stride, stride * r, output + j * m, scratch, m);

        const std::size_t root_step = size_ / n;
        for (std::size_t t = 0; t < r; ++t) {
            for (std::size_t s = 0; s < m; ++s) {
                const std::size_t k = s + m * t;
                std::complex<float> sum{};
                for (std::size_t j = 0; j < r; ++j) {
                    const std::size_t index = (j * k * root_step) % size_;
                    sum += output[j * m + s] * twiddles_[index];
                }
                scratch[k] = sum;
            }
        }
        std::copy_n(scratch, n, output);
    }

    std::size_t size_;
    std::vector<std::complex<float>> twiddles_;
};

} // namespace datapump::tunnel::inverse_test
