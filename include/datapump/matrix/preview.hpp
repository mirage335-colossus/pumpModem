#pragma once

#include "datapump/matrix/helper.hpp"
#include "datapump/matrix/carrier.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <stop_token>
#include <vector>

namespace datapump { class Crypto; }

namespace datapump::matrix {

inline constexpr unsigned preview_columns = 512;

struct TransmitPreviewRow {
    std::array<float, preview_columns> power_db{};
    std::uint64_t first_sample = 0;
};

struct TransmitPreview {
    std::vector<TransmitPreviewRow> rows;
    double noise_reference_db = 0;
    double first_hz = 0;
    double iq_rate = sample_rate;
    double bin_spacing_hz = spacing_hz;
    double coded_glide_limit_ms = 0;
};

struct TransmitPreviewOptions {
    double cover_ratio = 0;
    std::optional<HelperTransmit> helper;
    double block_en0_db = 32;
    // Two-second start index. Pass the resulting DATA key address as ordinal.
    std::optional<std::uint64_t> utc_opening;
    std::optional<CarrierSettings> carrier{};
};

// Deterministic expected transmit spectrum before the modeled propagation path.
// Columns increase in signed audio frequency. Row sample coordinates are
// relative to the beginning of this emitted preview.
TransmitPreview preview_transmission(const Profile&, const Crypto&, std::uint64_t ordinal,
                                     std::uint16_t word, const TransmitPreviewOptions& = {},
                                     std::stop_token = {});

} // namespace datapump::matrix
