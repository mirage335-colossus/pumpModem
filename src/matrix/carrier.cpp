#include "datapump/matrix/carrier.hpp"
#include "datapump/helper_carrier.hpp"

#include <atomic>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace datapump::matrix {
namespace {
using Complex = std::complex<double>;
constexpr double tau = 2 * std::numbers::pi;

double auxiliary_power(std::string_view choice, double data) {
    if (choice == "+3dB") return data * std::pow(10., .3);
    if (choice == "-3dB") return data * std::pow(10., -.3);
    if (choice == "-10dB") return data * .1;
    if (choice == "-20dB") return data * .01;
    if (choice == "40W") return 40;
    if (choice == "4W") return 4;
    if (choice == "100mW") return .1;
    if (choice == "2mW") return .002;
    throw std::invalid_argument("Invalid Matrix Aux only setting");
}

double ramp(double seconds, double length) {
    if (seconds <= 0) return 0;
    if (seconds >= length) return 1;
    return .5 - .5 * std::cos(std::numbers::pi * seconds / length);
}

// Each lane can seek independently, including fractional interpolation reads
// on either side of a boundary. Never share mutable generator state.
struct Record {
    std::uint64_t source = 0, dwell = 0;
    std::array<Complex, helper::metadata_symbol_count> symbols{};
    double scale = 1;
    void prepare(std::uint64_t id, std::uint64_t index, const std::string& text,
                 const Crypto& key, bool short_lead) {
        const auto ticks = (index * 131072 + 2) / 5;
        const auto packet = helper::metadata_packet(ticks, text, &key);
        for (std::size_t i = 0; i < symbols.size(); ++i)
            symbols[i] = helper::apsk_point(packet.symbols[i]);
        // Midpoint integration at 2 kHz covers each 8 ms taper with 16
        // samples and each 20 ms transition with 40. The straight portions
        // alone occupy at least 108/320, so peak/mean amplitude stays <1.8.
        const unsigned count = short_lead ? 640 : 800;
        double power = 0;
        for (unsigned i = 0; i < count; ++i)
            power += std::norm(helper::auxiliary_record((i + .5L) / 2000, symbols, short_lead));
        scale = std::sqrt(count / power);
        source = id;
        dwell = index;
    }
};
}

CarrierFrequencies carrier_frequencies(const Profile& p) {
    const auto center = p.transmit_audio_center_hz();
    if (p.position_pool == PositionPool::hf_guarded_128)
        return {center - 1000, center + 1250, center - 600};
    // Keep the existing DATA catalogue and remain within the ordinary
    // capture converter's 0.42 * min(input, output) passband.
    if (p.iq_rate() == sample_rate)
        return {center - 1250, center + 1300, center + 1187.5};
    return {center - 1250, center + 1250, center + 1500};
}

CarrierWaveform::CarrierWaveform(const Profile& p, const CarrierSettings& settings,
        std::uint64_t first, std::optional<std::uint64_t> samples, std::optional<UtcTime> opening, const Crypto* key)
    : key_(key ? *key : Crypto::amateur()), callsign_(settings.callsign), frequencies_(carrier_frequencies(p)),
      center_(p.transmit_audio_center_hz()), rate_(p.iq_rate_hz()), duration_(samples.value_or(0) / rate_) {
    static std::atomic<std::uint64_t> next{1};
    id_ = next.fetch_add(1, std::memory_order_relaxed);
    const auto data = settings.data_watts;
    if (!(std::isfinite(data) && data > 0) || callsign_.size() > helper::metadata_max_characters ||
        std::ranges::any_of(callsign_, [](unsigned char c) { return c < 32 || c > 126; }))
        throw std::invalid_argument("Enter positive TX power and up to 16 printable ASCII callsign characters");
    if (settings.aux_only != "Off") {
        auxiliary_watts_ = auxiliary_power(settings.aux_only, data);
    } else {
        const auto power = helper::effective_helper_power({.power_w = settings.helper_watts,
            .data_power_w = data, .ratio_limit_db = settings.ratio_limit_db, .callsign = callsign_});
        if (!power) return;
        // The beacon shares the pilot budget, even when DATA is much weaker.
        // Use the shared 0, -3 and -9 dB split for active component powers.
        auxiliary_watts_ = power * helper::auxiliary_power_fraction;
        pilot_watts_ = power - auxiliary_watts_;
        high_ = std::sqrt(power * helper::pilot_power_fraction / data);
        low_ = high_ * std::sqrt(helper::low_pilot_relative_power);
    }
    auxiliary_ = std::sqrt(auxiliary_watts_ / data);
    if (p.sub9()) throw std::invalid_argument("Sub9 IQ cannot carry the Matrix Auxiliary waveform");
    if (!std::isfinite(peak_amplitude()) || peak_amplitude() > std::sqrt(std::numeric_limits<float>::max()) ||
        !(auxiliary_ > 0) || (low_ && frequencies_.low_hz < 175) ||
        frequencies_.auxiliary_hz < 275 || high_audio_hz() >= audio_rate / 2)
        throw std::invalid_argument("Matrix carrier power or audio placement is outside the supported range");
    if (p.guarded_hops() || p.fhss.enabled()) {
        dwell_ = p.dwell_samples() / rate_;
        phase_ = p.dwell_phase(first) / rate_;
        if (p.long_tone_energy()) rolling_word_ = p.block_samples() / rate_;
    }
    const auto start_ns = opening ? opening->time_since_epoch().count() : 0;
    if (start_ns < 0 || start_ns * 1.e-9L + duration_ >= 4294967296.L)
        throw std::invalid_argument("Matrix Auxiliary time is outside the Helper metadata calendar");
    // Keep integral UTC throughout. Re-rounding a floating absolute time
    // per sample can repeat or split a record at a half-dwell boundary.
    start_ns_ = static_cast<std::uint64_t>(start_ns);
    if (!samples) duration_ = 4294967296. - start_ns_ * 1.e-9;
}

double CarrierWaveform::high_audio_hz() const {
    return std::max(high_ ? frequencies_.high_hz + 50 : 0.,
                    auxiliary_ ? frequencies_.auxiliary_hz + 125 : 0.);
}

std::optional<CarrierGeometry> CarrierWaveform::renderer_geometry() const {
    if (dwell_) return {};
    return CarrierGeometry{rate_, duration_,
        {frequencies_.low_hz-center_, frequencies_.high_hz-center_, frequencies_.auxiliary_hz-center_},
        {low_, high_, auxiliary_}};
}

CarrierRecord CarrierWaveform::renderer_record(std::uint64_t index) const {
    Record record;
    record.prepare(id_, epoch_at(0) + index, callsign_, key_, false);
    return {record.symbols, record.scale};
}

std::complex<double> CarrierWaveform::sample(double index) const {
    const double time = index / rate_;
    if (!(time >= 0 && time < duration_) || !auxiliary_) return {};
    const bool short_lead = dwell_ == .4;
    auto gain = ramp(std::min(time, duration_ - time), .004);
    auto local = time;
    if (dwell_) {
        const double word = rolling_word_ ? std::fmod(time, rolling_word_) : time;
        const double position = std::fmod(word + phase_, dwell_);
        const double quiet = short_lead ? .020 : .060;
        double edge = std::min(position, dwell_ - position);
        if (rolling_word_) edge = std::min(edge, rolling_word_ - word);
        gain *= ramp(edge - quiet, .020);
        if (!gain) return {};
        // A packed opening can begin partway through a dwell. Start the
        // first record there, then restart on each actual RF retune.
        local = std::min(time, position - (quiet + .020));
    }
    const auto line = [&](double hz) { return std::polar(1., tau * std::remainder((hz - center_) * time, 1.)); };
    Complex value{};
    if (high_) value = gain * (high_ * line(frequencies_.high_hz) + low_ * line(frequencies_.low_hz));
    if (local < 0) return value;
    const auto ordinal = short_lead ? 0ULL : static_cast<std::uint64_t>(std::floor(local * 2.5));
    const auto elapsed = local - ordinal * .4;
    if (short_lead && elapsed >= .320) return value;
    const auto epoch = epoch_at(dwell_ ? std::llround((time - local) * 1.e9) : 0) + ordinal;
    thread_local Record record;
    if (record.source != id_ || record.dwell != epoch)
        record.prepare(id_, epoch, callsign_, key_, short_lead);
    return value + (gain * auxiliary_ * record.scale) * line(frequencies_.auxiliary_hz) *
        helper::auxiliary_record(elapsed, record.symbols, short_lead);
}
} // namespace datapump::matrix
