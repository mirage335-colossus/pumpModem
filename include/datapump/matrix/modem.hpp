#pragma once

#include <array>
#include <chrono>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <ratio>
#include <span>
#include <vector>

namespace datapump { class Crypto; }

namespace datapump::matrix {

using Sample = std::complex<float>;
inline constexpr int sample_rate = 3200;
inline constexpr int audio_rate = 48000;
inline constexpr int cell_samples = 512;
inline constexpr int grid_positions = 352;
inline constexpr int grid_center_hz = 1550;
inline constexpr int first_bin = -176;
inline constexpr float spacing_hz = 6.25f;
static_assert(cell_samples * spacing_hz == sample_rate);
inline constexpr int words = 1024;
inline constexpr int symbols = 32;
inline constexpr int hop_samples = 1280;
inline constexpr int hop_quiet_samples = 64;
inline constexpr int hop_ramp_samples = 64;
inline constexpr int hop_flat_offset = hop_quiet_samples + hop_ramp_samples;

enum class PositionPool : std::uint8_t { hf_wide_352, hf_guarded_128 };
enum class AddressMode : std::uint8_t { ordinal, utc };

// A shared Unix UTC grid. Every supported DATA block lasts a whole number
// of these slots, including the guard and ramps of the hopping waveform.
using UtcTime = std::chrono::sys_time<std::chrono::nanoseconds>;
inline constexpr std::size_t utc_slot_samples = 4096;
inline constexpr auto utc_slot_duration = std::chrono::duration_cast<std::chrono::nanoseconds>(
    std::chrono::duration<std::int64_t, std::ratio<1, sample_rate>>{utc_slot_samples});
inline constexpr auto utc_search_radius = std::chrono::seconds(6);
static_assert((symbols * cell_samples) % utc_slot_samples == 0);
static_assert((symbols / 2 * hop_samples) % utc_slot_samples == 0);

struct UtcAddressRange {
    std::uint64_t first = 0;
    unsigned count = 0;
};

std::uint64_t utc_address_at_or_after(UtcTime);
UtcTime utc_address_time(std::uint64_t);
// Inclusive clock uncertainty around the first and last candidate arrivals.
UtcAddressRange utc_candidate_addresses(UtcTime first_capture_start, UtcTime last_capture_start);

// Initial HF profile. Address parameters are provisioned identically on both peers.
struct Profile {
    unsigned copies = 2;
    unsigned cells_per_tone = 1;
    int nominal_shift_hz = 0;
    std::uint64_t epoch = 0;
    bool hopping = false;
    PositionPool position_pool = PositionPool::hf_wide_352;
    AddressMode address_mode = AddressMode::ordinal;

    // The reciprocal of the nominal frequency spacing on the capture clock.
    constexpr std::uint32_t spacing_interval_samples() const { return cell_samples; }
    std::size_t position_begin() const { return position_pool == PositionPool::hf_guarded_128 ? 164 : 0; }
    std::size_t position_count() const { return position_pool == PositionPool::hf_guarded_128 ? 128 : grid_positions; }
    std::size_t tone_count() const { return symbols * std::size_t(copies); }
    std::size_t tone_samples() const { return cell_samples * std::size_t(cells_per_tone); }
    std::size_t tone_offset(std::size_t slot) const {
        if (!hopping) return slot * tone_samples();
        return slot / 2 * hop_samples + hop_flat_offset + (slot % 2) * cell_samples;
    }
    std::size_t block_samples() const {
        return hopping ? tone_count() / 2 * hop_samples : tone_count() * tone_samples();
    }
    std::uint64_t address_step() const {
        return address_mode == AddressMode::utc ? block_samples() / utc_slot_samples : 1;
    }
    void validate() const;
};

struct Tone {
    std::array<std::uint16_t, words> position{};
    std::uint8_t phase_quarters{};
    std::uint8_t symbol{};
};

struct Schedule {
    std::vector<Tone> tones;
    std::vector<std::int8_t> hop_shift_bins;
    std::uint16_t word_mask{};
    std::uint64_t ordinal{};
};

// Chunkable real-audio rendering for long held-tone profiles.
class AudioWaveform {
public:
    AudioWaveform(const Profile&, const Schedule&, std::uint16_t payload, float amplitude = 1);
    std::size_t size_samples() const noexcept { return sample_count_; }
    std::size_t render(std::span<float> output, std::size_t first_frame) const;

private:
    struct ToneState {
        std::uint16_t position{};
        std::uint8_t phase_quarters{};
    };

    Profile profile_;
    std::vector<ToneState> tones_;
    std::size_t sample_count_{};
    float amplitude_{};
};

Schedule make_schedule(const Profile&, const Crypto&, std::uint64_t ordinal);
void modulate_into(const Profile&, const Schedule&, std::uint16_t payload, std::span<Sample>, float amplitude = 1);
std::vector<Sample> modulate(const Profile&, const Schedule&, std::uint16_t payload, float amplitude = 1);
std::vector<float> modulate_audio(const Profile&, const Schedule&, std::uint16_t payload, float amplitude = 1);

} // namespace datapump::matrix
