#include "datapump/matrix/modem.hpp"

#include "datapump/crypto.hpp"
#include "tone_transition.hpp"

#include <openssl/evp.h>

#include <algorithm>
#include <array>
#include <bit>
#include <bitset>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace datapump::matrix {
namespace {

constexpr std::string_view address_version = "datapump/matrix-fsk/address/v1";
constexpr std::string_view profile_address_version = "datapump/matrix-fsk/address/profile/v2";
constexpr std::string_view utc_address_version = "datapump/matrix-fsk/address/utc/word/v4";
constexpr std::string_view utc_opening_version = "datapump/matrix-fsk/address/utc/opening/v5";
constexpr std::string_view utc_bucket_version = "datapump/matrix-fsk/address/utc/grid/v6";
constexpr std::string_view utc_uniform_version = "datapump/matrix-fsk/address/utc/grid/v7";
constexpr std::string_view channel_version = "/channel/v1";
constexpr std::string_view satellite_channel_version = "/satellite-channel/v1";

// Protocol spellings. A catalog rename, alternate transponder, or new
// orbit must not silently give the spacecraft a different channel.
struct SatelliteNames {
    int norad;
    std::string_view console, scheduled;
};
constexpr SatelliteNames satellite_names[]{
    {44909, "RS-44/console",    "RS-44/scheduled"},
    {43803, "JO-97/console",    "JO-97/scheduled"},
    {43700, "QO-100/console",   "QO-100/scheduled"},
    { 7530, "AO-7/console",     "AO-7/scheduled"}, // A and B
    {39444, "AO-73/console",    "AO-73/scheduled"},
    {24278, "FO-29/console",    "FO-29/scheduled"},
    {44881, "TO-108/console",   "TO-108/scheduled"},
    {62391, "LASARsat/console", "LASARsat/scheduled"},
    {27607, "SO-50/console",    "SO-50/scheduled"},
    {25544, "ISS/console",      "ISS/scheduled"},
    {101101,"SO-131/console",   "SO-131/scheduled"}, // UNNE-1B
    {59112, "SONATE-2/console", "SONATE-2/scheduled"}, // Receive only
};

const SatelliteNames& satellite_identity(int norad) {
    for (const auto& names : satellite_names)
        if (names.norad == norad) return names;
    throw std::invalid_argument("Unknown Matrix satellite channel");
}
constexpr std::string_view whitening_domain = "datapump/matrix-fsk/payload-whitening/v1";
constexpr std::string_view order_domain = "datapump/matrix-fsk/symbol-order/v1";
constexpr std::string_view matrix_domain = "datapump/matrix-fsk/matrices/v1";
constexpr std::string_view mask_domain = "datapump/matrix-fsk/symbol-masks/v1";
constexpr std::string_view placement_domain = "datapump/matrix-fsk/placement/v1";
constexpr std::string_view phase_domain = "datapump/matrix-fsk/phase/v1";
constexpr std::string_view hop_domain = "datapump/matrix-fsk/hop-shift/v1";
constexpr std::string_view rf_hop_domain = "datapump/matrix-fsk/rf-hop/v1";
constexpr std::string_view long_list_domain = "datapump/matrix-fsk/rf-hop/list-sha512/v1";
constexpr std::size_t original_hop_limit = 200;
constexpr std::string_view narrow_profile_suffix = "/hf128-experimental-v1";
constexpr double tau = 2.0 * std::numbers::pi_v<double>;
constexpr auto max_utc_time = std::chrono::nanoseconds::max().count();

auto utc_interval_nanoseconds(std::chrono::nanoseconds interval) {
    if (interval.count() <= 0) throw std::invalid_argument("Matrix UTC interval must be positive.");
    return interval.count();
}

struct UtcCaptureRange {
    std::chrono::nanoseconds::rep earliest, latest;
};

UtcCaptureRange utc_capture_range(UtcTime first, UtcTime last, UtcArrivalWindow arrival) {
    const auto first_capture = first.time_since_epoch().count();
    const auto last_capture = last.time_since_epoch().count();
    if (first_capture < 0 || last_capture < first_capture)
        throw std::invalid_argument("Matrix UTC capture interval is invalid.");
    // Invert capture = scheduled + arrival, saturating at the UTC epoch
    // and the last representable date. Never grow the existing menu budget.
    constexpr auto span = std::chrono::nanoseconds(2 * utc_search_radius).count();
    const auto low = arrival.earliest.count(), high = arrival.latest.count();
    if (high < low || low < -span || (low <= max_utc_time - span && high > low + span))
        throw std::invalid_argument("Invalid Matrix UTC arrival window.");
    if (last_capture < low || (high < 0 && first_capture > max_utc_time + high)) return {1, 0};
    return {first_capture < high ? 0 : first_capture - high,
            low < 0 && last_capture > max_utc_time + low ? max_utc_time : last_capture - low};
}

UtcAddressRange utc_candidate_points(UtcTime first_capture_start, UtcTime last_capture_start,
                                     std::chrono::nanoseconds slot, unsigned limit, UtcArrivalWindow arrival) {
    const auto step = utc_interval_nanoseconds(slot);
    const auto [earliest, latest] = utc_capture_range(first_capture_start, last_capture_start, arrival);
    if (earliest > latest) return {};
    const auto first = static_cast<std::uint64_t>(earliest / step + (earliest % step != 0));
    const auto last = static_cast<std::uint64_t>(latest / step);
    if (first > last) return {};
    if (last - first >= limit)
        throw std::invalid_argument("Matrix UTC capture interval exceeds the supported point menu.");
    return {first, static_cast<unsigned>(last - first + 1)};
}

void append_u32(std::vector<std::uint8_t>& bytes, std::uint32_t value) {
    for (int i = 3; i >= 0; --i) bytes.push_back(static_cast<std::uint8_t>(value >> (i * 8)));
}

void append_u64(std::vector<std::uint8_t>& bytes, std::uint64_t value) {
    for (int i = 7; i >= 0; --i) bytes.push_back(static_cast<std::uint8_t>(value >> (i * 8)));
}

std::string_view schedule_version(const Profile& profile, std::optional<std::uint64_t> opening) {
    if (profile.packed())
        return profile.address_mode == AddressMode::utc ? "datapump/matrix-fsk/address/utc/packed/v2" :
                                                        "datapump/matrix-fsk/address/packed/v2";
    if (profile.address_mode != AddressMode::utc)
        return profile.utc_uniform_calendar() ? profile_address_version : address_version;
    if (profile.utc_uniform_calendar()) return profile.utc_exact_calendar() ? utc_uniform_version : utc_bucket_version;
    return opening ? utc_opening_version : utc_address_version;
}

struct ScheduleContext {
    const Profile& profile;
    const Schedule& schedule;
    std::string_view version;
    ChannelAddress channel;
};

std::vector<std::uint8_t> address_context(const ScheduleContext& source, std::string_view domain,
                                         std::uint32_t item = 0) {
    const auto& [profile, schedule, version, channel] = source;
    const bool utc = profile.address_mode == AddressMode::utc;
    const bool compact = profile.utc_uniform_calendar();
    const auto pool_domain = profile.position_pool == PositionPool::hf_guarded_128
        ? narrow_profile_suffix : std::string_view{};
    std::vector<std::uint8_t> context;
    const auto preset = channel.fec_channel.preset();
    const auto name = channel.fec_channel.text();
    const auto suffix = channel.satellite_channel ? satellite_channel_version : channel_version;
    context.reserve(version.size() + suffix.size() + domain.size() + pool_domain.size() + 35 +
                    (channel.satellite_channel ? channel.satellite_channel->text().size() : 0) +
                    (preset ? 0 : name.size()) +
                    (utc || compact ? 11 : 0) + (schedule.utc_opening ? 8 : 0));
    context.insert(context.end(), version.begin(), version.end());
    context.insert(context.end(), suffix.begin(), suffix.end());
    context.push_back(0);
    context.insert(context.end(), domain.begin(), domain.end());
    if (!pool_domain.empty()) context.insert(context.end(), pool_domain.begin(), pool_domain.end());
    context.push_back(0);
    append_u64(context, profile.epoch);
    append_u64(context, schedule.ordinal);
    if (channel.satellite_channel) {
        const auto label = channel.satellite_channel->text();
        context.push_back(static_cast<std::uint8_t>(label.size()));
        context.insert(context.end(), label.begin(), label.end());
    } else {
        append_u32(context, channel.interval_millihz);
        append_u64(context, static_cast<std::uint64_t>(channel.center_millihz));
    }
    // Preserve the original preset byte. The high bit separates names from
    // presets and the length keeps the following item index unambiguous.
    if (preset) {
        context.push_back(*preset);
    } else {
        context.push_back(static_cast<std::uint8_t>(0x80u | name.size()));
        context.insert(context.end(), name.begin(), name.end());
    }
    append_u32(context, item);
    if (utc || compact) {
        append_u32(context, profile.copies);
        append_u32(context, profile.cells_per_tone);
        context.push_back(profile.hopping ? 1 : 0);
        context.push_back(static_cast<std::uint8_t>(profile.position_pool));
        context.push_back(static_cast<std::uint8_t>(profile.waveform));
    }
    if (schedule.utc_opening) append_u64(context, *schedule.utc_opening);
    if (profile.fhss.enabled()) {
        context.push_back(static_cast<std::uint8_t>(profile.fhss.mode));
        append_u32(context, profile.fhss.dwell_ms);
    }
    if (profile.coded_mfsk) {
        // Distinct public placement domain. No extra bits on the air.
        // A different UTC address quantum needs a distinct domain even
        // when another schedule happens to use identical tones and copies.
        context.push_back(profile.fm_compact && profile.mfsk_sparse_utc ? (profile.fm_half_khz() ? 0xc7 : 0xc6) :
                          profile.so131_narrow ? (profile.mfsk_sparse_utc ? 0xc8 : 0xc5) :
                          profile.mfsk_sparse_utc ? 0xc4 :
                          profile.fm_half_khz() ? 0xc3 : profile.fm_compact ? 0xc2 : 0xc1);
        if (profile.mfsk_looks != 10) append_u32(context, profile.mfsk_looks);
    }
    return context;
}

// Counter-mode bytes are addressed independently for each purpose and public
// coordinate. Refill at exact byte offsets so no schedule domain shares a key.
class RandomStream {
public:
    RandomStream(const Crypto& parent, const ScheduleContext& source, std::string_view domain, std::uint32_t item = 0)
        : key_(parent.confidentiality_child(address_context(source, domain, item))),
          epoch_(source.profile.epoch) {}
    RandomStream(const Crypto& hop_key, std::uint64_t cycle)
        : key_(hop_key), epoch_(cycle), purpose_(StreamPurpose::Fhss) {}

    std::uint8_t byte() {
        if (buffer_.empty() || cursor_ == buffer_.size()) refill();
        return buffer_[cursor_++];
    }

    std::uint32_t u32() {
        std::uint32_t value = 0;
        for (int i = 0; i < 4; ++i) value = (value << 8) | byte();
        return value;
    }

    std::uint32_t uniform(std::uint32_t bound) {
        const auto threshold = static_cast<std::uint32_t>(-bound) % bound;
        while (true) {
            const auto value = u32();
            if (value >= threshold) return value % bound;
        }
    }

private:
    void refill() {
        buffer_ = key_.stream(purpose_, epoch_, offset_, purpose_ == StreamPurpose::Fhss ? 800 : 4096);
        if (offset_ > std::numeric_limits<std::uint64_t>::max() - buffer_.size()) {
            throw std::overflow_error("Matrix schedule stream offset overflow");
        }
        offset_ += buffer_.size();
        cursor_ = 0;
    }

    Crypto key_;
    std::uint64_t epoch_{};
    StreamPurpose purpose_ = StreamPurpose::Data;
    std::uint64_t offset_{};
    Bytes buffer_;
    std::size_t cursor_ = 0;
};

std::uint16_t payload_mask(const Crypto& key, const ScheduleContext& source) {
    const auto whitening_key = key.confidentiality_child(address_context(source, whitening_domain));
    const auto mask = whitening_key.confidentiality_stream(source.profile.epoch, 0, 2);
    return static_cast<std::uint16_t>((mask[0] | (std::uint16_t(mask[1]) << 8)) & 0x03ffU);
}

void shuffle(std::span<int> values, RandomStream& random) {
    for (std::size_t remaining = values.size(); remaining > 1; --remaining) {
        const auto selected = random.uniform(static_cast<std::uint32_t>(remaining));
        std::swap(values[remaining - 1], values[selected]);
    }
}

// Packed DATA indexes one public sequence by physical dwell. Other
// profiles start a new independently addressed sequence at each word.
// Bind the ordered list once, without treating individual hops as changes
// to the nominal FDMA channel. The IF placement also follows the hop key.
Crypto rf_hop_key(const Crypto& key, const ScheduleContext& source) {
    Schedule origin{};
    if (source.profile.packed()) origin.ordinal = source.schedule.ordinal % source.profile.address_step();
    const auto& shifts = source.profile.fhss.shifts_hz;
    const bool long_list = shifts.size() > original_hop_limit;
    auto context = address_context({source.profile, source.profile.packed() ? origin : source.schedule,
                                    source.version, source.channel}, long_list ? long_list_domain : rf_hop_domain);
    const auto prefix = context.size();
    context.reserve(prefix + shifts.size() * sizeof(double));
    for (double shift : shifts)
        append_u64(context, std::bit_cast<std::uint64_t>(shift == 0. ? 0. : shift));
    // Bind longer lists in a separate domain with bounded HKDF info.
    // Preserve every previously supported list and named schedule verbatim.
    if (long_list) {
        std::array<std::uint8_t, 64> digest;
        if (EVP_Digest(context.data() + prefix, context.size() - prefix, digest.data(), nullptr,
                       EVP_sha512(), nullptr) != 1)
            throw std::runtime_error("Matrix FHSS list digest failed.");
        context.resize(prefix);
        context.insert(context.end(), digest.begin(), digest.end());
    }
    return key.confidentiality_child(context);
}

class HopOrder {
public:
    HopOrder(const Crypto& key, const ScheduleContext& source)
        : key(rf_hop_key(key, source)), order(source.profile.fhss.shifts_hz.size()),
          first(0) {
        const auto layout = source.profile.dwell_layout();
        if (layout.slots == 1) return;
        const auto ordinal = source.schedule.ordinal / layout.stride;
        const auto tail = (ordinal % layout.slots) * layout.groups / layout.slots;
        if (ordinal / layout.slots > (std::numeric_limits<std::uint64_t>::max() - tail) / layout.groups)
            throw std::overflow_error("Matrix FHSS dwell ordinal overflow.");
        first = ordinal / layout.slots * layout.groups + tail;
    }

    std::uint16_t channel(std::size_t hop) {
        if (hop > std::numeric_limits<std::uint64_t>::max() - first)
            throw std::overflow_error("Matrix FHSS hop overflow.");
        const auto index = first + hop;
        const auto cycle = index / order.size();
        if (cycle != loaded) {
            RandomStream random(key, cycle);
            std::iota(order.begin(), order.end(), 0);
            shuffle(order, random);
            loaded = cycle;
        }
        return static_cast<std::uint16_t>(order[index % order.size()]);
    }
    const Crypto key;
private:
    std::vector<int> order;
    std::uint64_t first, loaded = std::numeric_limits<std::uint64_t>::max();
};

bool add_independent_row(std::array<std::uint16_t, 10>& basis, std::uint16_t row) {
    for (int bit = 9; bit >= 0; --bit) {
        const auto mask = static_cast<std::uint16_t>(1U << bit);
        if ((row & mask) == 0) continue;
        if (basis[bit] != 0) {
            row ^= basis[bit];
        } else {
            basis[bit] = row;
            return true;
        }
    }
    return false;
}

void validate_message(const Profile& profile, const Schedule& schedule, std::uint16_t payload) {
    if (payload >= words) throw std::invalid_argument("Matrix payload must fit the configured 10-bit word");
    if (schedule.tones.size() != profile.tone_count()) throw std::invalid_argument("Matrix schedule does not match its profile");
    if (schedule.word_mask >= words) throw std::invalid_argument("Matrix schedule has an invalid word mask");
    if (schedule.utc_opening && (profile.address_mode != AddressMode::utc || profile.utc_uniform_calendar() ||
        utc_address_for(utc_opening_time(*schedule.utc_opening), profile.utc_slot()) != schedule.ordinal))
        throw std::invalid_argument("Matrix opening schedule does not match its UTC word address");
    for (const auto& tone : schedule.tones) {
        if (tone.phase_quarters >= 4) throw std::invalid_argument("Matrix schedule has an invalid keyed phase");
        if (tone.symbol >= symbols) throw std::invalid_argument("Matrix schedule has an invalid symbol");
        if (std::ranges::any_of(tone.position, [&](std::uint16_t position) {
                return !profile.contains_position(position);
            })) {
            throw std::invalid_argument("Matrix schedule contains a tone outside its configured grid");
        }
    }
    const auto expected_hops = profile.hopping ? profile.tone_count() / 2 : 0;
    if (schedule.hop_shift_bins.size() != expected_hops) {
        throw std::invalid_argument("Matrix schedule does not match its configured hopping profile");
    }
    if (std::ranges::any_of(schedule.hop_shift_bins, [](std::int8_t shift) { return shift < -6 || shift > 6; })) {
        throw std::invalid_argument("Matrix schedule contains a hop shift outside its configured range");
    }
}

void render_iq_tone(std::span<Sample> destination, int bin, std::uint8_t phase_quarters, float amplitude) {
    // The oscillator returns to its keyed phase after every integral
    // placement. Avoid accumulated recurrence error at the joins.
    const auto& phases = detail::iq_grid_phases();
    unsigned phase = phase_quarters * (cell_samples / 4u);
    for (auto& value : destination) {
        value = Sample(phases[phase & (cell_samples - 1u)]) * amplitude;
        phase += unsigned(bin);
    }
}

void render_iq_ramp(std::span<Sample> destination, int bin, std::uint8_t phase_quarters,
                    float amplitude, bool before) {
    // Each scored tone spans an integral number of cycles. The prefix
    // counts back from its onset, and the suffix starts on the same phase.
    const auto& phases = detail::iq_grid_phases();
    auto phase = phase_quarters * (cell_samples / 4u);
    if (before) phase -= unsigned(bin) * unsigned(destination.size());
    for (std::size_t sample = 0; sample < destination.size(); ++sample) {
        const double fraction = static_cast<double>(sample) / (destination.size() - 1);
        const float up = static_cast<float>(0.5 - 0.5 * std::cos(std::numbers::pi_v<double> * fraction));
        const float gain = amplitude * (before ? up : 1.f - up);
        destination[sample] = Sample(phases[phase & (cell_samples - 1u)]) * gain;
        phase += unsigned(bin);
    }
}

// The edge of a finite train may fall between two tone opportunities.
// Keep its taper in the active word, including on a random-access PCM seek.
template<class Value>
void apply_train_fades(std::span<Value> samples, std::size_t first, std::size_t total,
                       std::size_t ramp, DataNeighbors fades) {
    const auto apply = [&](std::size_t base, bool rising) {
        const auto end = std::min(first + samples.size(), base + ramp);
        for (auto i = std::max(first, base); i < end; ++i) {
            const auto from_edge = rising ? i - base : base + ramp - 1 - i;
            samples[i - first] *= static_cast<float>(.5 - .5 * std::cos(
                std::numbers::pi * double(from_edge) / double(ramp - 1)));
        }
    };
    if (fades.previous) apply(0, true);
    if (fades.next) apply(total - ramp, false);
}

struct AudioFrequencies {
    std::int64_t center, bin, units_per_hz;
};

// Absolute word coordinates keep a seek into either half of a glide exact.
template<class Select, class Rotate>
void shape_tone(const Profile& profile, DataNeighbors adjacent, std::size_t index,
                std::size_t onset, std::size_t duration, bool ramp_up, bool ramp_down,
                unsigned rate, std::size_t first, std::size_t end, Select select, Rotate rotate) {
    if (!profile.smooth_tones()) return;
    const auto current = select(index);
    const auto half = [&](DataTone old_tone, DataTone new_tone, bool after) {
        if (!profile.contains_position(old_tone.position) || !profile.contains_position(new_tone.position)) return;
        const int delta = int(new_tone.position) - int(old_tone.position);
        const int quarters = int(new_tone.phase_quarters) - int(old_tone.phase_quarters);
        if (!delta && !quarters) return;
        const auto boundary = after ? onset : onset + duration;
        const detail::ToneGlide glide(profile, old_tone.position, new_tone.position, quarters, rate);
        const auto support = static_cast<std::size_t>(std::ceil(glide.width / 2.));
        const auto begin = std::max(first, after ? boundary : boundary - support);
        const auto stop = std::min(end, after ? boundary + support : boundary);
        for (auto i = begin; i < stop; ++i) {
            const auto d = static_cast<unsigned>(after ? i - boundary : boundary - i);
            rotate(i, detail::glide_phase(delta, glide, after, d, profile.bin_spacing_hz(), rate));
        }
    };
    if (!ramp_up && (index || adjacent.previous))
        half(index ? select(index - 1) : adjacent.previous_tone, current, true);
    if (!ramp_down && (index + 1 < profile.tone_count() || adjacent.next))
        half(current, index + 1 < profile.tone_count() ? select(index + 1) : adjacent.next_tone, false);
}

template<class Value>
void fade_unguarded(const Profile& profile, std::span<Value> samples, std::size_t first,
                    std::size_t length, unsigned rate, DataNeighbors adjacent) {
    if (profile.smooth_tones() && !profile.long_tone_energy())
        apply_train_fades(samples, first, length, detail::train_edge_samples(profile, rate),
                          {!adjacent.previous, !adjacent.next});
}

std::int64_t audio_phase_numerator(std::int64_t frequency, std::int64_t frame, std::int64_t units_per_hz) {
    if (units_per_hz == 8) return frequency * frame;
    // Discard whole revolutions before multiplying. With a nanohertz grid
    // this stays exact at the frame offsets of multi-day transmissions.
    const auto seconds = (frame / audio_rate) % units_per_hz;
    const auto subsecond = frame % audio_rate;
    const auto second_phase = (frequency % units_per_hz) * seconds % units_per_hz;
    return second_phase * audio_rate + frequency * subsecond;
}

double audio_phase(const AudioFrequencies& frequencies, int bin, std::uint8_t phase_quarters,
                   std::int64_t sample_coordinate, std::int64_t tone_start_coordinate,
                   std::uint64_t carrier_start_frame) {
    const auto phase_modulus = frequencies.units_per_hz * audio_rate;
    // Reduce the origin before adding it to the local coordinate. In
    // particular, a long noise stream may exceed the signed frame range.
    const auto center_frame = (static_cast<std::uint64_t>(sample_coordinate) % phase_modulus +
                               carrier_start_frame % phase_modulus) % phase_modulus;
    const auto center = audio_phase_numerator(frequencies.center, static_cast<std::int64_t>(center_frame),
                                              frequencies.units_per_hz) % phase_modulus;
    const auto tone = audio_phase_numerator(bin * frequencies.bin, sample_coordinate - tone_start_coordinate,
                                            frequencies.units_per_hz) % phase_modulus;
    const auto numerator = center + tone;
    const auto remainder = numerator % phase_modulus;
    return tau * static_cast<double>(remainder) / phase_modulus +
           static_cast<double>(phase_quarters) * (std::numbers::pi_v<double> / 2.0);
}

void render_audio_segment(std::span<float> output, std::size_t request_first,
                          std::size_t segment_first, std::size_t segment_size,
                          const AudioFrequencies& frequencies, int bin,
                          std::uint8_t phase_quarters, float amplitude,
                          std::size_t tone_start, bool ramp_up, bool ramp_down,
                          std::uint64_t carrier_start_frame,
                          std::span<const double> carrier_phase_rad = {}) {
    const auto overlap_first = std::max(request_first, segment_first);
    const auto request_end = request_first + output.size();
    const auto segment_end = segment_first + segment_size;
    const auto overlap_end = std::min(request_end, segment_end);
    if (overlap_first >= overlap_end) return;

    const auto local_first = overlap_first - segment_first;
    const auto overlap_count = overlap_end - overlap_first;
    const double frequency = static_cast<double>(frequencies.center + bin * frequencies.bin) / frequencies.units_per_hz;
    const double increment = tau * frequency / audio_rate;
    const double phase = audio_phase(frequencies, bin, phase_quarters,
                                     static_cast<std::int64_t>(overlap_first), static_cast<std::int64_t>(tone_start),
                                     carrier_start_frame);
    double real = std::cos(phase), imag = std::sin(phase);
    const double step_real = std::cos(increment), step_imag = std::sin(increment);
    auto* destination = output.data() + (overlap_first - request_first);
    for (std::size_t sample = 0; sample < overlap_count; ++sample) {
        const auto local_sample = local_first + sample;
        double envelope = 1.0;
        if (ramp_up) {
            const double fraction = static_cast<double>(local_sample) / (segment_size - 1);
            envelope = 0.5 - 0.5 * std::cos(std::numbers::pi_v<double> * fraction);
        } else if (ramp_down) {
            const double fraction = static_cast<double>(local_sample) / (segment_size - 1);
            envelope = 0.5 + 0.5 * std::cos(std::numbers::pi_v<double> * fraction);
        }
        if (carrier_phase_rad.empty()) {
            destination[sample] = amplitude * static_cast<float>(envelope * real);
        } else {
            const double extra = carrier_phase_rad[overlap_first - request_first + sample];
            const double shifted = real * std::cos(extra) - imag * std::sin(extra);
            destination[sample] = amplitude * static_cast<float>(envelope * shifted);
        }
        const double next_real = real * step_real - imag * step_imag;
        imag = real * step_imag + imag * step_real;
        real = next_real;
        if ((local_sample & 255U) == 255U) {
            const double magnitude = std::hypot(real, imag);
            if (magnitude > 0.0) { real /= magnitude; imag /= magnitude; }
        }
    }
}

} // namespace

std::string_view waveform_id(Waveform waveform) {
    switch (waveform) {
    case Waveform::standard: return "6.25";
    case Waveform::fast_31: return "31.25";
    case Waveform::fast_62: return "62.5";
    case Waveform::fast_62_125: return "62.5-125";
    case Waveform::wide_125: return "15.625/125";
    case Waveform::mid_15: return "15.625";
    case Waveform::mid_15_31: return "15.625-31.25";
    case Waveform::mid_15_62: return "15.625-62.5";
    case Waveform::fast_31_62: return "31.25-62.5";
    case Waveform::sub9: return "sub9";
    }
    throw std::invalid_argument("Matrix waveform profile is unsupported");
}

std::string_view waveform_label(Waveform waveform) {
    switch (waveform) {
    case Waveform::standard: return "6.25 Hz rate / 6.25 Hz spacing";
    case Waveform::fast_31: return "31.25 Hz rate / 31.25 Hz spacing";
    case Waveform::fast_62: return "62.5 Hz rate / 62.5 Hz spacing";
    case Waveform::fast_62_125: return "62.5 Hz rate / 125 Hz spacing";
    case Waveform::wide_125: return "15.625 Hz rate / 125 Hz spacing";
    case Waveform::mid_15: return "15.625 Hz rate / 15.625 Hz spacing";
    case Waveform::mid_15_31: return "15.625 Hz rate / 31.25 Hz spacing";
    case Waveform::mid_15_62: return "15.625 Hz rate / 62.5 Hz spacing";
    case Waveform::fast_31_62: return "31.25 Hz rate / 62.5 Hz spacing";
    case Waveform::sub9: return "Sub9 0.25 mHz rate / 5 mHz spacing / 25 mHz bandwidth";
    }
    throw std::invalid_argument("Matrix waveform profile is unsupported");
}

Waveform parse_waveform(std::string_view id) {
    for (auto waveform : supported_waveforms)
        if (id == waveform_id(waveform)) return waveform;
    throw std::invalid_argument("Matrix waveform profile is unsupported");
}

UtcTime utc_data_start_at_or_after(UtcTime time, std::chrono::nanoseconds period) {
    (void)utc_interval_nanoseconds(period);
    if (time < UtcTime{}) throw std::invalid_argument("Matrix UTC time is before the Unix epoch.");
    const auto offset = time.time_since_epoch() % period;
    if (offset == std::chrono::nanoseconds::zero()) return time;
    const auto advance = period - offset;
    if (advance > UtcTime::max() - time)
        throw std::overflow_error("Matrix UTC DATA start exceeds the time range.");
    return time + advance;
}

UtcTime utc_opening_time(std::uint64_t opening, std::chrono::nanoseconds period) {
    return utc_address_time(opening, period);
}

std::uint64_t utc_opening_address(UtcTime exact_start, std::chrono::nanoseconds period) {
    (void)utc_interval_nanoseconds(period);
    if (exact_start < UtcTime{} || exact_start.time_since_epoch() % period != std::chrono::nanoseconds::zero())
        throw std::invalid_argument("Matrix UTC opening must be on its exact time grid at or after the Unix epoch.");
    return static_cast<std::uint64_t>(exact_start.time_since_epoch() / period);
}

std::uint64_t utc_address_for(UtcTime time, std::chrono::nanoseconds slot) {
    const auto count = utc_interval_nanoseconds(slot);
    const auto value = time.time_since_epoch().count();
    if (value < 0) throw std::invalid_argument("Matrix UTC time is before the Unix epoch.");
    return static_cast<std::uint64_t>(value / count);
}

UtcTime utc_address_time(std::uint64_t address, std::chrono::nanoseconds slot) {
    const auto count = utc_interval_nanoseconds(slot);
    if (address > static_cast<std::uint64_t>(max_utc_time / count))
        throw std::overflow_error("Matrix UTC address exceeds the time range.");
    return UtcTime{std::chrono::nanoseconds{static_cast<std::chrono::nanoseconds::rep>(address) * count}};
}

UtcAddressRange utc_candidate_addresses(UtcTime first_capture_start, UtcTime last_capture_start,
                                        std::chrono::nanoseconds word_duration, UtcArrivalWindow arrival) {
    const auto count = utc_interval_nanoseconds(word_duration);
    const auto [earliest, latest] = utc_capture_range(first_capture_start, last_capture_start, arrival);
    if (earliest > latest) return {};
    const auto first = static_cast<std::uint64_t>(earliest / count);
    const auto last = static_cast<std::uint64_t>(latest / count);
    if (last - first >= max_utc_candidates)
        throw std::invalid_argument("Matrix UTC capture interval exceeds the supported address menu.");
    return {first, static_cast<unsigned>(last - first + 1)};
}

UtcAddressRange utc_candidate_word_points(UtcTime first_capture_start, UtcTime last_capture_start,
                                          std::chrono::nanoseconds slot, unsigned candidate_limit, UtcArrivalWindow arrival) {
    if (!candidate_limit || candidate_limit > max_mfsk_utc_candidates)
        throw std::invalid_argument("Matrix UTC word point limit exceeds the supported menu.");
    return utc_candidate_points(first_capture_start, last_capture_start, slot, candidate_limit, arrival);
}

UtcAddressRange utc_candidate_openings(UtcTime first_capture_start, UtcTime last_capture_start, UtcArrivalWindow arrival) {
    return utc_candidate_points(first_capture_start, last_capture_start, utc_data_start_period,
                                max_utc_opening_candidates, arrival);
}

SatelliteChannel SatelliteChannel::console(int norad) {
    return SatelliteChannel(satellite_identity(norad).console);
}

SatelliteChannel SatelliteChannel::scheduled(int norad) {
    return SatelliteChannel(satellite_identity(norad).scheduled);
}

ChannelAddress Profile::channel_address() const {
    const double carrier = nominal_carrier_hz();
    if (!std::isfinite(carrier) || std::abs(carrier) > max_rf_shift_hz + audio_rate ||
        !std::isfinite(rf_shift_hz) || std::abs(rf_shift_hz) > max_rf_shift_hz)
        throw std::invalid_argument("Invalid Matrix nominal frequency");
    if (satellite_channel) return {0, 0, fec_channel, satellite_channel};

    // Count the full nominal tone slots, not just the distance between
    // outer centers. Neither capture guards nor individual hops enter here.
    const double bandwidth = double(position_count()) * tone_spacing_hz();
    const auto interval = std::llround(std::min(25., .4 * bandwidth) * 1000.);
    if (interval <= 0) throw std::invalid_argument("Invalid Matrix channel spacing");
    // Compare against the midpoint in Hz. Scaling a decimal tie (e.g.
    // 8125.005 Hz) before rounding can put it on the wrong side. All
    // integer products below are exact even at the 300 GHz dial limit.
    const double magnitude = std::abs(carrier);
    auto index = static_cast<std::int64_t>(magnitude * 1000. / double(interval));
    const double midpoint = double((2 * index + 1) * interval) / 2000.;
    if (magnitude >= midpoint) ++index;
    return {(carrier < 0 ? -index : index) * interval, static_cast<std::uint32_t>(interval), fec_channel};
}

void Profile::validate() const {
    if (address_mode != AddressMode::ordinal && address_mode != AddressMode::utc)
        throw std::invalid_argument("Matrix address mode is unsupported");
    if (std::ranges::find(supported_waveforms, waveform) == supported_waveforms.end())
        throw std::invalid_argument("Matrix waveform profile is unsupported");
    if (position_pool != PositionPool::hf_wide_352 && position_pool != PositionPool::hf_guarded_128 &&
        !wide_offset_pool())
        throw std::invalid_argument("Matrix position pool is unsupported");
    if (sub9() &&
        (!copies || copies > sub9_max_copies ||
         std::ranges::find(sub9_tone_holds, cells_per_tone) == sub9_tone_holds.end() ||
         hopping || position_pool != PositionPool::hf_wide_352 || wide_audio_capture()))
        throw std::invalid_argument("Matrix Sub9 requires one or two copies and a supported tone hold, with hopping and wide IF off");
    const bool wide_capture_rolling = wide_capture_rolling_waveform();
    if (wide_eme_capture && (wide_if_capture || !wide_capture_rolling))
        throw std::invalid_argument("Matrix 32 kHz IQ capture requires a supported UTC rolling waveform and a dedicated IF");
    if (wide_offset_pool() && ((iq_rate() != 8000 && !wide_capture_rolling) || hopping))
        throw std::invalid_argument("Matrix wide-offset position pools require a supported rolling waveform without hopping");
    if (wide_if_capture && (!wide_offset_pool() || iq_rate() != 8000))
        throw std::invalid_argument("Matrix wide IF capture requires the 8 kHz wide-offset tone pool");
    if (fm_compact && (!coded_mfsk || fhss.enabled() ||
        (waveform != Waveform::mid_15_31 && waveform != Waveform::mid_15_62)))
        throw std::invalid_argument("Compact FM-D requires fixed-channel 31.25 or 62.5 Hz coded MFSK");
    if (so131_narrow && (!satellite_channel || !satellite_channel->so131() ||
        !coded_mfsk || address_mode != AddressMode::utc || fm_compact ||
        (waveform != Waveform::mid_15_31 && waveform != Waveform::mid_15_62) ||
        mfsk_looks > mfsk_regular_looks || hopping || fhss.enabled()))
        throw std::invalid_argument("Narrow SO-131 requires its direct-FSK satellite channel and fixed UTC MFSK.");
    if (coded_mfsk && (position_pool != PositionPool::hf_wide_352 || wide_audio_capture() || hopping ||
                       (waveform != Waveform::mid_15_31 && waveform != Waveform::mid_15_62 && waveform != Waveform::wide_125) ||
                       cells_per_tone != 1 || (waveform == Waveform::mid_15_31 ?
                           std::ranges::find(mfsk_dense_lengths, mfsk_looks) == mfsk_dense_lengths.end() :
                           std::ranges::find(mfsk_lengths, mfsk_looks) == mfsk_lengths.end())))
        throw std::invalid_argument("Coded Matrix MFSK requires the 8 kHz HF-wide profile and a supported symbol duration");
    if (coded_mfsk && mfsk_looks > mfsk_regular_looks &&
        (fhss.enabled() || !(mfsk_page_search || mfsk_message_words)))
        throw std::invalid_argument("Long coded Matrix holds require a fixed-frequency interleave span");
    if (copies == 0 || copies > (coded_mfsk ? 256u : 64u))
        throw std::invalid_argument(coded_mfsk ? "Coded Matrix MFSK supports 1–256 copies" :
                                                  "Matrix copies must be from 1 through 64");
    if (!mfsk_blind_limit || mfsk_blind_limit > mfsk_max_depth)
        throw std::invalid_argument("Invalid Matrix MFSK blind width.");
    if (mfsk_sparse_utc && (!coded_mfsk || address_mode != AddressMode::utc ||
        (fm_compact && (satellite_channel != SatelliteChannel::scheduled(27607) || mfsk_blind_limit != 1)) ||
        (so131_narrow && (satellite_channel != SatelliteChannel::scheduled(101101) || mfsk_blind_limit != 2)) ||
        mfsk_message_words || mfsk_page_search || fhss.enabled() || utc_slot() % sparse_opening_period !=
        std::chrono::nanoseconds::zero()))
        throw std::invalid_argument("Invalid sparse Matrix MFSK UTC calendar.");
    if (coded_mfsk && tone_count() > mfsk_word_limit() / tone_samples())
        throw std::invalid_argument("Matrix block exceeds the configured waveform bound");
    if (mfsk_page_search && (!coded_mfsk || mfsk_message_words || mfsk_blind_limit < 2 ||
        fhss.enabled() || max_word_samples() > mfsk_span_limit() / 5))
        throw std::invalid_argument("Invalid extended Matrix MFSK page search.");
    if (mfsk_message_words && (!coded_mfsk || fhss.enabled() || mfsk_message_words < 2 ||
        mfsk_message_words > mfsk_max_message_words ||
        max_word_samples() > mfsk_span_limit() / mfsk_message_words))
        throw std::invalid_argument("Agreed Matrix span exceeds the fixed MFSK placement domain.");
    if (fhss.enabled()) {
        if (coded_mfsk && waveform == Waveform::mid_15_31)
            throw std::invalid_argument("64-position coded Matrix MFSK requires RF hopping off.");
        if (hopping || sub9())
            throw std::invalid_argument("Matrix RF hopping is incompatible with Sub9 and experimental two-tone hopping.");
        const auto limit = fhss.mode == FhssMode::list ? max_fhss_list_size : original_hop_limit;
        if (fhss.mode > FhssMode::list || fhss.shifts_hz.size() < 2 || fhss.shifts_hz.size() > limit ||
            std::ranges::find(fhss_dwells_ms, fhss.dwell_ms) == fhss_dwells_ms.end())
            throw std::invalid_argument("Invalid Matrix FHSS channel set or dwell.");
        const auto valid = [](double hz) { return hz >= 0. && hz <= max_rf_shift_hz; };
        if (!std::ranges::all_of(fhss.shifts_hz, valid))
            throw std::invalid_argument("Matrix FHSS needs RF shifts between 0 and 300 GHz.");
        // Preserve the keyed order. Most large lists are already sorted.
        std::span<const double> shifts = fhss.shifts_hz;
        std::vector<double> sorted;
        if (!std::ranges::is_sorted(shifts)) {
            sorted = fhss.shifts_hz;
            std::ranges::sort(sorted);
            shifts = sorted;
        }
        if (std::ranges::adjacent_find(shifts) != shifts.end())
            throw std::invalid_argument("Matrix FHSS needs distinct RF shifts.");
        if (guarded_hops() && !tones_per_hop())
            throw std::invalid_argument("No complete Matrix tone fits the FHSS dwell. Select a longer dwell.");
    }
    const bool extended_hold = cells_per_tone == 64 && waveform == Waveform::standard &&
                               position_pool == PositionPool::hf_wide_352 && copies <= 4;
    const bool long_hold = wide_offset_pool()
        ? valid_rolling_tone_hold()
        : position_pool == PositionPool::hf_wide_352 && !hopping &&
            valid_long_tone_hold(copies, cells_per_tone, iq_rate());
    if (wide_offset_pool() && !long_hold)
        throw std::invalid_argument("Matrix wide-offset profiles require a supported rolling hold "
            "with two visits for the four-tone pool or an aligned visit schedule for the other pools");
    if (!cells_per_tone || (cells_per_tone > 32 && !extended_hold && !long_hold)) {
        throw std::invalid_argument("Matrix tone hold exceeds the supported geometry. Long holds require internal hopping off and checkpoint-aligned visits of a supported word.");
    }
    if (waveform != Waveform::standard && (hopping || position_pool == PositionPool::hf_guarded_128))
        throw std::invalid_argument("Matrix hopping and the guarded position pool require the 6.25 Hz profile");
    if (hopping && cells_per_tone != 1) throw std::invalid_argument("The 0.4-second Matrix hop profile requires one-cell tones");
    if (hopping && position_pool == PositionPool::hf_guarded_128) {
        throw std::invalid_argument("The guarded 128-position Matrix profile requires FHSS off");
    }
    if (position_pool == PositionPool::hf_guarded_128 && copies < 2) {
        throw std::invalid_argument("The guarded 128-position Matrix profile requires at least two copies per symbol");
    }
    if (nominal_shift_hz % 10 != 0) throw std::invalid_argument("Matrix nominal shift must be a multiple of 10 Hz");
    if (!std::isfinite(rf_shift_hz) || std::abs(rf_shift_hz) > max_rf_shift_hz ||
        (absolute_carrier_hz && !(*absolute_carrier_hz > 0. && *absolute_carrier_hz <= max_rf_shift_hz)))
        throw std::invalid_argument("Invalid Matrix RF shift or carrier");
    const double shifted_center = transmit_audio_center_hz();
    const double low = shifted_center + position_hz(position_begin());
    const double high = shifted_center + position_hz(position_begin() + position_extent() - 1);
    const double extra_extent = hopping ? 6.0 * bin_spacing_hz() : sub9() ? bin_spacing_hz() / 2. : 0.;
    if (!std::isfinite(shifted_center) || low - extra_extent <= 0.0 ||
        high + extra_extent >= static_cast<double>(audio_rate) / 2.0) {
        throw std::invalid_argument("Matrix FSK allocation exceeds the non-aliased audio band");
    }
    // Coded DATA uses the streaming source and a compact placement bank.
    // Include the actual padded RF calendar in the final limit.
    const auto sample_limit = coded_mfsk ? mfsk_word_limit() :
        std::size_t(symbols) * 64 * cell_samples * 32;
    if (!long_hold && max_word_samples() > sample_limit) {
        throw std::invalid_argument("Matrix block exceeds the configured waveform bound");
    }
    if (long_hold && !long_waveform_samples_fit()) {
        throw std::invalid_argument("Matrix long waveform exceeds the platform audio sample range");
    }
}

std::uint64_t Profile::word_offset(std::uint64_t first_ordinal, std::uint64_t words) const {
    const auto layout = dwell_layout();
    const auto block = layout.groups * layout.span + layout.groups / layout.slots * layout.remainder;
    constexpr auto limit = std::numeric_limits<std::uint64_t>::max();
    if (!block || words > limit / block) throw std::overflow_error("Matrix word clock overflow.");
    const auto span = words * block;
    if (!layout.remainder) return span;
    const auto k = layout.slots, rem = layout.groups % k;
    const auto first = layout.phase(first_ordinal);
    const auto last = first + words % k * rem;
    auto gaps = words / k * rem + last / k;
    // The start and end slots may own different parts of the RF guard.
    std::size_t extra = 0;
    if (first && !(last % k)) {
        --gaps;
        extra = layout.remainder - layout.edge;
    } else if (!first && last % k) {
        extra = layout.edge;
    }
    if (extra > limit - span || gaps > (limit - span - extra) / layout.remainder)
        throw std::overflow_error("Matrix dwell clock overflow.");
    return span + gaps * layout.remainder + extra;
}

std::uint64_t Profile::word_index(std::uint64_t first_ordinal, std::uint64_t sample) const {
    const auto layout = dwell_layout();
    if (!layout.remainder) return sample / (layout.groups * layout.span);
    return layout.locate(first_ordinal, sample).group / layout.groups;
}

// Map the interleaved launch points onto the sampled calendar. A train
// advances by stride each word, keeping the same delay from its base grid.
// The last subinterval absorbs all residual samples at a physical retune.
static std::uint64_t packed_opening_at_or_before(const Profile& p, std::uint64_t sample) {
    const auto word = p.word_index(0, sample);
    const auto stride = p.address_step();
    if (stride == 1) return word;
    const auto step = p.pcm_grid_step();
    const auto within = (sample - p.word_offset(0, word)) / step;
    const auto offset = ((within + 1) * stride - 1) / (p.min_word_samples() / step);
    return word * stride + std::min(stride - 1, offset);
}

UtcTime utc_opening_time(std::uint64_t opening, const Profile& p) {
    if (!p.packed()) return utc_opening_time(opening, p.utc_opening_period());
    const auto stride = p.address_step();
    const auto step = p.pcm_grid_step();
    const auto offset = (opening % stride) * (p.min_word_samples() / step) / stride * step;
    const auto base = p.word_offset(0, opening / stride);
    if (base > std::numeric_limits<std::uint64_t>::max() - offset)
        throw std::overflow_error("Matrix UTC packed opening exceeds the time range.");
    return utc_address_time(base + offset, std::chrono::nanoseconds{p.iq_sample_period_ns()});
}

std::uint64_t utc_opening_address(UtcTime start, const Profile& p) {
    if (!p.packed()) return utc_opening_address(start, p.utc_opening_period());
    const auto sample = utc_opening_address(start, std::chrono::nanoseconds{p.iq_sample_period_ns()});
    const auto address = packed_opening_at_or_before(p, sample);
    if (utc_opening_time(address, p) != start)
        throw std::invalid_argument("Matrix packed opening must begin at a scheduled DATA word.");
    return address;
}

UtcTime utc_data_start_at_or_after(UtcTime time, const Profile& p) {
    if (!p.packed()) return utc_data_start_at_or_after(time, p.utc_opening_period());
    const auto sample = utc_address_for(time, std::chrono::nanoseconds{p.iq_sample_period_ns()});
    const auto address = packed_opening_at_or_before(p, sample);
    return utc_opening_time(address + (utc_opening_time(address, p) < time), p);
}

UtcAddressRange utc_packed_addresses(const Profile& p, UtcTime first, UtcTime last, UtcArrivalWindow arrival) {
    if (!p.packed()) throw std::invalid_argument("Matrix UTC packed clock requires shared dwells.");
    const auto [earliest, latest] = utc_capture_range(first, last, arrival);
    if (earliest > latest) return {};
    const auto tick = p.iq_sample_period_ns();
    auto begin = packed_opening_at_or_before(p, earliest / tick);
    if (utc_opening_time(begin, p).time_since_epoch().count() < earliest) ++begin;
    const auto end = packed_opening_at_or_before(p, latest / tick);
    if (end < begin) return {};
    if (end - begin >= max_utc_candidates)
        throw std::invalid_argument("Matrix UTC capture interval exceeds the supported packed menu.");
    return {begin, static_cast<unsigned>(end - begin + 1)};
}

std::uint64_t utc_transmit_word_address(const Profile& profile, UtcTime physical_opening, std::size_t word) {
    profile.validate();
    const auto opening = utc_opening_address(physical_opening, profile);
    const auto start = physical_opening.time_since_epoch().count();
    if (profile.packed()) {
        if (profile.word_offset(opening, word) > std::uint64_t((max_utc_time - start) / profile.iq_sample_period_ns()))
            throw std::overflow_error("Matrix UTC DATA word exceeds the time range.");
        return opening + word * profile.address_step();
    }
    const auto word_duration = profile.utc_slot().count();
    if (word > static_cast<std::uint64_t>((max_utc_time - start) / word_duration))
        throw std::overflow_error("Matrix UTC DATA word exceeds the time range.");
    const auto onset = start + static_cast<std::chrono::nanoseconds::rep>(word) * word_duration;
    return utc_address_for(UtcTime{std::chrono::nanoseconds{onset}}, profile.utc_key_slot());
}

namespace {

Schedule make_addressed_schedule(const Profile& profile, const Crypto& key, std::uint64_t ordinal,
                                 std::optional<std::uint64_t> opening, detail::MfskCode* mfsk_code = nullptr,
                                 bool mfsk_phases = false) {
    if (mfsk_code && !profile.coded_mfsk)
        throw std::invalid_argument("Compact MFSK code extraction requires a coded MFSK profile");
    Schedule schedule;
    schedule.ordinal = ordinal;
    schedule.utc_opening = opening;
    const ScheduleContext source{profile, schedule, schedule_version(profile, opening), profile.channel_address()};
    schedule.word_mask = payload_mask(key, source);
    std::optional<HopOrder> hops;
    if (profile.fhss.enabled()) hops.emplace(key, source);
    const auto active_tones = profile.tone_count();
    if (mfsk_code) {
        mfsk_code->tones.clear();
        mfsk_code->tones.resize(active_tones);
    } else {
        schedule.tones.resize(active_tones);
    }
    if (profile.hopping) schedule.hop_shift_bins.resize(active_tones / 2);

    const auto compact = profile.waveform != Waveform::standard;
    const unsigned label_bits = profile.sub9() ? 10 : compact ? std::bit_width(profile.position_count()) - 1 : 8;
    const auto label_mask = (1u << label_bits) - 1;
    const bool two_wide_offset_visits = profile.position_pool == PositionPool::hf_wide_offset &&
        profile.waveform == Waveform::wide_125 && profile.copies == 2;
    const bool two_sub9_visits = profile.sub9() && profile.copies == 2;
    std::optional<std::bitset<words>> used_characters;
    if (two_wide_offset_visits) used_characters.emplace();
    std::array<std::array<std::uint8_t, words>, symbols> labels{};
    const auto make_labels = [&](std::uint32_t visit) {
        RandomStream matrices(key, source, matrix_domain, visit);
        RandomStream masks(key, source, mask_domain, visit);
        for (auto& symbol_labels : labels) {
            std::array<std::uint16_t, 10> equations{};
            if (used_characters) {
                // The three nonzero characters of each two-bit label must be
                // disjoint across slots. The last slot starts with 189 occupied
                // characters, so a bounded cyclic scan always finds both rows.
                const auto find_row = [&](const auto& allowed) -> std::uint16_t {
                    const auto start = matrices.u32() & (words - 1);
                    for (unsigned offset = 0; offset < words; ++offset) {
                        const auto row = (start + offset) & (words - 1);
                        if (row && !(*used_characters)[row] && allowed(row)) return static_cast<std::uint16_t>(row);
                    }
                    throw std::logic_error("Matrix four-tone character pool exhausted");
                };
                equations[0] = find_row([](unsigned) { return true; });
                equations[1] = find_row([&](unsigned row) {
                    return row != equations[0] && !(*used_characters)[row ^ equations[0]];
                });
                used_characters->set(equations[0]).set(equations[1]).set(equations[0] ^ equations[1]);
            } else {
                std::array<std::uint16_t, 10> basis{};
                for (auto& row : std::span(equations).first(label_bits)) {
                    if (compact || profile.position_pool == PositionPool::hf_guarded_128) {
                        do {
                            row = static_cast<std::uint16_t>(matrices.u32() & 0x03ffU);
                        } while (!add_independent_row(basis, row));
                    } else {
                        row = static_cast<std::uint16_t>(matrices.u32() & 0x03ffU);
                    }
                }
            }
            const auto mask = static_cast<std::uint16_t>((profile.sub9() ? masks.u32() : masks.byte()) & label_mask);
            for (std::uint16_t word = 0; word < words; ++word) {
                auto label = mask;
                for (std::size_t bit = 0; bit < label_bits; ++bit) {
                    label ^= static_cast<std::uint16_t>((std::popcount(static_cast<unsigned>(equations[bit] & word)) & 1U) << bit);
                }
                // The full-rank Sub9 transform permutes the 1,024 words.
                // Reducing the labels to five puts 204 or 205 on every tone.
                symbol_labels[word] = static_cast<std::uint8_t>(profile.sub9() ? label % sub9_tone_positions : label);
            }
        }
    };
    make_labels(0);
    if (mfsk_code) mfsk_code->labels = labels;

    std::vector<int> order(active_tones);
    RandomStream ordering(key, source, order_domain);
    if (profile.hopping || two_sub9_visits || (profile.long_tone_energy() && profile.copies > 1)) {
        // Repeat the order so successive visits are one full round
        // apart. Frequency and phase still come from each physical slot.
        std::array<int, symbols> round{};
        for (unsigned copy = 0; copy < profile.copies; ++copy) {
            if (copy == 0 || profile.hopping) {
                for (std::size_t symbol = 0; symbol < symbols; ++symbol) round[symbol] = static_cast<int>(symbol);
                shuffle(round, ordering);
            }
            std::copy(round.begin(), round.end(), order.begin() + static_cast<std::ptrdiff_t>(copy * symbols));
        }
    } else {
        for (std::size_t i = 0; i < active_tones; ++i) order[i] = static_cast<int>(i % symbols);
        shuffle(order, ordering);
    }
    for (std::size_t hop = 0; hop < schedule.hop_shift_bins.size(); ++hop) {
        RandomStream shift(key, source, hop_domain, static_cast<std::uint32_t>(hop));
        schedule.hop_shift_bins[hop] = static_cast<std::int8_t>(static_cast<int>(shift.uniform(13)) - 6);
    }

    const auto group_tones = profile.tones_per_hop();
    std::size_t rf_start = 0;
    std::uint16_t previous_channel = 0;
    std::uint32_t previous_phase_group_offset = 0;
    for (std::size_t tone_index = 0; tone_index < active_tones; ++tone_index) {
        // Give each rolling round new discrimination between words, even
        // where their first labels coincide. Preserve older schedule domains.
        if (tone_index && tone_index % symbols == 0 &&
            (two_wide_offset_visits || two_sub9_visits || profile.interleaved_rolling_waveform() ||
             (profile.long_tone_energy() && !profile.wide_offset_pool() && profile.copies > 4)))
            make_labels(static_cast<std::uint32_t>(tone_index / symbols));
        Tone scratch{};
        auto& tone = mfsk_code ? scratch : schedule.tones[tone_index];
        const auto symbol = static_cast<std::size_t>(order[tone_index]);
        tone.symbol = static_cast<std::uint8_t>(symbol);
        if (hops) {
            // Carrier evolution across a dwell is independent of the
            // keyed quarter-turn at each physical tone.
            if (group_tones && tone_index % group_tones) {
                tone.fhss_channel = previous_channel;
                tone.phase_group_offset = previous_phase_group_offset;
            } else {
                const auto onset = profile.tone_offset(tone_index, ordinal);
                tone.fhss_channel = hops->channel((profile.dwell_phase(ordinal) + onset) / profile.dwell_samples());
                if (group_tones) {
                    if (!tone_index || tone.fhss_channel != previous_channel)
                        rf_start = onset;
                    // Hopped words stay inside the original 32-bit domain.
                    tone.phase_group_offset = static_cast<std::uint32_t>(onset - rf_start);
                }
            }
        }
        const auto slot = std::uint32_t(tone_index) | (std::uint32_t(tone.fhss_channel) << 16);
        const auto& placement_key = hops ? hops->key : key;
        // Energy-only callers omit the phase stream. An eligible coherent
        // coded receiver requests exactly the transmitter's scheduled draw.
        if (!mfsk_code || mfsk_phases) {
            RandomStream phase(placement_key, source, phase_domain, slot);
            tone.phase_quarters = static_cast<std::uint8_t>(phase.byte() & 3U);
        }

        std::array<std::uint16_t, grid_positions> position_map{};
        const std::size_t map_size = profile.hopping ? 340 : profile.position_count();
        const std::size_t map_begin = profile.hopping ? 6 : profile.position_begin();
        for (std::size_t i = 0; i < map_size; ++i) {
            position_map[i] = static_cast<std::uint16_t>(map_begin + i * profile.position_stride());
        }
        RandomStream placement(placement_key, source, placement_domain, slot);
        // Fisher-Yates directly over the uint16 map, retaining unbiased selection.
        for (std::size_t remaining = map_size; remaining > 1; --remaining) {
            const auto selected = placement.uniform(static_cast<std::uint32_t>(remaining));
            std::swap(position_map[remaining - 1], position_map[selected]);
        }

        const int hop_shift = profile.hopping ? schedule.hop_shift_bins[tone_index / 2] : 0;
        if (mfsk_code) {
            auto& placement = mfsk_code->tones[tone_index];
            placement.symbol = tone.symbol;
            placement.phase_quarters = tone.phase_quarters;
            placement.fhss_channel = tone.fhss_channel;
            placement.offset = profile.tone_offset(tone_index, ordinal);
            for (std::size_t label = 0; label < map_size; ++label) {
                const auto physical = (position_map[label] - profile.position_begin()) / profile.position_stride();
                placement.position[label] = static_cast<std::uint8_t>(physical);
            }
        } else for (std::uint16_t word = 0; word < words; ++word) {
            const auto map_index = labels[symbol][word] % map_size;
            tone.position[word] = static_cast<std::uint16_t>(position_map[map_index] + hop_shift);
        }
        previous_channel = tone.fhss_channel;
        previous_phase_group_offset = tone.phase_group_offset;
    }
    return schedule;
}

} // namespace

Schedule make_schedule(const Profile& profile, const Crypto& key, std::uint64_t ordinal) {
    profile.validate();
    if (profile.address_mode == AddressMode::utc) {
        if (profile.packed()) (void)utc_opening_time(ordinal, profile);
        else (void)utc_address_time(ordinal, profile.utc_key_slot());
    }
    return make_addressed_schedule(profile, key, ordinal, {});
}

detail::MfskCode make_mfsk_code(const Profile& profile, const Crypto& key, std::uint64_t ordinal,
                               std::uint16_t& word_mask, bool phases) {
    profile.validate();
    if (!profile.coded_mfsk) throw std::invalid_argument("Matrix profile does not use coded MFSK");
    if (profile.address_mode == AddressMode::utc) {
        if (profile.packed()) (void)utc_opening_time(ordinal, profile);
        else (void)utc_address_time(ordinal, profile.utc_key_slot());
    }
    detail::MfskCode result;
    const auto schedule = make_addressed_schedule(profile, key, ordinal, {}, &result, phases);
    word_mask = schedule.word_mask;
    return result;
}

std::vector<double> fhss_shifts(const Profile& profile, const Crypto& key, std::uint64_t ordinal,
                               std::optional<std::uint64_t> opening, std::size_t first, std::size_t count) {
    profile.validate();
    if (!profile.fhss.enabled()) return {};
    const auto limit = 1 + (profile.dwell_phase(ordinal) + profile.word_samples(ordinal) - 1) / profile.dwell_samples();
    if (count > max_fhss_list_size || first > limit || count > limit - first)
        throw std::invalid_argument("Matrix FHSS preview exceeds its word or the hop preview limit.");
    Schedule word;
    word.ordinal = ordinal;
    if (!profile.utc_uniform_calendar()) word.utc_opening = opening;
    HopOrder hops(key, {profile, word, schedule_version(profile, word.utc_opening), profile.channel_address()});
    std::vector<double> shifts;
    shifts.reserve(count);
    for (std::size_t i = 0; i < count; ++i)
        shifts.push_back(profile.fhss.shifts_hz[hops.channel(first + i)]);
    return shifts;
}

Schedule make_utc_opening_schedule(const Profile& profile, const Crypto& key, std::uint64_t opening) {
    profile.validate();
    if (profile.address_mode != AddressMode::utc) throw std::invalid_argument("Matrix opening schedules require UTC addressing");
    const auto ordinal = utc_transmit_word_address(profile, utc_opening_time(opening, profile), 0);
    if (profile.utc_uniform_calendar()) return make_addressed_schedule(profile, key, ordinal, {});
    return make_addressed_schedule(profile, key, ordinal, opening);
}

const std::array<std::complex<double>, cell_samples>& detail::iq_grid_phases() {
    static_assert(std::has_single_bit(unsigned(cell_samples)) && cell_samples % 4 == 0);
    static const auto phases = [] {
        std::array<std::complex<double>, cell_samples> values;
        for (std::size_t index = 0; index < values.size(); ++index)
            values[index] = std::polar(1., tau * double(index) / cell_samples);
        return values;
    }();
    return phases;
}

void detail::long_tone_cell(const Schedule& schedule, std::uint16_t payload, std::size_t slot,
                            std::span<Sample, cell_samples> destination, float amplitude) {
    const auto& tone = schedule.tones[slot];
    const auto bin = static_cast<int>(tone.position[payload ^ schedule.word_mask]) + first_bin;
    const auto& phases = iq_grid_phases();
    for (unsigned offset = 0; offset < cell_samples; ++offset) {
        const auto phase = (unsigned(bin) * offset + tone.phase_quarters * (cell_samples / 4u)) & (cell_samples - 1u);
        destination[offset] = Sample(phases[phase]) * amplitude;
    }
}

double Profile::mean_tx_active_samples() const {
    if (!guarded_hops()) return double(block_samples());
    const auto layout = dwell_layout();
    return double(tone_count() * tone_samples()) + 2. * ramp_samples() * layout.groups / layout.slots;
}

double Profile::mean_tx_energy_samples() const {
    if (fhss.enabled() && long_tone_energy()) {
        const auto dwell = dwell_samples();
        const auto full = block_samples() / dwell;
        const auto tail = block_samples() % dwell;
        // Rolling ramps sample [0, pi), with a zero at each outside edge.
        const auto edges = 2 * flat_offset();
        const auto ramps = .75 * ramp_samples() - 1.;
        double energy = full * (double(dwell - edges) + ramps);
        if (tail >= edges) return energy + double(tail - edges) + ramps;
        // Only the last truncated dwell can have overlapping ramps.
        for (std::size_t i = 0; i < tail; ++i) {
            const double gain = fhss_gain(full * dwell + i);
            energy += gain * gain;
        }
        return energy;
    }
    if (!guarded_hops()) return double(block_samples());
    const auto layout = dwell_layout();
    // Sum of squared raised-cosine samples including both endpoints.
    const double ramp_energy = (3. * ramp_samples() + 1.) / 8.;
    return mean_tx_active_samples() - 2. * (ramp_samples() - ramp_energy) * layout.groups / layout.slots;
}

void modulate_into(const Profile& profile, const Schedule& schedule, std::uint16_t payload,
                   std::span<Sample> output, float amplitude, DataNeighbors adjacent) {
    profile.validate();
    validate_message(profile, schedule, payload);
    if (!std::isfinite(amplitude) || amplitude < 0.0f || amplitude > 1.0f) throw std::invalid_argument("Matrix amplitude must be finite and between zero and one");
    if (output.size() != profile.word_samples(schedule.ordinal))
        throw std::invalid_argument("Matrix output span must match the configured DATA block");
    const auto word = static_cast<std::uint16_t>((payload & 0x03ffU) ^ schedule.word_mask);
    const auto tone_samples = profile.tone_samples();
    const auto select = [&](std::size_t i) { return selected_tone(schedule.tones[i], word); };
    const auto render = [&](std::size_t i, std::size_t offset, bool up, bool down) {
        const auto tone = select(i);
        render_iq_tone(output.subspan(offset, tone_samples), int(tone.position) + first_bin,
                       tone.phase_quarters, amplitude);
        shape_tone(profile, adjacent, i, offset, tone_samples, up, down, profile.iq_rate(), 0, output.size(),
                   select, [&](std::size_t sample, double phase) { output[sample] *= Sample(std::polar(1., phase)); });
    };
    if (profile.guarded_hops()) {
        std::fill(output.begin(), output.end(), Sample{});
        const auto group = profile.tones_per_hop();
        for (std::size_t first_tone = 0; first_tone < schedule.tones.size(); first_tone += group) {
            const auto end_tone = std::min(first_tone + group, schedule.tones.size());
            const auto last_tone = end_tone - 1;
            const auto first_tone_bin = static_cast<int>(schedule.tones[first_tone].position[word]) + first_bin;
            const auto last_tone_bin = static_cast<int>(schedule.tones[last_tone].position[word]) + first_bin;
            const auto edge = profile.group_envelope(first_tone / group, schedule.ordinal);
            const auto onset = profile.tone_offset(first_tone, schedule.ordinal);
            if (edge.ramp_up)
                render_iq_ramp(output.subspan(edge.begin, onset - edge.begin), first_tone_bin,
                               schedule.tones[first_tone].phase_quarters, amplitude, true);
            for (auto tone_index = first_tone; tone_index < end_tone; ++tone_index) {
                const auto offset = profile.tone_offset(tone_index, schedule.ordinal);
                render(tone_index, offset, tone_index == first_tone && edge.ramp_up,
                       tone_index == last_tone && edge.ramp_down);
            }
            const auto finish = profile.tone_offset(last_tone, schedule.ordinal) + tone_samples;
            if (edge.ramp_down)
                render_iq_ramp(output.subspan(finish, edge.end - finish), last_tone_bin,
                               schedule.tones[last_tone].phase_quarters, amplitude, false);
        }
        apply_train_fades(output, 0, output.size(), profile.ramp_samples(),
                          profile.train_fades(schedule.ordinal, adjacent));
        return;
    }
    for (std::size_t tone_index = 0; tone_index < schedule.tones.size(); ++tone_index) {
        if (!profile.long_tone_energy()) {
            render(tone_index, tone_index * tone_samples, false, false);
            continue;
        }
        auto destination = output.subspan(tone_index * tone_samples, tone_samples);
        detail::long_tone_cell(schedule, payload, tone_index, destination.first<cell_samples>(), amplitude);
        for (std::size_t offset = cell_samples; offset < destination.size(); offset += cell_samples)
            std::copy_n(destination.begin(), cell_samples, destination.begin() + offset);
        // Shape after copying. Shaping the template would repeat one
        // transition on every cell of a possibly multi-hour hold.
        shape_tone(profile, adjacent, tone_index, tone_index * tone_samples, tone_samples,
                   false, false, profile.iq_rate(), 0, output.size(), select,
                   [&](std::size_t sample, double phase) { output[sample] *= Sample(std::polar(1., phase)); });
    }
    if (profile.fhss.enabled() && profile.long_tone_energy()) {
        for (std::size_t sample = 0; sample < output.size(); ++sample)
            output[sample] *= profile.fhss_gain(sample);
    }
    fade_unguarded(profile, output, 0, output.size(), profile.iq_rate(), adjacent);
}

std::vector<Sample> modulate(const Profile& profile, const Schedule& schedule,
                             std::uint16_t payload, float amplitude, DataNeighbors adjacent) {
    profile.validate();
    if (profile.long_tone_energy())
        throw std::invalid_argument("Long Matrix DATA requires streaming waveform generation");
    std::vector<Sample> output(profile.word_samples(schedule.ordinal));
    modulate_into(profile, schedule, payload, output, amplitude, adjacent);
    return output;
}

AudioWaveform::AudioWaveform(const Profile& profile, const Schedule& schedule,
                             std::uint16_t payload, float amplitude, std::uint64_t carrier_start_frame,
                             DataNeighbors adjacent)
    : profile_(profile), ordinal_(schedule.ordinal), carrier_start_frame_(carrier_start_frame),
      adjacent_(adjacent), amplitude_(amplitude) {
    profile_.validate();
    if (!profile_.audio_samples_fit(profile_.word_samples(schedule.ordinal)))
        throw std::invalid_argument("Matrix waveform exceeds the platform audio sample range");
    validate_message(profile_, schedule, payload);
    if (!std::isfinite(amplitude_) || amplitude_ < 0.0f || amplitude_ > 1.0f) {
        throw std::invalid_argument("Matrix amplitude must be finite and between zero and one");
    }
    const auto word = static_cast<std::uint16_t>((payload & 0x03ffU) ^ schedule.word_mask);
    tones_.reserve(schedule.tones.size());
    for (const auto& tone : schedule.tones) {
        tones_.push_back({tone.position[word], tone.phase_quarters});
    }
    sample_count_ = profile_.audio_samples(profile_.word_samples(schedule.ordinal));
}

float Profile::fhss_gain(std::size_t word_sample, unsigned rate) const {
    if (!fhss.enabled() || !long_tone_energy()) return 1.0f;
    if (!rate) rate = static_cast<unsigned>(iq_rate());
    const auto dwell = std::size_t(rate) * fhss.dwell_ms / 1000;
    const auto quiet = std::size_t(rate) * (fhss.dwell_ms == 400 ? 20 : 60) / 1000;
    const auto ramp = std::size_t(rate) * 20 / 1000;
    const auto total = rate == audio_rate ? audio_samples(block_samples()) : block_samples();
    if (!dwell || !ramp || word_sample >= total) return 0.0f;
    const auto start = word_sample / dwell * dwell;
    const auto length = std::min(dwell, total - start);
    const auto offset = word_sample - start;
    const auto edge_gain = [quiet, ramp](std::size_t distance) {
        if (distance < quiet) return 0.0f;
        if (distance >= quiet + ramp) return 1.0f;
        const double fraction = static_cast<double>(distance - quiet) / ramp;
        return static_cast<float>(0.5 - 0.5 * std::cos(std::numbers::pi_v<double> * fraction));
    };
    return std::min(edge_gain(offset), edge_gain(length - 1 - offset));
}

std::size_t AudioWaveform::render(std::span<float> output, std::size_t first_frame,
                                  std::span<const double> carrier_phase_rad) const {
    if (!carrier_phase_rad.empty() && (!profile_.coded_mfsk || profile_.guarded_hops() || profile_.fhss.enabled()))
        throw std::invalid_argument("Matrix carrier phase requires unguarded coded MFSK");
    if (output.empty() || first_frame >= sample_count_) return 0;
    const auto count = std::min(output.size(), sample_count_ - first_frame);
    if (!carrier_phase_rad.empty()) {
        if (carrier_phase_rad.size() < count ||
            !std::all_of(carrier_phase_rad.begin(), carrier_phase_rad.begin() + count,
                         [](double phase) { return std::isfinite(phase); }))
            throw std::invalid_argument("Matrix carrier phase must cover the rendered samples and be finite");
    }
    auto destination = output.first(count);
    const auto last_frame = first_frame + count - 1;

    // Keep the original exact eighth-hertz lattice for existing profiles.
    const std::int64_t units_per_hz = profile_.sub9() || profile_.audio_carrier_hz ? 1'000'000'000 : 8;
    const AudioFrequencies frequencies{std::llround(profile_.transmit_audio_center_hz() * units_per_hz),
        std::llround(profile_.bin_spacing_hz() * units_per_hz), units_per_hz};
    const auto tone_audio_samples = profile_.audio_samples(profile_.tone_samples());
    const auto render = [&](std::size_t i, std::size_t onset, bool up, bool down) {
        if (onset > last_frame || onset + tone_audio_samples <= first_frame) return;
        const auto& tone = tones_[i];
        const int bin = int(tone.position) + first_bin;
        render_audio_segment(destination, first_frame, onset, tone_audio_samples, frequencies, bin,
                             tone.phase_quarters, amplitude_, onset, false, false, carrier_start_frame_,
                             carrier_phase_rad);
        shape_tone(profile_, adjacent_, i, onset, tone_audio_samples, up, down, audio_rate, first_frame,
                   first_frame + count, [&](std::size_t index) { return tones_[index]; },
                   [&](std::size_t frame, double correction) {
                       const double phase = audio_phase(frequencies, bin, tone.phase_quarters, frame, onset,
                                                        carrier_start_frame_);
                       if (carrier_phase_rad.empty())
                           destination[frame - first_frame] = amplitude_ * static_cast<float>(std::cos(phase + correction));
                       else
                           destination[frame - first_frame] = amplitude_ * static_cast<float>(
                               std::cos(phase + correction + carrier_phase_rad[frame - first_frame]));
                   });
    };
    if (!profile_.guarded_hops()) {
        const auto last_tone = last_frame / tone_audio_samples;
        for (auto i = first_frame / tone_audio_samples; i <= last_tone; ++i)
            render(i, i * tone_audio_samples, false, false);
        if (profile_.fhss.enabled() && profile_.long_tone_energy()) {
            for (std::size_t sample = 0; sample < count; ++sample)
                destination[sample] *= profile_.fhss_gain(first_frame + sample, audio_rate);
        }
        fade_unguarded(profile_, destination, first_frame, sample_count_, audio_rate, adjacent_);
        return count;
    }

    std::fill(destination.begin(), destination.end(), 0.0f);
    // A short device buffer may intersect just one of thousands of
    // groups. Seek on the same IQ clock as the random-access source.
    const auto layout = profile_.dwell_layout();
    const auto group_at = [&](std::size_t frame) {
        return layout.locate(ordinal_, std::uint64_t(frame) * profile_.iq_rate() / audio_rate).group;
    };
    const auto group = layout.tones;
    const auto last_group = group_at(last_frame);
    for (std::size_t g = group_at(first_frame); g <= last_group; ++g) {
        const auto first_tone = g * group;
        const auto end_tone = std::min(first_tone + group, tones_.size());
        const auto last_tone = end_tone - 1;
        const auto& first = tones_[first_tone];
        const auto& last = tones_[last_tone];
        const int first_tone_bin = static_cast<int>(first.position) + first_bin;
        const int last_tone_bin = static_cast<int>(last.position) + first_bin;
        const auto first_start = profile_.audio_samples(profile_.tone_offset(first_tone, ordinal_));
        const auto last_start = profile_.audio_samples(profile_.tone_offset(last_tone, ordinal_));
        const auto edge = profile_.group_envelope(g, ordinal_);
        const auto begin = profile_.audio_samples(edge.begin);
        const auto finish = last_start + tone_audio_samples;
        render_audio_segment(destination, first_frame, begin, first_start - begin,
                             frequencies, first_tone_bin, first.phase_quarters, amplitude_, first_start,
                             edge.ramp_up, false, carrier_start_frame_);
        for (auto tone_index = first_tone; tone_index < end_tone; ++tone_index) {
            const auto tone_start = profile_.audio_samples(profile_.tone_offset(tone_index, ordinal_));
            render(tone_index, tone_start, tone_index == first_tone && edge.ramp_up,
                   tone_index == last_tone && edge.ramp_down);
        }
        render_audio_segment(destination, first_frame, finish, profile_.audio_samples(edge.end) - finish,
                             frequencies, last_tone_bin, last.phase_quarters, amplitude_, last_start,
                             false, edge.ramp_down, carrier_start_frame_);
    }
    apply_train_fades(destination, first_frame, sample_count_, profile_.audio_samples(profile_.ramp_samples()),
                      profile_.train_fades(ordinal_, adjacent_));
    return count;
}

std::vector<float> modulate_audio(const Profile& profile, const Schedule& schedule,
                                 std::uint16_t payload, float amplitude, std::uint64_t carrier_start_frame,
                                 DataNeighbors adjacent) {
    if (profile.long_tone_energy() || profile.sub9())
        throw std::invalid_argument("Long Matrix DATA requires streaming audio rendering");
    AudioWaveform waveform(profile, schedule, payload, amplitude, carrier_start_frame, adjacent);
    std::vector<float> output(waveform.size_samples());
    waveform.render(output, 0);
    return output;
}

} // namespace datapump::matrix
