#pragma once

#include "datapump/matrix/workspace.hpp"
#include "../dsp_cancelled.hpp"
#include "matrix/energy_search.hpp"
#include "matrix/long_diffuse.hpp"
#include "search_fft.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <numbers>
#include <optional>
#include <span>
#include <stop_token>
#include <stdexcept>
#include <utility>

namespace datapump::matrix::detail {

// Extended holds evaluate each projection checkpoint once.
// Longer holds merge adjacent checkpoints before storing their bounded
// cumulative spectra.
class LongPower {
public:
    static constexpr unsigned cells_per_checkpoint = 16;
    static constexpr unsigned checkpoint_samples = cells_per_checkpoint * cell_samples;
    static constexpr unsigned maximum_batch_checkpoints = 16;
    static constexpr std::size_t maximum_batch_samples = maximum_batch_checkpoints * checkpoint_samples;
    static constexpr std::size_t staging_bytes = maximum_batch_samples * sizeof(Sample);
    static bool device_candidate(const Search&) noexcept;
    using BatchProjector = std::function<bool(std::span<const Sample>, std::span<std::uint32_t>)>;

    explicit LongPower(std::size_t history_samples, bool buffer_gpu_checkpoints = false,
                       unsigned merge_checkpoints = 1, bool diffuse_projection = false)
        : LongPower(history_samples, buffer_gpu_checkpoints, merge_checkpoints,
                    diffuse_projection ? std::optional<LongDiffuse>(std::in_place) : std::nullopt) {}

    LongPower(std::size_t history_samples, bool buffer_gpu_checkpoints,
              unsigned merge_checkpoints, std::optional<LongDiffuse> diffuse, bool translations = false,
              std::size_t history_byte_limit = std::numeric_limits<std::size_t>::max())
        : merge_checkpoints_(checked_merge(merge_checkpoints)),
          columns_(checked_columns(translations, diffuse.has_value())),
          checkpoint_cells_(diffuse ? diffuse->checkpoint_cells() : cells_per_checkpoint),
          rows_(checked_rows(history_samples, merge_checkpoints_ * checkpoint_length_samples(), columns_,
                             buffer_gpu_checkpoints || diffuse.has_value(), history_byte_limit)),
          prefix_(std::make_unique_for_overwrite<std::uint32_t[]>(rows_ * columns_)),
          buffer_checkpoints_(buffer_gpu_checkpoints || diffuse.has_value()),
          diffuse_(std::move(diffuse)) {
        reset(0);
    }

    void reset(std::uint64_t origin) {
        origin_ = origin;
        checkpoints_ = 0;
        filled_ = 0;
        pending_cells_ = 0;
        pending_checkpoints_ = 0;
        pending_power_.fill(0.);
        merged_increment_.fill(0);
        std::fill_n(prefix_.get(), columns_, 0u);
    }

    // Input is contiguous, validated IQ. A physical gap resets the caller's
    // search and this lattice together before samples resume.
    std::size_t push(std::span<const Sample> input, EnergySearch& workers, std::stop_token stop = {},
                     const BatchProjector& device = {}) {
        if (buffer_checkpoints_) return push_checkpoints(input, workers, stop, device);
        std::size_t work = 0;
        while (!input.empty()) {
            if (stop.stop_requested()) throw DspCancelled("Matrix long power projection interrupted");
            if (!filled_ && !pending_cells_ && input.size() >= minimum_parallel_samples &&
                (device || workers.available_coordinators() > 1)) {
                const auto count = std::min(input.size(), maximum_batch_samples) / checkpoint_samples;
                project_checkpoints(input.first(count * checkpoint_samples), count, workers, stop, device);
                input = input.subspan(count * checkpoint_samples);
                work += count * cells_per_checkpoint;
                continue;
            }
            if (!filled_ && input.size() >= cell_samples) {
                project_cell(input.first<cell_samples>(), pending_power_, stop);
                input = input.subspan(cell_samples);
            } else {
                const auto count = std::min(input.size(), cell_.size() - filled_);
                std::copy_n(input.begin(), count, cell_.begin() + filled_);
                input = input.subspan(count);
                filled_ += count;
                if (filled_ != cell_.size()) continue;
                project_cell(cell_, pending_power_, stop);
                filled_ = 0;
            }
            ++work;
            if (++pending_cells_ == cells_per_checkpoint) {
                append_checkpoint<projection_bins>([&](unsigned bin) { return quantize(pending_power_[bin]); });
                pending_cells_ = 0;
                pending_power_.fill(0.);
            }
        }
        return work;
    }

    std::size_t buffered_samples() const noexcept { return buffer_checkpoints_ ? filled_ : 0; }

    unsigned checkpoint_length_cells() const noexcept { return checkpoint_cells_; }
    unsigned checkpoint_length_samples() const noexcept { return checkpoint_length_cells() * cell_samples; }

    std::optional<LongDiffuseDevicePlan> diffuse_device_plan() const noexcept {
        if (!diffuse_ || columns_ != projection_bins) return {};
        return diffuse_->device_plan();
    }

    void row(std::uint64_t first_sample, std::size_t cell_count,
             std::span<float, projection_bins> result, unsigned plane = 1) const {
        const bool translations = columns_ == LongDiffuse::translated_bins;
        if (plane >= translation_planes || (!translations && plane != 1))
            throw std::out_of_range("Matrix long power carrier plane is outside its retained geometry");
        const auto merged_samples = merge_checkpoints_ * checkpoint_length_samples();
        const auto merged_cells = merge_checkpoints_ * checkpoint_length_cells();
        if (first_sample < origin_ || (first_sample - origin_) % merged_samples ||
            !cell_count || cell_count % merged_cells || cell_count > max_unmerged_long_tone_cells * merge_checkpoints_) {
            throw std::out_of_range("Matrix long power aperture is outside its checkpoint geometry");
        }
        const auto first = (first_sample - origin_) / merged_samples;
        const auto last = first + cell_count / merged_cells;
        if (last > checkpoints_ || checkpoints_ - first >= rows_) {
            throw std::out_of_range("Matrix long power aperture is outside retained history");
        }
        const auto scale = 1. / ((fraction_scale / merge_checkpoints_) * double(cell_count));
        const auto first_row = prefix_.get() + (first % rows_) * columns_;
        const auto last_row = prefix_.get() + (last % rows_) * columns_;
        const auto power_at = [&](unsigned column) {
            // Unsigned subtraction undoes prior wraps. The difference over
            // a supported hold is in the signed 32-bit half-range.
            const std::uint32_t difference = last_row[column] - first_row[column];
            const auto excess = std::bit_cast<std::int32_t>(difference);
            return 1. + excess * scale;
        };
        if (translations) {
            std::ranges::fill(result, 1.f);
            for (unsigned position = 0; position < grid_positions; ++position)
                result[physical_bin(position)] = float(power_at(plane * grid_positions + position));
        } else {
            for (unsigned bin = 0; bin < projection_bins; ++bin) {
                const auto power = power_at(bin);
                // A weighted row can have large stationary offsets under colored
                // noise. Remove its across-tone mean before clipping the score.
                result[bin] = float(diffuse_ ? power : std::clamp(power, 0., power_cap));
            }
        }
    }

    void reference_checkpoint(std::span<const Sample> input,
                              std::span<std::uint32_t, projection_bins> deltas, std::stop_token stop) const {
        if (input.size() != checkpoint_length_samples())
            throw std::invalid_argument("Matrix rolling reference requires one complete checkpoint");
        PowerSum sum{};
        if (diffuse_) {
            diffuse_->project(input, sum, stop);
        } else {
            for (std::size_t offset = 0; offset < input.size(); offset += cell_samples)
                project_cell(std::span<const Sample, cell_samples>(input.data() + offset, cell_samples), sum, stop);
        }
        std::ranges::transform(sum, deltas.begin(), quantize);
    }

private:
    using PowerSum = std::array<double, projection_bins>;
    static constexpr unsigned translation_planes = 3;
    static constexpr unsigned fraction_scale = 4096;
    static constexpr double power_cap = 8.;
    // Small CPU-only pushes retain the immediate serial path. A ready batch
    // supplies enough independent FFT and normalization work to wake lanes.
    static constexpr std::size_t minimum_parallel_samples = 4 * checkpoint_samples;
    // Each projection is bounded to 8·Q12 per base cell in either direction.
    // A stored checkpoint divides the base sums by its merge factor, so the
    // worst magnitude over a supported hold stays constant. Allow two units
    // per base-scale cell for both rounding stages. The prefix may wrap.
    static_assert(max_unmerged_long_tone_cells * std::uint64_t(power_cap * fraction_scale + 2) <
                  std::uint64_t(std::numeric_limits<std::int32_t>::max()));
    static_assert(long_tone_holds.back() == max_unmerged_long_tone_cells * max_long_checkpoint_factor);
    static_assert(fraction_scale % max_long_checkpoint_factor == 0);
    static_assert(Profile{.cells_per_tone = long_tone_holds.front()}.acquisition_step_samples() == checkpoint_samples);
    static_assert(std::ranges::all_of(long_tone_holds, [](auto hold) { return hold % cells_per_checkpoint == 0; }));
    static_assert(cell_samples * 2 == projection_bins);
    static_assert(checkpoint_samples == LongDiffuse::samples_per_checkpoint);
    static_assert(LongDiffuse::translated_bins == translation_planes * grid_positions);

    static constexpr unsigned physical_bin(unsigned position) {
        return unsigned(2 * (first_bin + int(position))) & (projection_bins - 1);
    }

    static unsigned checked_merge(unsigned merge_checkpoints) {
        if (!std::has_single_bit(merge_checkpoints) || merge_checkpoints > max_long_checkpoint_factor)
            throw std::invalid_argument("Matrix rolling power checkpoint merge must be a power of two up to sixteen");
        return merge_checkpoints;
    }

    static unsigned checked_columns(bool translations, bool diffuse) {
        if (translations && !diffuse)
            throw std::invalid_argument("Matrix translated long power requires a diffuse projector");
        return translations ? LongDiffuse::translated_bins : projection_bins;
    }

    static std::size_t checked_rows(std::size_t history_samples, unsigned merged_samples, unsigned columns,
                                    bool buffered, std::size_t history_byte_limit) {
        if (!history_samples) throw std::invalid_argument("Matrix rolling history needs a nonempty sample horizon");
        const auto rows = history_samples / merged_samples + (history_samples % merged_samples != 0) + 1;
        const auto row_bytes = columns * sizeof(std::uint32_t);
        const auto staging = buffered ? staging_bytes : 0;
        if (rows > (std::numeric_limits<std::size_t>::max() - staging) / row_bytes)
            throw std::length_error("Matrix rolling history exceeds the platform address range");
        require_workspace_bytes(history_byte_limit, rows * row_bytes + staging);
        return rows;
    }

    void project_cell(std::span<const Sample, cell_samples> cell, PowerSum& sum, std::stop_token stop) const {
        std::array<Sample, projection_bins> spectrum{};
        std::copy(cell.begin(), cell.end(), spectrum.begin());
        modem::detail::search_fft::fft(spectrum, false, fft_plan_, stop);

        std::array<float, projection_bins> power;
        std::array<float, grid_positions> reference;
        for (unsigned i = 0; i < projection_bins; ++i) power[i] = std::norm(spectrum[i]);
        for (unsigned p = 0; p < grid_positions; ++p) reference[p] = power[physical_bin(p)];
        const auto median = reference.begin() + grid_positions / 2;
        std::nth_element(reference.begin(), median, reference.end());
        const float floor = std::max(*median / std::numbers::ln2_v<float>, 1.e-24f);
        for (auto& value : power) value = std::min(value, float(power_cap) * floor) / floor;

        // Odd FFT bins are half-bin offsets. Each parity has its own
        // in-band mean relative to the even-bin median. Center both so a
        // tiny persistent floor bias cannot accumulate over a long hold.
        std::array<double, 2> mean{};
        for (unsigned p = 0; p < grid_positions; ++p) {
            mean[0] += power[physical_bin(p)];
            mean[1] += power[physical_bin(p) + 1];
        }
        for (auto& value : mean) value /= grid_positions;
        for (unsigned i = 0; i < projection_bins; ++i) sum[i] += power[i] - mean[i & 1u];
    }

    static std::uint32_t quantize(double power) {
        return static_cast<std::uint32_t>(std::lround(power * fraction_scale));
    }

    std::size_t push_checkpoints(std::span<const Sample> input, EnergySearch& workers,
                                 std::stop_token stop, const BatchProjector& device) {
        std::size_t work = 0;
        const auto checkpoint = checkpoint_length_samples();
        const auto batch = maximum_batch_checkpoints * checkpoint;
        while (!input.empty()) {
            if (stop.stop_requested()) throw DspCancelled("Matrix long power projection interrupted");
            const auto available = filled_ + std::min(input.size(), std::size_t(batch) - filled_);
            const auto count = available / checkpoint;
            const auto complete = count * checkpoint;
            if (!filled_ && count) {
                project_checkpoints(input.first(complete), count, workers, stop, device);
                input = input.subspan(complete);
            } else {
                // Preserve a split checkpoint across capture timestamps. When
                // possible, submit it with the new whole checkpoints at once.
                if (!staging_) staging_ = std::make_unique_for_overwrite<Sample[]>(maximum_batch_samples);
                const auto copied = (count ? complete : available) - filled_;
                std::ranges::copy(input.first(copied), staging_.get() + filled_);
                input = input.subspan(copied);
                if (!count) {
                    filled_ = available;
                    break;
                }
                project_checkpoints(std::span(staging_.get(), complete), count, workers, stop, device);
                filled_ = 0;
            }
            work += count * checkpoint_length_cells();
        }
        return work;
    }

    void project_checkpoints(std::span<const Sample> input, std::size_t count, EnergySearch& workers,
                             std::stop_token stop, const BatchProjector& device) {
        if (columns_ == LongDiffuse::translated_bins)
            project_checkpoint_rows<LongDiffuse::translated_bins>(input, count, workers, stop, {});
        else
            project_checkpoint_rows<projection_bins>(input, count, workers, stop, device);
    }

    template<unsigned columns>
    void project_checkpoint_rows(std::span<const Sample> input, std::size_t count, EnergySearch& workers,
                                 std::stop_token stop, const BatchProjector& device) {
        std::array<std::uint32_t, maximum_batch_checkpoints * columns> increments;
        if (!device || !device(input, std::span(increments).first(count * columns))) {
            const auto checkpoint = checkpoint_length_samples();
            workers.parallel(count, stop, [&](std::size_t index) {
                const auto samples = input.subspan(index * checkpoint, checkpoint);
                const auto deltas = std::span<std::uint32_t, columns>(increments.data() + index * columns, columns);
                if constexpr (columns == projection_bins) {
                    reference_checkpoint(samples, deltas, stop);
                } else {
                    std::array<double, columns> sum;
                    diffuse_->project_translated(samples.first<checkpoint_samples>(), sum, stop);
                    std::ranges::transform(sum, deltas.begin(), quantize);
                }
            });
        }
        // Publish only complete increments, in chronological order. The
        // integer prefix addition is independent of the projection route.
        if (stop.stop_requested()) throw DspCancelled("Matrix long power projection interrupted");
        for (std::size_t index = 0; index < count; ++index)
            append_checkpoint<columns>([&](unsigned bin) { return increments[index * columns + bin]; });
    }

    template<unsigned columns>
    void append_checkpoint(const auto& increment) {
        const auto maximum = (std::numeric_limits<std::uint64_t>::max() - origin_) / checkpoint_length_samples();
        if (checkpoints_ * merge_checkpoints_ + pending_checkpoints_ >= maximum) {
            throw Error("Matrix long power sample position overflow");
        }
        if (merge_checkpoints_ == 1) {
            publish_checkpoint<columns>(increment);
            return;
        }
        for (unsigned bin = 0; bin < columns; ++bin)
            merged_increment_[bin] += std::bit_cast<std::int32_t>(increment(bin));
        if (++pending_checkpoints_ < merge_checkpoints_) return;

        // Requantize complete groups with ties away from zero, regardless
        // of whether their base increments came from the CPU or an adapter.
        const auto shift = std::countr_zero(merge_checkpoints_);
        const auto half = static_cast<std::int64_t>(merge_checkpoints_ / 2);
        publish_checkpoint<columns>([&](unsigned bin) {
            const auto total = merged_increment_[bin];
            merged_increment_[bin] = 0;
            // Signed right shift rounds down. Subtract one from the bias
            // for negative values to preserve rounding away from zero at ties.
            return static_cast<std::uint32_t>((total + half - (total < 0)) >> shift);
        });
        pending_checkpoints_ = 0;
    }

    template<unsigned columns>
    void publish_checkpoint(const auto& increment) {
        const auto previous = prefix_.get() + (checkpoints_ % rows_) * columns;
        const auto next = prefix_.get() + ((checkpoints_ + 1) % rows_) * columns;
        for (unsigned i = 0; i < columns; ++i) next[i] = previous[i] + increment(i);
        ++checkpoints_;
    }

    const unsigned merge_checkpoints_;
    const unsigned columns_;
    const unsigned checkpoint_cells_;
    std::size_t rows_;
    std::unique_ptr<std::uint32_t[]> prefix_;
    bool buffer_checkpoints_;
    std::unique_ptr<Sample[]> staging_;
    std::optional<LongDiffuse> diffuse_;
    modem::detail::search_fft::FloatPlan fft_plan_{projection_bins};
    std::array<Sample, cell_samples> cell_{};
    PowerSum pending_power_{};
    std::uint64_t origin_ = 0;
    std::uint64_t checkpoints_ = 0;
    std::size_t filled_ = 0;
    unsigned pending_cells_ = 0;
    unsigned pending_checkpoints_ = 0;
    std::array<std::int64_t, LongDiffuse::translated_bins> merged_increment_{};
};

} // namespace datapump::matrix::detail
