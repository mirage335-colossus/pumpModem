#pragma once

#include "carrier_trajectory.hpp"

#include <algorithm>
#include <array>
#include <functional>
#include <span>

namespace datapump::matrix::detail {

inline constexpr unsigned carrier_correction_group = 8;

inline bool group_carrier_corrections(const Profile& profile, const Search& search,
                                      std::size_t paths, std::size_t rows) {
    return search.grouped_carrier_corrections && search.compute == Compute::automatic &&
        profile.bounded_carrier_scoring() &&
        search.spread && !search.wide_offset_section_bins.empty() &&
        rows > profile.tone_count() && paths >= carrier_correction_group;
}

struct CarrierCorrectionBand {
    std::size_t begin = 0, head = projection_bins, tail = 0;
};

inline CarrierCorrectionBand carrier_correction_band(const Profile& profile,
                                                      const CarrierTrajectoryPath& path,
                                                      bool restrict_to_candidates) {
    const auto carrier_bins = std::size_t(path.last_shift - path.first_shift + 1);
    const auto candidate_bins = 2 * (profile.position_extent() - 1) + carrier_bins;
    if (!restrict_to_candidates || candidate_bins >= projection_bins) return {};
    const auto begin = unsigned(2 * (first_bin + int(profile.position_begin())) + path.first_shift)
        & (projection_bins - 1);
    const auto head = std::min(candidate_bins, std::size_t(projection_bins - begin));
    return {begin, head, candidate_bins - head};
}

inline void add_carrier_section(float* output, const float* physical, unsigned shift,
                                CarrierCorrectionBand band) {
    // The unrestricted route needs only the wrap in the rotated source.
    if (band.head == projection_bins) {
        const auto head = projection_bins - shift;
        std::transform(output, output + head, physical + shift, output, std::plus<>{});
        std::transform(output + head, output + projection_bins, physical, output + head, std::plus<>{});
        return;
    }
    const auto add_span = [&](std::size_t start, std::size_t count) {
        const auto source = (start + shift) & (projection_bins - 1);
        const auto head = std::min(count, projection_bins - source);
        auto* target = output + start;
        std::transform(target, target + head, physical + source, target, std::plus<>{});
        std::transform(target + head, target + count, physical, target + head, std::plus<>{});
    };
    add_span(band.begin, band.head);
    if (band.tail) add_span(0, band.tail);
}

inline void clip_carrier_power(float* output, CarrierCorrectionBand band, float power_cap) {
    const auto clamp = [power_cap](float value) { return std::clamp(value, 0.f, power_cap); };
    auto* head = output + band.begin;
    std::transform(head, head + band.head, head, clamp);
    std::transform(output, output + band.tail, output, clamp);
}

// Inputs share a physical-frequency row for each tone section. Reuse it
// across paths before moving to the next section. Each output still adds
// sections in ascending order. The two output planes are path-major.
template<std::size_t Extent>
inline void correct_adaptive_carrier_group(const Profile& profile, unsigned sections,
                                           std::span<const CarrierTrajectoryPath, Extent> paths,
                                           std::span<const float> physical, std::span<const float> adaptive,
                                           std::span<float> energy, std::span<float> spread, float power_cap) {
    std::array<CarrierCorrectionBand, carrier_correction_group> bands;
    for (std::size_t path = 0; path < paths.size(); ++path)
        bands[path] = carrier_correction_band(profile, paths[path], true);

    const auto path_stride = profile.tone_count() * projection_bins;
    for (std::size_t tone = 0; tone < profile.tone_count(); ++tone) {
        const auto tone_offset = tone * projection_bins;
        const auto correct_tone = [&](const auto& visit) {
            for (std::size_t path = 0; path < paths.size(); ++path) {
                const auto offset = path * path_stride + tone_offset;
                visit(path, energy.data() + offset, spread.data() + offset);
            }
        };
        correct_tone([](std::size_t, float* power, float* wide) {
            std::fill_n(power, projection_bins, 1.f);
            std::fill_n(wide, projection_bins, 1.f);
        });
        for (unsigned section = 0; section < sections; ++section) {
            const auto row = tone * sections + section;
            const auto* physical_row = physical.data() + row * projection_bins;
            const auto* adaptive_row = adaptive.data() + row * projection_bins;
            correct_tone([&](std::size_t path, float* power, float* wide) {
                const auto shift = unsigned(paths[path].offsets[row]) & (projection_bins - 1);
                add_carrier_section(power, physical_row, shift, bands[path]);
                add_carrier_section(wide, adaptive_row, shift, bands[path]);
            });
        }
        correct_tone([&](std::size_t path, float* power, float* wide) {
            clip_carrier_power(power, bands[path], power_cap);
            clip_carrier_power(wide, bands[path], power_cap);
        });
    }
}

} // namespace datapump::matrix::detail
