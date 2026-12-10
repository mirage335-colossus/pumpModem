#pragma once

#include <array>
#include <chrono>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <ratio>
#include <span>
#include <string_view>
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
enum class Waveform : std::uint8_t { standard, fast_31, fast_62, wide_125 };

std::string_view waveform_id(Waveform);
std::string_view waveform_label(Waveform);
Waveform parse_waveform(std::string_view);

// The standard profile retains its original Unix UTC grid. Faster profiles
// use their own base word duration as the tick.
using UtcTime = std::chrono::sys_time<std::chrono::nanoseconds>;
inline constexpr std::size_t utc_slot_samples = 4096;
inline constexpr auto utc_slot_duration = std::chrono::duration_cast<std::chrono::nanoseconds>(
    std::chrono::duration<std::int64_t, std::ratio<1, sample_rate>>{utc_slot_samples});
inline constexpr auto utc_search_radius = std::chrono::seconds(6);
inline constexpr unsigned max_utc_candidates = 32;
static_assert((symbols * cell_samples) % utc_slot_samples == 0);
static_assert((symbols / 2 * hop_samples) % utc_slot_samples == 0);

struct UtcAddressRange {
    std::uint64_t first = 0;
    unsigned count = 0;
};

std::uint64_t utc_address_at_or_after(UtcTime, std::chrono::nanoseconds slot = utc_slot_duration);
UtcTime utc_address_time(std::uint64_t, std::chrono::nanoseconds slot = utc_slot_duration);
// Inclusive clock uncertainty around the first and last candidate arrivals.
UtcAddressRange utc_candidate_addresses(UtcTime first_capture_start, UtcTime last_capture_start,
                                        std::chrono::nanoseconds slot = utc_slot_duration);

// Waveform and address parameters are provisioned identically at both peers.
struct Profile {
    unsigned copies = 2;
    unsigned cells_per_tone = 1;
    int nominal_shift_hz = 0;
    std::uint64_t epoch = 0;
    bool hopping = false;
    PositionPool position_pool = PositionPool::hf_wide_352;
    AddressMode address_mode = AddressMode::ordinal;
    Waveform waveform = Waveform::standard;

    constexpr int iq_rate() const {
        switch (waveform) {
        case Waveform::standard: return sample_rate;
        case Waveform::fast_31: return 16000;
        case Waveform::fast_62: return 32000;
        case Waveform::wide_125: return 8000;
        }
        return sample_rate;
    }
    constexpr double bin_spacing_hz() const { return double(iq_rate()) / cell_samples; }
    constexpr std::size_t position_stride() const { return waveform == Waveform::wide_125 ? 8 : 1; }
    constexpr double tone_spacing_hz() const { return bin_spacing_hz() * position_stride(); }
    constexpr double fsk_rate_hz() const { return double(iq_rate()) / tone_samples(); }
    constexpr std::uint32_t spacing_interval_samples() const { return cell_samples / position_stride(); }
    constexpr std::size_t position_begin() const {
        if (waveform != Waveform::standard)
            return grid_positions / 2 - position_count() / 2 * position_stride();
        return position_pool == PositionPool::hf_guarded_128 ? 164 : 0;
    }
    constexpr std::size_t position_count() const {
        switch (waveform) {
        case Waveform::standard: return position_pool == PositionPool::hf_guarded_128 ? 128 : grid_positions;
        case Waveform::fast_31: return 64;
        case Waveform::fast_62: return 32;
        case Waveform::wide_125: return 16;
        }
        return grid_positions;
    }
    constexpr std::size_t position_extent() const { return 1 + (position_count() - 1) * position_stride(); }
    constexpr bool contains_position(std::size_t index) const {
        return index >= position_begin() && index - position_begin() < position_extent() &&
            (index - position_begin()) % position_stride() == 0;
    }
    constexpr double position_hz(std::size_t index) const { return (first_bin + int(index)) * bin_spacing_hz(); }
    constexpr std::size_t audio_samples(std::size_t iq_samples) const {
        // Cell and word boundaries map to exact integer frames at 48 kHz.
        const auto rate = std::size_t(iq_rate());
        return iq_samples / rate * audio_rate + (iq_samples % rate) * audio_rate / rate;
    }
    constexpr std::size_t tone_count() const { return symbols * std::size_t(copies); }
    constexpr std::size_t tone_samples() const { return cell_samples * std::size_t(cells_per_tone); }
    constexpr std::size_t tone_offset(std::size_t slot) const {
        if (!hopping) return slot * tone_samples();
        return slot / 2 * hop_samples + hop_flat_offset + (slot % 2) * cell_samples;
    }
    constexpr std::size_t block_samples() const {
        return hopping ? tone_count() / 2 * hop_samples : tone_count() * tone_samples();
    }
    constexpr std::chrono::nanoseconds utc_slot() const {
        return waveform == Waveform::standard ? utc_slot_duration :
            std::chrono::nanoseconds(std::int64_t(symbols) * cell_samples * 1'000'000'000 / iq_rate());
    }
    constexpr std::uint64_t address_step() const {
        if (address_mode != AddressMode::utc) return 1;
        const auto slot_samples = waveform == Waveform::standard ? utc_slot_samples : symbols * cell_samples;
        return block_samples() / slot_samples;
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
