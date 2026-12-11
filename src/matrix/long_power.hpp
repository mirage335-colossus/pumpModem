#pragma once

#include "matrix/scoring.hpp"
#include "search_fft.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <numbers>
#include <span>
#include <stop_token>
#include <stdexcept>

namespace datapump::matrix::detail {

// A single nominal time lattice for extended standard-grid holds. Each
// short-cell power is evaluated once. Retain a bounded ring of cumulative
// spectra instead of keeping and reprojecting the raw IQ of a whole word.
class LongPower {
public:
    static constexpr unsigned cells_per_checkpoint = 16;
    static constexpr unsigned checkpoint_samples = cells_per_checkpoint * cell_samples;
    static constexpr unsigned maximum_hold_cells = long_tone_holds.back();

    explicit LongPower(std::size_t history_samples)
        : rows_(checked_rows(history_samples)),
          prefix_(std::make_unique_for_overwrite<Prefix[]>(rows_)) {
        reset(0);
    }

    void reset(std::uint64_t origin) {
        origin_ = origin;
        checkpoints_ = 0;
        filled_ = 0;
        pending_cells_ = 0;
        pending_power_.fill(0.);
        prefix_[0].fill(0);
    }

    // Input is contiguous, validated IQ. A physical gap resets the caller's
    // search and this lattice together before samples resume.
    std::size_t push(std::span<const Sample> input, std::stop_token stop = {}) {
        std::size_t work = 0;
        while (!input.empty()) {
            if (stop.stop_requested()) throw Error("Matrix long power projection interrupted");
            const auto count = std::min(input.size(), cell_.size() - filled_);
            std::copy_n(input.begin(), count, cell_.begin() + filled_);
            input = input.subspan(count);
            filled_ += count;
            if (filled_ != cell_.size()) continue;
            accumulate_cell(stop);
            filled_ = 0;
            ++work;
            if (++pending_cells_ == cells_per_checkpoint) checkpoint();
        }
        return work;
    }

    void row(std::uint64_t first_sample, std::size_t cell_count,
             std::span<float, projection_bins> result) const {
        if (first_sample < origin_ || (first_sample - origin_) % checkpoint_samples ||
            !cell_count || cell_count % cells_per_checkpoint || cell_count > maximum_hold_cells) {
            throw std::out_of_range("Matrix long power aperture is outside its checkpoint geometry");
        }
        const auto first = (first_sample - origin_) / checkpoint_samples;
        const auto last = first + cell_count / cells_per_checkpoint;
        if (last > checkpoints_ || checkpoints_ - first >= rows_) {
            throw std::out_of_range("Matrix long power aperture is outside retained history");
        }
        const auto& before = prefix_[first % rows_];
        const auto& after = prefix_[last % rows_];
        const auto scale = 1. / (fraction_scale * double(cell_count));
        for (unsigned i = 0; i < projection_bins; ++i) {
            // Unsigned subtraction undoes prior wraps. The difference over
            // a supported hold is in the signed 32-bit half-range.
            const std::uint32_t difference = after[i] - before[i];
            const auto excess = std::bit_cast<std::int32_t>(difference);
            result[i] = float(std::clamp(1. + excess * scale, 0., power_cap));
        }
    }

private:
    using Prefix = std::array<std::uint32_t, projection_bins>;
    static constexpr unsigned fraction_scale = 4096;
    static constexpr double power_cap = 8.;
    static constexpr std::size_t maximum_history_bytes = 256u * 1024u * 1024u;
    // Per-cell power minus its parity mean lies in [-8,8]. Include one
    // unit per checkpoint for rounding. A longer history can wrap freely.
    static_assert(maximum_hold_cells * std::uint64_t(power_cap * fraction_scale + 1) <
                  std::uint64_t(std::numeric_limits<std::int32_t>::max()));
    static_assert(Profile{.cells_per_tone = long_tone_holds.front()}.acquisition_step_samples() == checkpoint_samples);
    static_assert(std::ranges::all_of(long_tone_holds, [](auto hold) { return hold % cells_per_checkpoint == 0; }));
    static_assert(cell_samples * 2 == projection_bins);

    static std::size_t checked_rows(std::size_t history_samples) {
        const auto rows = history_samples / checkpoint_samples +
                          (history_samples % checkpoint_samples != 0) + 1;
        if (!history_samples || rows > maximum_history_bytes / sizeof(Prefix)) {
            throw std::length_error("Matrix long power history exceeds its bounded workspace");
        }
        return rows;
    }

    void accumulate_cell(std::stop_token stop) {
        std::array<Sample, projection_bins> spectrum{};
        std::copy(cell_.begin(), cell_.end(), spectrum.begin());
        modem::detail::search_fft::fft(spectrum, false, fft_plan_, stop);

        std::array<float, projection_bins> power;
        std::array<float, grid_positions> reference;
        for (unsigned i = 0; i < projection_bins; ++i) power[i] = std::norm(spectrum[i]);
        const auto bin = [](unsigned p) {
            return unsigned(2 * (first_bin + int(p))) & (projection_bins - 1);
        };
        for (unsigned p = 0; p < grid_positions; ++p) reference[p] = power[bin(p)];
        const auto median = reference.begin() + grid_positions / 2;
        std::nth_element(reference.begin(), median, reference.end());
        const float floor = std::max(*median / std::numbers::ln2_v<float>, 1.e-24f);
        for (auto& value : power) value = std::min(value, float(power_cap) * floor) / floor;

        // Odd FFT bins are half-bin offsets. Each parity has its own
        // in-band mean relative to the even-bin median. Center both so a
        // tiny persistent floor bias cannot accumulate over a long hold.
        std::array<double, 2> mean{};
        for (unsigned p = 0; p < grid_positions; ++p) {
            mean[0] += power[bin(p)];
            mean[1] += power[bin(p) + 1];
        }
        for (auto& value : mean) value /= grid_positions;
        for (unsigned i = 0; i < projection_bins; ++i) pending_power_[i] += power[i] - mean[i & 1u];
    }

    void checkpoint() {
        if (checkpoints_ == (std::numeric_limits<std::uint64_t>::max() - origin_) / checkpoint_samples) {
            throw Error("Matrix long power sample position overflow");
        }
        const auto& previous = prefix_[checkpoints_ % rows_];
        auto& next = prefix_[(checkpoints_ + 1) % rows_];
        for (unsigned i = 0; i < projection_bins; ++i) {
            const auto update = std::lround(pending_power_[i] * fraction_scale);
            next[i] = previous[i] + static_cast<std::uint32_t>(update);
        }
        ++checkpoints_;
        pending_cells_ = 0;
        pending_power_.fill(0.);
    }

    std::size_t rows_;
    std::unique_ptr<Prefix[]> prefix_;
    modem::detail::search_fft::FloatPlan fft_plan_{projection_bins};
    std::array<Sample, cell_samples> cell_{};
    std::array<double, projection_bins> pending_power_{};
    std::uint64_t origin_ = 0;
    std::uint64_t checkpoints_ = 0;
    std::size_t filled_ = 0;
    unsigned pending_cells_ = 0;
};

} // namespace datapump::matrix::detail
