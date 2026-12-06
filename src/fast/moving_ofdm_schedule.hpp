#pragma once

#include "short_tile_transform.hpp"
#include "sync_keystream.hpp"
#include "datapump/fast/profile.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace datapump::fast::acoustic_ofdm {

// Every phase uses the same 768-sample constellation tile. All ordinals
// passed to the waveform context are absolute tile coordinates.
class MovingOfdmSchedule {
public:
    static constexpr std::size_t samples_per_tile = ShortTileTransform::size;
    static constexpr std::size_t audio_rate = 48000;
    static constexpr std::size_t first_bin = 8;
    static constexpr std::size_t last_occupied_bin = 288;
    static constexpr std::size_t bits_per_bin = 2;
    static constexpr std::size_t cadence = 3;
    static constexpr std::size_t bootstrap_tiles = 45;
    static constexpr std::size_t bootstrap_banks = 3;
    static constexpr std::size_t bootstrap_cadence = 48;
    static constexpr std::size_t bootstrap_settling_tiles = 9;
    static constexpr std::size_t terminal_bank_tiles = 6;
    static constexpr std::size_t terminal_banks = 3;
    static constexpr std::size_t terminal_tiles = terminal_bank_tiles * terminal_banks;
    static constexpr std::size_t delay_support = 360;
    static constexpr double doppler_support_hz = 12.;
    static constexpr std::size_t last_clock_fit_tile = 27;
    static constexpr std::array<std::size_t, 3> nonce_tiles{34, 35, 37};

    static bool matches(const Profile& profile) noexcept {
        return profile.acoustic_ofdm && profile.ofdm_fft_size == samples_per_tile;
    }

    MovingOfdmSchedule(const Profile& profile, std::size_t cycle_bits)
        : cycle_bits_(cycle_bits) {
        const auto minimum = minimum_preamble_seconds(profile) * audio_rate;
        const auto tile_count = (minimum + samples_per_tile - 1) / samples_per_tile;
        const auto minimum_bootstrap = bootstrap_tiles + bootstrap_settling_tiles +
            (bootstrap_banks - 1) * bootstrap_cadence;
        const auto all_tiles = tile_count < minimum_bootstrap ? minimum_bootstrap : tile_count;
        const auto baseline_groups = (all_tiles + cadence - 1) / cadence;
        // Preserve the tile phase at DATA and keep the existing bootstrap
        // banks contiguous after the added independently addressed settling.
        preamble_tiles_ = with_preamble_reserve(profile, baseline_groups) * cadence;
    }

    std::size_t last_bin() const noexcept { return last_occupied_bin; }
    std::size_t payload_bins() const noexcept { return (last_occupied_bin - first_bin + 1) / 2; }
    std::size_t payload_bits_per_tile() const noexcept { return payload_bins() * bits_per_bin; }
    std::size_t preamble_tiles() const noexcept { return preamble_tiles_; }
    std::size_t bootstrap_origin(std::size_t bank) const noexcept {
        return preamble_tiles_ - bootstrap_tiles - bootstrap_settling_tiles -
            (bootstrap_banks - 1 - bank) * bootstrap_cadence;
    }
    std::size_t cycle_tiles() const noexcept {
        const auto bits_per_pair = 2 * payload_bits_per_tile();
        return cadence * ((cycle_bits_ + bits_per_pair - 1) / bits_per_pair);
    }

    bool payload_bin(std::size_t bin) const noexcept {
        return bin > first_bin && bin <= last_occupied_bin && ((bin - first_bin) % 2 != 0);
    }

    std::optional<std::size_t> nonce_bit(std::size_t ordinal, std::size_t bin) const noexcept {
        if (!payload_bin(bin) || ordinal < bootstrap_origin(0)) return {};
        const auto relative = (ordinal - bootstrap_origin(0)) % bootstrap_cadence;
        for (std::size_t tile = 0; tile < nonce_tiles.size(); ++tile) {
            if (relative != nonce_tiles[tile]) continue;
            const auto bit = tile * payload_bits_per_tile() + (bin - first_bin - 1);
            if (bit < detail::extended_waveform_nonce_bits) return bit;
        }
        return {};
    }

    bool training(std::size_t cycle_tile) const noexcept { return cycle_tile % cadence == 0; }

    std::optional<std::size_t> cycle_bit(std::size_t cycle_tile, std::size_t bin) const noexcept {
        if (training(cycle_tile) || !payload_bin(bin) || cycle_tile >= cycle_tiles()) return {};
        const auto payload_tile = cycle_tile - cycle_tile / cadence - 1;
        const auto bit = payload_tile * payload_bits_per_tile() + (bin - first_bin - 1);
        if (bit >= cycle_bits_) return {};
        return bit;
    }

private:
    std::size_t cycle_bits_;
    std::size_t preamble_tiles_;
};

}
