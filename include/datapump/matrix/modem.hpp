#pragma once

#include "datapump/matrix/fec_channel.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <optional>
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
inline constexpr int wide_offset_nominal_shift_hz = 300;
inline constexpr int wide_offset_audio_low_hz = 250;
inline constexpr int wide_offset_audio_high_hz = 3500;
inline constexpr int wide_offset_iq_edge_hz = 1650;
inline constexpr int wide_if_audio_center_hz = 4500;
inline constexpr int wide_if_iq_edge_hz = 3500;
inline constexpr int wide_eme_audio_center_hz = 12000;
inline constexpr int wide_eme_iq_edge_hz = 9500;
inline constexpr float wide_eme_max_guard_hz = 1000.f;
inline constexpr float spacing_hz = 6.25f;
static_assert(cell_samples * spacing_hz == sample_rate);
inline constexpr double sub9_iq_rate_hz = 2.56;
inline constexpr std::int64_t sub9_iq_sample_period_ns = 390625000;
inline constexpr std::size_t sub9_pcm_frames_per_iq_sample = 18750;
inline constexpr unsigned sub9_cells_per_tone = 20;
inline constexpr unsigned sub9_max_copies = 2;
// At least two 200 s cells keep the outer tones' first nulls inside
// the 25 mHz nominal allocation. Keep the original hold as the final choice.
inline constexpr std::array sub9_tone_holds{2u, 4u, 8u, 12u, 16u, sub9_cells_per_tone};
inline constexpr unsigned sub9_tone_positions = 5;
static_assert(audio_rate / sub9_iq_rate_hz == sub9_pcm_frames_per_iq_sample);
inline constexpr int words = 1024;
inline constexpr int symbols = 32;
inline constexpr int hop_samples = 1280;
inline constexpr int hop_quiet_samples = 64;
inline constexpr int hop_ramp_samples = 64;
inline constexpr int hop_flat_offset = hop_quiet_samples + hop_ramp_samples;
// Each hold is the total number of energy cells per logical tone, across its visits.
inline constexpr unsigned max_unmerged_long_tone_cells = 25600;
inline constexpr unsigned legacy_max_long_tone_cells = 204800;
inline constexpr unsigned max_long_checkpoint_factor = 16;
inline constexpr std::array<unsigned, 13> long_tone_holds{
    400, 800, 1600, 3200, 6400, 12800, 16000, max_unmerged_long_tone_cells, 51200, 102400,
    legacy_max_long_tone_cells, 327680, 409600};
// Explicit stable-carrier geometry. Double the retained word, while keeping
// each power query at an established visit length and the Auto catalogue fixed.
inline constexpr unsigned extended_centered_visit_cells = legacy_max_long_tone_cells;
inline constexpr unsigned long_tone_checkpoint_cells = 16;
// Wide-offset holds count cells in each physical visit.
inline constexpr unsigned short_wide_offset_hold = 32;
inline constexpr unsigned short_wide_offset_single_visit_hold = 48;
inline constexpr unsigned short_wide_offset_two_checkpoint_hold = 64;
inline constexpr unsigned wide_eme_coarse_hold = long_tone_checkpoint_cells;
inline constexpr unsigned wide_eme_coarse_checkpoint_cells = wide_eme_coarse_hold / 2;
inline constexpr unsigned wide_offset_affine_max_hold = 1600;
inline constexpr unsigned wide_offset_quadratic_max_hold = 8448;
inline constexpr unsigned wide_offset_extended_two_visit_hold = 43008;
inline constexpr unsigned wide_offset_longer_two_visit_hold = 131072;
// Bound the restart search at 320 tones, including all 319 split points.
inline constexpr unsigned max_rolling_visits = 10;
// Ordinary rolling powers have no split-point search. The tracked tile,
// clock uncertainty and workspace can lower the 64-copy profile limit.
inline constexpr unsigned max_ordinary_rolling_visits = 64;
inline constexpr unsigned min_rolling_visit_checkpoints = 3;
inline constexpr std::array wide_offset_long_tone_holds{short_wide_offset_hold, short_wide_offset_single_visit_hold,
    short_wide_offset_two_checkpoint_hold, 96u, 192u, 416u, 800u,
    wide_offset_affine_max_hold, 2304u, 3200u, 6400u, 7680u, 7936u, wide_offset_quadratic_max_hold,
    10240u, 12800u, 16384u, wide_offset_extended_two_visit_hold, 78336u, 102400u,
    wide_offset_longer_two_visit_hold, legacy_max_long_tone_cells, long_tone_holds.back()};

constexpr unsigned wide_offset_checkpoint_factor(unsigned cells_per_tone) {
    // Keep three timing looks per tone in the short single-visit shape.
    if (cells_per_tone == short_wide_offset_single_visit_hold) return 1;
    // Merge more power rows for the longer, curved paths. The scored arrival
    // grid is independent of the public 2.048-second launch and key grid.
    if (cells_per_tone > 3200) return max_long_checkpoint_factor;
    return cells_per_tone > wide_offset_affine_max_hold ? 8u : 2u;
}

constexpr unsigned long_tone_checkpoint_factor(unsigned total_cells, int iq_rate = sample_rate) {
    if (total_cells > legacy_max_long_tone_cells) return max_long_checkpoint_factor;
    // Keep a 2.048-second minimum acquisition step at 8 kHz so tracking
    // can cover the full UTC uncertainty interval.
    const auto timing_factor = iq_rate == 8000 ? 2u : 1u;
    return std::max(timing_factor, total_cells / max_unmerged_long_tone_cells);
}

constexpr bool valid_long_tone_hold(unsigned copies, unsigned cells_per_tone, int iq_rate = sample_rate) {
    if (iq_rate == sample_rate && copies == 4 && cells_per_tone == extended_centered_visit_cells)
        return true;
    if ((iq_rate != sample_rate && iq_rate != 8000) || !copies || copies == 3 ||
        copies > max_ordinary_rolling_visits ||
        (copies <= 4 ? cells_per_tone < long_tone_holds.front() : cells_per_tone <= 64) ||
        cells_per_tone > long_tone_holds.back() / copies)
        return false;
    const unsigned total = copies * cells_per_tone;
    const unsigned checkpoint = long_tone_checkpoint_cells * long_tone_checkpoint_factor(total, iq_rate);
    if (cells_per_tone % checkpoint != 0 || cells_per_tone < min_rolling_visit_checkpoints * checkpoint)
        return false;
    for (const auto hold : long_tone_holds)
        if (total == hold) return true;
    return false;
}

constexpr bool wide_offset_daily_two_visit_hold(unsigned copies, unsigned cells_per_tone) {
    // These are the only daily holds with the four-tone two-visit geometry.
    return copies == 2 && (cells_per_tone == wide_offset_extended_two_visit_hold ||
                           cells_per_tone == 102400 || cells_per_tone == wide_offset_longer_two_visit_hold);
}

constexpr bool valid_wide_offset_long_tone_hold(unsigned copies, unsigned cells_per_tone) {
    if (cells_per_tone == short_wide_offset_hold) return copies == 2;
    if (cells_per_tone == short_wide_offset_single_visit_hold ||
        cells_per_tone == short_wide_offset_two_checkpoint_hold) return copies == 1;
    const auto visits_fit = (copies == 1 && cells_per_tone != wide_offset_longer_two_visit_hold) ||
        (copies == 2 && cells_per_tone <= wide_offset_quadratic_max_hold / 2) ||
        wide_offset_daily_two_visit_hold(copies, cells_per_tone);
    return visits_fit && std::ranges::find(wide_offset_long_tone_holds, cells_per_tone) !=
        wide_offset_long_tone_holds.end();
}

static_assert(std::ranges::all_of(wide_offset_long_tone_holds, [](unsigned cells) {
    return cells % (long_tone_checkpoint_cells * wide_offset_checkpoint_factor(cells)) == 0;
}));

// Position pool values are part of the keyed schedule's wire domain.
enum class PositionPool : std::uint8_t { hf_wide_352, hf_guarded_128, hf_wide_offset, hf_full_rolling };
enum class AddressMode : std::uint8_t { ordinal, utc };
// Append new waveforms to preserve the existing keyed schedule identities.
enum class Waveform : std::uint8_t {
    standard, fast_31, fast_62, wide_125, mid_15, mid_15_31, mid_15_62, fast_31_62, sub9, fast_62_125
};

inline constexpr std::array supported_waveforms{
    Waveform::standard, Waveform::mid_15, Waveform::mid_15_31, Waveform::mid_15_62, Waveform::wide_125,
    Waveform::fast_31, Waveform::fast_31_62, Waveform::fast_62, Waveform::fast_62_125, Waveform::sub9
};

std::string_view waveform_id(Waveform);
std::string_view waveform_label(Waveform);
Waveform parse_waveform(std::string_view);

// The standard waveform uses two-second UTC openings and word-duration
// buckets for continuation. Compact and long geometries use exact points
// on a lattice commensurate with their opening and word durations.
using UtcTime = std::chrono::sys_time<std::chrono::nanoseconds>;
inline constexpr auto utc_data_start_period = std::chrono::seconds(2);
inline constexpr std::chrono::nanoseconds max_automatic_utc_opening_period = std::chrono::milliseconds(2048);
inline constexpr auto utc_search_radius = std::chrono::seconds(6);
// Inclusive capture date minus scheduled DATA date. The default search
// predates clock guidance and includes six seconds in either direction.
struct UtcArrivalWindow {
    std::chrono::nanoseconds earliest = -utc_search_radius;
    std::chrono::nanoseconds latest = utc_search_radius;
    bool operator==(const UtcArrivalWindow&) const = default;
};
inline constexpr unsigned max_utc_candidates = 32;
// A 40.96 s aperture step on each side plus the two 6 s clock guards.
inline constexpr unsigned max_long_utc_candidates = 46;
// A 163.84 s MFSK tone plus one 16.384 s step and the two 6 s guards
// span at most 94 points of the 2.048 s calendar.
inline constexpr unsigned max_mfsk_utc_candidates = 94;
inline constexpr unsigned max_utc_opening_candidates = 8;
inline constexpr unsigned max_utc_menu = max_utc_candidates + max_utc_opening_candidates;

struct UtcAddressRange {
    std::uint64_t first = 0;
    unsigned count = 0;
    bool operator==(const UtcAddressRange&) const = default;
};

UtcTime utc_data_start_at_or_after(UtcTime, std::chrono::nanoseconds period = utc_data_start_period);
UtcTime utc_opening_time(std::uint64_t opening, std::chrono::nanoseconds period = utc_data_start_period);
std::uint64_t utc_opening_address(UtcTime exact_start, std::chrono::nanoseconds period = utc_data_start_period);
std::uint64_t utc_address_for(UtcTime, std::chrono::nanoseconds slot);
// The left edge of the address bucket. DATA may start inside the bucket.
UtcTime utc_address_time(std::uint64_t, std::chrono::nanoseconds slot);
// All word-duration buckets intersecting the inclusive clock uncertainty
// around the first and last candidate arrivals.
UtcAddressRange utc_candidate_addresses(UtcTime first_capture_start, UtcTime last_capture_start,
                                        std::chrono::nanoseconds word_duration, UtcArrivalWindow = {});
// Exact DATA starts inside the inclusive clock uncertainty interval.
UtcAddressRange utc_candidate_word_points(UtcTime first_capture_start, UtcTime last_capture_start,
                                          std::chrono::nanoseconds slot, unsigned candidate_limit = max_utc_candidates,
                                          UtcArrivalWindow = {});
// The even UTC starts inside the same inclusive clock uncertainty interval.
UtcAddressRange utc_candidate_openings(UtcTime first_capture_start, UtcTime last_capture_start, UtcArrivalWindow = {});

// Waveform and address parameters are provisioned identically at both peers.
inline constexpr double max_rf_shift_hz = 300.e9;

// Provisioned locally from the catalog. Only the stable name and context
// enter a schedule. The NORAD number is a lookup key, never a dial or label.
class SatelliteChannel {
public:
    static SatelliteChannel console(int norad);
    static SatelliteChannel scheduled(int norad);
    bool so131() const {
        return *this == console(101101) || *this == scheduled(101101);
    }
    constexpr std::string_view text() const { return text_; }
    bool operator==(const SatelliteChannel&) const = default;
private:
    explicit constexpr SatelliteChannel(std::string_view text) : text_(text) {}
    std::string_view text_; // Only refers to program-lifetime channel literals.
};

// The same identity is used for stream derivation and UTC reuse protection.
struct ChannelAddress {
    // Both grid fields are zero for satellite channels.
    std::int64_t center_millihz;
    std::uint32_t interval_millihz;
    FecChannel fec_channel;
    std::optional<SatelliteChannel> satellite_channel{};
    bool operator==(const ChannelAddress&) const = default;
};

enum class FhssMode : std::uint8_t { off, fcc, eu, list };
inline constexpr std::size_t max_fhss_list_size = 512;
inline constexpr std::array fhss_dwells_ms{400u, 1000u, 2000u, 4000u, 10000u, 20000u, 40000u};
inline constexpr double fhss_boundary_hz = 800e6;
// Offsets from the nominal RF shift, before any tuning correction. The
// default retains the original named placement or absolute dial list.
struct FhssRange {
    double lower_hz = 0.;
    std::optional<double> upper_hz{}; // Auto preserves the generated or supplied span.
    // An explicit 0/Auto requests placement from RF Shift too. Omitting
    // both controls preserves existing absolute lists and peer schedules.
    bool relative = false;
    bool operator==(const FhssRange&) const = default;
};
struct Fhss {
    FhssMode mode = FhssMode::off;
    unsigned dwell_ms = 0; // Zero requests Auto in LinkInputs. Profiles carry resolved values.
    std::vector<double> shifts_hz{}; // Ordered RF dial frequencies, excluding the fixed audio IF.
    FhssRange range{};
    constexpr bool enabled() const { return mode != FhssMode::off; }
    bool operator==(const Fhss&) const = default;
};

struct DataTone {
    std::uint16_t position = grid_positions; // No selected adjacent tone.
    std::uint8_t phase_quarters = 0;
};

// Only immediately adjacent DATA words can share an envelope. Their
// selected endpoint tones also determine the two halves of the glide.
struct DataNeighbors {
    bool previous = false;
    bool next = false;
    DataTone previous_tone{}, next_tone{};
};

struct MfskGroup {
    std::size_t first;
    unsigned depth;
    bool operator==(const MfskGroup&) const = default;
};

struct Profile {
    unsigned copies = 2;
    unsigned cells_per_tone = 1;
    int nominal_shift_hz = 0;
    std::uint64_t epoch = 0;
    bool hopping = false;
    PositionPool position_pool = PositionPool::hf_wide_352;
    AddressMode address_mode = AddressMode::ordinal;
    Waveform waveform = Waveform::standard;
    // Receive-only band selection. It does not enter the keyed waveform.
    bool wide_if_capture = false;
    // Explicit local audio carrier after subtracting the external RF shift.
    std::optional<double> audio_carrier_hz{};
    // Receive-only selection for the independent wide IF with 32 kHz IQ.
    bool wide_eme_capture = false;
    // Auto adds the uncorrected RF dial to the transmit audio center.
    // Keep an explicit absolute carrier intact across IF conversions.
    double rf_shift_hz = 0.;
    std::optional<double> absolute_carrier_hz{};
    FecChannel fec_channel{};
    // Overrides only the logical frequency address. Keep RF values above
    // available for physical placement, link budgets and oscillator error.
    std::optional<SatelliteChannel> satellite_channel{};
    Fhss fhss{};
    static constexpr unsigned mfsk_look_samples = 128;
    static constexpr std::array mfsk_lengths{1u, 2u, 4u, 10u, 20u, 40u, 80u, 100u, 120u, 160u,
                                             320u, 640u, 1280u, 2560u, 5120u, 10240u};
    static constexpr unsigned mfsk_regular_looks = 160;
    static constexpr std::array mfsk_dense_lengths{1u, 2u, 4u, 5u, 10u, 20u, 40u, 80u, 160u};
    // At 8 kHz each short look is padded to twice its length for the FFT.
    static constexpr double mfsk_bin_hz = 8000. / (2 * mfsk_look_samples);
    static constexpr unsigned mfsk_standard_side_bins = 16;
    // 19 half-bins, the 1 kHz allocation edge and the 50 Hz filter
    // allowance fit within the ordinary ±1650 Hz IQ capture.
    static constexpr unsigned mfsk_max_side_bins = 19;
    static_assert(mfsk_max_side_bins * mfsk_bin_hz + 1050. <= wide_offset_iq_edge_hz);
    static constexpr unsigned mfsk_clock_trials = 129;
    static constexpr unsigned mfsk_single_clock_trials = 9;
    // One keyed placement spans whole FFT looks. The 62.5/125 Hz
    // lattices use 16 ms, the 31.25 Hz lattice 32 ms. Ten 16 ms looks
    // retain the original 6.25-symbol/s wire format.
    bool coded_mfsk = false;
    unsigned mfsk_looks = 10;
    // SO-131 direct-FSK alphabet, independent of the FM-D audio grid.
    bool so131_narrow = false;
    // Fixed-channel satellite FM-D. Both alphabets start 500 Hz below
    // the common IQ reference. The lower half needs no extra RF retune.
    bool fm_compact = false;
    constexpr bool fm_half_khz() const { return fm_compact && waveform == Waveform::mid_15_31; }
    constexpr unsigned mfsk_base_look_samples() const {
        return waveform == Waveform::mid_15_31 ? 256u : mfsk_look_samples;
    }
    constexpr double mfsk_frequency_bin_hz() const { return 8000. / (2 * mfsk_base_look_samples()); }
    constexpr unsigned mfsk_projection_step() const {
        return mfsk_looks == 1 ? mfsk_base_look_samples() / 4 :
               mfsk_looks <= 10 ? mfsk_base_look_samples() / 2 : mfsk_base_look_samples();
    }
    // Only the completed sliding sums are spaced farther apart. Every
    // disjoint FFT look still enters the rolling sum. Keep 80 possible
    // boundaries per long tone, including every acquisition grid point.
    constexpr unsigned mfsk_history_step() const {
        return mfsk_projection_step() * (mfsk_looks > mfsk_regular_looks ? mfsk_looks / 80 : 1u);
    }
    constexpr bool mfsk_spectral_history() const {
        return coded_mfsk && (mfsk_looks > mfsk_regular_looks || (mfsk_page_search && mfsk_looks >= 80));
    }
    // The streamed source and the placement bank address samples, but
    // accelerators only address the compact ring of accumulated spectra.
    // Bound the full page and leave headroom for PCM and capture overlap.
    constexpr std::uint64_t mfsk_word_limit() const {
        if (mfsk_looks <= mfsk_regular_looks) return 1ULL << 27;
        return sizeof(std::size_t) >= 8 ?
            256ULL * symbols * mfsk_lengths.back() * mfsk_look_samples : 1ULL << 29;
    }
    constexpr std::uint64_t mfsk_span_limit() const {
        // A validated full group must also fit the 48 kHz PCM cursor
        // used by live audio (six frames per 8 kHz IQ sample).
        if constexpr (sizeof(std::size_t) < 8)
            return std::numeric_limits<std::size_t>::max() / (audio_rate / 8000);
        if (mfsk_looks <= mfsk_regular_looks) return std::numeric_limits<std::uint32_t>::max();
        return 5 * mfsk_word_limit();
    }
    // A shared, repeatable opening span. A nonzero value replaces
    // blind width discovery. It never comes from a received field.
    unsigned mfsk_message_words = 0;
    static constexpr unsigned mfsk_max_depth = 32;
    static constexpr unsigned mfsk_max_message_words = 1024;
    // The declared link planner can narrow the public search to meet
    // its work, margin and memory budgets. Never infer this from live load.
    unsigned mfsk_blind_limit = mfsk_max_depth;
    // The planner can price longer history for up to five blind widths.
    // A deep link may qualify fewer. Never force a minimum message length.
    bool mfsk_page_search = false;
    // Extra public short-page search on an intermittent satellite. Space
    // legal UTC starts just beyond the entire +/-6 s arrival interval so
    // each candidate onset needs only one address. No received mode bit.
    bool mfsk_sparse_utc = false;
    static constexpr auto sparse_opening_period = std::chrono::milliseconds(12288);
    static constexpr std::size_t mfsk_group_rows = 35'840;
    constexpr unsigned mfsk_interleave_depth() const {
        if (!coded_mfsk || fhss.enabled() || !copies || !max_word_samples()) return 1;
        if (mfsk_message_words) return mfsk_message_words;
        if (mfsk_page_search) return std::min(5u, mfsk_blind_limit);
        const auto hop = mfsk_projection_step();
        const auto budget = mfsk_looks < 10 ? mfsk_group_rows * hop :
            std::min<std::size_t>(128'000 * hop, 1024 * iq_rate());
        // Reuse the projected history on short, lightly repeated words.
        // Bound the sum of cold layout scores, rather than capping every
        // message at seven words regardless of the cost of one word.
        const auto by_visits = (mfsk_looks < 10 ? 280u : 200u) / copies;
        // The planner still quotes the compact four-lane link first.
        // Where work and history allow, keep a 50-bit page in one group.
        const auto by_work = mfsk_looks == 10 && copies >= 25 ? 5u :
            std::clamp(128u / copies, 7u, mfsk_max_depth);
        return unsigned(std::max<std::size_t>(1, std::min<std::size_t>(
            {mfsk_blind_limit, by_work, by_visits, budget / max_word_samples()})));
    }
    constexpr unsigned mfsk_layout_count() const {
        return mfsk_message_words ? 1 : mfsk_interleave_depth();
    }
    // Local transmit geometry only. Split an incomplete last group and
    // its predecessor evenly, so 8 words at depth 7 become 4+4, not 7+1.
    // The receiver searches the permutations without knowing this count.
    constexpr MfskGroup mfsk_group(std::size_t data_words, std::size_t word) const {
        const auto d = mfsk_interleave_depth();
        if (word >= data_words || d == 1) return {word, 1};
        if (data_words <= d) return {0, unsigned(data_words)};
        if (mfsk_message_words) {
            // Repeat complete spans. Split a short remainder only if it
            // exceeds the compact tracked menu. Avoid a final singleton
            // when there is another legal split of that remainder.
            const auto end = data_words - data_words % d;
            if (word < end) return {word - word % d, d};
            for (auto first = end; first < data_words;) {
                const auto left = unsigned(data_words - first);
                auto width = left;
                while (!mfsk_tail_width(width) || (left > 2 && left - width == 1)) --width;
                if (word < first + width) return {first, width};
                first += width;
            }
        }
        const auto tail = unsigned(data_words % d);
        const auto start = data_words - tail - d;
        if (!tail || word < start) return {word - word % d, d};
        const auto left = d == 2 ? 2u : (d + tail) / 2;
        if (word < start + left) return {start, left};
        return {start + left, d + tail - left};
    }
    // A later word's UTC address can be in the first lane's blind menu.
    // With identical visit orders a one-tone shift aligns most of that
    // word to lane zero. Vary both visit order and physical displacement.
    static constexpr unsigned mfsk_visit(unsigned depth, unsigned visit, unsigned lane = 0) {
        static_assert(symbols == 32);
        if (depth > 7) {
            // Index every lane independently, including lanes 512 apart.
            // Two fixed permutations keep a change of lane from becoming
            // a constant shift of the entire sequence of visits.
            constexpr unsigned char a[symbols] = {7,2,18,11,3,26,31,8,13,24,27,25,9,12,20,29,
                21,4,10,15,6,5,17,19,30,0,16,14,28,1,22,23};
            constexpr unsigned char b[symbols] = {15,27,8,17,13,26,28,4,7,10,22,6,16,31,21,19,
                2,29,3,0,23,9,18,12,24,20,25,30,11,14,1,5};
            const auto id = (depth * 137u + lane * 73u) & 1023u;
            return b[(a[(visit + id) & 31u] + (id >> 5)) & 31u];
        }
        if (!lane && depth == 7) return symbols - 1 - visit;
        // Lane zero uses strides 1..6. The other lanes use 7..27 in
        // triangular order. Each is invertible modulo the prime 31.
        const auto stride = lane ? 6 + (depth - 1) * (depth - 2) / 2 + lane : depth;
        return visit == symbols - 1 ? visit : stride * visit % (symbols - 1);
    }
    // One tone from each word in every stripe, even with a single
    // copy. Vary lane order to avoid locking to a periodic relay gate.
    // The public integer mixer is just a deterministic timing permutation.
    static constexpr unsigned mfsk_rotation(std::uint32_t stripe, unsigned depth) {
        auto x = (stripe + 1u) * 0x9e3779b9u;
        x = (x ^ (x >> 16)) * 0x85ebca6bu;
        return (x ^ (x >> 13)) % depth;
    }
    constexpr std::size_t mfsk_interleaved_tone(std::size_t lane, std::size_t tone,
                                                unsigned depth = 0) const {
        if (!depth) depth = mfsk_interleave_depth();
        if (depth == 1) return tone;
        const auto visit = unsigned(tone % symbols);
        const auto stripe = tone - visit + mfsk_visit(depth, visit, unsigned(lane));
        const auto rotation = mfsk_rotation(std::uint32_t(stripe), depth);
        if (depth <= 7) return stripe * depth + (lane + rotation) % depth;
        // A rotation alone keeps neighbors adjacent on every stripe. A
        // changing invertible stride also breaks that fixed displacement.
        auto stride = 1 + mfsk_rotation(std::uint32_t(stripe) ^ 0x9e3779b9u, depth - 1);
        while (std::gcd(stride, depth) != 1) ++stride;
        return stripe * depth + (stride * lane + rotation) % depth;
    }
    constexpr std::size_t mfsk_history_span() const {
        return max_word_samples() * mfsk_interleave_depth();
    }
    // A fully erased group may precede a second, surviving group.
    // Following k missed slots, only whole blocks and possibly the
    // shorter half of a balanced pair can precede another group.
    // At most 16 small widths plus two per octave and the full span.
    // This bounds all-lane recovery checks to linear work in the span.
    constexpr bool mfsk_tail_width(unsigned d) const {
        return !mfsk_message_words || d == mfsk_message_words || d <= 16 ||
               std::has_single_bit(d) || (d % 3 == 0 && std::has_single_bit(d / 3));
    }
    constexpr bool mfsk_terminal_width(unsigned width) const {
        // At span 18 or above, a remainder of 17 is packed as 15+2
        // to avoid a singleton. Even that 15-lane group can continue.
        if (mfsk_message_words) return width < (mfsk_message_words > 17 ? 15u : mfsk_message_words);
        return width < (mfsk_interleave_depth() + 1) / 2;
    }
    constexpr unsigned mfsk_following_depth(unsigned missed) const {
        if (mfsk_message_words) return missed % mfsk_message_words ? 1 : mfsk_message_words;
        const auto d = mfsk_interleave_depth();
        const auto left = missed % d;
        if (!left) return d;
        return left >= (d + 1) / 2 && left >= 2 ? left + 1 : 1;
    }
    constexpr unsigned receive_quiet_span(unsigned quiet) const {
        if (!quiet) return quiet;
        if (mfsk_message_words) return quiet + (mfsk_message_words - quiet % mfsk_message_words) % mfsk_message_words;
        const auto last = quiet - 1;
        const auto d = mfsk_interleave_depth();
        // The latest full boundary and the final possible balanced
        // boundary dominate every earlier aperture in the same block.
        return std::max(last - last % d + d, last + mfsk_following_depth(last));
    }
    constexpr unsigned receive_tail_slots(std::size_t data_words, unsigned quiet) const {
        if (!data_words) return quiet;
        const auto final = mfsk_group(data_words, data_words - 1);
        return final.depth == 1 || mfsk_terminal_width(final.depth)
            ? quiet : receive_quiet_span(quiet);
    }
    // The start search absorbs a constant timing offset. At the midpoint
    // between clock trials the worst centered slip is half this interval.
    // Long symbols still integrate every 16 ms look. Price clock slip
    // against the whole symbol, independently of the FFT row spacing.
    constexpr double mfsk_clock_interval() const {
        if (mfsk_spectral_history())
            return std::max(1.5 * mfsk_projection_step(), tone_samples() / 24.);
        return 1.5 * mfsk_projection_step();
    }
    constexpr unsigned mfsk_slopes_for(double ppm, unsigned depth) const {
        const auto radius = max_word_samples() * depth * ppm / ((1.e6 - ppm) * mfsk_projection_step());
        if (mfsk_interleave_depth() == 1) return radius <= .125 ? 1u : mfsk_single_clock_trials;
        if (radius <= .5) return 1;
        const unsigned limit = mfsk_message_words || mfsk_page_search ? mfsk_clock_trials : 11u;
        const auto stride = mfsk_clock_interval() / mfsk_projection_step();
        for (unsigned n = 3; n < limit; n += 2)
            if (radius <= stride * (n - 1)) return n;
        return limit;
    }
    constexpr bool mfsk_clock_grid_fits(double ppm) const {
        return (!mfsk_message_words && !mfsk_page_search) || mfsk_history_span() * ppm <=
            (mfsk_clock_trials - 1) * (1.e6 - ppm) * mfsk_clock_interval();
    }
    constexpr unsigned mfsk_slopes(double ppm, bool group = true) const {
        return mfsk_slopes_for(ppm, group ? mfsk_interleave_depth() : 1);
    }
    constexpr unsigned mfsk_search_count(double ppm) const {
        if (mfsk_message_words) return mfsk_slopes_for(ppm, mfsk_message_words);
        unsigned count = 0;
        for (unsigned d = 1; d <= mfsk_interleave_depth(); ++d) count += mfsk_slopes_for(ppm, d);
        return count;
    }

    // The cold receiver searches just the agreed opening. At a tracked
    // boundary a missing first lane can require checking every later
    // lane of every permitted continuation before quiet can be scored.
    constexpr unsigned mfsk_tail_trials(double ppm) const {
        unsigned trials = 0;
        for (unsigned d = 1; d <= mfsk_message_words; ++d)
            if (mfsk_tail_width(d)) trials += d * mfsk_slopes_for(ppm, d);
        return trials;
    }

    ChannelAddress channel_address() const;
    double nominal_carrier_hz() const {
        return absolute_carrier_hz.value_or(rf_shift_hz + transmit_audio_center_hz());
    }

    constexpr bool sub9() const { return waveform == Waveform::sub9; }
    constexpr bool wide_offset_pool() const {
        return position_pool == PositionPool::hf_wide_offset || position_pool == PositionPool::hf_full_rolling;
    }
    constexpr unsigned compact_rolling_copies() const {
        return position_pool == PositionPool::hf_wide_offset && waveform == Waveform::wide_125 ? 2u : 1u;
    }
    // A partition of a single catalogue hold retains its original clock.
    // Keep at least three checkpoints per visit, clear of the dedicated
    // short-SSB confirmation geometries and the four-position code.
    constexpr bool interleaved_rolling_waveform() const {
        if (copies < 2 || copies > max_rolling_visits || !wide_offset_pool() || iq_rate() != 8000 ||
            compact_rolling_copies() != 1 || cells_per_tone > wide_offset_long_tone_holds.back() / copies)
            return false;
        const auto total = copies * cells_per_tone;
        const auto checkpoint = long_tone_checkpoint_cells * wide_offset_checkpoint_factor(total);
        return cells_per_tone >= min_rolling_visit_checkpoints * checkpoint && cells_per_tone % checkpoint == 0 &&
            valid_wide_offset_long_tone_hold(1, total);
    }
    constexpr unsigned rolling_hold_cells() const {
        return interleaved_rolling_waveform() ? copies * cells_per_tone : cells_per_tone;
    }
    constexpr bool supports_carrier_restart() const {
        return long_tone_energy() && (tone_count() <= 64 || interleaved_rolling_waveform()) &&
            !(wide_eme_capture && cells_per_tone == wide_eme_coarse_hold);
    }
    constexpr bool eme_rolling_waveform() const {
        return waveform == Waveform::fast_62 && position_pool == PositionPool::hf_wide_offset &&
            address_mode == AddressMode::utc &&
            (cells_per_tone == short_wide_offset_hold || cells_per_tone == wide_eme_coarse_hold) &&
            copies == 1 && !hopping;
    }
    constexpr bool wide_capture_rolling_waveform() const {
        if (eme_rolling_waveform()) return true;
        if (position_pool != PositionPool::hf_wide_offset || address_mode != AddressMode::utc ||
            copies != 1 || hopping) return false;
        const auto longer_hold = cells_per_tone == short_wide_offset_two_checkpoint_hold;
        return waveform == Waveform::fast_62_125 ? longer_hold || cells_per_tone == short_wide_offset_hold :
            waveform == Waveform::fast_62 && longer_hold;
    }
    constexpr bool short_ssb_rolling_waveform() const {
        return iq_rate() == 8000 && wide_offset_pool() && (cells_per_tone == short_wide_offset_single_visit_hold ||
            cells_per_tone == short_wide_offset_two_checkpoint_hold);
    }
    constexpr bool valid_rolling_tone_hold() const {
        return wide_capture_rolling_waveform() || interleaved_rolling_waveform() ||
            (iq_rate() == 8000 && copies == compact_rolling_copies() &&
            (cells_per_tone != short_wide_offset_two_checkpoint_hold || position_pool == PositionPool::hf_full_rolling) &&
            valid_wide_offset_long_tone_hold(copies, cells_per_tone));
    }
    constexpr bool wide_audio_capture() const { return wide_if_capture || wide_eme_capture; }
    constexpr double transmit_audio_center_hz() const { return audio_carrier_hz.value_or(double(grid_center_hz) + nominal_shift_hz); }
    constexpr double receive_audio_center_hz() const {
        if (wide_eme_capture) return wide_eme_audio_center_hz;
        return wide_if_capture ? wide_if_audio_center_hz : transmit_audio_center_hz();
    }
    constexpr int capture_audio_low_hz() const {
        if (wide_eme_capture) return wide_eme_audio_center_hz - wide_eme_iq_edge_hz;
        return wide_if_capture ? wide_if_audio_center_hz - wide_if_iq_edge_hz : wide_offset_audio_low_hz;
    }
    constexpr int capture_audio_high_hz() const {
        if (wide_eme_capture) return wide_eme_audio_center_hz + wide_eme_iq_edge_hz;
        return wide_if_capture ? wide_if_audio_center_hz + wide_if_iq_edge_hz : wide_offset_audio_high_hz;
    }
    constexpr int capture_iq_edge_hz() const {
        if (wide_eme_capture) return wide_eme_iq_edge_hz;
        return wide_if_capture ? wide_if_iq_edge_hz : wide_offset_iq_edge_hz;
    }
    constexpr bool daily_carrier_model() const {
        return wide_offset_pool() && rolling_hold_cells() > wide_offset_quadratic_max_hold;
    }
    constexpr bool four_position_daily_visits() const {
        return compact_rolling_copies() == 2 && wide_offset_daily_two_visit_hold(copies, cells_per_tone);
    }
    constexpr bool bounded_carrier_scoring() const {
        return wide_audio_capture() || position_pool == PositionPool::hf_full_rolling || four_position_daily_visits();
    }
    constexpr int iq_rate() const {
        switch (waveform) {
        case Waveform::standard:
        case Waveform::sub9: return sample_rate;
        case Waveform::fast_31:
        case Waveform::fast_31_62: return 16000;
        case Waveform::fast_62:
        case Waveform::fast_62_125: return 32000;
        case Waveform::mid_15:
        case Waveform::mid_15_31:
        case Waveform::mid_15_62:
        case Waveform::wide_125: return 8000;
        }
        return sample_rate;
    }
    // The Sub9 DSP lattice uses the same 512 samples at a different physical clock.
    constexpr double iq_rate_hz() const { return sub9() ? sub9_iq_rate_hz : double(iq_rate()); }
    constexpr std::int64_t iq_sample_period_ns() const { return sub9() ? sub9_iq_sample_period_ns : 1'000'000'000 / iq_rate(); }
    constexpr double bin_spacing_hz() const { return iq_rate_hz() / cell_samples; }
    constexpr std::size_t position_stride() const {
        switch (waveform) {
        case Waveform::mid_15_31:
        case Waveform::fast_31_62:
        case Waveform::fast_62_125: return 2;
        case Waveform::mid_15_62: return 4;
        case Waveform::wide_125: return 8;
        default: return 1;
        }
    }
    constexpr double tone_spacing_hz() const { return bin_spacing_hz() * position_stride(); }
    constexpr double fsk_rate_hz() const { return iq_rate_hz() / tone_samples(); }
    // Within half a cycle the finite-symbol response is weakest at the
    // carrier bound. Doppler and phase diffusion weight the lag covariance.
    constexpr bool mfsk_carrier_fits_symbol(double radius_hz) const {
        return radius_hz * tone_samples() <= .5 * iq_rate_hz();
    }
    constexpr std::uint32_t spacing_interval_samples() const { return cell_samples / position_stride(); }
    constexpr std::size_t position_begin() const {
        if (fm_compact && coded_mfsk) return grid_positions / 2 - 32;
        if (waveform != Waveform::standard)
            return grid_positions / 2 - position_count() / 2 * position_stride();
        return position_pool == PositionPool::hf_guarded_128 ? 164 : 0;
    }
    constexpr std::size_t position_count() const {
        if ((fm_compact || so131_narrow) && coded_mfsk) return 16;
        const bool narrow = position_pool == PositionPool::hf_wide_offset;
        switch (waveform) {
        case Waveform::standard: return position_pool == PositionPool::hf_guarded_128 ? 128 : grid_positions;
        case Waveform::mid_15: return narrow ? 32 : 128;
        case Waveform::mid_15_31: return narrow ? 16 : 64;
        case Waveform::mid_15_62: return narrow ? 8 : 32;
        case Waveform::wide_125: return narrow ? 4 : 16;
        case Waveform::fast_31: return 64;
        case Waveform::fast_31_62:
        case Waveform::fast_62: return 32;
        case Waveform::fast_62_125: return 16;
        case Waveform::sub9: return sub9_tone_positions;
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
        if (sub9()) return iq_samples * sub9_pcm_frames_per_iq_sample;
        const auto rate = std::size_t(iq_rate());
        return iq_samples / rate * audio_rate + (iq_samples % rate) * audio_rate / rate;
    }
    constexpr bool audio_samples_fit(std::size_t iq_samples) const {
        if (sub9()) return iq_samples <= std::numeric_limits<std::size_t>::max() / sub9_pcm_frames_per_iq_sample;
        const auto rate = std::size_t(iq_rate());
        const auto remainder = (iq_samples % rate) * audio_rate / rate;
        return iq_samples / rate <= (std::numeric_limits<std::size_t>::max() - remainder) / audio_rate;
    }
    constexpr std::size_t tone_count() const { return symbols * std::size_t(copies); }
    constexpr std::size_t tone_samples() const {
        return coded_mfsk ? std::size_t(mfsk_looks) * mfsk_base_look_samples() : cell_samples * std::size_t(cells_per_tone);
    }
    // Illustrated RF hops use the guarded renderer. Rolling holds retain their
    // checkpoint geometry.
    constexpr bool guarded_hops() const { return hopping || (fhss.enabled() && !long_tone_energy()); }
    constexpr std::size_t dwell_samples() const {
        return hopping ? hop_samples : std::size_t(iq_rate()) * fhss.dwell_ms / 1000;
    }
    constexpr std::size_t ramp_samples() const { return std::size_t(iq_rate()) / 50; }
    constexpr std::size_t flat_offset() const {
        return (hopping || fhss.dwell_ms == 400 ? 2 : 4) * ramp_samples();
    }
    // Each group holds gcd(tones per word, tones per dwell) successive
    // tones. Groups have no gaps. The first and last slot of a physical
    // dwell also own its leading and trailing RF transitions respectively.
    struct DwellLayout {
        std::size_t tones, groups, slots, span, remainder;
        std::size_t edge = 0, stride = 1;
        constexpr std::size_t phase(std::uint64_t ordinal) const {
            return (ordinal / stride % slots) * groups % slots;
        }
        constexpr std::size_t slot_start(std::size_t slot) const {
            return slot ? edge + slot * span : 0;
        }
        constexpr std::size_t offset(std::size_t group, std::uint64_t ordinal) const {
            const auto first = phase(ordinal), total = first + group;
            return group * span + total / slots * remainder +
                   (total % slots ? edge : 0) - (first ? edge : 0);
        }
        // A word includes floor(G/K) whole RF transitions plus at most
        // one more. The extra transition can be split across two words.
        constexpr std::size_t shortest() const {
            return groups * span + groups / slots * remainder +
                   (slots > 1 && groups % slots == slots - 1 ? edge : 0);
        }
        constexpr std::size_t longest() const {
            return groups * span + (groups + slots - 1) / slots * remainder -
                   (groups % slots == 1 ? edge : 0);
        }
        struct Position {
            std::uint64_t group;
            std::size_t slot, sample;
        };
        constexpr Position locate(std::uint64_t ordinal, std::uint64_t sample) const {
            const auto dwell = slots * span + remainder;
            const auto first = phase(ordinal);
            const auto shifted = sample % dwell + slot_start(first);
            const auto local = static_cast<std::size_t>(shifted % dwell);
            const auto slot = local < edge ? 0 : std::min(slots - 1, (local - edge) / span);
            return {(sample / dwell + shifted / dwell) * slots + slot - first, slot, local - slot_start(slot)};
        }
    };
    constexpr std::size_t pcm_grid_step() const {
        return iq_rate() / std::gcd(iq_rate(), audio_rate);
    }
    constexpr DwellLayout dwell_layout() const {
        const auto n = tone_count(), tone = tone_samples(), dwell = dwell_samples(), edge = flat_offset();
        if (!guarded_hops() || !n || !tone || dwell < 2 * edge + tone)
            return {0, 1, 1, n * tone, 0};
        const auto capacity = (dwell - 2 * edge) / tone;
        if (!fhss.enabled()) return {capacity, (n + capacity - 1) / capacity, 1, dwell, 0};
        const auto q = std::gcd(n, capacity);
        DwellLayout layout{q, n / q, capacity / q, q * tone, dwell - capacity * tone, edge};
        if (address_mode == AddressMode::utc && layout.slots > 1) {
            // Interleave fixed launch offsets within the shortest word.
            // Reserve the variability of the final gap before rounding on
            // the shared IQ/PCM grid. A train keeps one offset throughout.
            const auto maximum = std::size_t(max_automatic_utc_opening_period.count() / iq_sample_period_ns());
            const auto extra = layout.longest() - layout.shortest();
            const auto step = pcm_grid_step();
            const auto interval = maximum > extra ? (maximum - extra) / step * step : 0;
            // A long manual tone can leave more than the automatic
            // launch budget at a retune. Keep the compact calendar's
            // half-second minimum spacing so the default ±6 s capture
            // window fits the 32-address receiver menu even then.
            const auto max_stride = std::max<std::size_t>(1, layout.shortest() / (iq_rate() / 2));
            layout.stride = interval ? std::min(max_stride, 1 + (layout.shortest() - 1) / interval)
                                     : max_stride;
        }
        return layout;
    }
    constexpr std::size_t tones_per_hop() const { return dwell_layout().tones; }
    constexpr std::size_t groups_per_word() const { return dwell_layout().groups; }
    constexpr std::size_t groups_per_dwell() const { return dwell_layout().slots; }
    constexpr bool single_tone_dwell() const {
        const auto layout = dwell_layout();
        return layout.tones == 1 && layout.slots == 1;
    }
    constexpr bool packed() const { return groups_per_dwell() > 1; }
    constexpr bool fractional_dwell() const {
        const auto layout = dwell_layout();
        return layout.slots > 1 && layout.groups > 1;
    }
    constexpr std::size_t words_per_dwell() const {
        const auto layout = dwell_layout();
        return layout.groups == 1 ? layout.slots : 1;
    }
    constexpr std::size_t group_offset(std::size_t group, std::uint64_t ordinal) const {
        return dwell_layout().offset(group, ordinal);
    }
    constexpr std::size_t dwell_phase(std::uint64_t ordinal) const {
        const auto layout = dwell_layout();
        return layout.slot_start(layout.phase(ordinal));
    }
    constexpr std::size_t tone_offset(std::size_t slot, std::uint64_t ordinal = 0) const {
        const auto layout = dwell_layout();
        if (!layout.tones) return slot * tone_samples();
        const auto group = slot / layout.tones;
        const bool leading = (layout.phase(ordinal) + group) % layout.slots == 0;
        return layout.offset(group, ordinal) + (leading ? flat_offset() : 0) +
            slot % layout.tones * tone_samples();
    }
    struct GroupEnvelope {
        std::size_t begin, end; // Half-open word-relative IQ interval.
        bool ramp_up, ramp_down;
    };
    // Only the outer edges of an RF dwell have space outside the tones.
    constexpr GroupEnvelope group_envelope(std::size_t group, std::uint64_t ordinal) const {
        const auto layout = dwell_layout();
        const auto slot = (layout.phase(ordinal) + group) % layout.slots;
        const auto first = group * layout.tones;
        const auto count = std::min(layout.tones, tone_count() - first);
        const auto start = tone_offset(first, ordinal);
        return {start - (slot == 0 ? ramp_samples() : 0),
                start + count * tone_samples() + (slot + 1 == layout.slots ? ramp_samples() : 0),
                slot == 0, slot + 1 == layout.slots};
    }
    // An isolated train edge inside a physical dwell tapers within the
    // scheduled samples. Adjacent DATA needs no transition at all.
    constexpr DataNeighbors train_fades(std::uint64_t ordinal, DataNeighbors adjacent) const {
        const auto layout = dwell_layout();
        const auto first = layout.phase(ordinal);
        return {!adjacent.previous && first != 0, !adjacent.next && (first + layout.groups) % layout.slots != 0};
    }
    // The nominal first word can differ from both the shortest and the
    // longest. A specific word's extent always comes from its address.
    constexpr std::size_t block_samples() const { return word_samples(0); }
    constexpr std::size_t min_word_samples() const { return dwell_layout().shortest(); }
    constexpr std::size_t max_word_samples() const {
        return dwell_layout().longest();
    }
    constexpr std::size_t word_samples(std::uint64_t ordinal) const {
        const auto layout = dwell_layout();
        return layout.offset(layout.groups, ordinal);
    }
    std::uint64_t word_offset(std::uint64_t first_ordinal, std::uint64_t words) const;
    std::uint64_t word_index(std::uint64_t first_ordinal, std::uint64_t sample) const;
    constexpr double mean_word_seconds() const {
        const auto layout = dwell_layout();
        return layout.slots > 1 ? (fhss.dwell_ms / 1000.) * layout.groups / layout.slots :
            double(block_samples()) / iq_rate_hz();
    }
    constexpr double data_energy_samples() const {
        return fhss.enabled() ? double(tone_count()) * tone_samples() : double(block_samples());
    }
    // Mean per queued word, including just the physical RF ramps.
    // Long rolling holds use their separate gain model.
    double mean_tx_active_samples() const;
    double mean_tx_energy_samples() const;
    float fhss_gain(std::size_t word_sample, unsigned rate = 0) const;
    // Long, non-hopped words can exceed a platform's IQ or PCM index range.
    constexpr bool long_waveform_samples_fit() const {
        const auto iq_per_visit = std::uint64_t(symbols) * cell_samples * cells_per_tone;
        return copies && iq_per_visit <= std::numeric_limits<std::size_t>::max() / copies &&
            audio_samples_fit(static_cast<std::size_t>(iq_per_visit * copies));
    }
    constexpr std::chrono::nanoseconds utc_slot() const {
        return std::chrono::nanoseconds(std::int64_t(block_samples()) * iq_sample_period_ns());
    }
    constexpr bool long_tone_energy() const {
        return (wide_offset_pool() ? cells_per_tone >= wide_offset_long_tone_holds.front() : cells_per_tone > 64) ||
            (cells_per_tone == wide_eme_coarse_hold && eme_rolling_waveform());
    }
    // Sub9 has 390.625 ms between IQ samples. All SSB grids, including
    // rolling holds, can resolve the adaptive millisecond joins.
    constexpr bool smooth_tones() const { return !sub9(); }
    constexpr unsigned long_checkpoint_factor() const {
        // Dedicated EME waveforms retain each rolling checkpoint.
        if (eme_rolling_waveform()) return 1;
        // Direct wide capture keeps two timing looks per held tone.
        if (wide_capture_rolling_waveform())
            return cells_per_tone / (2 * long_tone_checkpoint_cells);
        if (wide_offset_pool()) return wide_offset_checkpoint_factor(rolling_hold_cells());
        return long_tone_checkpoint_factor(copies * cells_per_tone, iq_rate());
    }
    constexpr unsigned rolling_checkpoint_cells() const {
        return cells_per_tone == wide_eme_coarse_hold && eme_rolling_waveform() ?
            wide_eme_coarse_checkpoint_cells : long_tone_checkpoint_cells;
    }
    constexpr unsigned acquisition_step_samples() const {
        if (sub9()) return 8;
        if (coded_mfsk)
            return mfsk_looks < 10 ? mfsk_projection_step() : mfsk_base_look_samples() * (mfsk_looks / 10);
        return long_tone_energy() ? rolling_checkpoint_cells() * long_checkpoint_factor() * cell_samples : cell_samples / 8;
    }
    constexpr unsigned short_ssb_confirmation_starts() const {
        if (!short_ssb_rolling_waveform() || address_mode != AddressMode::utc) return 0;
        // Compare both sides of the UTC clock allowance plus room for
        // partial-word matches that precede the true onset by several tones.
        // The first checkpoint is included.
        const auto step = std::int64_t(acquisition_step_samples()) * iq_sample_period_ns();
        const auto clock = std::chrono::nanoseconds(2 * utc_search_radius).count();
        const auto span = clock + 3 * std::int64_t(tone_samples()) * iq_sample_period_ns();
        return 1 + unsigned((span + step - 1) / step);
    }
    constexpr std::size_t short_ssb_confirmation_history() const {
        const auto starts = short_ssb_confirmation_starts();
        return starts ? starts * acquisition_step_samples() + block_samples() / 2 : 0;
    }
    constexpr bool utc_uniform_calendar() const {
        return waveform != Waveform::standard || long_tone_energy() || packed();
    }
    constexpr bool utc_exact_calendar() const { return packed() || utc_opening_period() != utc_data_start_period; }
    // Packed UTC openings have unequal intervals. This is the longest
    // interval for sizing. Use the profile overloads below for UTC dates.
    constexpr std::chrono::nanoseconds utc_opening_period() const { return utc_calendar().period; }
    constexpr std::chrono::nanoseconds utc_key_slot() const { return utc_calendar().slot; }
    constexpr unsigned utc_candidate_limit() const {
        // Compare every start within one tone before committing. Charge
        // the wider address menu only for holds that actually need it.
        if (coded_mfsk && mfsk_looks > mfsk_regular_looks) {
            const auto span = std::chrono::nanoseconds(iq_sample_period_ns() *
                (tone_samples() + acquisition_step_samples())) + 2 * utc_search_radius;
            return std::max(max_utc_candidates, 1u + unsigned(span / utc_key_slot()));
        }
        return long_checkpoint_factor() == max_long_checkpoint_factor ?
            max_long_utc_candidates : max_utc_candidates;
    }
    constexpr std::uint64_t address_step() const {
        if (address_mode != AddressMode::utc || !utc_uniform_calendar()) return 1;
        if (packed()) return dwell_layout().stride;
        const auto [period, slot] = utc_calendar();
        return period == utc_data_start_period ? 1 : utc_slot() / slot;
    }
    void validate() const;

private:
    struct UtcCalendar {
        std::chrono::nanoseconds period, slot;
    };

    constexpr UtcCalendar utc_calendar() const {
        constexpr auto one_second = std::chrono::seconds(1);
        const auto word_duration = utc_slot();
        if (packed()) {
            const auto layout = dwell_layout();
            const auto step = pcm_grid_step(), units = layout.shortest() / step;
            const auto minimum = units / layout.stride * step;
            const auto maximum = (units + layout.stride - 1) / layout.stride * step +
                layout.longest() - layout.shortest();
            const auto tick = std::chrono::nanoseconds(iq_sample_period_ns());
            return {maximum * tick, minimum * tick};
        }
        if (!utc_uniform_calendar()) return {utc_data_start_period, word_duration};
        if (mfsk_sparse_utc) return {sparse_opening_period, sparse_opening_period};
        const auto minimum_slot = word_duration >= utc_data_start_period ? utc_data_start_period :
            word_duration >= one_second ? one_second : std::chrono::milliseconds(500);
        // Prefer the common 2.048 s grid when it preserves the cold-search
        // address density. The compatible alternatives are ordered by period.
        constexpr std::array<std::chrono::nanoseconds, 4> periods{max_automatic_utc_opening_period,
            std::chrono::milliseconds(1536), std::chrono::milliseconds(2560), std::chrono::milliseconds(3072)};
        for (const auto period_ns : periods) {
            const auto slot = std::chrono::nanoseconds(std::gcd(word_duration.count(), period_ns.count()));
            if (slot >= minimum_slot) return {period_ns, slot};
        }
        return {utc_data_start_period, minimum_slot};
    }
};

// Profile-aware conversions include the IQ/PCM rounding gap at each dwell boundary.
UtcTime utc_data_start_at_or_after(UtcTime, const Profile&);
UtcTime utc_opening_time(std::uint64_t opening, const Profile&);
std::uint64_t utc_opening_address(UtcTime exact_start, const Profile&);

// Address of a word on the physical DATA cadence from an exact legal opening.
std::uint64_t utc_transmit_word_address(const Profile&, UtcTime physical_opening, std::size_t word);
UtcAddressRange utc_packed_addresses(const Profile&, UtcTime first, UtcTime last, UtcArrivalWindow);

struct Tone {
    std::array<std::uint16_t, words> position{};
    std::uint8_t phase_quarters{};
    std::uint8_t symbol{};
    std::uint16_t fhss_channel{}; // Shift index at this tone's onset.
    // Compact FHSS only. IQ samples from the first flat tone on this
    // uninterrupted RF setting to the first flat tone in this group.
    std::uint32_t phase_group_offset{};
};

inline DataTone selected_tone(const Tone& tone, std::uint16_t masked_word) {
    return {tone.position[masked_word], tone.phase_quarters};
}

struct Schedule {
    std::vector<Tone> tones;
    std::vector<std::int8_t> hop_shift_bins;
    std::uint16_t word_mask{};
    std::uint64_t ordinal{};
    std::optional<std::uint64_t> utc_opening;
};

namespace detail {
struct MfskCode {
    struct Placement {
        std::array<std::uint8_t, 64> position{};
        std::uint8_t symbol{};
        std::uint8_t phase_quarters{};
        std::uint16_t fhss_channel{};
        std::size_t offset{};
    };
    std::array<std::array<std::uint8_t, words>, symbols> labels{};
    std::vector<Placement> tones;
    unsigned layout_width = 1, layout_lane = 0;
};
}

// Chunkable real-audio rendering for long held-tone profiles.
class AudioWaveform {
public:
    // The optional origin advances the audio-center carrier on the PCM
    // timeline. Tone phase remains local to each keyed tone.
    AudioWaveform(const Profile&, const Schedule&, std::uint16_t payload, float amplitude = 1,
                  std::uint64_t carrier_start_frame = 0, DataNeighbors adjacent = {});
    std::size_t size_samples() const noexcept { return sample_count_; }
    std::span<const DataTone> tones() const noexcept { return tones_; }
    // Optional additive carrier phase in radians, indexed from output[0].
    // Only ordinary, unguarded coded MFSK supports this correction. The
    // span must cover all samples actually rendered and contain finite values.
    std::size_t render(std::span<float> output, std::size_t first_frame,
                       std::span<const double> carrier_phase_rad = {}) const;

private:
    Profile profile_;
    std::uint64_t ordinal_{};
    std::uint64_t carrier_start_frame_{};
    DataNeighbors adjacent_;
    std::vector<DataTone> tones_;
    std::size_t sample_count_{};
    float amplitude_{};
};

Schedule make_schedule(const Profile&, const Crypto&, std::uint64_t ordinal);
Schedule make_utc_opening_schedule(const Profile&, const Crypto&, std::uint64_t opening);
detail::MfskCode make_mfsk_code(const Profile&, const Crypto&, std::uint64_t ordinal,
                              std::uint16_t& word_mask, bool phases = false);
// A bounded slice of the illustrated word-relative RF schedule. Random access
// avoids retaining millions of hops for a multi-day rolling word.
std::vector<double> fhss_shifts(const Profile&, const Crypto&, std::uint64_t ordinal,
                               std::optional<std::uint64_t> opening, std::size_t first, std::size_t count);
void modulate_into(const Profile&, const Schedule&, std::uint16_t payload, std::span<Sample>,
                   float amplitude = 1, DataNeighbors adjacent = {});
std::vector<Sample> modulate(const Profile&, const Schedule&, std::uint16_t payload,
                             float amplitude = 1, DataNeighbors adjacent = {});
std::vector<float> modulate_audio(const Profile&, const Schedule&, std::uint16_t payload, float amplitude = 1,
                                  std::uint64_t carrier_start_frame = 0, DataNeighbors adjacent = {});

namespace detail {
// Integer-grid oscillator shared by long IQ rendering and simulation.
const std::array<std::complex<double>, cell_samples>& iq_grid_phases();
// Repeatable cell for a validated schedule, payload and tone slot.
void long_tone_cell(const Schedule&, std::uint16_t payload, std::size_t slot,
                    std::span<Sample, cell_samples>, float amplitude = 1.f);
}

} // namespace datapump::matrix
