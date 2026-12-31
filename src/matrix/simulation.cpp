#include "datapump/matrix/session.hpp"
#include "datapump/matrix/auxiliary_monitor.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/matrix/workspace.hpp"
#include "datapump/background_noise.hpp"
#include "datapump/crypto.hpp"
#include "datapump/execution.hpp"

#include "channel_random_process.hpp"
#include "channel_spread.hpp"
#include "matrix/automatic_tuner.hpp"
#include "matrix/pilot_front_end.hpp"
#include "matrix/receive_if.hpp"
#include "matrix/cover.hpp"
#include "matrix/carrier_trajectory.hpp"
#include "matrix/fractional.hpp"
#include "matrix/fhss_loss.hpp"
#include "matrix/fm_relay.hpp"
#include "matrix/frequency_path.hpp"
#include "matrix/power_envelope.hpp"
#include "matrix/message_train.hpp"
#include "matrix/observation.hpp"
#include "matrix/scoring.hpp"
#include "matrix/simulation_vulkan.hpp"
#include "matrix/simulation_interference.hpp"
#include "matrix/tone_observation.hpp"
#include "matrix/tone_transition.hpp"
#include "matrix/vulkan_placement.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <deque>
#include <iterator>
#include <limits>
#include <memory>
#include <numeric>
#include <numbers>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>

#if defined(DATAPUMP_MATRIX_CUDA)
#include <cstdio>
#include <cuda_runtime_api.h>
#endif

namespace datapump::matrix {

struct detail::SimulationPreparation {
    static unsigned lanes(const Receiver& receiver) { return receiver.simulation_lanes(); }
    static void run(Receiver& receiver, unsigned jobs, std::stop_token stop,
                    const std::function<void(std::size_t)>& work) {
        receiver.prepare_simulation(jobs, stop, work);
    }
};

namespace {

using Clock = std::chrono::steady_clock;
using SampleIndex = std::uint64_t;

double elapsed(Clock::time_point started) {
    return std::chrono::duration<double>(Clock::now() - started).count();
}

constexpr std::size_t input_chunk = 4096;
static_assert(input_chunk % cell_samples == 0);
static_assert(input_chunk == detail::simulation_vulkan_block_samples);
constexpr double tau = 2 * std::numbers::pi;
constexpr double fraction_per_ppm = 1e-6;
constexpr double daily_angular_rate = tau / detail::carrier_wander_period_seconds;
constexpr std::uint64_t direct_seed_mask = 0x4d41545249584431ULL;
constexpr std::uint64_t delayed_seed_mask = 0x4d41545249584432ULL;
constexpr unsigned maximum_gpu_lanes = 4;
constexpr unsigned minimum_gpu_blocks = 16;
constexpr unsigned batch_blocks = detail::simulation_vulkan_maximum_samples / input_chunk;

constexpr std::size_t simulation_chunk_samples(const Profile& profile) {
    // Resolve oscillator motion within a 4,000-second Sub9 tone, even
    // though a normal renderer block would span 1,600 physical seconds.
    return profile.sub9() ? cell_samples : input_chunk;
}

constexpr bool uses_streamed_source(const Profile& profile) {
    return profile.long_tone_energy() || profile.sub9() || profile.coded_mfsk;
}

constexpr bool uses_batched_channel(const Profile& profile) {
    // Resolve phase jumps on the ordered preparation lane. Each renderer
    // sees its own immutable radio window, including the delayed ray.
    return profile.long_tone_energy() || profile.coded_mfsk;
}

// The coded simulator shares rolling DATA's input and two
// overlapping diffusion slabs. Keep this charge out of live RX admission.
constexpr std::uint64_t coded_channel_bytes(const Profile& profile) {
    return profile.coded_mfsk ? 32ULL * 1024 * 1024 : 0;
}

std::size_t replay_fft_samples(const Profile& profile, const Simulation& settings) {
    auto slew = std::abs(settings.drift_hz_per_second);
    if (settings.oscillators) {
        const auto& model = *settings.oscillators;
        const auto rf_ppm = model.shared_reference ? model.clock_bound_ppm : model.rf_bound_ppm;
        const auto audio_edge = std::abs(profile.receive_audio_center_hz()) + profile.iq_rate_hz() / 2.;
        const auto daily_slew = daily_angular_rate * fraction_per_ppm *
            (rf_ppm * std::abs(model.shift_hz) + model.clock_bound_ppm * audio_edge);
        slew = model.wander ? model.carrier_slew_hz_per_second.value_or(daily_slew) : 0.;
    }
    // Keep each look within a hold, with a bin wide enough for the declared
    // spread and a carrier that moves at most half a bin during the look.
    for (std::size_t length = simulation_chunk_samples(profile); length > cell_samples; length /= 2) {
        const auto seconds = double(length) / profile.iq_rate_hz();
        if (length <= profile.tone_samples() && 2. * settings.spread_hz * seconds <= 1. &&
            slew * seconds * seconds <= .5)
            return length;
    }
    return cell_samples;
}

class ReplaySpectrum {
public:
    ReplaySpectrum(std::size_t aperture_samples, std::size_t total_samples, std::size_t bucket_samples,
                   bool sub9, std::stop_token stop)
        : total_samples_(total_samples), bucket_samples_(bucket_samples), aperture_samples_(aperture_samples),
          sub9_(sub9), plan_((sub9 ? 4 : 1) * aperture_samples, stop),
          fft_((sub9 ? 4 : 1) * aperture_samples), sum_(fft_.size()) {
        start_bucket(0);
    }

    void start_bucket(std::size_t first) {
        first_ = first;
        // Existing raw rows end one cell after their lattice positions. Use
        // every fourth raw row as a spectrum boundary, plus the final row.
        const auto phase = first < cell_samples ? 0 : (first - cell_samples) % bucket_samples_;
        const auto advance = bucket_samples_ - phase + (first < cell_samples ? cell_samples - first : 0);
        end_ = first + std::min(total_samples_ - first, advance);
        first_frame_ = first / aperture_samples_ + (first % aperture_samples_ != 0);
        frames_ = end_ / aperture_samples_ > first_frame_ ? end_ / aperture_samples_ - first_frame_ : 0;
        // Longer replays can spend more samples reducing periodogram variance
        // while remaining a bounded fraction of the channel sample stream.
        looks_ = frames_ ? (sub9_ ? std::clamp<std::size_t>(frames_ / 2, 1, 16) :
            std::clamp<std::size_t>(frames_ / 4, 1, 256)) : 0;
        next_look_ = measured_ = 0;
        std::ranges::fill(sum_, 0.);
    }

    void collect(std::size_t offset, std::span<const Sample> chunk, std::size_t through, std::stop_token stop) {
        // Apertures divide renderer chunks and UTC refresh boundaries, so
        // complete frames never need a second copy across chunk boundaries.
        for (; next_look_ < looks_; ++next_look_) {
            const auto frame = first_frame_ + (2 * next_look_ + 1) * frames_ / (2 * looks_);
            const auto start = frame * aperture_samples_;
            if (start + aperture_samples_ > through) break;
            if (start < offset) continue;
            // Sub9 has very few coarse bins. Sample the actual spectrum
            // between them without lengthening the physical IQ aperture.
            const auto copied = std::ranges::copy(chunk.subspan(start - offset, aperture_samples_), fft_.begin());
            std::fill(copied.out, fft_.end(), Sample{});
            modem::detail::search_fft::fft(fft_, false, plan_, stop);
            for (std::size_t i = 0; i < sum_.size(); ++i)
                sum_[i] += std::norm(fft_[i]);
            ++measured_;
        }
    }

    std::shared_ptr<const AveragedCaptureSpectrum> finish(std::size_t through, double noise_variance) {
        if (through != end_) return {};
        std::shared_ptr<AveragedCaptureSpectrum> result;
        if (measured_) {
            const auto length = fft_.size();
            result = std::make_shared<AveragedCaptureSpectrum>();
            result->first_sample = first_;
            result->fft_samples = length;
            result->looks = measured_;
            if (sub9_) result->aperture_samples = aperture_samples_;
            result->power_db.resize(length);
            const auto aperture = double(aperture_samples_);
            if (noise_variance > 0)
                result->noise_reference_db = float(10 * std::log10(noise_variance / aperture));
            const auto scale = 1. / (aperture * aperture * double(measured_));
            for (std::size_t i = 0; i < length; ++i) {
                const auto power = sum_[(i + length / 2) & (length - 1)] * scale;
                result->power_db[i] = float(10 * std::log10(std::max(1.e-24, power)));
            }
        }
        start_bucket(through);
        return result;
    }

private:
    const std::size_t total_samples_, bucket_samples_, aperture_samples_;
    const bool sub9_;
    const modem::detail::search_fft::FloatPlan plan_;
    std::vector<Sample> fft_;
    std::vector<double> sum_;
    std::size_t first_ = 0, end_ = 0, first_frame_ = 0, frames_ = 0;
    std::size_t looks_ = 0, next_look_ = 0, measured_ = 0;
};

// The historical daily stress supplies conditional comparison replays.
struct DailyCurve {
    double bias = 0, sine = 0, cosine = 0;

    double at(double time) const {
        const auto angle = daily_angular_rate * time;
        return bias + sine * std::sin(angle) + cosine * std::cos(angle);
    }

    double integral(double time) const {
        const auto half_sine = std::sin(daily_angular_rate * time / 2);
        const auto sinusoidal = 2 * sine * half_sine * half_sine + cosine * std::sin(daily_angular_rate * time);
        return bias * time + sinusoidal / daily_angular_rate;
    }

    DailyCurve scaled(double factor) const { return {bias * factor, sine * factor, cosine * factor}; }
    DailyCurve operator+(const DailyCurve& other) const {
        return {bias + other.bias, sine + other.sine, cosine + other.cosine};
    }

    std::array<double, 2> extrema(double last) const {
        const auto angle = daily_angular_rate * last;
        const auto amplitude = std::hypot(sine, cosine);
        if (angle >= tau) return {bias - amplitude, bias + amplitude};
        auto turn = std::atan2(sine, cosine);
        if (turn < 0) turn += tau;
        const auto end = at(last);
        const auto minimum_turn = std::fmod(turn + std::numbers::pi, tau);
        return {minimum_turn <= angle ? bias - amplitude : std::min(bias + cosine, end),
                turn <= angle ? bias + amplitude : std::max(bias + cosine, end)};
    }
};

DailyCurve oscillator_curve(double bound, bool wander, std::uint64_t seed) {
    if (bound == 0) return {};
    std::mt19937_64 random(seed);
    const auto signed_unit = [&] { return std::generate_canonical<double, 53>(random) - .5; };
    const auto tx = signed_unit();
    const auto rx = signed_unit();
    const auto static_error = bound * (tx - rx);
    if (!wander) return {static_error};
    const auto angle = tau * std::generate_canonical<double, 53>(random);
    constexpr double swing = detail::declared_wander_fraction;
    return {static_error * (1 - swing), bound * swing * std::cos(angle), bound * swing * std::sin(angle)};
}

struct FrequencyPoint {
    double frequency, integral, slew;

    FrequencyPoint scaled(double factor) const {
        return {frequency * factor, integral * factor, slew * factor};
    }

    FrequencyPoint operator+(const FrequencyPoint& other) const {
        return {frequency + other.frequency, integral + other.integral, slew + other.slew};
    }
};

// An aperiodic stress with independently seeded pauses, rates and
// reversals. Each signed pair of triangular excursions has zero area,
// so its absolute phase is available without replaying preceding events.
// All turns are on renderer chunk boundaries.
class OscillatorExcursions {
public:
    OscillatorExcursions(double headroom, double slew_per_second, std::uint64_t seed,
                         std::size_t leg_samples, std::size_t block_samples, double rate)
        : headroom_(headroom), slew_(slew_per_second), seed_(seed),
          block_samples_(block_samples), max_leg_(std::max<std::size_t>(1, leg_samples / block_samples_)),
          slot_samples_((4 * max_leg_ + 1) * block_samples_), rate_(rate) {}

    FrequencyPoint at(SampleIndex sample) const {
        if (slew_ == 0 || headroom_ == 0) return {};
        const auto event = excursion(sample / slot_samples_);
        auto local = sample % slot_samples_;
        if (local < event.first || local >= event.first + 4 * event.leg) return {};
        local -= event.first;
        const auto leg = local / event.leg;
        const auto u = double(local % event.leg) / double(event.leg);
        const auto seconds = double(event.leg) / rate_;
        constexpr std::array<double, 5> height{0, 1, 0, -1, 0};
        constexpr std::array<double, 4> area{0, .5, 1, .5};
        const auto slope = height[leg + 1] - height[leg];
        return {event.amplitude * (height[leg] + slope * u),
            event.amplitude * seconds * (area[leg] + u * (height[leg] + .5 * slope * u)),
            event.amplitude * slope / seconds};
    }

    template<class Visit>
    void visit_turns(SampleIndex last, Visit visit) const {
        if (slew_ == 0 || headroom_ == 0) return;
        for (SampleIndex slot = 0; slot <= last / slot_samples_; ++slot) {
            const auto event = excursion(slot);
            const auto base = slot * slot_samples_;
            for (std::size_t turn = 0; turn <= 4; ++turn) {
                const auto local = event.first + turn * event.leg;
                if (local > last - base) break;
                visit(base + local);
            }
        }
    }

private:
    struct Excursion {
        std::size_t first, leg;
        double amplitude;
    };

    Excursion excursion(SampleIndex slot) const {
        using channel_model::detail::random_process_mix;
        const auto bits = random_process_mix(seed_ ^ random_process_mix(slot));
        const auto half = max_leg_ / 2;
        const auto leg = (max_leg_ - static_cast<std::size_t>(bits % (half + 1))) * block_samples_;
        const auto available = (slot_samples_ - 4 * leg) / block_samples_;
        const auto first = static_cast<std::size_t>((bits >> 21) % (available + 1)) * block_samples_;
        const auto rate_fraction = .5 + .5 * double((bits >> 42) & 0xffff) / 65535.;
        const auto amplitude = std::min(headroom_, rate_fraction * slew_ * (double(leg) / rate_));
        return {first, leg, (bits >> 63) ? amplitude : -amplitude};
    }

    double headroom_, slew_;
    std::uint64_t seed_;
    std::size_t block_samples_, max_leg_, slot_samples_;
    double rate_;
};

class BoundedOscillatorCurve {
public:
    BoundedOscillatorCurve(double bound, double bias, double slew, std::uint64_t seed, const Profile& profile)
        : bias_(bias), rate_(profile.iq_rate_hz()),
          fast_(.25 * (bound - std::abs(bias)), .25 * slew, seed, profile.tone_samples() / 8,
                simulation_chunk_samples(profile), rate_),
          slow_(.75 * (bound - std::abs(bias)), .75 * slew, seed ^ 0x33b3723f129bd754ULL,
                profile.block_samples() / 4, simulation_chunk_samples(profile), rate_) {}

    FrequencyPoint at(SampleIndex sample) const {
        const auto baseline = FrequencyPoint{bias_, bias_ * (double(sample) / rate_), 0.};
        // Independent short disturbances ride on sustained drift across
        // several tones. The two slew and amplitude budgets sum to the cap.
        return baseline + fast_.at(sample) + slow_.at(sample);
    }

    template<class Visit>
    void visit_turns(SampleIndex last, const Visit& visit) const {
        fast_.visit_turns(last, visit);
        slow_.visit_turns(last, visit);
    }

private:
    double bias_, rate_;
    OscillatorExcursions fast_, slow_;
};

// Cubic Hermite interpolation of an integrated frequency over one ingest
// chunk. The analytic endpoints and rates agree across adjacent chunks.
struct IntegratedChunk {
    double initial = 0, step = 0, quadratic = 0, cubic = 0;

    double at(double index) const { return initial + index * (step + index * (quadratic + index * cubic)); }
    double derivative(double index) const { return step + index * (2. * quadratic + 3. * index * cubic); }
};

IntegratedChunk integrated_chunk(const DailyCurve& curve, SampleIndex offset, std::size_t count,
                                 double rate, double scale) {
    const auto first = double(offset) / rate;
    const auto after = (double(offset) + count) / rate;
    const auto initial = curve.integral(first) * scale;
    const auto mean_step = (curve.integral(after) * scale - initial) / count;
    const auto step = curve.at(first) * scale / rate;
    const auto last_step = curve.at(after) * scale / rate;
    return {initial, step, (3 * mean_step - 2 * step - last_step) / count,
            (step + last_step - 2 * mean_step) / (double(count) * count)};
}

IntegratedChunk integrated_chunk(const FrequencyPoint& point, double rate, double scale) {
    return {point.integral * scale, point.frequency * scale / rate,
        .5 * point.slew * scale / (rate * rate), 0.};
}

struct DeclaredOscillators {
    static constexpr std::uint64_t clock_seed_mask = 0xcdfd685a2eb87b85ULL;
    static constexpr std::uint64_t rf_seed_mask = 0x26c6b8795de02388ULL;

    SimulationOscillators settings;
    DailyCurve clock, rf, carrier;
    std::optional<BoundedOscillatorCurve> bounded_clock, bounded_rf_clock;
    double rf_scale, audio_scale;
    double independent_rf_slew_ppm = 0.;

    DeclaredOscillators(const SimulationOscillators& requested, const Profile& profile, std::uint64_t seed,
                        std::optional<std::uint64_t> common_rf_seed = {})
        : settings(requested),
          clock(oscillator_curve(settings.clock_bound_ppm, daily_wander(), seed ^ clock_seed_mask)),
          rf_scale(fraction_per_ppm * settings.shift_hz),
          audio_scale(fraction_per_ppm * profile.receive_audio_center_hz()) {
        const auto captured_rf_bound = captured_rf_ppm();
        const auto rf_seed = common_rf_seed.value_or(seed) ^ rf_seed_mask;
        const auto rf_clock = settings.shared_reference ? clock :
            oscillator_curve(captured_rf_bound, daily_wander(), rf_seed);
        rf = rf_clock.scaled(rf_scale);
        carrier = rf + clock.scaled(audio_scale);
        if (!settings.wander || !settings.carrier_slew_hz_per_second) return;

        const auto first = profile.position_begin();
        const auto last = first + profile.position_extent() - 1;
        const auto center = profile.receive_audio_center_hz();
        const auto hop = profile.hopping ? 6. * profile.bin_spacing_hz() : 0.;
        const auto audio_edge = std::max(std::abs(center + profile.position_hz(first)),
                                         std::abs(center + profile.position_hz(last))) + hop;
        // Allocate both clocks the same normalized slew using the full
        // oscillator ratings. External tuning changes the offset envelope.
        const auto envelope = declared_rf_ppm() * std::abs(rf_scale) +
            settings.clock_bound_ppm * audio_edge * fraction_per_ppm;
        const auto unit_slew = envelope > 0 ? *settings.carrier_slew_hz_per_second / envelope : 0.;
        const auto clock_slew = settings.clock_slew_ppm_per_second.value_or(unit_slew * settings.clock_bound_ppm);
        independent_rf_slew_ppm = settings.rf_slew_ppm_per_second.value_or(unit_slew * settings.rf_bound_ppm);
        const auto combined_slew = std::abs(rf_scale) *
            (settings.shared_reference ? clock_slew : independent_rf_slew_ppm) +
            audio_edge * fraction_per_ppm * clock_slew;
        if (combined_slew > *settings.carrier_slew_hz_per_second * (1. + 1.e-12))
            throw std::invalid_argument("Matrix reference slew exceeds its combined carrier allowance.");
        bounded_clock.emplace(settings.clock_bound_ppm, clock.bias, clock_slew,
                              seed ^ clock_seed_mask, profile);
        if (!settings.shared_reference)
            bounded_rf_clock.emplace(captured_rf_bound, rf_clock.bias, independent_rf_slew_ppm,
                                     rf_seed, profile);
    }

    bool daily_wander() const { return settings.wander && !settings.carrier_slew_hz_per_second; }
    bool has_independent_rf() const { return !settings.shared_reference && settings.rf_bound_ppm > 0 && rf_scale != 0; }
    double declared_rf_ppm() const {
        return settings.shared_reference ? settings.clock_bound_ppm : settings.rf_bound_ppm;
    }

    double captured_rf_ppm() const {
        const auto full = declared_rf_ppm();
        const auto scale = std::abs(rf_scale);
        if (settings.tuned_rf_error_hz && *settings.tuned_rf_error_hz < full * scale)
            return *settings.tuned_rf_error_hz / scale;
        return full;
    }

    // The existing IF stress uses one normalized trajectory for both
    // stages. Keep the IF contribution fixed as the converter changes
    // frequency (and possibly sign). External tuning contracts the
    // combined trajectory by the same fraction on every channel.
    double hop_ratio(double dial) const {
        const auto& m = settings;
        const double full = declared_rf_ppm() * rf_scale;
        if (full == 0.) return 0.;
        const auto converter = m.shift_hz - m.fhss_if_hz;
        const auto actual = dial + m.fhss_correction_hz - m.fhss_if_hz;
        return ((full - m.fhss_if_error_hz) * (actual / converter) + m.fhss_if_error_hz) / full;
    }

    IntegratedChunk rf_chunk(SampleIndex offset, std::size_t count, double rate) const {
        return bounded_clock ? integrated_chunk(rf_at(offset), rate, tau) :
            integrated_chunk(rf, offset, count, rate, tau);
    }

    FrequencyPoint rf_at(SampleIndex sample) const {
        const auto& curve = bounded_rf_clock ? *bounded_rf_clock : *bounded_clock;
        return curve.at(sample).scaled(rf_scale);
    }

    double maximum_excursion(double propagation_hz, bool full_rf_envelope) const {
        if (bounded_clock || full_rf_envelope) return std::abs(propagation_hz) +
            captured_rf_ppm() * std::abs(rf_scale) + settings.clock_bound_ppm * std::abs(audio_scale);
        return std::abs(carrier.bias + propagation_hz) + std::hypot(carrier.sine, carrier.cosine);
    }

    IntegratedChunk clock_chunk(SampleIndex offset, std::size_t count, double rate) const {
        const auto scale = rate * fraction_per_ppm;
        if (bounded_clock) return integrated_chunk(bounded_clock->at(offset), rate, scale);
        return integrated_chunk(clock, offset, count, rate, scale);
    }

    IntegratedChunk carrier_chunk(SampleIndex offset, std::size_t count, double rate, double propagation_hz,
                                  bool include_rf = true) const {
        if (bounded_clock) {
            auto value = bounded_clock->at(offset).scaled(audio_scale);
            if (include_rf) value = rf_at(offset) + value;
            return integrated_chunk(value + FrequencyPoint{propagation_hz, propagation_hz * (double(offset) / rate), 0},
                                    rate, tau);
        }
        auto shifted = include_rf ? carrier : clock.scaled(audio_scale);
        shifted.bias += propagation_hz;
        return integrated_chunk(shifted, offset, count, rate, tau);
    }

    SimulationOscillatorReport report(SampleIndex count, double rate) const {
        SimulationOscillatorReport result{
            .clock_bound_ppm = settings.clock_bound_ppm,
            .rf_bound_ppm = settings.shift_hz == 0 ? 0 : declared_rf_ppm(),
            .shift_hz = settings.shift_hz,
            .phase_rad_sqrt_s = settings.phase_rad_sqrt_s,
            .shared_reference = settings.shared_reference,
            .wander = settings.wander,
            .observed_samples = count,
            .carrier_slew_hz_per_second = settings.carrier_slew_hz_per_second,
            .tuned_rf_error_hz = settings.tuned_rf_error_hz ?
                std::optional{captured_rf_ppm() * std::abs(rf_scale)} : std::nullopt};
        if (count && bounded_clock) {
            const auto observe = [&](SampleIndex sample, bool first = false) {
                const auto clock_point = bounded_clock->at(sample);
                const auto rf_point = rf_at(sample);
                const auto common = rf_point + clock_point.scaled(audio_scale);
                const auto range = [first](double value, double& minimum, double& maximum) {
                    minimum = first ? value : std::min(minimum, value);
                    maximum = first ? value : std::max(maximum, value);
                };
                range(clock_point.frequency, result.minimum_clock_ppm, result.maximum_clock_ppm);
                range(rf_point.frequency, result.minimum_rf_hz, result.maximum_rf_hz);
                range(common.frequency, result.minimum_carrier_hz, result.maximum_carrier_hz);
                range(common.slew, result.minimum_carrier_slew_hz_per_second, result.maximum_carrier_slew_hz_per_second);
            };
            observe(0, true);
            bounded_clock->visit_turns(count - 1, observe);
            if (bounded_rf_clock) bounded_rf_clock->visit_turns(count - 1, observe);
            observe(count - 1);
        } else if (count) {
            const auto last = double(count - 1) / rate;
            const auto [clock_min, clock_max] = clock.extrema(last);
            const auto [rf_min, rf_max] = rf.extrema(last);
            const auto [carrier_min, carrier_max] = carrier.extrema(last);
            result.minimum_clock_ppm = clock_min;
            result.maximum_clock_ppm = clock_max;
            result.minimum_rf_hz = rf_min;
            result.maximum_rf_hz = rf_max;
            result.minimum_carrier_hz = carrier_min;
            result.maximum_carrier_hz = carrier_max;
        }
        return result;
    }

    double source_sample(SampleIndex index, double rate) const {
        const auto integral = bounded_clock ? bounded_clock->at(index).integral : clock.integral(double(index) / rate);
        return double(index) + integral * rate * fraction_per_ppm;
    }
};

Crypto wrong_key_fixture() {
    std::array<std::uint8_t, 64> serpent{}, aes{};
    serpent.fill(0x5a);
    aes.fill(0x93);
    return Crypto::from_independent_roots(serpent, aes);
}

struct CaptureLevel {
    SampleIndex first, after;
    double scale;
};

// The capture clock owns the gate, so independent source clock error cannot
// change the relay schedule. Integer sample periods avoid accumulated drift
// and do not allocate one event per cycle for long transmissions.
struct RelayCycleSamples {
    SampleIndex period, on, phase, origin;

    std::pair<bool, SampleIndex> segment(SampleIndex first) const {
        const auto relative = (first % period + period - origin % period) % period;
        const auto current = (relative + phase) % period;
        const bool active = current < on;
        return {active, active ? on - current : period - current};
    }
};

RelayCycleSamples relay_cycle_samples(const SimulationRelayCycle& cycle, double rate, double data_arrival) {
    // Doubles must resolve individual samples throughout a period. Leave
    // room for modular additions in the unsigned sample representation.
    constexpr double maximum = 0x1p52;
    const auto ticks = [rate](double seconds) {
        const double value = seconds * rate;
        if (!(std::isfinite(value) && value >= 0 && value <= maximum))
            throw std::invalid_argument("Matrix relay cycle exceeds the sample range");
        return static_cast<SampleIndex>(std::round(value));
    };
    if (!(std::isfinite(cycle.period_seconds) && std::isfinite(cycle.on_seconds) &&
          std::isfinite(cycle.phase_seconds) && cycle.period_seconds > 0 &&
          cycle.on_seconds > 0 && cycle.on_seconds < cycle.period_seconds &&
          cycle.phase_seconds >= 0 && cycle.phase_seconds < cycle.period_seconds))
        throw std::invalid_argument("Invalid Matrix relay cycle");
    const auto period = ticks(cycle.period_seconds);
    const auto on = ticks(cycle.on_seconds);
    const auto phase = ticks(cycle.phase_seconds);
    const double origin = data_arrival * rate;
    if (!(on > 0 && on < period && phase < period && std::isfinite(origin) && origin >= 0 && origin <= maximum))
        throw std::invalid_argument("Matrix relay cycle must retain distinct sample intervals");
    // Use the first sample at or after nominal DATA arrival, with the
    // same roundoff allowance used for DATA-relative capture intervals.
    const auto nearest = std::round(origin);
    const auto tolerance = std::min(.25, 8 * std::numeric_limits<double>::epsilon() * std::abs(origin));
    return {period, on, phase, static_cast<SampleIndex>(
        std::abs(origin - nearest) <= tolerance ? nearest : std::ceil(origin))};
}

template<class Event, class Scale>
std::vector<CaptureLevel> capture_levels(const std::vector<Event>& events, double rate,
                                         SampleIndex samples, Scale scale,
                                         std::optional<double> data_origin = {}) {
    if (events.size() > simulation_interval_limit)
        throw std::invalid_argument("Too many Matrix simulation stress intervals");
    std::vector<CaptureLevel> levels;
    levels.reserve(events.size());
    const auto boundary = [&](double seconds) {
        if (!data_origin) return std::ceil(seconds * rate);
        // Adjacent intervals can express a shared boundary as start + duration
        // or as a single start. Avoid extending by a sample due to roundoff
        // when adding the DATA origin lands almost exactly on the IQ grid.
        const auto sample = (*data_origin + seconds) * rate;
        const auto nearest = std::round(sample);
        const auto tolerance = std::min(.25, 8 * std::numeric_limits<double>::epsilon() * std::abs(sample));
        return std::abs(sample - nearest) <= tolerance ? nearest : std::ceil(sample);
    };
    for (const auto& event : events) {
        const auto [start, duration] = event.interval;
        const auto first = boundary(start);
        const auto after = boundary(start + duration);
        if (!(start >= 0 && duration > 0 && first < after &&
              static_cast<long double>(after) <= static_cast<long double>(samples)))
            throw std::invalid_argument("Matrix simulation stress interval must cover at least one sample inside the capture");
        levels.push_back({static_cast<SampleIndex>(first), static_cast<SampleIndex>(after), scale(event)});
    }
    std::ranges::sort(levels, {}, &CaptureLevel::first);
    for (std::size_t i = 1; i < levels.size(); ++i) {
        if (levels[i - 1].after > levels[i].first)
            throw std::invalid_argument("Matrix simulation stress intervals of the same kind overlap");
    }
    return levels;
}

double capture_level_at(const std::vector<CaptureLevel>& levels, std::size_t& next,
                        SampleIndex first, SampleIndex& after, double baseline) {
    while (next < levels.size() && levels[next].after <= first) ++next;
    if (next == levels.size()) return baseline;
    const auto& level = levels[next];
    if (first < level.first) {
        after = std::min(after, level.first);
        return baseline;
    }
    after = std::min(after, level.after);
    return level.scale;
}

double amplitude_scale(double level_db) {
    if (!(level_db >= -100 && level_db <= 100))
        throw std::invalid_argument("Matrix simulation stress level must be finite and between -100 and 100 dB");
    return std::pow(10., level_db / 20.);
}

// The long DATA source is piecewise periodic with an integer tone bin and a
// keyed phase. For each fractional interpolation phase, cache the response
// of the native sinc interpolator to those sinusoids. Only the short overlap
// across a tone boundary needs the individual taps.
const auto& long_tone_interpolation() {
    using Kernel = std::array<std::complex<double>, detail::interpolation_phases>;
    static const auto response = [] {
        std::vector<Kernel> result(grid_positions);
        const auto& phases = detail::iq_grid_phases();
        const auto& weights = detail::interpolation_table();
        for (unsigned position = 0; position < grid_positions; ++position) {
            const int bin = first_bin + int(position);
            for (std::size_t phase = 0; phase < weights.size(); ++phase) {
                for (std::size_t tap = 0; tap < detail::interpolation_taps; ++tap) {
                    const auto phase_index = (unsigned(bin) * unsigned(int(tap) - detail::interpolation_left)) &
                                            (cell_samples - 1u);
                    result[position][phase] += phases[phase_index] * weights[phase][tap];
                }
            }
        }
        return result;
    }();
    return response;
}

struct PowerWord {
    SampleIndex begin, end;
    detail::PowerEnvelope envelope;
};

class LongSource {
public:
    LongSource(const Profile& profile, const Crypto& key, std::uint64_t first_ordinal,
               std::optional<std::uint64_t> utc_opening, std::span<const std::uint16_t> payloads,
               std::span<const SimulationDataOutage> outages, std::stop_token stop,
               AveragePower courtesy = AveragePower::full, std::vector<PowerWord>* power_words = nullptr)
        : profile_(profile), layout_(profile.dwell_layout()), first_ordinal_(first_ordinal),
          extent_(profile.word_offset(first_ordinal, payloads.size())), tone_samples_(profile.tone_samples()),
          transition_samples_(detail::transition_support(profile)),
          edge_samples_(profile.smooth_tones() ? detail::train_edge_samples(profile, profile.iq_rate()) : 0),
          interpolate_phases_(profile.sub9()), phases_(detail::iq_grid_phases()),
          response_(long_tone_interpolation()) {
        // The bounded message needs one selected tone per transmitted
        // symbol. Share this small immutable table instead of re-deriving the
        // full keyed codebook independently on each render lane.
        if (profile.tone_count() && payloads.size() > tones_.max_size() / profile.tone_count())
            throw std::length_error("Matrix simulation tone table exceeds the platform range");
        tones_.resize(profile.tone_count() * payloads.size(), detail::simulation_muted_tone);
        if (profile.guarded_hops()) fades_.reserve(payloads.size());
        for (std::size_t word = 0; word < payloads.size(); ++word) {
            execution::checkpoint();
            if (stop.stop_requested()) throw std::runtime_error("Matrix simulation cancelled");
            if (profile.guarded_hops())
                fades_.push_back(profile.train_fades(first_ordinal + word * profile.address_step(),
                                                      detail::data_neighbors(payloads, word)));
            if (payloads[word] == quiet_transmit_slot) continue;
            const auto schedule = detail::transmission_word_schedule(profile, key, first_ordinal, word, utc_opening);
            const auto selected = payloads[word] ^ schedule.word_mask;
            // Build the compact render table in physical order. Both CPU
            // and device paths apply channel outages after this permutation.
            const auto group = detail::interleaved_group(profile, payloads, word);
            const auto first = (group ? group->first : word) * profile.tone_count();
            for (std::size_t i = 0; i < schedule.tones.size(); ++i) {
                const auto& tone = schedule.tones[i];
                const auto index = group ? profile.mfsk_interleaved_tone(word - group->first, i, group->depth) : i;
                tones_[first + index] = tone.position[selected] | (std::uint32_t(tone.phase_quarters) << tone_phase_shift);
            }
        }
        // Match playback's envelope phase at each physical word boundary.
        // The first tone can come from a different logical word, and an
        // outage affects the path only after the envelope has been chosen.
        if (power_words) {
            for (std::size_t word = 0; word < payloads.size(); ++word) {
                if (payloads[word] == quiet_transmit_slot) continue;
                const auto phase = std::uint8_t((tones_[word * profile.tone_count()] >> tone_phase_shift) & 3u);
                power_words->push_back({profile.word_offset(first_ordinal, word),
                    profile.word_offset(first_ordinal, word + 1), {courtesy, phase}});
            }
        }
        for (const auto& outage : outages) {
            const auto first = outage.word_index * profile.tone_count() + outage.first_tone;
            auto affected = std::span(tones_).subspan(first, outage.tone_count);
            if (profile.smooth_tones()) {
                // Obstruction follows emission. Retain the transmitted tone
                // so neighboring glides do not acquire artificial train edges.
                for (auto& tone : affected)
                    if (tone != detail::simulation_muted_tone) tone |= detail::simulation_outage_flag;
            } else {
                std::ranges::fill(affected, detail::simulation_muted_tone);
            }
        }
    }

    std::complex<double> sample(double index) const {
        if (index < 0 || index >= extent_ + detail::fractional_support_samples) return {};
        auto center = static_cast<std::uint64_t>(index);
        const auto fraction = index - static_cast<double>(center);
        if (fraction == 0) return integer_sample(center);
        const auto position = fraction * detail::interpolation_phases;
        if (interpolate_phases_) {
            // A phase table step is 1.53 ms at 2.56 samples/s. Resolve the
            // Sub9 echo delay within each step rather than rounding to it.
            const auto phase = static_cast<std::size_t>(position);
            const auto weight = position - phase;
            const auto value = fractional_sample(center, phase);
            if (weight == 0.) return value;
            const auto after = phase + 1;
            const auto next = after < detail::interpolation_phases ? fractional_sample(center, after) :
                integer_sample(center + 1);
            return value + weight * (next - value);
        }
        auto phase = static_cast<std::size_t>(std::lround(position));
        if (phase == detail::interpolation_phases) {
            ++center;
            phase = 0;
        }
        return fractional_sample(center, phase);
    }

    detail::SimulationVulkanSource device_source() const {
        return {extent_, tone_samples_, tones_, phases_, response_};
    }

private:
    std::complex<double> fractional_sample(std::uint64_t center, std::size_t phase) const {
        const auto local = center % tone_samples_;
        const auto right = detail::interpolation_taps - detail::interpolation_left - 1;
        if (center < extent_) {
            if (profile_.guarded_hops()) {
                // Packed FHSS inserts address-dependent spacing between dwell
                // groups, and its edge/train ramps are not represented by
                // fhss_gain(). Reuse the sinusoid response only when every
                // sinc tap is inside one actual, flat tone placement.
                const auto position = layout_.locate(first_ordinal_, center);
                const auto word = position.group / layout_.groups;
                const auto group = position.group % layout_.groups;
                const auto first = group * layout_.tones;
                const auto count = std::min<std::uint64_t>(layout_.tones, profile_.tone_count() - first);
                const auto flat = position.slot ? 0 : profile_.flat_offset();
                const auto end = flat + count * tone_samples_;
                if (word < fades_.size() && position.sample >= flat && position.sample < end) {
                    const auto tone_offset = position.sample - flat;
                    const auto within_tone = tone_offset % tone_samples_;
                    if (within_tone >= detail::interpolation_left + transition_samples_ &&
                        tone_samples_ - within_tone > right + transition_samples_) {
                        const auto ordinal = first_ordinal_ + word * profile_.address_step();
                        const auto word_local = layout_.offset(group, ordinal) + position.sample;
                        const auto length = layout_.offset(layout_.groups, ordinal);
                        const auto ramp = profile_.ramp_samples();
                        const bool train_is_flat =
                            (!fades_[word].previous || word_local >= ramp + detail::interpolation_left) &&
                            (!fades_[word].next ||
                             (length > word_local && length - 1 - word_local >= ramp + right));
                        if (train_is_flat) {
                            const auto tone_index = first + tone_offset / tone_samples_;
                            const auto tone = tones_[word * profile_.tone_count() + tone_index];
                            if (tone_is_silent(tone)) return {};
                            return oscillator(tone, within_tone) * response_[tone & tone_position_mask][phase];
                        }
                    }
                }
            } else {
                // The cached sinusoid response is valid only when the complete
                // sinc aperture lies on the flat part of a rolling FHSS
                // envelope. At a ramp or quiet edge use the actual taps.
                bool inside_tone = local >= detail::interpolation_left + transition_samples_ &&
                    tone_samples_ - local > right + transition_samples_;
                if (inside_tone && profile_.smooth_tones()) {
                    const auto index = center / tone_samples_;
                    if (local < detail::interpolation_left + edge_samples_ &&
                        (!index || tones_[index - 1] == detail::simulation_muted_tone))
                        inside_tone = false;
                    if (tone_samples_ - local <= right + edge_samples_ &&
                        (index + 1 == tones_.size() || tones_[index + 1] == detail::simulation_muted_tone))
                        inside_tone = false;
                }
                const bool flat_envelope = inside_tone && (!profile_.fhss.enabled() ||
                     (profile_.fhss_gain((center - detail::interpolation_left) % profile_.block_samples()) == 1.f &&
                     profile_.fhss_gain((center + right) % profile_.block_samples()) == 1.f));
                if (flat_envelope) {
                    const auto tone = tone_at(center);
                    if (tone_is_silent(tone)) return {};
                    return oscillator(tone, center) * response_[tone & tone_position_mask][phase];
                }
            }
        }
        std::complex<double> value{};
        const auto& weights = detail::interpolation_table()[phase];
        for (std::size_t tap = 0; tap < detail::interpolation_taps; ++tap) {
            const auto coordinate = std::int64_t(center) + int(tap) - detail::interpolation_left;
            if (coordinate >= 0)
                value += integer_sample(static_cast<std::uint64_t>(coordinate)) * weights[tap];
        }
        return value;
    }

    static constexpr unsigned tone_phase_shift = 9;
    static constexpr std::uint32_t tone_position_mask = (1u << tone_phase_shift) - 1u;
    static_assert(grid_positions <= tone_position_mask + 1);
    std::uint32_t tone_at(std::uint64_t sample) const { return tones_[sample / tone_samples_]; }
    static constexpr bool tone_is_silent(std::uint32_t tone) {
        return tone == detail::simulation_muted_tone || (tone & detail::simulation_outage_flag) != 0;
    }

    std::complex<double> oscillator(std::uint32_t tone, std::uint64_t sample) const {
        // All supported tones have integral cycles per placement, so the
        // phase table starts each placement at its keyed quarter turn.
        const auto phase_index = (unsigned(first_bin + int(tone & tone_position_mask)) * unsigned(sample) +
                                 (tone >> tone_phase_shift) * (cell_samples / 4u)) & (cell_samples - 1u);
        return phases_[phase_index];
    }

    std::complex<double> transition_rotation(std::uint32_t before, std::uint32_t after,
                                             bool following, unsigned distance) const {
        const auto delta = int(after & tone_position_mask) - int(before & tone_position_mask);
        const auto quarters = int((after >> tone_phase_shift) & 3u) - int((before >> tone_phase_shift) & 3u);
        if (profile_.coded_mfsk) return detail::mfsk_rotation(before & tone_position_mask, after & tone_position_mask,
                                                              profile_.tone_samples(), quarters, following, distance);
        const detail::ToneGlide glide(profile_, before & tone_position_mask, after & tone_position_mask, quarters,
                                      profile_.iq_rate());
        return std::polar(1., detail::glide_phase(delta, glide, following, distance,
                                                 profile_.bin_spacing_hz(), profile_.iq_rate()));
    }

    double edge_gain(unsigned distance) const {
        if (profile_.coded_mfsk) return detail::mfsk_edge_gain(distance);
        return distance >= edge_samples_ ? 1. :
            .5 - .5 * std::cos(std::numbers::pi * distance / (edge_samples_ - 1));
    }

    std::complex<double> shaped_oscillator(std::uint32_t tone, std::size_t index, std::uint64_t local,
                                           bool previous, bool next, bool taper) const {
        auto value = oscillator(tone, local);
        if (local < std::max(transition_samples_, edge_samples_)) {
            previous = previous && index && tones_[index - 1] != detail::simulation_muted_tone;
            if (previous && local < transition_samples_)
                value *= transition_rotation(tones_[index - 1], tone, true, static_cast<unsigned>(local));
            else if (!previous && taper)
                value *= edge_gain(static_cast<unsigned>(local));
        }
        const auto remaining = tone_samples_ - local;
        if (remaining <= std::max(transition_samples_, edge_samples_)) {
            next = next && index + 1 < tones_.size() && tones_[index + 1] != detail::simulation_muted_tone;
            if (next && remaining < transition_samples_)
                value *= transition_rotation(tone, tones_[index + 1], false, static_cast<unsigned>(remaining));
            else if (!next && taper)
                value *= edge_gain(static_cast<unsigned>(remaining - 1));
        }
        return value;
    }

    std::complex<double> integer_sample(std::uint64_t coordinate) const {
        if (coordinate >= extent_) return {};
        if (profile_.guarded_hops()) {
            // Random-access sources used by overlap and false-admission
            // simulations must follow the same guarded dwell layout as
            // modulate_into, including the keyed edge ramps.
            const auto position = layout_.locate(first_ordinal_, coordinate);
            const auto word = position.group / layout_.groups;
            const auto first = position.group % layout_.groups * layout_.tones;
            const auto count = std::min<std::uint64_t>(layout_.tones, profile_.tone_count() - first);
            const auto group = position.group % layout_.groups;
            const auto ramp = profile_.ramp_samples();
            const auto local = position.sample;
            const auto flat = position.slot ? 0 : profile_.flat_offset();
            const auto end = flat + count * tone_samples_;
            const auto begin_edge = position.slot ? 0 : flat - ramp;
            const auto end_edge = position.slot + 1 == layout_.slots ? end + ramp : end;
            if (local < begin_edge || local >= end_edge) return {};
            std::size_t tone_index, phase_sample;
            double gain = 1.;
            if (local < flat) {
                tone_index = first;
                phase_sample = (cell_samples - (flat - local) % cell_samples) % cell_samples;
            } else if (local < end) {
                tone_index = first + (local - flat) / tone_samples_;
                phase_sample = (local - flat) % tone_samples_;
            } else {
                tone_index = first + count - 1;
                phase_sample = (local - end) % cell_samples;
            }
            if (!position.slot && local - begin_edge < ramp)
                gain = .5 - .5 * std::cos(std::numbers::pi * double(local - begin_edge) / double(ramp - 1));
            if (position.slot + 1 == layout_.slots && end_edge - 1 - local < ramp)
                gain *= .5 + .5 * std::cos(std::numbers::pi * double(local - (end_edge - ramp)) / double(ramp - 1));
            // A quiet neighboring word can start or stop a train inside a
            // physical dwell. Its taper spans the word boundary and may
            // cross multiple short tone groups.
            if (fades_[word].previous || fades_[word].next) {
                const auto ordinal = first_ordinal_ + word * profile_.address_step();
                const auto word_local = layout_.offset(group, ordinal) + local;
                if (fades_[word].previous && word_local < ramp)
                    gain *= .5 - .5 * std::cos(std::numbers::pi * double(word_local) / double(ramp - 1));
                if (fades_[word].next) {
                    const auto length = layout_.offset(layout_.groups, ordinal);
                    if (length - 1 - word_local < ramp)
                        gain *= .5 - .5 * std::cos(std::numbers::pi * double(length - 1 - word_local) / double(ramp - 1));
                }
            }
            const auto tone = tones_[word * profile_.tone_count() + tone_index];
            if (tone_is_silent(tone)) return {};
            if (profile_.smooth_tones() && local >= flat && local < end)
                return shaped_oscillator(tone, word * profile_.tone_count() + tone_index, phase_sample,
                    tone_index > first || position.slot != 0,
                    tone_index + 1 < first + count || position.slot + 1 != layout_.slots, false) * gain;
            return oscillator(tone, phase_sample) * gain;
        }
        const auto tone = tone_at(coordinate);
        if (tone_is_silent(tone)) return {};
        const auto value = profile_.smooth_tones()
            ? shaped_oscillator(tone, coordinate / tone_samples_, coordinate % tone_samples_, true, true, true)
            : oscillator(tone, coordinate);
        return profile_.fhss.enabled() ? value * double(profile_.fhss_gain(coordinate % profile_.block_samples())) : value;
    }

    Profile profile_;
    Profile::DwellLayout layout_;
    std::uint64_t first_ordinal_, extent_, tone_samples_;
    unsigned transition_samples_, edge_samples_;
    bool interpolate_phases_;
    const std::array<std::complex<double>, cell_samples>& phases_;
    const std::vector<std::array<std::complex<double>, detail::interpolation_phases>>& response_;
    std::vector<std::uint32_t> tones_;
    std::vector<DataNeighbors> fades_;
};

struct RenderedSource {
    std::vector<Sample> samples;
    std::vector<PowerWord> power_words;
    std::span<const SimulationInterval> full_drive;
    double sample_seconds = 0;
    std::optional<LongSource> long_source;
    // The independent carrier is added before propagation, including in
    // random-access and streamed sources. Quiet placeholders remain silent.
    std::shared_ptr<const CarrierWaveform> carrier;
    std::vector<std::pair<SampleIndex, SampleIndex>> carrier_quiet;
    double carrier_ramp = 0;
    SampleIndex data_start = 0;
    SampleIndex physical_end = 0;
    SampleIndex horizon = 0; // Includes logical DATA quiet slots, not stored zeros.

    std::complex<double> sample(double index) const {
        auto value = composite(index);
        if (power_words.empty()) return value;
        // The envelope belongs to the emission, including each delayed
        // copy. Keep the same phase tag and normalized word time as audio.
        const auto it = std::upper_bound(power_words.begin(),power_words.end(),index,
            [](double t,const PowerWord& w) {return t < double(w.begin);});
        const auto& word = it == power_words.begin() ? *it : *std::prev(it);
        const auto reduced = word.envelope.gain(index - double(word.begin),double(word.end - word.begin));
        if (full_drive.empty()) return value * reduced;
        const double t = (index - double(data_start)) * sample_seconds;
        const auto next = std::upper_bound(full_drive.begin(),full_drive.end(),t,
            [](double at,const SimulationInterval& w) {return at < w.start_seconds;});
        if (next == full_drive.begin()) return value * reduced;
        const auto& clear = *std::prev(next);
        const double left = t - clear.start_seconds, right = clear.duration_seconds - left;
        if (right <= 0) return value * reduced;
        const double edge = clear.start_seconds == 0 ? right : std::min(left,right);
        return value * detail::smooth_power_mix(reduced,1.,std::min(1.,edge/detail::power_transition_seconds));
    }

    std::complex<double> composite(double index) const {
        auto value = long_source ? long_source->sample(index) : detail::sample_bandlimited(samples, index);
        if (!carrier || index < 0 || index >= double(physical_end)) return value;
        double gain = 1;
        if (!carrier_quiet.empty()) {
            const auto next = std::upper_bound(carrier_quiet.begin(), carrier_quiet.end(), index,
                [](double position, const auto& interval) { return position < double(interval.first); });
            if (next != carrier_quiet.begin() && index < double(std::prev(next)->second)) return value;
            const auto ramp = [](double t) {
                t = std::clamp(t, 0., 1.);
                return .5 - .5 * std::cos(std::numbers::pi * t);
            };
            if (next != carrier_quiet.begin())
                gain *= ramp((index - double(std::prev(next)->second)) / carrier_ramp);
            if (next != carrier_quiet.end())
                gain *= ramp((double(next->first) - index) / carrier_ramp);
        }
        return value + gain * carrier->sample(index - double(data_start));
    }
};

class FalseAdmissionSource {
public:
    FalseAdmissionSource(const Profile& profile, UtcTime first, std::uint64_t seed, bool lead_in,
                         unsigned quiet_slots)
        : profile_(profile), start_(first), next_(first), random_(seed ^ 0x9eba71695befc421ULL),
          lead_in_(lead_in), quiet_slots_(quiet_slots) {}

    void prepare(double first, double last, std::stop_token stop) {
        while (!bursts_.empty() && after(bursts_.front()) + detail::fractional_support_samples < first)
            bursts_.pop_front();
        while (sample_at(next_) <= last + detail::fractional_support_samples) {
            execution::checkpoint();
            if (stop.stop_requested()) throw std::runtime_error("Matrix simulation cancelled");
            std::array<std::uint16_t, 3> random_words;
            for (auto& word : random_words) word = static_cast<std::uint16_t>(random_() % words);
            const auto random_size = lead_in_ ? 1 : std::size_t(1 + random_() % random_words.size());
            const auto payloads = lead_in_ && send_lead_in_ ? acquisition_words() :
                std::span<const std::uint16_t>(random_words).first(random_size);
            send_lead_in_ = !send_lead_in_;
            const auto first_sample = sample_at(next_);
            const auto opening = utc_opening_address(next_, profile_);
            const auto first_ordinal = utc_transmit_word_address(profile_, next_, 0);
            const auto gap = quiet_slots_ + (lead_in_ ? 0 : random_() % 3);
            const auto elapsed = profile_.word_offset(first_ordinal, payloads.size() + gap);
            const auto tick = profile_.iq_sample_period_ns();
            if (elapsed > static_cast<std::uint64_t>((UtcTime::max() - next_).count() / tick))
                throw std::length_error("Matrix false-admission UTC source horizon overflows");
            next_ = utc_data_start_at_or_after(next_ + std::chrono::nanoseconds(elapsed * tick), profile_);
            // After a front-end hiatus, skip schedules that cannot contribute
            // even an interpolation tail to the requested slab.
            if (first_sample + profile_.word_offset(first_ordinal, payloads.size()) +
                detail::fractional_support_samples < first) continue;
            bursts_.emplace_back(first_sample, payloads.size(), profile_, key_, first_ordinal, opening, payloads, stop);
        }
    }

    std::complex<double> sample(double index) const {
        // Consecutive bursts are separated by at least one word. An aperture's
        // bounded sinc support can therefore intersect only one burst.
        const auto next = std::ranges::upper_bound(bursts_, index, {}, &Burst::first);
        if (next == bursts_.begin()) return {};
        const auto& burst = *std::prev(next);
        if (index < after(burst) + detail::fractional_support_samples)
            return burst.waveform.sample(index - burst.first);
        return {};
    }

    void advance(double through, std::optional<double> in_band_since) {
        for (auto& burst : bursts_) {
            auto complete_words = burst.counted;
            while (complete_words < burst.words && burst.point(complete_words + 1, profile_) <= through)
                ++complete_words;
            transmitted_words_ += complete_words - burst.counted;
            if (in_band_since) {
                auto eligible = burst.counted;
                while (eligible < complete_words && burst.point(eligible, profile_) < *in_band_since) ++eligible;
                if (complete_words > eligible) in_band_words_ += complete_words - eligible;
            }
            burst.counted = complete_words;
        }
    }

    std::uint64_t transmitted_words() const { return transmitted_words_; }
    std::uint64_t in_band_words() const { return in_band_words_; }

private:
    struct Burst {
        Burst(double start, std::size_t count, const Profile& profile, const Crypto& key, std::uint64_t ordinal,
              std::uint64_t opening, std::span<const std::uint16_t> payloads, std::stop_token stop)
            : first(start), address(ordinal), words(count), waveform(profile, key, ordinal, opening, payloads, {}, stop) {}
        double point(std::size_t word, const Profile& profile) const {
            return first + profile.word_offset(address, word);
        }
        double first;
        std::uint64_t address;
        std::size_t words, counted = 0;
        LongSource waveform;
    };

    double sample_at(UtcTime time) const { return double((time - start_).count()) / profile_.iq_sample_period_ns(); }
    double after(const Burst& burst) const { return burst.point(burst.words, profile_); }

    const Profile& profile_;
    UtcTime start_, next_;
    std::mt19937_64 random_;
    const Crypto key_ = Crypto::temporary();
    const bool lead_in_;
    const unsigned quiet_slots_;
    bool send_lead_in_ = true;
    std::uint64_t transmitted_words_ = 0, in_band_words_ = 0;
    std::deque<Burst> bursts_;
};

std::vector<SimulationImpulse> false_admission_impulses(double seconds, double iq_rate, std::uint64_t seed,
                                                       FalseAdmissionReport& report) {
    std::mt19937_64 random(seed ^ 0x173d26d9b258bf64ULL);
    report.interference = static_cast<FalseAdmissionInterference>(random() % 3);
    const auto count = report.interference == FalseAdmissionInterference::many ? 24u + unsigned(random() % 41) :
        report.interference == FalseAdmissionInterference::few ? 1u + unsigned(random() % 5) : 0u;
    // Split the horizon into disjoint time bands. The event position within
    // each band is random, with no overlap after rounding to IQ samples.
    const auto samples = static_cast<SampleIndex>(std::floor(seconds * iq_rate));
    const auto bands = std::min<SampleIndex>(count, samples);
    std::uniform_real_distribution<double> unit(0., 1.);
    std::vector<SimulationImpulse> impulses;
    impulses.reserve(static_cast<unsigned>(bands));
    for (unsigned i = 0; i < bands; ++i) {
        const auto first = i * samples / bands;
        const auto end = (i + 1) * samples / bands;
        const auto nominal_length = static_cast<SampleIndex>(std::ceil(iq_rate * (.0005 + .0495 * unit(random))));
        const auto length = std::clamp<SampleIndex>(nominal_length, 1, end - first);
        const auto start = first + random() % (1 + end - first - length);
        const double excess_db = 12. + 28. * unit(random);
        // Use times in the interiors of the integer sample rounding bins.
        impulses.push_back({{(double(start) - (start ? .25 : 0.)) / iq_rate, double(length) / iq_rate}, excess_db});
    }
    report.impulses = static_cast<unsigned>(impulses.size());
    return impulses;
}

class RadioRestart {
public:
    RadioRestart(const SimulationRadioRestart& requested, const DeclaredOscillators& oscillator,
                 const Profile& profile, const RenderedSource& source, std::size_t data_end, std::uint64_t seed)
        : rate_(profile.iq_rate_hz()), rf_scale_(oscillator.rf_scale), audio_scale_(oscillator.audio_scale),
          first_(source.data_start + std::ceil(requested.start_seconds * rate_)),
          after_(source.data_start + std::ceil((requested.start_seconds + requested.duration_seconds) * rate_)) {
        if (!(requested.start_seconds > 0. && requested.duration_seconds > 0. &&
              first_ < after_ && after_ < data_end))
            throw std::invalid_argument("Matrix radio restart must leave DATA on both sides of its outage");
        std::mt19937_64 phase_random(seed ^ 0x3d6ce2ea58ed6c41ULL);
        restart_phase_ = tau * std::generate_canonical<double, 53>(phase_random);
        const auto& model = oscillator.settings;
        if (model.shared_reference || model.rf_bound_ppm == 0. || rf_scale_ == 0.) {
            if (requested.before_fraction != 0. || requested.after_fraction != 0.)
                throw std::invalid_argument("Matrix radio restart needs an independent RF reference for a frequency change; use zero fractions for a phase-only restart");
            return;
        }
        if (oscillator.daily_wander())
            throw std::invalid_argument("Matrix radio restart requires a bounded or stationary oscillator model");
        if (!(std::abs(requested.before_fraction) <= 1. && std::abs(requested.after_fraction) <= 1.))
            throw std::invalid_argument("Matrix radio restart fractions must be between -1 and 1");
        before_rf_.emplace(model.rf_bound_ppm, requested.before_fraction * model.rf_bound_ppm,
                           oscillator.independent_rf_slew_ppm, seed ^ 0x95e6b19ce0024c17ULL, profile);
        after_rf_.emplace(model.rf_bound_ppm, requested.after_fraction * model.rf_bound_ppm,
                          oscillator.independent_rf_slew_ppm, seed ^ 0x2edaf2feee202739ULL, profile);
    }

    bool replaces_rf() const { return before_rf_.has_value(); }

    std::complex<double> sample(const RenderedSource& source, double index, double rf_ratio) const {
        if (index < 0. || (index >= first_ && index < after_)) return {};
        const auto value = source.sample(index);
        if (index >= after_) {
            const auto phase = after_rf_ ? tau * rf_point(*after_rf_, index - after_).integral : 0.;
            return value * std::polar(1., restart_phase_ + rf_ratio * phase);
        }
        if (!before_rf_) return value;
        return value * std::polar(1., tau * rf_point(*before_rf_, index).integral * rf_ratio);
    }

    void describe(SimulationOscillatorReport& report, double last_source_sample, const RenderedSource& source,
                  const auto& ratio_at) const {
        report.radio_restart.emplace();
        report.radio_restart->start_seconds = (first_ - source.data_start) / rate_;
        report.radio_restart->duration_seconds = (after_ - first_) / rate_;
        if (!before_rf_) return;
        report.radio_restart->rf_before_hz = rf_point(*before_rf_, first_).frequency * ratio_at(first_ - 1);
        report.radio_restart->rf_after_hz = rf_point(*after_rf_, 0.).frequency * ratio_at(after_);
        if (!report.observed_samples) return;
        const auto before = rf_point(*before_rf_, 0.).frequency;
        double low = before, high = before;
        const auto observe = [&](const BoundedOscillatorCurve& curve, double count) {
            const auto record = [&](double index) {
                const auto frequency = rf_point(curve, index).frequency;
                low = std::min(low, frequency);
                high = std::max(high, frequency);
            };
            curve.visit_turns(static_cast<std::size_t>(count), record);
            record(0.);
            record(count);
        };
        observe(*before_rf_, std::min(first_, last_source_sample));
        if (last_source_sample >= after_) observe(*after_rf_, last_source_sample - after_);
        report.minimum_rf_hz = low;
        report.maximum_rf_hz = high;
        report.carrier_ranges_are_bounds = true;
        // The clock and independent RF extrema need not coincide. Bound
        // their combined excursion without reporting the reset as slew.
        report.minimum_carrier_hz = low + report.minimum_clock_ppm * audio_scale_;
        report.maximum_carrier_hz = high + report.maximum_clock_ppm * audio_scale_;
        if (report.carrier_slew_hz_per_second) {
            report.minimum_carrier_slew_hz_per_second = -*report.carrier_slew_hz_per_second;
            report.maximum_carrier_slew_hz_per_second = *report.carrier_slew_hz_per_second;
        }
    }

private:
    FrequencyPoint rf_point(const BoundedOscillatorCurve& curve, double index) const {
        const auto whole = static_cast<std::size_t>(index);
        const auto elapsed = (index - double(whole)) / rate_;
        auto point = curve.at(whole);
        point.integral += (point.frequency + .5 * point.slew * elapsed) * elapsed;
        point.frequency += point.slew * elapsed;
        return point.scaled(rf_scale_);
    }

    double rate_, rf_scale_, audio_scale_, first_, after_, restart_phase_ = 0.;
    std::optional<BoundedOscillatorCurve> before_rf_, after_rf_;
};

// The baseband source already contains each mute. Model its RF return
// separately because the direct path and echo can cross it at different times.
class DataOutageRestarts {
public:
    DataOutageRestarts(const DeclaredOscillators& oscillator, const Profile& profile, const RenderedSource& source,
                       std::uint64_t first_ordinal,
                       std::span<const SimulationDataOutage> outages, std::uint64_t seed)
        : oscillator_(oscillator), rate_(profile.iq_rate_hz()) {
        using channel_model::detail::random_process_mix;
        for (const auto& outage : outages) {
            if (!outage.phase_resets_on_return()) continue;
            const auto word = source.data_start + profile.word_offset(first_ordinal, outage.word_index);
            const auto returning_tone = outage.first_tone + outage.tone_count;
            const auto ordinal = first_ordinal + outage.word_index * profile.address_step();
            auto return_start = profile.tone_offset(returning_tone, ordinal);
            // The first tone of a guarded dwell starts with a ramp. Keep the
            // phase change in the muted interval before that ramp. The phase
            // table changes only at cell boundaries, including when a dwell
            // or its guard is shorter than a cell.
            if (profile.guarded_hops()) {
                const auto group = profile.tones_per_hop();
                if (returning_tone % group == 0)
                    return_start = profile.group_envelope(returning_tone / group, ordinal).begin;
            }
            const auto after = (word + return_start) / cell_samples * cell_samples;
            const auto event_seed = random_process_mix(seed ^ random_process_mix(outage.word_index));
            std::mt19937_64 phase_random(event_seed ^ 0x508c34718a82c13dULL);
            auto& event = events_.emplace_back(after, tau * (std::generate_canonical<double, 53>(phase_random) - .5));
            if (outage.return_rf_fraction && oscillator_.has_independent_rf()) {
                const auto bound = oscillator_.captured_rf_ppm();
                event.curve.emplace(bound, *outage.return_rf_fraction * bound, oscillator_.independent_rf_slew_ppm,
                                    event_seed ^ 0xea45dc2d73892571ULL, profile);
                replaces_rf_ = true;
            }
        }
        std::ranges::sort(events_, {}, &Event::after);
        std::optional<std::size_t> latest_curve;
        for (std::size_t i = 0; i < events_.size(); ++i) {
            if (events_[i].curve) latest_curve = i;
            events_[i].latest_curve = latest_curve;
        }
    }

    bool replaces_rf() const { return replaces_rf_; }

    // A hopping outage return needs the full RF integral before phase
    // reduction. Its independent restart phase stays in radians.
    double hopping_phase(double index, double ratio) const {
        const auto sample = static_cast<std::size_t>(index);
        const auto next = std::ranges::upper_bound(events_, sample, {}, &Event::after);
        const auto phase = next == events_.begin() ? 0. : std::prev(next)->phase;
        return phase + ratio * integrated_chunk(rf_at(sample, next), rate_, tau).at(index - double(sample));
    }

    void fill(std::size_t first, std::span<detail::SimulationSourcePhase> coefficients) const {
        auto next = std::ranges::upper_bound(events_, first, {}, &Event::after);
        for (auto& cell : coefficients) {
            while (next != events_.end() && next->after <= first) ++next;
            const auto point = integrated_chunk(rf_at(first, next), rate_, tau);
            const auto phase = next == events_.begin() ? 0. : std::prev(next)->phase;
            cell = {std::remainder(point.initial, tau) + phase, point.step, point.quadratic};
            first += cell_samples;
        }
    }

    void describe(SimulationOscillatorReport& report, std::size_t last) const {
        if (!replaces_rf()) return;
        auto low = rf_at(0, events_.begin()).frequency;
        auto high = low;
        const auto observe_segment = [&](auto next, std::size_t start, std::size_t end,
                                         const std::optional<BoundedOscillatorCurve>& curve) {
            const auto observe = [&](std::size_t local) {
                const auto hz = rf_at(start + local, next).frequency;
                low = std::min(low, hz);
                high = std::max(high, hz);
            };
            observe(0);
            if (curve) curve->visit_turns(end - start, observe);
            observe(end - start);
        };
        std::size_t start = 0;
        auto next = events_.begin();
        const auto* curve = &oscillator_.bounded_rf_clock;
        for (auto event = events_.begin(); event != events_.end() && event->after <= last; ++event) {
            if (!event->curve) continue;
            observe_segment(next, start, event->after, *curve);
            start = event->after;
            next = std::next(event);
            curve = &event->curve;
        }
        observe_segment(next, start, last, *curve);
        report.minimum_rf_hz = low;
        report.maximum_rf_hz = high;
        report.carrier_ranges_are_bounds = true;
        // Neither the independent RF edges nor the shared clock dominate at
        // coincident times. Sum their extrema for the combined excursion bound.
        const auto clock = std::minmax({report.minimum_clock_ppm * oscillator_.audio_scale,
                                        report.maximum_clock_ppm * oscillator_.audio_scale});
        report.minimum_carrier_hz = low + clock.first;
        report.maximum_carrier_hz = high + clock.second;
        if (report.carrier_slew_hz_per_second) {
            report.minimum_carrier_slew_hz_per_second = -*report.carrier_slew_hz_per_second;
            report.maximum_carrier_slew_hz_per_second = *report.carrier_slew_hz_per_second;
        }
    }

private:
    struct Event {
        std::size_t after;
        double phase;
        std::optional<BoundedOscillatorCurve> curve{};
        std::optional<std::size_t> latest_curve{};
    };

    FrequencyPoint rf_at(std::size_t sample, std::vector<Event>::const_iterator next) const {
        if (!replaces_rf()) return {};
        if (next != events_.begin()) {
            if (const auto latest = std::prev(next)->latest_curve) {
                const auto& event = events_[*latest];
                return event.curve->at(sample - event.after).scaled(oscillator_.rf_scale);
            }
        }
        if (oscillator_.bounded_rf_clock) return oscillator_.rf_at(sample);
        return {oscillator_.rf.bias, oscillator_.rf.bias * (double(sample) / rate_), 0.};
    }

    const DeclaredOscillators& oscillator_;
    double rate_;
    std::vector<Event> events_;
    bool replaces_rf_ = false;
};

struct SourcePhaseCells {
    std::size_t first = 0, count = 0;
};

SourcePhaseCells source_phase_cells(double first, double last, double delay, std::size_t extent) {
    first = std::max(0., first - delay);
    last = std::min(last, std::nextafter(double(extent + detail::fractional_support_samples), 0.));
    if (last < first) return {};
    const auto first_cell = static_cast<std::size_t>(first) / cell_samples;
    const auto last_cell = static_cast<std::size_t>(last) / cell_samples;
    return {first_cell * cell_samples, last_cell - first_cell + 1};
}

// Every lane owns its fading and noise caches. The waveform is shared read-only.
struct SimulationRays {
    std::optional<channel_model::detail::FixedGaussianRay> direct, delayed;

    SimulationRays(double spread, std::uint64_t seed) {
        if (spread > 0.) {
            direct.emplace(spread, seed ^ direct_seed_mask);
            delayed.emplace(spread, seed ^ delayed_seed_mask);
        }
    }
};

struct SimulationLane : SimulationRays {
    background_noise::Generator noise;
    std::optional<background_noise::Generator> impulse;
    std::optional<detail::FhssLossPlan::Reader> fhss_loss;
    std::size_t path_interval = 0, impulse_interval = 0;

    SimulationLane(const Simulation& settings, const background_noise::Config& config, bool has_impulses)
        : SimulationRays(settings.channel == Channel::diffuse ? settings.spread_hz : 0., settings.seed),
          noise(config) {
        if (has_impulses) impulse.emplace(config);
    }

};

std::optional<double> sample_channel_center_fading(const Profile& profile, const Simulation& settings,
        std::span<const std::uint16_t> payloads, std::size_t data_start, std::uint64_t first_ordinal,
        std::complex<double> static_direct, std::complex<double> static_delayed) {
    const auto word_seconds = profile.block_samples() / profile.iq_rate_hz();
    // Sparse samples explain near-static fades. Rapidly changing channels
    // need a different estimator to report a useful realized power average.
    if (settings.channel != Channel::diffuse || settings.spread_hz * word_seconds > 1.) return {};
    const auto last = std::ranges::find_if(payloads.rbegin(), payloads.rend(), [](auto word) {
        return word != quiet_transmit_slot;
    });
    if (last == payloads.rend()) return {};
    const auto word = std::size_t(last.base() - payloads.begin() - 1);
    const auto outage = std::ranges::find(settings.data_outages, word, &SimulationDataOutage::word_index);
    if (settings.spread_hz == 0.) {
        const auto power = .5 * std::norm(static_direct + static_delayed);
        return power > 0. ? std::optional{10. * std::log10(power)} : std::nullopt;
    }

    // Separate ray instances keep the renderer's sampled sequence and caches
    // independent of this diagnostic. At baseband center both taps add at
    // zero relative delay phase. Individual occupied tones can differ.
    channel_model::detail::FixedGaussianRay direct(settings.spread_hz, settings.seed ^ direct_seed_mask);
    channel_model::detail::FixedGaussianRay delayed(settings.spread_hz, settings.seed ^ delayed_seed_mask);
    const auto first = (data_start + profile.word_offset(first_ordinal, word)) / profile.iq_rate_hz();
    constexpr unsigned samples = 128;
    unsigned used = 0;
    double power = 0.;
    for (unsigned i = 0; i < samples; ++i) {
        const auto position = (i + .5) / samples;
        const auto tone = static_cast<unsigned>(position * profile.tone_count());
        if (outage != settings.data_outages.end() && tone >= outage->first_tone &&
            tone - outage->first_tone < outage->tone_count) continue;
        const auto time = profile.packed() ?
            first + (profile.tone_offset(tone, first_ordinal + word * profile.address_step()) + std::fmod(position * profile.tone_count(), 1.) *
                     profile.tone_samples()) / profile.iq_rate_hz() : first + position * word_seconds;
        power += .5 * std::norm(direct.value(time) + delayed.value(time));
        ++used;
    }
    return used && power > 0. ? std::optional{10. * std::log10(power / used)} : std::nullopt;
}

// Prepare in calendar order. Each parallel render block receives its
// own immutable window, including the preceding TX phases until the
// corresponding delayed rays drain.
struct RadioWindow {
    struct Setting {
        double first = 0., ratio = 1., receiver_phase = 0.;
        std::complex<double> transmitter{1., 0.};
        // The synchronized receiver knows its own dial and when it
        // changed. Keep these separate from synthesized oscillator error.
        double dial_hz = 0.;
        SampleIndex receiver_sample = 0;
    };
    // At 3200 Hz a 4096-sample block plus 0.1% slip and a 500 ms
    // echo spans under five 400 ms dwells. Allow shortened final
    // rolling dwells at word edges as well.
    std::array<Setting, 12> settings{};
    std::size_t count = 1;
    IntegratedChunk rf;

    const Setting& at(double sample) const {
        auto n = count - 1;
        while (n && sample < settings[n].first) --n;
        return settings[n];
    }
    double correction(double sample, double i) const {
        const auto& s = at(sample);
        return s.receiver_phase + (s.ratio - 1.) * rf.at(i);
    }
};

class HoppingRadio {
public:
    HoppingRadio(const Profile& profile, const Crypto& key, std::uint64_t ordinal,
                 std::optional<std::uint64_t> opening, SampleIndex end, std::uint64_t seed, unsigned blocks)
        : p_(profile), key_(key), ordinal_(ordinal), opening_(opening), end_(end),
          seed_(seed), windows_(blocks) {}

    const RadioWindow* prepare(std::size_t block, SampleIndex offset, std::size_t count, double advance,
                               double delay, const IntegratedChunk& clock, const DeclaredOscillators* clocks,
                               bool include_rf, double manual_scale = 1.) {
        const auto start = double(offset) + advance;
        const auto coordinate = [&](std::size_t i) {
            const double absolute = double(offset + i);
            return (clocks ? absolute + clock.at(double(i)) : absolute * manual_scale) + advance;
        };
        const auto first = coordinate(0);
        const auto last = coordinate(count - 1);
        const auto keep = first - delay;
        while (recent_.count > 1 && recent_.settings[1].first <= keep) {
            --recent_.count;
            std::copy_n(recent_.settings.begin() + 1, recent_.count, recent_.settings.begin());
        }
        recent_.rf = clocks && include_rf ? clocks->rf_chunk(offset, count, p_.iq_rate_hz()) : IntegratedChunk{};
        while (next_ < end_ && double(next_) <= last) {
            const auto boundary = next_;
            const double dial = dial_at(boundary, &next_);
            if (previous_ == dial) continue;
            const auto ratio = clocks ? clocks->hop_ratio(dial) : 1.;
            // Invert the same monotone clock as the interpolator.
            // At <=1000 ppm, five iterations resolve a sample fraction.
            auto i = double(boundary) - first;
            if (clocks)
                for (unsigned n = 0; n < 5; ++n) i = (double(boundary) - start) - clock.at(i);
            else i /= manual_scale;
            const auto receiver_sample = offset + SampleIndex(std::ceil(std::max(0., i)));
            if (!previous_) {
                recent_.settings[0].ratio = ratio;
                recent_.settings[0].dial_hz = dial;
                recent_.settings[0].receiver_sample = receiver_sample;
                low_ = high_ = ratio;
            } else {
                const auto& old = recent_.settings[recent_.count - 1];
                // Only the derivative changes in the RF integral. Separate
                // synthesizer changes from clock, fading and noise draws.
                const auto phase = old.receiver_phase + (old.ratio - ratio) * recent_.rf.at(i) +
                    jump(boundary, 0x86f5aa2ac94ef76bULL);
                const auto tx = jump(boundary, 0xb7c4ec6e725e17b1ULL);
                if (double(boundary) <= keep) recent_.count = 0;
                if (recent_.count == recent_.settings.size())
                    throw std::length_error("Matrix FHSS retune window exceeds the sampled delay support");
                recent_.settings[recent_.count++] = {double(boundary), ratio, std::remainder(phase, tau),
                                                     std::polar(1., tx), dial, receiver_sample};
                ++retunes_;
                low_ = std::min(low_, ratio);
                high_ = std::max(high_, ratio);
            }
            previous_ = dial;
        }
        windows_[block] = recent_;
        return &windows_[block];
    }

    // Read the wanted receive dial timeline even if another render has
    // reused the slab to mix a second station. Delayed paths can retain
    // earlier settings in a later block, so visit each change only once.
    template<class Select>
    void visit_dials(std::size_t first_block, std::size_t block_count, SampleIndex first,
                     SampleIndex end, const Select& select) const {
        for (const auto& window : std::span(windows_).subspan(first_block, block_count)) {
            for (const auto& setting : std::span(window.settings).first(window.count)) {
                if (setting.receiver_sample < first || setting.receiver_sample >= end || !setting.dial_hz) continue;
                select(setting.receiver_sample, setting.dial_hz);
                first = setting.receiver_sample + 1;
            }
        }
    }

    void describe(SimulationOscillatorReport& report, double audio_scale) const {
        report.fhss_retunes = retunes_;
        if (!report.observed_samples || !previous_) return;
        // Dial and oscillator extrema need not coincide. Report bounds
        // on their products. A synthesizer step is not oscillator drift.
        const auto a = report.minimum_rf_hz, b = report.maximum_rf_hz;
        const auto bounds = std::minmax({low_ * a, high_ * a, low_ * b, high_ * b});
        report.minimum_rf_hz = bounds.first;
        report.maximum_rf_hz = bounds.second;
        const auto audio = std::minmax({audio_scale * report.minimum_clock_ppm,
                                       audio_scale * report.maximum_clock_ppm});
        report.minimum_carrier_hz = bounds.first + audio.first;
        report.maximum_carrier_hz = bounds.second + audio.second;
        report.carrier_ranges_are_bounds = true;
        if (report.carrier_slew_hz_per_second) {
            report.minimum_carrier_slew_hz_per_second = -*report.carrier_slew_hz_per_second;
            report.maximum_carrier_slew_hz_per_second = *report.carrier_slew_hz_per_second;
        }
    }

    double dial_at(SampleIndex sample, SampleIndex* next = nullptr) {
        const auto word = p_.word_index(ordinal_, sample);
        const auto address = ordinal_ + word * p_.address_step();
        const auto begin = p_.word_offset(ordinal_, word);
        const auto phase = p_.dwell_phase(address);
        const auto dwell = p_.dwell_samples();
        const auto hop = (phase + sample - begin) / dwell;
        const auto length = p_.word_samples(address);
        if (word != page_word_ || hop < page_first_ || hop - page_first_ >= shifts_.size()) {
            const auto limit = 1 + (phase + length - 1) / dwell;
            const auto keyed = opening_ && word ?
                utc_transmit_word_address(p_, utc_opening_time(*opening_, p_), word) : address;
            shifts_ = fhss_shifts(p_, key_, keyed, word ? std::nullopt : opening_, hop,
                                  std::min<std::size_t>(max_fhss_list_size, limit - hop));
            page_word_ = word;
            page_first_ = hop;
        }
        // Packed words can share a dwell. Rolling words restart their
        // calendar after a partial final dwell.
        if (next) {
            *next = begin + (hop + 1) * dwell - phase;
            if (!p_.packed()) *next = std::min(*next, begin + length);
        }
        return shifts_[hop - page_first_];
    }

private:
    double jump(SampleIndex edge, std::uint64_t domain) const {
        using channel_model::detail::random_process_mix;
        const auto bits = random_process_mix(seed_ ^ domain ^ random_process_mix(edge));
        return tau * std::ldexp(double(bits >> 11), -53);
    }

    const Profile& p_;
    const Crypto& key_;
    std::uint64_t ordinal_;
    std::optional<std::uint64_t> opening_;
    SampleIndex end_, next_ = 0;
    std::uint64_t seed_, retunes_ = 0, page_word_ = 0, page_first_ = 0;
    std::vector<RadioWindow> windows_;
    RadioWindow recent_;
    std::vector<double> shifts_;
    std::optional<double> previous_;
    double low_ = 1., high_ = 1.;
};

struct SimulationBlock {
    IntegratedChunk clock, carrier;
    bool source_finished = false;
    const RadioWindow* radio = nullptr;

    // A single block can straddle a dial change. Apply the tuner's
    // virtual IF to the frequency present at this sample.
    bool in_band(double index, double i, double rate, double passband) const {
        const auto slope = carrier.derivative(i) + (radio->at(index).ratio - 1.) * radio->rf.derivative(i);
        return std::abs(slope) * rate / tau < passband;
    }
};

struct SourceSchedule {
    std::uint64_t first_ordinal;
    std::optional<UtcTime> first_data_utc;
};

struct PhaseProcess {
    explicit PhaseProcess(std::uint64_t seed) : random(seed ^ 0xf9d7e8fc076f3714ULL) {}
    double phase = 0.;
    std::mt19937_64 random;
    std::normal_distribution<double> noise;
};

// The two clocks can separate by at most 1000 ppm each. Allow another
// word for rounding, the leading fractional tone, both quiet slots and
// tracking/filter support. The actual last source sample is checked below.
std::uint64_t overlap_word_bound(const Profile& profile, std::size_t payloads) {
    if (payloads > std::numeric_limits<std::uint64_t>::max() / 2)
        throw std::length_error("Matrix overlap source exceeds its address range");
    // Packed words have unequal lengths. Bound both endpoint calendar
    // phases and clock separation before converting back to a word count.
    const long double samples = 1.01L * profile.word_offset(0, payloads) +
        (max_simulation_arrival_seconds + 1.) * profile.iq_rate_hz() +
        (profile.packed() ? 3.L * profile.dwell_samples() : 0.L);
    if (samples >= std::numeric_limits<std::uint64_t>::max())
        throw std::length_error("Matrix overlap source exceeds its sample range");
    const auto count = profile.word_index(0, static_cast<std::uint64_t>(std::ceil(samples)));
    if (count > std::numeric_limits<std::uint64_t>::max() - 3)
        throw std::length_error("Matrix overlap source exceeds its address range");
    return count + 3;
}

// One continuously transmitting station in the same band. Only selected
// tones are stored, even for multi-day words. No key, payload or alignment
// from this source is passed to the receiver or the tuner.
struct OverlapSource {
    static constexpr std::uint64_t seed_mask = 0x78f45a450deb2413ULL;
    DeclaredOscillators clocks;
    PhaseProcess diffusion;
    std::vector<SimulationRays> rays;
    std::complex<double> gain, static_direct{}, static_delayed{};
    double advance;
    Crypto key = Crypto::temporary();
    std::optional<HoppingRadio> radio;
    LongSource waveform;

    OverlapSource(const Profile& profile, const Simulation& settings, const SimulationOscillators& model,
                  const SourceSchedule& schedule, SampleIndex frames, unsigned lanes, std::size_t payloads,
                  std::stop_token stop)
        // Start on the same RF shift even with a wide or scanning IF. Two
        // independent RF offsets could put the stations in separate bands.
        // Keep separate audio clocks unless they also supply that RF shift.
        // A subsequent wanted-radio power cycle never retunes the interferer.
        : clocks(model, profile, model.shared_reference && model.shift_hz != 0. ?
                 settings.seed : settings.seed ^ seed_mask, settings.seed),
          diffusion(settings.seed ^ seed_mask),
          waveform([&] {
              std::mt19937_64 random(settings.seed ^ seed_mask);
              gain = std::polar(amplitude_scale(*settings.wrong_key_overlap_db),
                                tau * std::generate_canonical<double, 53>(random));
              advance = settings.delay_ms * profile.iq_rate_hz() / 1000. + detail::fractional_support_samples +
                  profile.tone_samples() * std::generate_canonical<double, 53>(random);
              const auto end = clocks.source_sample(frames, profile.iq_rate_hz()) + advance +
                               detail::fractional_support_samples;
              if (!(end > 0 && end < double(std::numeric_limits<std::uint64_t>::max())))
                  throw std::length_error("Matrix overlap exceeds its reserved source horizon");
              const auto last = profile.word_index(schedule.first_ordinal, static_cast<std::uint64_t>(std::ceil(end)));
              if (last >= overlap_word_bound(profile, payloads))
                  throw std::length_error("Matrix overlap exceeds its reserved source horizon");
              std::vector<std::uint16_t> data(static_cast<std::size_t>(last + 1));
              for (auto& word : data) word = static_cast<std::uint16_t>(random() % words);
              const auto opening = utc_opening_address(*schedule.first_data_utc, profile);
              if (profile.fhss.enabled())
                  radio.emplace(profile, key, schedule.first_ordinal, opening, static_cast<SampleIndex>(std::ceil(end)),
                                settings.seed ^ seed_mask, uses_batched_channel(profile) ? batch_blocks : 1u);
              return LongSource(profile, key, schedule.first_ordinal, opening, data, {}, stop);
          }()) {
        if (settings.channel != Channel::diffuse) return;
        if (settings.spread_hz > 0.) {
            rays.reserve(lanes);
            for (unsigned i = 0; i < lanes; ++i)
                rays.emplace_back(settings.spread_hz, settings.seed ^ seed_mask);
        } else {
            std::mt19937_64 random(settings.seed ^ seed_mask ^ direct_seed_mask);
            std::normal_distribution<double> ray(0, .7071067811865475244);
            static_direct = {ray(random), ray(random)};
            static_delayed = {ray(random), ray(random)};
        }
    }

    void add(SampleIndex offset, std::span<Sample> input, const SimulationBlock& block,
             std::span<const double> phase, std::size_t lane, double rate, double delay, bool diffuse,
             double passband) {
        if (block.source_finished) return; // Outside the current IF or settling.
        const auto emitted = [&](double index) {
            const auto value = waveform.sample(index);
            return block.radio ? value * block.radio->at(index).transmitter : value;
        };
        for (std::size_t i = 0; i < input.size(); ++i) {
            const double index = double(offset + i) + block.clock.at(double(i)) + advance;
            if (block.radio && !block.in_band(index, i, rate, passband)) continue;
            auto value = emitted(index);
            if (diffuse) {
                const auto seconds = index / rate;
                const auto d = rays.empty() ? static_direct : rays[lane].direct->value(seconds);
                const auto r = rays.empty() ? static_delayed : rays[lane].delayed->value(seconds);
                value = (value * d + emitted(index - delay) * r) * .7071067811865475244;
            }
            const auto angle = block.carrier.at(double(i)) + (phase.empty() ? 0. : phase[i]) +
                (block.radio ? block.radio->correction(index, i) : 0.);
            input[i] += static_cast<Sample>(value * std::polar(1., angle) * gain);
        }
    }
};

struct SimulationPhaseSlab {
    explicit SimulationPhaseSlab(std::size_t phase_count) : diffusion(phase_count) {}

    std::span<double> phase(std::size_t first, std::size_t size) {
        return diffusion.empty() ? std::span<double>{} : std::span(diffusion).subspan(first, size);
    }

    std::array<SimulationBlock, batch_blocks> blocks;
    std::vector<double> diffusion;
};

struct SimulationVulkanLane {
    std::unique_ptr<detail::SimulationVulkanDevice> device;
    SimulationLane stochastic;
    std::vector<std::uint8_t> entropy;
    std::vector<detail::SimulationVulkanBlock> blocks;
    std::vector<detail::SimulationSourcePhase> source_phase;
    std::array<std::vector<double>, 4> knots;
    std::array<double, 2> seconds_per_sample{};

    SimulationVulkanLane(std::unique_ptr<detail::SimulationVulkanDevice> ready,
                         const Simulation& settings, const background_noise::Config& config)
        : device(std::move(ready)), stochastic(settings, config, false) {}

    std::size_t staging_bytes() const {
        auto bytes = entropy.capacity() + blocks.capacity() * sizeof(detail::SimulationVulkanBlock) +
            source_phase.capacity() * sizeof(detail::SimulationSourcePhase) +
            (device ? device->host_staging_bytes() : 0);
        for (const auto& window : knots) bytes += window.capacity() * sizeof(double);
        return bytes;
    }

    bool render(SampleIndex first, std::span<const SimulationBlock> prepared, std::span<const double> diffusion,
                const detail::SimulationVulkanChannel& channel, std::span<Sample> output,
                const std::optional<DataOutageRestarts>& restarts, std::size_t source_extent,
                std::stop_token stop, std::string& error, SimulationWork::VulkanStages& stages) {
        const auto coefficients = [](const IntegratedChunk& state) -> std::array<double, 4> {
            return {state.initial, state.step, state.quadratic, state.cubic};
        };
        blocks.clear();
        for (const auto& block : prepared)
            blocks.push_back({coefficients(block.clock), coefficients(block.carrier), block.source_finished});

        detail::SimulationVulkanBatch batch{static_cast<std::size_t>(first), blocks, diffusion, {}, {}};
        const auto final_signal_block = stochastic.direct || restarts ?
            std::find_if(prepared.rbegin(), prepared.rend(),
                [](const SimulationBlock& block) { return !block.source_finished; }) : prepared.rend();
        if (final_signal_block != prepared.rend()) {
            // A virtual IF can reject RF briefly and pass it again inside
            // the same slab. Retain the time support of the last active
            // block even if an earlier block had only receiver noise.
            const auto after = final_signal_block.base() - prepared.begin();
            const auto last = std::min(output.size(), std::size_t(after) * input_chunk) - 1;
            const auto tx_sample = [&](std::size_t i) {
                const auto& block = prepared[i / input_chunk];
                return double(first + i) + block.clock.at(double(i % input_chunk)) - channel.arrival;
            };
            const auto first_source = tx_sample(0);
            const auto last_source = tx_sample(last);
            if (restarts) {
                const auto phase = source_phase_cells(first_source, last_source, channel.delay_samples, source_extent);
                if (phase.count > detail::simulation_vulkan_maximum_source_phase_cells)
                    throw std::length_error("Matrix Vulkan source phase table exceeds its assignment bound");
                source_phase.resize(phase.count);
                restarts->fill(phase.first, source_phase);
                batch.source_phase_first = phase.first;
                batch.source_phase = source_phase;
            }
            if (stochastic.direct) {
                const auto ray_started = Clock::now();
                // The declared sample clock is monotone. Host-built knots use
                // the same realization as the CPU, at the transmitter's time.
                const auto begin = std::clamp(first_source, 0., channel.support_end) / channel.iq_rate;
                const auto end = std::clamp(last_source, 0., channel.support_end) / channel.iq_rate;
                const auto direct = stochastic.direct->knot_windows(begin, end, detail::simulation_vulkan_maximum_ray_knots,
                                                                    std::span(knots).first<2>());
                const auto delayed = stochastic.delayed->knot_windows(begin, end, detail::simulation_vulkan_maximum_ray_knots,
                                                                      std::span(knots).last<2>());
                const auto view = [](const auto& window) -> detail::SimulationVulkanRay {
                    return {window.origin, window.rate, window.first, window.covariance, window.knots};
                };
                batch.rays = {view(direct[0]), view(direct[1]), view(delayed[0]), view(delayed[1])};
                stages.ray_seconds = elapsed(ray_started);
            }
        }

        if (stop.stop_requested()) return false;
        const auto entropy_started = Clock::now();
        const auto bytes = output.size() * 16;
        if (entropy.size() < bytes) entropy.resize(bytes);
        // Every draw is overwritten. Keep the previous high-water size so
        // changing adapter shares do not keep clearing the same suffix.
        const auto draws = std::span(entropy).first(bytes);
        stochastic.noise.fill_gaussian_entropy(draws);
        stages.entropy_seconds = elapsed(entropy_started);
        batch.entropy = draws;
        return device->render(batch, output, stop, error, &stages);
    }
};

struct SimulationVulkanJob {
    std::size_t lane;
    unsigned first_block, block_end;
    bool success = false;
    Clock::time_point start, finish;
    SimulationWork::VulkanStages stages;
    std::string error;
};

unsigned assign_vulkan_jobs(std::span<const SimulationVulkanLane> lanes, unsigned mask,
                           unsigned blocks, std::size_t quiet,
                           std::span<SimulationVulkanJob> jobs) {
    unsigned used = 0;
    for (std::size_t i = 0; i < lanes.size(); ++i)
        if (mask & (1u << i)) jobs[used++].lane = i;
    if (!used) return 0;

    const auto measured = [&](unsigned i) { return lanes[jobs[i].lane].seconds_per_sample[quiet]; };
    double average = 0;
    unsigned observations = 0;
    for (unsigned i = 0; i < used; ++i) {
        if (const auto time = measured(i); time > 0) {
            average += time;
            ++observations;
        }
    }
    average = observations ? average / observations : 1.;
    std::array<double, maximum_gpu_lanes> speeds{};
    for (unsigned i = 0; i < used; ++i) speeds[i] = average / (measured(i) > 0 ? measured(i) : average);
    auto total_speed = std::accumulate(speeds.begin(), speeds.end(), 0.);
    unsigned first = 0;
    for (unsigned i = 0; i < used; ++i) {
        const auto remaining = blocks - first;
        const auto maximum = remaining - (used - i - 1) * minimum_gpu_blocks;
        const auto assigned = i + 1 == used ? remaining :
            std::clamp(unsigned(std::lround(remaining * speeds[i] / total_speed)), minimum_gpu_blocks, maximum);
        jobs[i].first_block = first;
        first += assigned;
        jobs[i].block_end = first;
        total_speed -= speeds[i];
    }
    return used;
}

// The physical adapter mask identifies comparable whole-slab routes. A slow
// adapter in a shared run cannot hide a faster solo route, and retiring an
// adapter does not discard the other devices' existing measurements.
struct SimulationRenderCosts {
    unsigned choose(std::span<const SimulationVulkanLane> lanes, unsigned width, std::size_t quiet, bool use_cpu) const {
        if (!width) return 0;
        std::array<unsigned, maximum_gpu_lanes> ranking{};
        unsigned healthy = 0;
        for (unsigned i = 0; i < lanes.size(); ++i)
            if (lanes[i].device) ranking[healthy++] = i;
        if (!healthy) return 0;
        const auto ranked = std::span(ranking).first(healthy);
        std::ranges::stable_sort(ranked, {}, [&](unsigned i) { return lanes[i].seconds_per_sample[quiet]; });

        std::array<unsigned, 2 * maximum_gpu_lanes> routes{};
        unsigned count = 0;
        if (use_cpu) routes[count++] = 0;
        // Sample every solo adapter and progressively wider groups of the
        // measured ranking. This never needs all possible device subsets.
        for (const auto i : ranked) routes[count++] = 1u << i;
        auto mask = 1u << ranked.front();
        for (const auto i : ranked.first(std::min(width, healthy)).subspan(1)) {
            mask |= 1u << i;
            routes[count++] = mask;
        }
        const auto available = std::span(routes).first(count);
        const auto time = [&](unsigned route) { return measurements[route].seconds_per_sample; };
        for (const auto route : available)
            if (!time(route)) return route;
        const auto fastest = *std::ranges::min_element(available, {}, time);
        for (const auto route : available) {
            if (route == fastest) continue;
            const auto& sample = measurements[route];
            // Share a roughly two percent recurring calibration budget
            // across alternatives, with a minimum gap between cheap trials.
            const auto budget = 50. * double(available.size() - 1);
            const auto spacing = std::clamp((time(route) / time(fastest) - 1.) * budget, 64., 1.e9);
            if (visits - sample.last_visit >= static_cast<std::uint64_t>(spacing)) return route;
        }
        return fastest;
    }

    void record(unsigned mask, std::size_t samples, double seconds) {
        auto& route = measurements[mask];
        const auto latest = seconds / samples;
        if (route.samples == 1) route.seconds_per_sample = std::min(route.seconds_per_sample, latest);
        else update(route.seconds_per_sample, samples, seconds);
        if (route.samples < 2) ++route.samples;
        route.last_visit = ++visits;
    }

    static void update(double& cost, std::size_t samples, double seconds) {
        const auto latest = seconds / samples;
        cost = cost == 0 ? latest : .75 * cost + .25 * latest;
    }

private:
    struct Measurement {
        double seconds_per_sample = 0;
        std::uint64_t last_visit = 0;
        unsigned samples = 0;
    };
    std::array<Measurement, 1u << maximum_gpu_lanes> measurements{};
    std::uint64_t visits = 0;
};

void record_render(Work& work, std::size_t samples, double seconds) {
    ++work.assignments;
    work.units += samples;
    work.last_seconds = seconds;
    work.total_seconds += seconds;
}

SourceSchedule simulation_source_schedule(const Profile& profile, const Search& search,
                                          const Simulation& settings, std::size_t slots) {
    if (profile.address_mode == AddressMode::utc) {
        if (settings.source_ordinal_offset != 0)
            throw std::invalid_argument("UTC Matrix simulation uses a scheduled DATA time instead of an ordinal offset");
        constexpr UtcTime synthetic_start{std::chrono::seconds{1'800'000'000}};
        const auto start = utc_data_start_at_or_after(settings.scheduled_data_utc.value_or(synthetic_start), profile);
        const auto first = utc_transmit_word_address(profile, start, 0);
        if (profile.word_offset(first, slots) > static_cast<std::uint64_t>(
                (UtcTime::max() - start).count() / profile.iq_sample_period_ns()))
            throw std::invalid_argument("Matrix simulation source schedule exceeds the supported UTC range");
        return {first, start};
    }
    if (settings.scheduled_data_utc || settings.capture_clock_offset != std::chrono::nanoseconds::zero())
        throw std::invalid_argument("Matrix simulation UTC settings require the UTC address mode");
    if (settings.source_ordinal_offset >= search.ordinal_count)
        throw std::invalid_argument("Matrix source opening ordinal must be inside the configured acquisition menu");
    if (search.configured_start && settings.source_ordinal_offset != 0)
        throw std::invalid_argument("Configured-start Matrix comparison requires the selected ordinal");
    const auto remaining = std::numeric_limits<std::uint64_t>::max() - search.first_ordinal;
    if (settings.source_ordinal_offset > remaining || slots > remaining - settings.source_ordinal_offset)
        throw std::invalid_argument("Matrix simulation source ordinal range overflows");
    return {search.first_ordinal + settings.source_ordinal_offset, std::nullopt};
}

UtcTime simulation_capture_utc(const Simulation& settings, UtcTime scheduled_data,
                               double arrival_seconds, long double capture_last_seconds) {
    using namespace std::chrono;
    const auto data_arrival = round<nanoseconds>(duration<double>{arrival_seconds});
    const auto scheduled = scheduled_data.time_since_epoch().count();
    const auto bias = settings.capture_clock_offset.count();
    constexpr auto maximum = nanoseconds::max().count();
    if (bias > maximum - scheduled || scheduled + bias < data_arrival.count())
        throw std::invalid_argument("Matrix simulation capture time lies outside the supported UTC range");
    const auto capture = scheduled + bias - data_arrival.count();
    if (duration<long double, std::nano>{duration<long double>{capture_last_seconds}}.count() > maximum - capture)
        throw std::invalid_argument("Matrix simulation capture exceeds the supported UTC range");
    return UtcTime{nanoseconds{capture}};
}

void add_cover(std::vector<Sample>& source, std::size_t data_start, std::size_t active_samples,
               const Profile& profile, const Simulation& settings) {
    detail::cover::add(std::span(source).subspan(data_start, active_samples), profile,
                       settings.cover_power_ratio, settings.cover_fixture_seed);
}

void observe_transmitted_tail(RenderedSource& source, const Profile& profile, const Crypto& key,
                              std::uint64_t first_ordinal, std::optional<std::uint64_t> utc_opening,
                              std::span<const std::uint16_t> payloads,
                              std::uint64_t data_start, bool has_data_outages, const Observe& observe,
                              const ObserveTone& observe_tone, std::stop_token stop) {
    if ((!observe && !observe_tone) || !source.physical_end || stop.stop_requested()) return;
    constexpr std::size_t max_rows = 512;
    // Coded MFSK also has a streamed source, but its symbols can be
    // shorter than a cell or span many cells. Keep a contiguous TX trace
    // rather than feeding overlapping or incomplete visits to the scope.
    const bool long_hold = profile.long_tone_energy() || profile.sub9();
    // Sample one physical cell per long visit. For gated visits use the
    // first flat cell, keeping the waterfall and scope aligned.
    const auto row_step = long_hold ? profile.tone_samples() : std::size_t(cell_samples);
    const auto rows = 1 + (source.physical_end - 1) / row_step;
    try {
        std::optional<modem::detail::search_fft::FloatPlan> plan;
        if (observe) plan.emplace(cell_samples);
        detail::TransmitToneObserver tones(profile, key, first_ordinal, payloads, data_start, observe_tone,
                                           false, utc_opening);
        for (auto index = rows - std::min<SampleIndex>(rows, max_rows); index < rows; ++index) {
            if (index % 32 == 0) execution::checkpoint();
            if (stop.stop_requested()) return;
            CaptureRow row;
            row.first_sample = index * row_step;
            if (long_hold && profile.fhss.enabled()) {
                const auto slot = index % profile.tone_count();
                const auto ordinal = first_ordinal + index / profile.tone_count() * profile.address_step();
                row.first_sample += detail::transmit_scope_offset(profile, slot, ordinal) -
                                     profile.tone_offset(slot, ordinal);
            }
            row.sample_count = std::min<std::size_t>(cell_samples, source.physical_end - row.first_sample);
            if (long_hold) row.snapshot_step_samples = row_step;
            if (source.long_source || source.carrier || !source.power_words.empty()) {
                for (unsigned i = 0; i < row.sample_count; ++i)
                    row.iq[i] = Sample(source.sample(double(row.first_sample + i)));
            } else {
                std::copy_n(source.samples.begin() + row.first_sample, row.sample_count, row.iq.begin());
            }
            if (stop.stop_requested()) return;
            // Muted visits still belong in the time/IQ display. They have no
            // transmitted phase to present in the measured tone scope.
            if (!has_data_outages || (observe_tone && std::ranges::any_of(std::span(row.iq).first(row.sample_count),
                    [](Sample sample) { return sample != Sample{}; })))
                tones.append(row);
            if (observe && !stop.stop_requested()) {
                detail::measure_capture_row(row, *plan, profile.sub9());
                observe(std::move(row));
            }
        }
    } catch (...) {
        // An optional display observer cannot fail the receiver simulation.
    }
}

RenderedSource render_source(const Profile& profile, const Crypto& key,
                             std::uint64_t first_ordinal, std::optional<std::uint64_t> utc_opening,
                             std::span<const std::uint16_t> payloads,
                             Search& search,
                             const Simulation& settings, std::stop_token stop,
                             const Observe& observe, const ObserveTone& observe_tone, bool monitor_auxiliary) {
    RenderedSource rendered;
    auto& source = rendered.samples;
    // The receiver must distinguish the final group from wider layouts.
    // Supply actual channel noise for its remaining hypotheses, without
    // lengthening the emission or changing the quiet decision threshold.
    const auto listen_slots = profile.receive_tail_slots(payloads.size(), search.quiet_slots);
    if (payloads.size() + listen_slots > std::numeric_limits<std::size_t>::max() / profile.max_word_samples())
        throw std::length_error("Matrix simulation source horizon overflows");
    if (uses_streamed_source(profile) && (settings.helper || settings.cover_power_ratio))
        throw std::invalid_argument("Streamed and Sub9 Matrix simulations require Helper and cover off");
    if (profile.fhss.enabled() && (settings.helper || settings.cover_power_ratio))
        throw std::invalid_argument("FHSS Matrix simulations require Helper and cover off");
    std::size_t lead = 0, tail = 0;
    if (settings.carrier && settings.helper)
        throw std::invalid_argument("Matrix simulation cannot combine the Console carrier with experimental Helper");
    if (settings.helper) {
        settings.helper->validate();
        if (profile.position_pool != PositionPool::hf_guarded_128 ||
            profile.nominal_shift_hz != 0 || profile.hopping)
            throw std::invalid_argument("Experimental Helper requires the unshifted, non-hopping guarded pool");
        lead = settings.helper->lead_samples();
        tail = settings.helper->tail_samples();
    }
    const auto data_samples = profile.word_offset(first_ordinal, payloads.size());
    if (data_samples > std::numeric_limits<std::size_t>::max() - lead)
        throw std::length_error("Matrix simulation source horizon overflows");
    const auto trailing = std::max<std::size_t>(
        profile.word_offset(first_ordinal + payloads.size() * profile.address_step(), listen_slots), tail);
    const auto data_start = lead;
    const auto data_end = data_start + data_samples;
    if (trailing > std::numeric_limits<std::size_t>::max() - data_end)
        throw std::length_error("Matrix simulation source horizon overflows");
    const auto physical_end = data_end + tail;
    constexpr auto sinc_padding = detail::fractional_support_samples;
    rendered.data_start = data_start;
    rendered.physical_end = physical_end;
    rendered.horizon = data_end + trailing;
    const auto setup_carrier = [&] {
        if (!settings.carrier) return;
        rendered.carrier = std::make_shared<const CarrierWaveform>(profile, *settings.carrier,
            first_ordinal, data_samples, utc_opening ? std::optional{utc_opening_time(*utc_opening, profile)}
                                                     : std::nullopt, &key);
        rendered.carrier_ramp = .004 * profile.iq_rate_hz();
        rendered.carrier_quiet.reserve(std::ranges::count(payloads, quiet_transmit_slot));
        for (std::size_t word = 0; word < payloads.size(); ++word) {
            if (payloads[word] != quiet_transmit_slot) continue;
            const auto first = data_start + profile.word_offset(first_ordinal, word);
            const auto end = data_start + profile.word_offset(first_ordinal, word + 1);
            rendered.carrier_quiet.emplace_back(first, end);
        }
    };
    auto source_bytes = settings.fm_relay ?
        fm::source_workspace_bytes(profile,payloads.size(),settings.fm_relay->path,settings.ssb_filter) :
        simulation_source_workspace_bytes(profile, payloads.size(), settings.helper,
        settings.wrong_key_overlap_db.has_value(), settings.fhss_loss_percent != 0, settings.ssb_filter);
    if (settings.carrier) {
        const auto quiet = std::uint64_t(std::ranges::count(payloads, quiet_transmit_slot));
        source_bytes = simulation_carrier_workspace_bytes(source_bytes, quiet, bool(settings.oscillators),
            profile.fhss.enabled(), monitor_auxiliary, search.carrier_radius_hz);
    }
    const bool courtesy = settings.courtesy != AveragePower::full;
    if (!settings.full_drive_intervals.empty()) {
        if (settings.courtesy != AveragePower::voice || settings.full_drive_intervals.size() > 64)
            throw std::invalid_argument("Invalid satellite Auto power schedule");
        double end = 0;
        for (auto w : settings.full_drive_intervals) {
            if (!(w.start_seconds >= end && w.duration_seconds > 0 &&
                  std::isfinite(w.start_seconds + w.duration_seconds)))
                throw std::invalid_argument("Invalid satellite Auto power interval");
            end = w.start_seconds + w.duration_seconds;
        }
        rendered.full_drive = settings.full_drive_intervals;
        rendered.sample_seconds = 1. / profile.iq_rate_hz();
    }
    if (courtesy) {
        if (payloads.size() > (std::numeric_limits<std::uint64_t>::max()-source_bytes)/sizeof(PowerWord))
            throw std::length_error("Matrix power envelope exceeds the source workspace");
        source_bytes += payloads.size()*sizeof(PowerWord);
    }
    // The transmitter scope ends with the page. The FM carrier can linger
    // for another 120 ms at the relay, only on the receive side.
    const auto hang = settings.fm_relay && settings.fm_relay->path == FmPath::audio ?
        std::min<std::size_t>(trailing, 120 * profile.iq_rate() / 1000) : 0;
    if (!search.workspace_bytes && source_bytes > 512ULL * 1024 * 1024)
        throw std::length_error("Matrix simulation source exceeds its 512 MiB bound");
    if (uses_streamed_source(profile) && !settings.fm_relay) {
        const bool device_render = !courtesy && !profile.sub9() && !profile.fhss.enabled() && settings.oscillators &&
            (settings.channel == Channel::diffuse || settings.channel == Channel::flat) &&
            settings.path_gains.empty() && !settings.relay_cycle && settings.impulses.empty() && !settings.radio_restart;
        check_operation_workspace(profile, search, source_bytes, device_render);
        setup_carrier();
        if (courtesy) rendered.power_words.reserve(payloads.size());
        rendered.long_source.emplace(profile, key, first_ordinal, utc_opening, payloads, settings.data_outages, stop,
                                     settings.courtesy,courtesy ? &rendered.power_words : nullptr);
        observe_transmitted_tail(rendered, profile, key, first_ordinal, utc_opening, payloads, data_start,
                                 !settings.data_outages.empty(), observe, observe_tone, stop);
        return rendered;
    }
    if (physical_end + hang > source.max_size() - sinc_padding)
        throw std::length_error("Matrix simulation source exceeds the platform sample range");
    check_operation_workspace(profile, search, source_bytes);
    setup_carrier();
    if (courtesy) rendered.power_words.reserve(payloads.size());
    source.reserve(physical_end + hang + sinc_padding);
    source.resize(data_start);
    if (settings.fm_relay && settings.fm_relay->path == FmPath::audio && !observe && !observe_tone) {
        // Only the mute mask is needed. The chronological FM path consumes
        // actual 48 kHz playback, not this transmitter display IQ.
        source.resize(physical_end,settings.data_outages.empty() ? Sample{} : Sample{1,0});
    } else {
        detail::TransmissionWordContext transmission(profile, key, first_ordinal, utc_opening, payloads);
        for (std::size_t message = 0; message < payloads.size(); ++message) {
            if (stop.stop_requested()) throw std::runtime_error("Matrix simulation cancelled");
            execution::checkpoint();
            const auto word_samples = profile.word_samples(first_ordinal + message * profile.address_step());
            if (payloads[message] == quiet_transmit_slot) {
                source.resize(source.size() + word_samples);
                continue;
            }
            const auto word = transmission.prepare(message);
            const auto first = source.size();
            if (courtesy) rendered.power_words.push_back({first,first+word_samples,
                {settings.courtesy,word.schedule.tones.front().phase_quarters}});
            source.resize(first + word_samples);
            modulate_into(profile, word.schedule, word.payload, std::span(source).subspan(first, word_samples),
                          1.f, word.adjacent);
        }
    }
    for (const auto& outage : settings.data_outages) {
        const auto word_start = data_start + profile.word_offset(first_ordinal, outage.word_index);
        for (std::size_t tone = outage.first_tone; tone < outage.first_tone + outage.tone_count; ++tone) {
            const auto ordinal = first_ordinal + outage.word_index * profile.address_step();
            auto first = word_start + profile.tone_offset(tone, ordinal);
            auto last = first + profile.tone_samples();
            if (profile.guarded_hops()) {
                const auto group = profile.tones_per_hop();
                const auto edge = profile.group_envelope(tone / group, ordinal);
                if (tone % group == 0) first = word_start + edge.begin;
                if ((tone + 1) % group == 0 || tone + 1 == profile.tone_count()) last = word_start + edge.end;
            }
            std::ranges::fill(std::span(source).subspan(first, last - first), Sample{});
        }
    }
    if (stop.stop_requested()) throw std::runtime_error("Matrix simulation cancelled");
    add_cover(source, data_start, data_samples, profile, settings);
    source.resize(physical_end);
    if (settings.helper)
        mix_helper(source, profile, data_start, data_end, *settings.helper, stop);
    observe_transmitted_tail(rendered, profile, key, first_ordinal, utc_opening, payloads, data_start,
                             !settings.data_outages.empty(), observe, observe_tone, stop);
    if (settings.fm_relay) {
        rendered.physical_end += hang;
        source.resize(rendered.physical_end);
        detail::render_fm_relay(source,profile,key,first_ordinal,utc_opening,payloads,settings,stop);
    }
    source.resize(rendered.physical_end + sinc_padding);
    return rendered;
}

} // namespace

std::chrono::nanoseconds ClockSync::simulated_offset(std::uint64_t seed) const {
    // Independent of the fading, oscillator and interruption streams. The
    // receiver sees only the resulting capture date and the declared bounds.
    (void)window();
    std::mt19937_64 random(seed ^ 0x75cfe1e2bf8a5b91ULL);
    const auto unit = [&] { return std::generate_canonical<double, 53>(random); };
    const auto tx_clock = unit(), rx_clock = unit();
    const auto clock = (rx_clock - tx_clock) * 2 * policy.accuracy_seconds;
    const auto first = std::max(0., policy.offset_seconds - policy.region_seconds / 2);
    const auto propagation = std::lerp(first, policy.offset_seconds + policy.region_seconds / 2, unit());
    const auto tx_lag = unit(), rx_lag = unit();
    const auto lag = (tx_lag + rx_lag) * audio_error_seconds;
    return std::chrono::round<std::chrono::nanoseconds>(std::chrono::duration<double>(clock + propagation + lag));
}

static std::uint64_t ssb_workspace_bytes(const Profile& profile, SsbFilter filter) {
    if (!detail::ssb_width_hz(filter)) return 0;
    if (profile.sub9()) throw std::invalid_argument("Matrix Sub9 IQ cannot represent an SSB passband");
    return detail::ReceiveIf::workspace_bytes(profile.iq_rate());
}

std::uint64_t simulation_source_workspace_bytes(const Profile& profile, std::size_t payload_count,
                                                const std::optional<HelperTransmit>& helper, bool overlap,
                                                bool fhss_loss, SsbFilter filter) {
    auto extra = coded_channel_bytes(profile) + ssb_workspace_bytes(profile, filter);
    if (overlap) {
        const auto lanes = uses_batched_channel(profile) ? batch_blocks : 1u;
        const auto bytes = profile.tone_count() * sizeof(std::uint32_t) + sizeof(std::uint16_t) +
            (profile.guarded_hops() ? sizeof(DataNeighbors) : 0);
        const auto count = overlap_word_bound(profile, payload_count);
        extra += sizeof(OverlapSource) + lanes * sizeof(SimulationRays) + profile.tone_count() * sizeof(Tone);
        if (count > (std::numeric_limits<std::uint64_t>::max() - extra) / bytes)
            throw std::length_error("Matrix overlap source workspace exceeds its address range");
        extra += count * bytes;
    }
    if (fhss_loss) {
        const auto lanes = uses_batched_channel(profile) ? batch_blocks : 1u;
        const auto loss_bytes = sizeof(detail::FhssLossPlan) +
            (lanes + 1) * (sizeof(detail::FhssLossPlan::Reader) + detail::FhssLossPlan::Reader::cache_bytes);
        if (loss_bytes > std::numeric_limits<std::uint64_t>::max() - extra)
            throw std::length_error("Matrix FHSS loss workspace exceeds its address range");
        extra += loss_bytes;
    }
    if (profile.fhss.enabled()) {
        const auto blocks = uses_batched_channel(profile) ? batch_blocks : 1u;
        const auto bytes = (overlap ? 2u : 1u) * (sizeof(HoppingRadio) + blocks * sizeof(RadioWindow) +
            2 * max_fhss_list_size * sizeof(double));
        if (bytes > std::numeric_limits<std::uint64_t>::max() - extra)
            throw std::length_error("Matrix FHSS radio workspace exceeds its address range");
        extra += bytes;
    }
    if (uses_streamed_source(profile)) {
        const auto tones = std::uint64_t{profile.tone_count()};
        if (!tones || payload_count > std::numeric_limits<std::uint64_t>::max() / tones / sizeof(std::uint32_t))
            throw std::length_error("Matrix streamed source workspace exceeds its address range");
        // The TX scope can retain a group of compact placements alongside
        // one materialized keyed schedule.
        const auto schedule_bytes = tones * (sizeof(Tone) + sizeof(std::int8_t)) +
            detail::TransmissionWordContext::interleave_cache_bytes(profile, payload_count);
        if (schedule_bytes > std::numeric_limits<std::uint64_t>::max() - extra)
            throw std::length_error("Matrix streamed schedule workspace exceeds its address range");
        extra += schedule_bytes;
        auto bytes = static_cast<std::uint64_t>(payload_count) * tones * sizeof(std::uint32_t);
        if (profile.guarded_hops()) {
            if (payload_count > (std::numeric_limits<std::uint64_t>::max() - bytes) / sizeof(DataNeighbors))
                throw std::length_error("Matrix streamed edge workspace exceeds its address range");
            bytes += static_cast<std::uint64_t>(payload_count) * sizeof(DataNeighbors);
        }
        if (bytes > std::numeric_limits<std::uint64_t>::max() - extra)
            throw std::length_error("Matrix streamed source workspace exceeds its address range");
        return extra + bytes;
    }
    // The buffered renderer keeps one additional addressed schedule for
    // the next word's selected endpoint while rendering the current word.
    if (payload_count > 1 && profile.smooth_tones()) {
        const auto ahead = sizeof(detail::TransmissionWordContext) +
            std::uint64_t{profile.tone_count()} * (sizeof(Tone) + (profile.hopping ? sizeof(std::int8_t) : 0));
        if (ahead > std::numeric_limits<std::uint64_t>::max() - extra)
            throw std::length_error("Matrix DATA transition workspace exceeds its address range");
        extra += ahead;
    }
    const auto halo = detail::fractional_support_samples + (helper ? helper->lead_samples() + helper->tail_samples() : 0);
    const auto block_bytes = std::uint64_t{profile.max_word_samples()} * sizeof(Sample);
    const auto halo_bytes = std::uint64_t{halo} * sizeof(Sample);
    if (extra > std::numeric_limits<std::uint64_t>::max() - halo_bytes ||
        (block_bytes && payload_count > (std::numeric_limits<std::uint64_t>::max() - halo_bytes - extra) / block_bytes))
        throw std::length_error("Matrix simulation source workspace exceeds its address range");
    return payload_count * block_bytes + halo_bytes + extra;
}

std::uint64_t fm::source_workspace_bytes(const Profile& profile,std::size_t count,FmPath path,SsbFilter filter) {
    if (!profile.coded_mfsk || profile.hopping || profile.fhss.enabled() || profile.iq_rate()!=8000 ||
        (path!=FmPath::audio && path!=FmPath::limiter))
        throw std::invalid_argument("Invalid Matrix FM source profile");
    const auto word=profile.max_word_samples();
    if (!word || count>7200ULL*profile.iq_rate()/word)
        throw std::length_error("Matrix FM simulation exceeds two hours");
    // Charge one schedule and interleave cache through the standard source
    // quote. The transmitter scope releases its context before playback.
    const auto base=simulation_source_workspace_bytes(profile,count,{},false,false,filter);
    const bool audio=path==FmPath::audio;
    const auto extent=count*word+detail::fractional_support_samples+(audio?120*profile.iq_rate()/1000:0);
    constexpr auto block=detail::fm_block_frames;
    // Two quadrature buffers and a phase buffer, including boundary
    // context. Allow for capacity growth on the second render call.
    const auto scratch=audio ? sizeof(detail::FmRepeater)+sizeof(detail::FmExciter)+sizeof(AudioWaveform)+
        fm_sample_limit*sizeof(FmSample)+
        block*sizeof(float)+2*(block+detail::FmExciter::extra_frames)*(2*sizeof(float)+sizeof(double))+
        std::uint64_t(profile.tone_count())*sizeof(DataTone) : sizeof(std::mt19937_64);
    const auto bytes=extent*sizeof(Sample)+scratch;
    if (bytes>std::numeric_limits<std::uint64_t>::max()-base)
        throw std::length_error("Matrix FM simulation workspace overflows");
    return base+bytes;
}

std::uint64_t simulation_carrier_workspace_bytes(std::uint64_t source_bytes, std::uint64_t quiet_count,
        bool declared_oscillators, bool hopping, bool monitor_auxiliary, double carrier_radius_hz) {
    // The device staging reservation includes four words per quiet interval
    // for each lane, in addition to the interval vector on the host.
    constexpr std::uint64_t word_bytes = sizeof(std::uint32_t);
    constexpr std::uint64_t staging_base = maximum_gpu_lanes *
        (20 + 20 * detail::simulation_vulkan_maximum_carrier_records) * word_bytes;
    constexpr std::uint64_t staging_per_quiet = maximum_gpu_lanes * 4 * word_bytes;
    constexpr std::uint64_t interval_bytes = sizeof(std::pair<SampleIndex, SampleIndex>);
    const bool stage = declared_oscillators && !hopping;
    const std::uint64_t fixed = sizeof(CarrierWaveform) + (stage ? staging_base : 0) +
        (monitor_auxiliary ? AuxiliaryMonitor::working_bytes(carrier_radius_hz) : 0);
    const auto maximum = std::numeric_limits<std::uint64_t>::max();
    const auto per_quiet = interval_bytes + (stage ? staging_per_quiet : 0);
    if (source_bytes > maximum - fixed || quiet_count > (maximum - source_bytes - fixed) / per_quiet)
        throw std::length_error("Matrix carrier source workspace exceeds its address range");
    return source_bytes + fixed + quiet_count * per_quiet;
}

std::uint64_t simulation_false_admission_source_workspace_bytes(const Profile& profile, SsbFilter filter) {
    // Complete bursts at both slab edges plus an interpolation halo.
    const auto batch = detail::simulation_vulkan_maximum_samples;
    const auto visits = profile.tone_count();
    const auto burst_words = std::max<std::size_t>(3, acquisition_words().size());
    const auto slab_words = batch / profile.block_samples() + 4;
    return coded_channel_bytes(profile) + ssb_workspace_bytes(profile, filter) +
        std::uint64_t(slab_words + 2 * burst_words) * visits * sizeof(std::uint32_t) +
        simulation_interval_limit * (sizeof(SimulationImpulse) + sizeof(CaptureLevel)) + 64 * 1024;
}

std::vector<SimulationAdapter> simulation_adapters() {
    std::vector<SimulationAdapter> adapters;
    const auto add = [&](SimulationAdapter candidate) {
        auto prior = std::ranges::find_if(adapters, [&](const auto& adapter) {
            return adapter.uuid == candidate.uuid || (candidate.pci && adapter.pci == candidate.pci);
        });
        if (prior == adapters.end()) {
            adapters.push_back(candidate);
        } else {
            prior->renders |= candidate.renders;
            if (!prior->pci) prior->pci = candidate.pci;
        }
    };
    std::string unavailable;
    for (const auto& vulkan : detail::matrix_vulkan_adapters(unavailable))
        add({vulkan.uuid, vulkan.pci, vulkan.integrated, vulkan.renderer_capable});
#if defined(DATAPUMP_MATRIX_CUDA)
    int count = 0;
    if (cudaGetDeviceCount(&count) != cudaSuccess || !count) return adapters;
    // The FFT path uses the current device. The coherent pool can additionally
    // use other visible GPUs with FP16 Tensor Core hardware (SM 7 or later).
    int fft_device = -1;
#if defined(DATAPUMP_MATRIX_CUDA_PROJECTION)
    if (cudaGetDevice(&fft_device) != cudaSuccess) fft_device = -1;
#endif
    for (int index = 0; index < count; ++index) {
        cudaDeviceProp properties{};
        int compute_mode = 0;
        if (cudaGetDeviceProperties(&properties, index) != cudaSuccess ||
            cudaDeviceGetAttribute(&compute_mode, cudaDevAttrComputeMode, index) != cudaSuccess ||
            compute_mode == cudaComputeModeProhibited || (properties.major < 7 && index != fft_device))
            continue;
        SimulationAdapter cuda;
        std::copy_n(properties.uuid.bytes, cuda.uuid.size(), cuda.uuid.begin());
        if (std::ranges::all_of(cuda.uuid, [](auto byte) { return byte == 0; })) continue;
        cuda.integrated = properties.integrated != 0;
        std::array<char, 32> address{};
        unsigned domain = 0, bus = 0, device = 0, function = 0;
        char trailing{};
        if (cudaDeviceGetPCIBusId(address.data(), static_cast<int>(address.size()), index) == cudaSuccess &&
            std::sscanf(address.data(), "%8x:%2x:%2x.%1x%c", &domain, &bus, &device, &function, &trailing) == 4 &&
            device <= 31 && function <= 7)
            cuda.pci = execution::PciAddress{domain, bus, device, function};
        add(cuda);
    }
#endif
    return adapters;
}

Processing simulate(const Profile& profile, const Crypto& key, const Search& requested,
                    std::span<const std::uint16_t> payloads, const Simulation& settings,
                    const Update& update, std::stop_token stop, const Observe& observe,
                    const ObserveTone& observe_tone, const Observe& observe_received) {
    profile.validate();
    requested.validate(profile.iq_rate());
    const auto track_steps = requested.tracking_radius_steps(profile);
    const auto iq_rate = profile.iq_rate_hz();
    const auto render_block_samples = simulation_chunk_samples(profile);
    const detail::FrequencyPath emitted_frequency(settings.path_frequencies);
    const auto& endurance = settings.false_admission;
    if (settings.fm_relay) {
        const auto& r = *settings.fm_relay;
        detail::validate_fm_samples(r);
        if ((profile.so131_narrow && r.path!=FmPath::limiter) ||
            (profile.fm_compact && (r.path != FmPath::audio ||
             profile.transmit_audio_center_hz() != fm::audio_center_hz)) ||
            !profile.coded_mfsk || profile.hopping || profile.fhss.enabled() || iq_rate != 8000 ||
            settings.helper || settings.carrier || settings.cover_power_ratio || settings.wrong_key_overlap_db ||
            settings.courtesy != AveragePower::full || endurance ||
            (r.path != FmPath::audio && r.path != FmPath::limiter) ||
            (r.path == FmPath::audio && profile.transmit_audio_center_hz() != fm::audio_center_hz) ||
            !(r.uplink_cn0_db_hz >= -100 && r.uplink_cn0_db_hz <= 160 &&
              std::abs(r.uplink_error_hz) <= 1.e6 && r.deviation_scale >= 0 && r.deviation_scale <= 2 &&
              r.voice_low_hz >= 100 && r.voice_low_hz <= 600 &&
              r.voice_high_hz >= 1800 && r.voice_high_hz <= 4000 &&
              r.ssb_half_width_hz >= 1100 && r.ssb_half_width_hz <= 1650 &&
              r.loss_db >= 0 && r.loss_db <= 30 && profile.transmit_audio_center_hz() >= 1400 &&
              profile.transmit_audio_center_hz() <= 1850))
            throw std::invalid_argument("Invalid Matrix FM satellite relay or waveform");
    }
    const auto streamed_source = endurance || uses_streamed_source(profile);
    if (settings.fhss_loss_percent > 99 ||
        (settings.fhss_loss_percent && (!profile.fhss.enabled() || profile.hopping || endurance ||
         !settings.data_outages.empty() || settings.radio_restart || settings.wrong_key_overlap_db)))
        throw std::invalid_argument("Matrix FHSS loss requires 0–99 percent and a hopping DATA simulation without other source outages or false admissions");
    if (settings.wrong_key_overlap_db) {
        if (endurance || settings.wrong_key_control || !settings.oscillators ||
            profile.address_mode != AddressMode::utc || profile.hopping ||
            (settings.channel != Channel::flat && settings.channel != Channel::diffuse))
            throw std::invalid_argument("Matrix overlap requires wanted UTC DATA with declared clocks and a flat or diffuse channel");
        (void)amplitude_scale(*settings.wrong_key_overlap_db);
    }
    if (endurance) {
        if (!payloads.empty() || profile.address_mode != AddressMode::utc || profile.hopping ||
            requested.configured_start || requested.acquisition_window_samples ||
            settings.channel != Channel::flat || !settings.oscillators || settings.wrong_key_control ||
            settings.helper || settings.carrier || settings.cover_power_ratio || settings.radio_restart || !settings.data_outages.empty() ||
            !settings.impulses.empty() || !settings.path_gains.empty() || settings.relay_cycle ||
            !emitted_frequency.empty() || settings.inter_message_quiet_slots ||
            observe || observe_tone || observe_received)
            throw std::invalid_argument("Matrix false-admission simulation requires continuous blind UTC flat-channel capture");
        if (endurance->compute_limit.count() < 0)
            throw std::invalid_argument("Matrix false-admission simulation needs a nonnegative compute limit");
        if (!(endurance->seconds > 0.) || !std::isfinite(endurance->seconds))
            throw std::invalid_argument("Matrix false-admission simulation requires a positive duration");
        if (endurance->stimulus != FalseAdmissionStimulus::background &&
            endurance->stimulus != FalseAdmissionStimulus::wrong_key)
            throw std::invalid_argument("Unknown Matrix false-admission stimulus");
    } else if (payloads.empty()) {
        throw std::invalid_argument("Matrix simulation requires at least one word");
    }
    if (settings.channel != Channel::flat && settings.channel != Channel::two_ray &&
        settings.channel != Channel::diffuse && settings.channel != Channel::bounded_rays)
        throw std::invalid_argument("Unknown Matrix simulation channel");
    if (!std::isfinite(settings.block_en0_db) || settings.block_en0_db < -40 || settings.block_en0_db > 100 ||
        !std::isfinite(settings.arrival_seconds) ||
        settings.arrival_seconds < 0 || settings.arrival_seconds > max_simulation_arrival_seconds ||
        !std::isfinite(settings.delay_ms) || settings.delay_ms < 0 || settings.delay_ms > 500 ||
        !std::isfinite(settings.spread_hz) || settings.spread_hz < 0 || settings.spread_hz > 100 ||
        !std::isfinite(settings.common_doppler_hz) || std::abs(settings.common_doppler_hz) > 31.25)
        throw std::invalid_argument("Invalid Matrix simulation channel settings");
    if (!settings.oscillators && (!std::isfinite(settings.carrier_hz) ||
        !std::isfinite(settings.drift_hz_per_second) || !std::isfinite(settings.clock_ppm) ||
        std::abs(settings.clock_ppm) > 1000))
        throw std::invalid_argument("Invalid manual Matrix oscillator settings");
    if (!settings.oscillators && std::abs(settings.carrier_hz) > requested.carrier_radius_hz)
        throw std::invalid_argument("Carrier offset outside receiver search ("+std::to_string(settings.carrier_hz)+
            " Hz vs ±"+std::to_string(requested.carrier_radius_hz)+" Hz)");
    if (profile.sub9() && (settings.spread_hz > .005 || settings.delay_ms > .05))
        throw std::invalid_argument("Sub9 Matrix simulation supports up to 5 mHz Doppler and 0.05 ms delay");
    const auto low_tone = profile.position_hz(profile.position_begin());
    const auto high_tone = profile.position_hz(profile.position_begin() + profile.position_extent() - 1);
    const auto tone_edge = std::max(std::abs(low_tone), std::abs(high_tone)) +
        (profile.hopping ? 6. * profile.bin_spacing_hz() : 0.);
    // Fixed ray laws have known edges. Gaussian rays have no hard support.
    const auto ray_edge = settings.channel == Channel::bounded_rays ? settings.spread_hz / 2. :
        settings.channel == Channel::two_ray ? settings.spread_hz : 0.;
    const bool tune_pilots = !settings.automatic_tuning && !endurance &&
        detail::PilotTuner::eligible(profile, requested);
    // The selected IF can be moved after rendering, but no sampled RF
    // scene can distinguish an aliased sideband. Include the full active
    // Auxiliary footprint, even when the DATA catalogue is narrower.
    const auto check_pilot_band = [&](double excursion, double clock_ppm) {
        if (!tune_pilots || !settings.carrier) return;
        const auto edge = carrier_frequencies(profile).auxiliary_hz - profile.transmit_audio_center_hz() + 125.;
        if (excursion + (edge + ray_edge) * (1. + clock_ppm * fraction_per_ppm) >= iq_rate / 2.)
            throw std::invalid_argument("Matrix Helper and Auxiliary excursion exceeds the sampled RF band");
    };
    if (profile.wide_eme_capture &&
        tone_edge + requested.carrier_radius_hz + requested.wide_offset_guard_hz > profile.capture_iq_edge_hz())
        throw std::invalid_argument("Matrix wide EME search exceeds the guarded real-IF capture band");
    if (settings.radio_restart && (!settings.oscillators || requested.configured_start))
        throw std::invalid_argument("Matrix radio restart requires a declared oscillator and blind reception");
    const auto outage_retunes = std::ranges::any_of(settings.data_outages, [](const auto& outage) {
        return outage.return_rf_fraction.has_value();
    });
    if (settings.automatic_tuning && (!profile.wide_eme_capture || !settings.oscillators ||
        requested.configured_start || settings.radio_restart || outage_retunes))
        throw std::invalid_argument("Matrix automatic tuning needs blind wide EME reception with a declared oscillator and phase-only DATA outages");
    const auto outage_restarts = std::ranges::any_of(settings.data_outages, &SimulationDataOutage::phase_resets_on_return);
    if (outage_restarts && (!settings.oscillators || requested.configured_start))
        throw std::invalid_argument("Matrix DATA outage RF returns require a declared oscillator and blind reception");
    std::optional<DeclaredOscillators> declared;
    if (settings.oscillators) {
        auto model = *settings.oscillators;
        const auto invalid_reference_rate = [&](std::optional<double> rate) {
            return rate && (!model.carrier_slew_hz_per_second || !(*rate >= 0.) || !std::isfinite(*rate));
        };
        if (!(model.clock_bound_ppm >= 0 && model.clock_bound_ppm <= 1000) ||
            !(model.rf_bound_ppm >= 0 && model.rf_bound_ppm <= 1000) ||
            !(std::abs(model.shift_hz) <= 300e9) ||
            !std::isfinite(model.phase_rad_sqrt_s) || model.phase_rad_sqrt_s < 0 ||
            invalid_reference_rate(model.clock_slew_ppm_per_second) || invalid_reference_rate(model.rf_slew_ppm_per_second) ||
            (model.carrier_slew_hz_per_second &&
             !(*model.carrier_slew_hz_per_second >= 0 &&
               *model.carrier_slew_hz_per_second <= maximum_declared_carrier_slew_hz_per_second)))
            throw std::invalid_argument("Invalid declared Matrix oscillator settings");
        if (profile.fhss.enabled()) {
            if (!std::isfinite(model.fhss_correction_hz) || !(model.fhss_if_hz >= 0.) ||
                !(model.fhss_if_error_hz >= 0.) ||
                (model.fhss_if_hz == 0. && model.fhss_if_error_hz != 0.) ||
                (model.fhss_if_hz > 0. && (model.shared_reference || model.fhss_if_hz >= model.shift_hz ||
                 model.fhss_if_error_hz > model.rf_bound_ppm * fraction_per_ppm * model.shift_hz + 1.e-10)))
                throw std::invalid_argument("Invalid Matrix FHSS converter or IF declaration");
            // Direct simulator callers may provide only the nominal dial.
            for (const auto dial : profile.fhss.shifts_hz) {
                const auto excursion = std::abs(dial + model.fhss_correction_hz - model.fhss_if_hz);
                if (excursion + model.fhss_if_hz > std::abs(model.shift_hz)) {
                    if (model.fhss_if_hz > 0.)
                        throw std::invalid_argument("Matrix FHSS converter exceeds the declared IF envelope");
                    model.shift_hz = excursion;
                }
            }
            if (!(std::abs(model.shift_hz) <= 300e9))
                throw std::invalid_argument("Matrix FHSS shift exceeds the supported range");
        }
        if (const auto tuned = model.tuned_rf_error_hz) {
            if (!std::isfinite(*tuned) || !(*tuned > 0.) || model.shared_reference || model.shift_hz == 0. ||
                (model.wander && !model.carrier_slew_hz_per_second))
                throw std::invalid_argument("Matrix external tuning requires a positive residual and an independent RF reference with bounded or stationary motion");
            if (settings.radio_restart)
                throw std::invalid_argument("Matrix radio restart can invalidate external tuning; simulate the full RF envelope or a DATA outage with tuning maintained");
        }
        // A scan must observe the full oscillator. Its resulting tuning
        // report is separate from the simulated RF frequency trajectory.
        if (settings.automatic_tuning) model.tuned_rf_error_hz.reset();
        declared.emplace(model, profile, settings.seed);
        const bool restart_replaces_rf = (settings.radio_restart || outage_retunes) && declared->has_independent_rf();
        if (outage_retunes && restart_replaces_rf && declared->daily_wander())
            throw std::invalid_argument("Matrix DATA outage RF returns require a bounded or stationary oscillator model");
        const auto excursion = declared->maximum_excursion(settings.common_doppler_hz,
                                                          restart_replaces_rf || profile.fhss.enabled());
        check_pilot_band(excursion, model.clock_bound_ppm);
        const auto band_edge = (tone_edge + ray_edge) * (1. + model.clock_bound_ppm * fraction_per_ppm);
        const auto capture_edge = profile.wide_eme_capture || (model.tuned_rf_error_hz && profile.wide_offset_pool()) ?
            std::min(iq_rate / 2., double(profile.capture_iq_edge_hz())) : iq_rate / 2.;
        if (!settings.automatic_tuning && excursion + band_edge >= capture_edge)
            throw std::invalid_argument("Declared Matrix oscillator excursion exceeds the sampled IQ band");
    } else if (profile.wide_eme_capture || tune_pilots) {
        const auto first = settings.carrier_hz + settings.common_doppler_hz;
        const auto last = first + settings.drift_hz_per_second *
            (settings.arrival_seconds + payloads.size() * (double(profile.max_word_samples()) / iq_rate) /
             (1. + settings.clock_ppm * fraction_per_ppm) + settings.delay_ms / 1000.);
        const auto band_edge = (tone_edge + ray_edge) * (1. + std::abs(settings.clock_ppm) * fraction_per_ppm);
        const auto excursion = std::max(std::abs(first), std::abs(last));
        check_pilot_band(excursion, std::abs(settings.clock_ppm));
        if (profile.wide_eme_capture && excursion + band_edge >= profile.capture_iq_edge_hz())
            throw std::invalid_argument("Manual Matrix oscillator excursion exceeds the guarded wide EME IF capture band");
    } else if (profile.sub9()) {
        const auto first = settings.carrier_hz + settings.common_doppler_hz;
        const auto last = first + settings.drift_hz_per_second *
            (payloads.size() * double(profile.max_word_samples()) / iq_rate + settings.delay_ms / 1000.);
        const auto band_edge = profile.tone_spacing_hz() * profile.position_count() / 2. + 2. * settings.spread_hz;
        if (std::max(std::abs(first), std::abs(last)) + band_edge >= iq_rate / 2.)
            throw std::invalid_argument("Manual Sub9 carrier excursion exceeds the sampled IQ band");
    }
    if (!std::isfinite(settings.cover_power_ratio) || settings.cover_power_ratio < 0 || settings.cover_power_ratio > 16)
        throw std::invalid_argument("Matrix cover power ratio must be finite and between 0 and 16");
    if (settings.channel == Channel::flat && (settings.delay_ms != 0 || settings.spread_hz != 0))
        throw std::invalid_argument("Flat Matrix simulation cannot add delay or Doppler spread");
    if (!update) throw std::invalid_argument("Matrix simulation needs a result observer");
    const auto has_oscillator_effect = [&] {
        if (!emitted_frequency.empty()) return true;
        if (settings.common_doppler_hz != 0.) return true;
        if (!declared) return settings.carrier_hz != 0 || settings.drift_hz_per_second != 0 || settings.clock_ppm != 0;
        const auto& model = declared->settings;
        return model.clock_bound_ppm != 0 || (model.shift_hz != 0 && model.rf_bound_ppm != 0 &&
            !model.shared_reference) || model.phase_rad_sqrt_s != 0;
    };
    if (requested.configured_start &&
        (settings.arrival_seconds != 0 || has_oscillator_effect() ||
         settings.capture_clock_offset != std::chrono::nanoseconds::zero() ||
         (settings.helper && settings.helper->lead_seconds != 0)))
        throw std::invalid_argument("Configured-start Matrix comparison requires aligned channel settings");
    if (settings.inter_message_quiet_slots != 0) {
        if (settings.inter_message_quiet_slots != requested.quiet_slots)
            throw std::invalid_argument("Matrix simulation train quiet slots must match the receiver");
        detail::validate_message_train(profile, payloads, settings.inter_message_quiet_slots,
                                       key.has_private_confidentiality());
    } else {
        if (payloads.size() > (key.has_private_confidentiality() ? private_word_limit : message_word_limit()))
            throw std::invalid_argument("Matrix simulation exceeds the bounded DATA words per episode");
        if (std::ranges::any_of(payloads, [](auto payload) { return payload >= words; }))
            throw std::invalid_argument("Matrix payload must fit ten bits");
    }
    if (!settings.data_outages.empty()) {
        if (profile.hopping || settings.helper || settings.cover_power_ratio || settings.radio_restart)
            throw std::invalid_argument("Matrix DATA outages require constant-power DATA with Helper, cover and radio restart off");
        if (settings.data_outages.size() > payloads.size())
            throw std::invalid_argument("Matrix DATA outages require at most one interval per word");
        const auto tones = profile.tone_count();
        std::vector<bool> interrupted(payloads.size());
        for (const auto& outage : settings.data_outages) {
            if (outage.word_index >= payloads.size() || interrupted[outage.word_index] ||
                !outage.tone_count || outage.tone_count > tones / 3 || outage.first_tone > tones - outage.tone_count)
                throw std::invalid_argument("Matrix DATA outage must select distinct words and at most one third of their tones");
            if (payloads[outage.word_index] == quiet_transmit_slot)
                throw std::invalid_argument("Matrix DATA outage cannot select a scheduled quiet slot");
            if (outage.phase_resets_on_return() &&
                (!outage.first_tone || outage.first_tone == tones - outage.tone_count))
                throw std::invalid_argument("Matrix DATA outage phase reset must leave tones on both sides");
            if (const auto fraction = outage.return_rf_fraction) {
                if (!(std::abs(*fraction) <= 1.) || (!declared->has_independent_rf() && *fraction != 0.))
                    throw std::invalid_argument("Matrix DATA outage RF return must stay within the independent RF envelope");
            }
            interrupted[outage.word_index] = true;
        }
    }

    const auto schedule = simulation_source_schedule(profile, requested, settings,
        payloads.size() + profile.receive_tail_slots(payloads.size(), requested.quiet_slots));
    const auto utc_opening = schedule.first_data_utc
        ? std::optional(utc_opening_address(*schedule.first_data_utc, profile)) : std::nullopt;
    std::optional<Crypto> wrong_sender;
    if (settings.wrong_key_control) wrong_sender.emplace(wrong_key_fixture());
    const auto& tx_key = wrong_sender ? *wrong_sender : key;
    SimulationWork work;
    const auto source_started = Clock::now();
    auto search = requested;
    auto source = endurance ? RenderedSource{} :
        render_source(profile, tx_key, schedule.first_ordinal, utc_opening, payloads,
                      search, settings, stop, observe, observe_tone, bool(observe_received));
    std::optional<detail::FhssLossPlan> fhss_loss;
    std::optional<SimulationFhssLossReport> fhss_loss_report;
    if (settings.fhss_loss_percent) {
        fhss_loss.emplace(profile, payloads, settings.fhss_loss_percent, settings.fhss_loss_fixture_seed,
                          schedule.first_ordinal);
        fhss_loss_report = fhss_loss->report(stop);
    }
    std::optional<FalseAdmissionReport> endurance_report;
    std::optional<FalseAdmissionSource> wrong_source;
    std::vector<SimulationImpulse> endurance_impulses;
    if (endurance) {
        const auto rendered_target = std::ceil(endurance->seconds * iq_rate /
            (1. - declared->settings.clock_bound_ppm * fraction_per_ppm));
        const bool wrong = endurance->stimulus == FalseAdmissionStimulus::wrong_key;
        // Bound time spent in tune settling and repeated aperture fill, and
        // bound integer coordinates to exactly representable doubles.
        const auto slots_to_fill = settings.automatic_tuning ? 8. : 2.;
        const auto extra = slots_to_fill * profile.mfsk_interleave_depth() * profile.block_samples() + 2. * iq_rate;
        const auto horizon = (settings.automatic_tuning ? 3. : 1.) * rendered_target + extra;
        if (!std::isfinite(horizon) || horizon >= detail::simulation_vulkan_coordinate_limit ||
            horizon / iq_rate > std::chrono::duration<double>(UtcTime::max() - *schedule.first_data_utc).count())
            throw std::length_error("Matrix false-admission simulation exceeds the UTC or sample range");
        endurance_report.emplace();
        endurance_report->required_samples = static_cast<SampleIndex>(rendered_target);
        source.horizon = static_cast<SampleIndex>(horizon);
        source.physical_end = wrong ? source.horizon : 0;
        if (wrong) wrong_source.emplace(profile, *schedule.first_data_utc, settings.seed, endurance->lead_in,
                                        search.quiet_slots);
        endurance_impulses = false_admission_impulses(endurance->seconds, iq_rate, settings.seed, *endurance_report);
        check_operation_workspace(profile, search, simulation_false_admission_source_workspace_bytes(profile, settings.ssb_filter));
    }
    std::optional<RadioRestart> restart;
    if (settings.radio_restart) {
        restart.emplace(*settings.radio_restart, *declared, profile, source,
                        source.data_start + profile.word_offset(schedule.first_ordinal, payloads.size()), settings.seed);
        work.render_status = "CPU renderer for the simulated radio restart";
    }
    std::optional<DataOutageRestarts> data_restarts;
    if (outage_restarts)
        data_restarts.emplace(*declared, profile, source, schedule.first_ordinal, settings.data_outages, settings.seed);
    work.source_seconds = elapsed(source_started);
    work.render_seconds += work.source_seconds;
    if (stop.stop_requested()) throw std::runtime_error("Matrix simulation cancelled");
    const auto delay_samples = settings.delay_ms * iq_rate / 1000.0;
    const double clock_scale = declared ? 1. : 1.0 + settings.clock_ppm * fraction_per_ppm;
    // The final quiet aperture needs future fit and tracking support. Blind
    // DATA tracking can also place that aperture one local fit neighborhood
    // later than the nominal simulation schedule. Keep sampling the channel
    // past both neighborhoods so the receiver can score the physical quiet.
    const auto step = profile.acquisition_step_samples();
    const auto fitting_support = profile.long_tone_energy() ? step : profile.tone_samples();
    const auto timing_support = fitting_support + track_steps * step;
    const auto timing_guard = requested.configured_start ? timing_support : 2 * timing_support;
    const auto clock_bound_ppm = declared ? declared->settings.clock_bound_ppm : std::abs(settings.clock_ppm);
    const auto clock_margin_ppm = clock_bound_ppm +
        std::max(requested.clock_trial_ppm, requested.clock_tolerance_ppm);
    const auto clock_margin = static_cast<std::size_t>(
        std::ceil(std::max(4u, profile.mfsk_interleave_depth() + 1u) *
                  profile.max_word_samples() * clock_margin_ppm * 1.001e-6));
    const auto tail_samples = timing_guard + clock_margin +
        static_cast<std::size_t>(std::ceil(delay_samples)) + 2 * detail::fractional_support_samples;
    const double arrival = settings.arrival_seconds * iq_rate;
    const auto target = arrival + source.horizon + tail_samples;
    const auto slowest = declared ? 1. - clock_bound_ppm * fraction_per_ppm : clock_scale;
    const double output_samples = std::ceil(target / slowest);
    const auto sample_limit = endurance ? detail::simulation_vulkan_coordinate_limit :
        static_cast<SampleIndex>(std::numeric_limits<std::size_t>::max());
    if (!std::isfinite(output_samples) || output_samples <= 0 ||
        output_samples >= static_cast<double>(sample_limit))
        throw std::length_error("Matrix simulation exceeds sample index range");
    auto output_count = static_cast<SampleIndex>(output_samples);
    if (declared && clock_bound_ppm != 0) {
        // The source mapping has strictly positive rate. Solve for the first
        // capture coordinate beyond the full delayed-tail and quiet support.
        SampleIndex first = 0;
        while (first < output_count) {
            const auto middle = std::midpoint(first, output_count);
            if (declared->source_sample(middle, iq_rate) < target) first = middle + 1;
            else output_count = middle;
        }
    }
    // FIR history is in receiver samples, after the clock mapping. Listen
    // through its decay without shifting the transmitted calendar.
    if (settings.ssb_filter != SsbFilter::off) {
        const auto tail = detail::ReceiveIf::tail_samples(profile.iq_rate());
        if (output_count >= sample_limit - tail)
            throw std::length_error("Matrix SSB filter tail exceeds sample index range");
        output_count += tail;
    }
    const auto data_arrival_seconds = (double(source.data_start) / iq_rate + settings.arrival_seconds) /
        (streamed_source || declared ? 1. : clock_scale);
    const auto path_levels = capture_levels(settings.path_gains, iq_rate, output_count, [](const auto& event) {
        return event.gain_db ? amplitude_scale(*event.gain_db) : 0.;
    }, settings.path_gains_from_data ? std::optional{data_arrival_seconds} : std::nullopt);
    const auto relay_cycle = settings.relay_cycle ?
        std::optional{relay_cycle_samples(*settings.relay_cycle, iq_rate, data_arrival_seconds)} : std::nullopt;
    const auto impulse_levels = capture_levels(endurance ? endurance_impulses : settings.impulses,
        iq_rate, output_count, [](const auto& event) {
        return amplitude_scale(event.excess_db);
    });
    std::optional<HoppingRadio> radio;
    if (profile.fhss.enabled() && !endurance)
        radio.emplace(profile, tx_key, schedule.first_ordinal, utc_opening, source.physical_end,
                      settings.seed, uses_batched_channel(profile) ? batch_blocks : 1u);
    const auto oscillator_report = [&](SampleIndex count) -> std::optional<SimulationOscillatorReport> {
        if (!declared) return {};
        auto report = declared->report(count, iq_rate);
        if (restart) {
            const auto source_sample = count ? declared->source_sample(count - 1, iq_rate) - arrival : 0.;
            restart->describe(report, std::clamp(source_sample, 0., double(source.physical_end)), source,
                [&](SampleIndex sample) { return radio ? declared->hop_ratio(radio->dial_at(sample)) : 1.; });
        }
        if (data_restarts && count) {
            const auto sample = declared->source_sample(count - 1, iq_rate) - arrival;
            data_restarts->describe(report, static_cast<std::size_t>(std::clamp(sample, 0., double(source.physical_end))));
        }
        if (radio) radio->describe(report, declared->audio_scale);
        return report;
    };
    std::optional<detail::AutomaticTuner> tuner;
    if (settings.automatic_tuning) {
        const auto setup_started = Clock::now();
        static_assert(detail::AutomaticTuner::look_samples == input_chunk);
        // Include the declared device allowance and the public bounds for
        // receiver audio-clock contribution and bulk Doppler. No realized
        // frequency, measured RF trajectory or transmitter metadata is used.
        const auto envelope = declared->declared_rf_ppm() * std::abs(declared->rf_scale) +
            declared->settings.clock_bound_ppm * std::abs(declared->audio_scale) + 31.25;
        const auto word_seconds = double(profile.block_samples()) / iq_rate;
        // Include one word and the maximum quarter-word feedback slab in
        // the motion allowance before postponing a dial correction.
        const auto word_budget = 1.25 * word_seconds * requested.carrier_slew_hz_per_second.value_or(0.f) +
            profile.tone_spacing_hz();
        tuner.emplace(envelope, profile.block_samples(), requested.carrier_radius_hz, word_budget, stop);
        work.receiver_setup_seconds += elapsed(setup_started);
    }
    std::optional<detail::PilotFrontEnd> pilot_if;
    std::optional<detail::ReceiveIf> ssb_if;
    if (tune_pilots || settings.ssb_filter != SsbFilter::off) {
        const auto started = Clock::now();
        if (tune_pilots)
            pilot_if.emplace(profile, requested.carrier_radius_hz, settings.ssb_filter);
        else
            ssb_if.emplace(profile.iq_rate(), settings.ssb_filter);
        work.receiver_setup_seconds += elapsed(started);
    }
    const auto tuning_report = [&]() -> std::optional<SimulationTuningReport> {
        if (tuner) return tuner->report();
        return {};
    };
    update({{}, {}, 0, output_count, oscillator_report(0), tuning_report(), 0., endurance_report, fhss_loss_report});

    // Keep measured rows throughout the receive timeline, including the first
    // and last cell. Long profiles skip whole rows and preserve sample offsets.
    const auto capture_cells = 1 + (output_count - 1) / cell_samples;
    const auto capture_stride = std::max<std::size_t>(1,
        (capture_cells + simulation_capture_row_limit - 3) / (simulation_capture_row_limit - 1));
    std::optional<modem::detail::search_fft::FloatPlan> capture_plan;
    std::optional<ReplaySpectrum> capture_spectrum;
    if (observe_received) {
        try { capture_plan.emplace(cell_samples, stop); }
        catch (...) { /* Display preparation is optional. */ }
        if (capture_plan && streamed_source) {
            const auto snapshots_per_average = profile.sub9() ?
                std::clamp<std::size_t>(profile.cells_per_tone / (2 * capture_stride), 1, 4) : 4;
            try { capture_spectrum.emplace(replay_fft_samples(profile, settings), output_count,
                                           snapshots_per_average * capture_stride * cell_samples, profile.sub9(), stop); }
            catch (...) { /* Keep the ordinary capture observations. */ }
        }
    }
    SampleIndex last_capture_input_end = 0;
    SampleIndex unobserved_samples = 0;
    bool capture_gap = false;
    unsigned previous_capture_command = 0;

    if (utc_opening && search.configured_start) {
        search.first_ordinal = schedule.first_ordinal;
        search.configured_utc_opening = utc_opening;
    }
    const auto receiver_setup_started = Clock::now();
    Receiver receiver(profile, key, search);
    const auto elapsed_capture = [&](SampleIndex frame) -> long double {
        if (declared) return declared->source_sample(frame, iq_rate) / iq_rate;
        return static_cast<long double>(frame) * (streamed_source ? clock_scale : 1.) / iq_rate;
    };
    std::optional<UtcTime> capture_utc;
    if (schedule.first_data_utc) {
        capture_utc = simulation_capture_utc(settings, *schedule.first_data_utc, data_arrival_seconds,
                                             elapsed_capture(output_count - 1));
        receiver.set_capture_utc(*capture_utc);
    }
    work.receiver_setup_seconds += elapsed(receiver_setup_started);
    std::optional<modem::detail::SpreadRay> two_ray;
    if (settings.channel == Channel::two_ray) {
        two_ray.emplace(iq_rate, settings.spread_hz, settings.seed ^ 0x4d41545249585452ULL);
    }
    std::complex<double> bounded_echo_phase{1, 0};
    if (settings.channel == Channel::bounded_rays) {
        std::mt19937_64 random(settings.seed ^ 0x965d607bc54f3289ULL);
        bounded_echo_phase = std::polar(1., tau * std::generate_canonical<double, 53>(random));
    }

    std::complex<double> static_direct{}, static_delayed{};
    if (settings.channel == Channel::diffuse && settings.spread_hz == 0) {
        std::mt19937_64 propagation_random(settings.seed);
        std::normal_distribution<double> ray(0, .7071067811865475244);
        static_direct = {ray(propagation_random), ray(propagation_random)};
        static_delayed = {ray(propagation_random), ray(propagation_random)};
    }
    work.channel_center_fading_db = sample_channel_center_fading(profile, settings, payloads, source.data_start,
                                                                 schedule.first_ordinal, static_direct, static_delayed);
    // block_en0_db is the received ratio *after* the two-leg budget has
    // priced the mean drive. Match noise to the emitted energy units so
    // the reduced uplink is charged exactly once, even under compression.
    const auto noise_variance = average_fraction(settings.courtesy) * profile.data_energy_samples() /
                                std::pow(10.0, settings.block_en0_db / 10.0);
    // At low C/N0 a +90 dB dwell can exceed the input guard in units
    // where the wanted amplitude is one. Set a single capture gain before
    // any draws, keeping nominal noise RMS <= 1 and all ratios intact.
    const double capture_gain = fhss_loss ? 1. / std::sqrt(std::max(1., noise_variance)) : 1.;
    const double captured_noise = noise_variance * capture_gain * capture_gain;
    const background_noise::Config noise_config{.mode = background_noise::Mode::RelativeWatts,
        .value = noise_variance, .reference_mean_square = 1., .reference_watts = 1.};
    double phase = 0;
    double previous_frequency = 0;
    const auto nominal_diffusion = declared ? declared->settings.phase_rad_sqrt_s / std::sqrt(iq_rate) : 0.;
    PhaseProcess wanted_phase(settings.seed);
    constexpr auto progress_interval = std::chrono::milliseconds(250);
    auto next_progress = Clock::now() + progress_interval;
    const auto channel_end = streamed_source ? source.physical_end : source.horizon;
    const auto support_end = channel_end + delay_samples + detail::fractional_support_samples;
    const auto rf_in_carrier = !(restart && restart->replaces_rf()) && !(data_restarts && data_restarts->replaces_rf());
    const double passband = tuner ? profile.capture_iq_edge_hz() - tone_edge - ray_edge - settings.spread_hz :
                                    std::numeric_limits<double>::infinity();
    const auto prepare = [&](SampleIndex offset, std::size_t count, std::span<double> diffusion,
                             OverlapSource* other = nullptr) {
        SimulationBlock block;
        if (!declared) return block;
        const auto& clocks = other ? other->clocks : *declared;
        block.clock = clocks.clock_chunk(offset, count, iq_rate);
        // The source time is strictly increasing. No later sample needs the
        // oscillator once the entire declared source and delay support ended.
        block.source_finished = !other && streamed_source && double(offset) + block.clock.initial - arrival >= support_end;
        if (block.source_finished) return block;
        block.carrier = clocks.carrier_chunk(offset, count, iq_rate, settings.common_doppler_hz, other || rf_in_carrier);
        if (!diffusion.empty()) {
            auto& process = other ? other->diffusion : wanted_phase;
            const auto sigma = nominal_diffusion * std::sqrt(1. + block.clock.step);
            if (sigma > 0) work.phase_increments += count - (offset == 0);
            for (std::size_t i = 0; i < count; ++i) {
                if (sigma > 0 && offset + i) {
                    process.phase += sigma * process.noise(process.random);
                    if (std::abs(process.phase) >= tau) process.phase = std::remainder(process.phase, tau);
                }
                diffusion[i] = process.phase;
            }
        }
        if (tuner) {
            const auto offset_hz = tuner->offset_hz();
            const auto radians_per_sample = tau * offset_hz / iq_rate;
            block.carrier.initial -= tau * std::remainder(offset_hz * double(offset) / iq_rate, 1.);
            block.carrier.step -= radians_per_sample;
            const auto residual = [&](double index) {
                return block.carrier.derivative(index) * iq_rate / tau;
            };
            // A conservative virtual analog IF admits the complete tone
            // footprint only while it fits inside the passband. Reject it
            // before sampling so far-off RF cannot alias into tuner evidence.
            const auto edge = std::max(std::abs(residual(0.)), std::abs(residual(count))) +
                tone_edge + ray_edge + settings.spread_hz;
            block.source_finished = tuner->settling() ||
                (emitted_frequency.empty() && !radio && edge >= profile.capture_iq_edge_hz());
        }
        return block;
    };

    const auto render_sampled_source = [&](SampleIndex offset, std::span<Sample> chunk, std::span<const double> diffusion,
                                           const SimulationBlock& block, SimulationLane& lane, const auto& emitted) {
        const auto source_index = [&](std::size_t i) {
            const auto absolute = offset + i;
            return declared ? double(absolute) + block.clock.at(double(i)) - arrival :
                double(absolute) * clock_scale - arrival;
        };
        const auto wanted = [&](double index, double common_hz, double source_scale) -> std::complex<double> {
            if (lane.fhss_loss && lane.fhss_loss->at(index - double(source.data_start)) == detail::FhssLoss::attenuated)
                return {};
            auto value = emitted(index);
            if (!emitted_frequency.empty()) {
                const double seconds = (index - double(source.data_start)) / iq_rate;
                const double frequency = common_hz + emitted_frequency.frequency(seconds) * source_scale;
                const double footprint = tone_edge * std::abs(source_scale) + ray_edge + settings.spread_hz;
                // The virtual analog IF rejects the full shifted footprint
                // before sampling. Large translator errors cannot alias back
                // into the modeled receiver or its automatic-tuning evidence.
                if (std::abs(frequency) + footprint >=
                    std::min(iq_rate / 2., double(profile.capture_iq_edge_hz()))) return {};
                value *= std::polar(1., tau * emitted_frequency.cycles(seconds));
            }
            return block.radio ? value * block.radio->at(index).transmitter : value;
        };
        const auto propagated = [&](std::size_t i) {
            if (block.source_finished) return std::complex<double>{};
            const double tx_index = source_index(i);
            const double tx_seconds = tx_index / iq_rate;
            if (emitted_frequency.empty() && tuner && block.radio && !block.in_band(tx_index, i, iq_rate, passband))
                return std::complex<double>{};
            double common_hz=0.,source_scale=1.;
            if (!emitted_frequency.empty()) {
                source_scale = declared ? 1. + block.clock.derivative(double(i)) : clock_scale;
                common_hz = declared ? block.carrier.derivative(double(i)) * iq_rate / tau :
                    settings.carrier_hz + settings.common_doppler_hz + settings.drift_hz_per_second * tx_seconds;
                if (block.radio) common_hz += (block.radio->at(tx_index).ratio - 1.) *
                    block.radio->rf.derivative(double(i)) * iq_rate / tau;
            }
            auto value = wanted(tx_index, common_hz, source_scale);
            if (tx_index >= 0 && tx_index < support_end) {
                if (lane.direct) {
                    const auto d = lane.direct->value(tx_seconds);
                    const auto r = lane.delayed->value(tx_seconds);
                    const auto echo = wanted(tx_index - delay_samples, common_hz, source_scale);
                    value = (value * d + echo * r) * .7071067811865475244;
                } else if (settings.channel == Channel::diffuse) {
                    const auto echo = wanted(tx_index - delay_samples, common_hz, source_scale);
                    value = (value * static_direct + echo * static_delayed) * .7071067811865475244;
                } else if (two_ray) {
                    const auto delayed_sample = wanted(tx_index - delay_samples, common_hz, source_scale);
                    value = two_ray->process(value, delayed_sample);
                } else if (settings.channel == Channel::bounded_rays) {
                    const auto echo = wanted(tx_index - delay_samples, common_hz, source_scale);
                    const auto rotation = std::polar(1., std::numbers::pi * settings.spread_hz * tx_seconds);
                    value = (value * std::conj(rotation) + echo * bounded_echo_phase * rotation) * .7071067811865475244;
                }
                const auto retune = block.radio ? block.radio->correction(tx_index, double(i)) : 0.;
                if (declared) {
                    const auto offset_phase = diffusion.empty() ? 0. : diffusion[i];
                    value *= std::polar(1., offset_phase + block.carrier.at(double(i)) + retune);
                } else {
                    const double frequency = settings.carrier_hz + settings.common_doppler_hz +
                        settings.drift_hz_per_second * tx_seconds;
                    phase += tau * (previous_frequency + frequency) * .5 / iq_rate;
                    previous_frequency = frequency;
                    value *= std::polar(1., phase + retune);
                }
            }
            return value;
        };
        const auto store = [&](std::size_t i, std::complex<double> value) {
            value *= capture_gain;
            chunk[i] = {static_cast<float>(value.real()), static_cast<float>(value.imag())};
        };
        // One renderer call processes at most one input block. Keep the
        // draws in double precision until noise and propagation are combined.
        std::array<std::complex<double>, input_chunk> noise;
        lane.noise.fill_gaussian_complex(std::span(noise).first(chunk.size()));
        if (lane.fhss_loss && !block.source_finished) {
            // Raise the total noise variance by 90 dB for the selected dwell.
            // Noise is added after propagation and survives signal blackouts.
            constexpr double noise_scale = 31622.776601683792;
            for (std::size_t i = 0; i < chunk.size(); ++i)
                if (lane.fhss_loss->at(source_index(i) - double(source.data_start)) == detail::FhssLoss::noisy)
                    noise[i] *= noise_scale;
        }
        if (path_levels.empty() && impulse_levels.empty() && !relay_cycle) {
            if (block.source_finished) {
                for (std::size_t i = 0; i < chunk.size(); ++i) store(i, noise[i]);
            } else {
                for (std::size_t i = 0; i < chunk.size(); ++i)
                    store(i, propagated(i) + noise[i]);
            }
        } else {
            for (SampleIndex first = offset, after; first < offset + chunk.size(); first = after) {
                after = offset + chunk.size();
                auto gain = capture_level_at(path_levels, lane.path_interval, first, after, 1.);
                if (relay_cycle) {
                    const auto [active, remaining] = relay_cycle->segment(first);
                    after = first + std::min(after - first, remaining);
                    if (!active) gain = 0.;
                }
                const auto impulse = capture_level_at(impulse_levels, lane.impulse_interval, first, after, 0.);
                for (std::size_t i = first - offset; i < after - offset; ++i) {
                    auto value = propagated(i) * gain + noise[i];
                    if (impulse != 0) value += lane.impulse->gaussian_complex() * impulse;
                    store(i, value);
                }
            }
        }
    };
    const auto render = [&](SampleIndex offset, std::span<Sample> chunk, std::span<const double> diffusion,
                            const SimulationBlock& block, SimulationLane& lane) {
        if (wrong_source) {
            render_sampled_source(offset, chunk, diffusion, block, lane,
                                  [&](double index) { return wrong_source->sample(index); });
        } else if (restart) {
            render_sampled_source(offset, chunk, diffusion, block, lane,
                                  [&](double index) { return restart->sample(source, index,
                                      block.radio ? block.radio->at(index).ratio : 1.); });
        } else if (data_restarts && block.radio && data_restarts->replaces_rf() && !block.source_finished) {
            render_sampled_source(offset, chunk, diffusion, block, lane, [&](double index) {
                const auto value = source.sample(index);
                if (index < 0. || value == std::complex<double>{}) return value;
                return value * std::polar(1., data_restarts->hopping_phase(index, block.radio->at(index).ratio));
            });
        } else if (data_restarts && !block.source_finished) {
            const auto first_source = double(offset) + block.clock.initial - arrival;
            const auto last = chunk.size() - 1;
            const auto last_source = double(offset + last) + block.clock.at(double(last)) - arrival;
            const auto cells = source_phase_cells(first_source, last_source, delay_samples, source.physical_end);
            // One render block plus the maximum permitted delay, stretch,
            // and alignment halo. Use the same table layout as Vulkan.
            constexpr auto capacity = (input_chunk + input_chunk / 1000 + 16000) / cell_samples + 3;
            std::array<detail::SimulationSourcePhase, capacity> phase;
            if (cells.count > phase.size()) throw std::length_error("Matrix CPU source phase table exceeds its assignment bound");
            data_restarts->fill(cells.first, std::span(phase).first(cells.count));
            render_sampled_source(offset, chunk, diffusion, block, lane, [&](double index) {
                const auto baseband = source.sample(index);
                if (baseband == std::complex<double>{}) return baseband;
                const auto relative = index - double(cells.first);
                const auto cell = static_cast<std::size_t>(relative) / cell_samples;
                const auto local = relative - double(cell * cell_samples);
                const auto& p = phase[cell];
                return baseband * std::polar(1., p[0] + local * (p[1] + local * p[2]));
            });
        } else {
            render_sampled_source(offset, chunk, diffusion, block, lane,
                                  [&](double index) { return source.sample(index); });
        }
    };

    // Align capture-date refreshes to render blocks, before the receiver sees
    // the samples dated by each anchor.
    const auto refresh_samples = static_cast<std::size_t>(std::ceil(60. * iq_rate));
    const auto refresh_period = ((refresh_samples + render_block_samples - 1) / render_block_samples) *
        render_block_samples;
    const bool dated = capture_utc.has_value() && (streamed_source || declared);
    const auto snapshot = [&] {
        auto report = receiver.processing();
        report.simulation_work = work;
        if (pilot_if) report.helper_tuning = pilot_if->report();
        return report;
    };
    const auto finish_capture_gap = [&]() -> std::optional<Receipt> {
        if (!unobserved_samples) return {};
        std::optional<Receipt> missed;
        while (unobserved_samples) {
            const auto skip = static_cast<std::size_t>(std::min<SampleIndex>(
                unobserved_samples, std::numeric_limits<std::size_t>::max()));
            missed = receiver.skip_input(skip);
            tuner->account_gap(skip);
            unobserved_samples -= skip;
        }
        // Once DATA is admitted, show any interruption in message history.
        // Before acquisition, scan gaps are already described by the tuner.
        if (tuner->report().confirmed_sample) return missed;
        return {};
    };
    SampleIndex processed = 0;
    SampleIndex scored_before_gap = 0, segment_first = 0;
    bool endurance_done = false;
    const auto fill_samples = receiver.processing().acquisition_fill_samples;
    std::optional<double> in_band_since;
    // A wide search can extend well beyond a selected radio filter. Require
    // the residual carrier to stay inside both for a whole wrong-key word.
    // Individual edge tones can still suffer attenuation in this experiment.
    const double radius = requested.carrier_radius_hz;
    const auto exposure_low = (ssb_if ? std::max(-radius, ssb_if->low_hz()) : -radius) * tau / iq_rate;
    const auto exposure_high = (ssb_if ? std::min(radius, ssb_if->high_hz()) : radius) * tau / iq_rate;
    const auto advance_wrong_source = [&](SampleIndex slab_offset, std::size_t first, std::size_t count,
                                          std::span<const SimulationBlock> prepared, bool dispatching) {
        const auto tx_sample = [&](SampleIndex receive_sample) {
            return double(elapsed_capture(receive_sample) * iq_rate) - arrival;
        };
        // A word qualifies only when its full RF duration passed the sampled
        // IF and lay within the active keyed receive search. Scanning or
        // settling does not qualify, even if a word was transmitted then.
        for (auto local = first; local < first + count;) {
            const auto block_index = local / render_block_samples;
            const auto next = std::min(first + count, (block_index + 1) * render_block_samples);
            const auto& block = prepared[block_index];
            const auto begin = double(local % render_block_samples);
            const auto end = begin + (next - local);
            const auto frequency = [&](double n) {
                return block.carrier.step + n * (2. * block.carrier.quadratic + 3. * n * block.carrier.cubic);
            };
            const auto inside = [&](double radians_per_sample) {
                return radians_per_sample >= exposure_low && radians_per_sample <= exposure_high;
            };
            bool in_band = inside(frequency(begin)) && inside(frequency(end));
            if (block.carrier.cubic != 0.) {
                const auto turn = -block.carrier.quadratic / (3. * block.carrier.cubic);
                if (turn > begin && turn < end) in_band &= inside(frequency(turn));
            }
            if (!dispatching || block.source_finished || !in_band) in_band_since.reset();
            else if (!in_band_since) in_band_since = tx_sample(slab_offset + local);
            wrong_source->advance(tx_sample(slab_offset + next), in_band_since);
            local = next;
        }
        endurance_report->transmitted_words = wrong_source->transmitted_words();
        endurance_report->in_band_words = wrong_source->in_band_words();
    };
    std::optional<AuxiliaryMonitor> auxiliary;
    std::optional<AuxiliaryObservation> pending_auxiliary;
    // The monitor needs consecutive records even when the waterfall samples
    // only one cell every few seconds. Spread up to eight three-minute
    // observations across long captures, starting at the first sample.
    // Short captures, live RX, DATA and propagation consume the full stream.
    const auto beacon_window = static_cast<SampleIndex>(std::ceil(180. * iq_rate));
    const auto beacon_period = std::max(beacon_window, 1 + (output_count - 1) / 8);
    const auto auxiliary_radius = pilot_if || tuner ? 0. : search.carrier_radius_hz;
    if (capture_plan && settings.carrier) {
        const auto anchor = capture_utc ? std::chrono::duration<long double>(capture_utc->time_since_epoch()).count() : 0.L;
        auxiliary.emplace(profile, &key, static_cast<std::uint64_t>(std::max(0.L, anchor) * 65536), auxiliary_radius);
    }
    const auto consume = [&](SampleIndex offset, std::span<const Sample> chunk,
                             std::size_t first, std::span<const SimulationBlock> prepared) {
        const auto count = chunk.size();
        if (capture_plan && (!tuner || !tuner->settling()) && !stop.stop_requested()) {
            const auto observer_started = Clock::now();
            try {
                // A discontinuity in input is different from a skipped FFT
                // snapshot. Keep a gap pending until the next observed row.
                const auto command = tuner ? tuner->report().commands : 0u;
                if (offset != last_capture_input_end || command != previous_capture_command) {
                    capture_gap = true;
                    if (capture_spectrum) capture_spectrum->start_bucket(offset);
                }
                previous_capture_command = command;
                last_capture_input_end = offset + count;
                const auto spectrum_through = [&](std::size_t through) -> std::shared_ptr<const AveragedCaptureSpectrum> {
                    if (!capture_spectrum) return {};
                    try {
                        capture_spectrum->collect(offset, chunk, through, stop);
                        return capture_spectrum->finish(through, captured_noise);
                    } catch (...) {
                        // The optional average can fail independently of raw FFT and IQ observations.
                        capture_spectrum.reset();
                        return {};
                    }
                };
                for (std::size_t first = 0; first < count && !stop.stop_requested(); first += cell_samples) {
                    const auto absolute = offset + first;
                    const auto samples = std::min<std::size_t>(cell_samples, count - first);
                    const auto phase = (absolute / cell_samples) % capture_stride;
                    if (auxiliary && absolute % beacon_period < beacon_window) {
                        if (auto measured = auxiliary->append(chunk.subspan(first, samples), absolute);
                            measured && (!pending_auxiliary || !pending_auxiliary->callsign_decoded ||
                                         !measured->callsign.empty()))
                            pending_auxiliary = std::move(measured);
                    }
                    if (phase && absolute + samples != output_count)
                        continue;
                    CaptureRow row;
                    row.first_sample = absolute;
                    if (pending_auxiliary) {
                        row.auxiliary.emplace(std::move(*pending_auxiliary));
                        pending_auxiliary.reset();
                    }
                    row.sample_count = samples;
                    row.gap_before = std::exchange(capture_gap, false);
                    if (capture_stride > 1) row.snapshot_step_samples = capture_stride * cell_samples;
                    // A unit-normalized FFT averages independent complex
                    // samples, making expected bin power variance / samples.
                    if (captured_noise > 0)
                        row.noise_reference_db = static_cast<float>(10 * std::log10(captured_noise / double(samples)));
                    row.averaged_spectrum = spectrum_through(absolute + samples);
                    std::copy_n(chunk.begin() + first, samples, row.iq.begin());
                    detail::measure_capture_row(row, *capture_plan, profile.wide_audio_capture() || profile.sub9());
                    observe_received(std::move(row));
                }
                if (!stop.stop_requested()) (void)spectrum_through(offset + count);
            } catch (...) {
                // An optional observer must not stop post-channel scoring.
                capture_plan.reset();
                capture_spectrum.reset();
            }
            work.observer_seconds += elapsed(observer_started);
        }
        const auto receiver_started = Clock::now();
        std::vector<Receipt> receipts;
        const bool dispatching = !tuner || tuner->dispatching_data();
        if (!dispatching) {
            unobserved_samples += count;
            if (endurance_report) {
                if (tuner->settling()) endurance_report->settling_samples += count;
                // A partial FFT look does not observe this interval.
                else if (count == detail::AutomaticTuner::look_samples)
                    endurance_report->scanned_samples += count;
            }
        } else {
            const bool resumed_capture = unobserved_samples != 0;
            auto missed = finish_capture_gap();
            if (resumed_capture && endurance_report) {
                scored_before_gap = endurance_report->scored_samples;
                segment_first = offset;
            }
            if (dated && offset && (resumed_capture || offset % refresh_period == 0)) {
                // Refresh as a dated live input would, following the actual
                // simulated device clock instead of the nominal IQ period.
                const auto elapsed = std::chrono::duration<long double>{elapsed_capture(offset)};
                receiver.set_capture_utc(*capture_utc + std::chrono::round<std::chrono::nanoseconds>(elapsed));
            }
            // Decide an RF candidate on all real samples available at its
            // deadline, including the last incomplete detector aperture.
            const bool drain = offset + count == output_count ||
                               (tuner && tuner->confirmation_due(offset + count));
            receipts = receiver.push_stream(chunk, drain, stop);
            if (missed) receipts.insert(receipts.begin(), std::move(*missed));
        }
        work.receiver_seconds += elapsed(receiver_started);
        if (tuner && (!tuner->report().confirmed || !receipts.empty()) && !stop.stop_requested()) {
            const auto tuner_started = Clock::now();
            tuner->observe(chunk, offset + count, receipts, stop);
            if (dispatching && !tuner->dispatching_data()) {
                // A keyed recenter can end a capture early. These final
                // receipts still belong to the old dial, before skip_input.
                auto tail = receiver.push_stream({}, true, stop);
                std::move(tail.begin(), tail.end(), std::back_inserter(receipts));
            }
            work.receiver_seconds += elapsed(tuner_started);
        }
        const auto now = Clock::now();
        processed = offset + count;
        if (wrong_source) advance_wrong_source(offset - first, first, count, prepared, dispatching);
        const bool limit_elapsed = endurance && endurance->compute_limit.count() &&
            std::chrono::duration_cast<std::chrono::milliseconds>(now - source_started) >= endurance->compute_limit;
        const bool inspect_endurance = endurance_report &&
            (tuner || limit_elapsed || processed >= endurance_report->required_samples);
        if (!receipts.empty() || now >= next_progress || inspect_endurance) {
            const auto observer_started = Clock::now();
            auto processing = snapshot();
            if (endurance_report) {
                const auto start = segment_first + fill_samples;
                endurance_report->scored_samples = scored_before_gap +
                    (processing.scored_through > start ? processing.scored_through - start : 0);
                const bool received_data = std::ranges::any_of(receipts, [](const Receipt& receipt) {
                    return receipt.decision == Decision::data || receipt.decision == Decision::complete;
                });
                const bool exercised = !wrong_source || (endurance_report->in_band_words &&
                    endurance_report->scored_samples >= std::min<SampleIndex>(
                        profile.block_samples(), endurance_report->required_samples));
                const auto watched = endurance_report->scanned_samples + endurance_report->scored_samples;
                endurance_report->completed = !received_data && !processing.acquisition_exhausted && exercised &&
                    watched >= endurance_report->required_samples;
                endurance_done = received_data || processing.acquisition_exhausted || endurance_report->completed;
                // Allow at least two full monitored intervals even on slow hosts.
                // Completion and actual admissions take precedence at the boundary.
                if (!endurance_done && limit_elapsed && watched >= 2ULL * profile.block_samples()) {
                    endurance_report->compute_limit_reached = true;
                    endurance_done = true;
                }
            }
            if (!receipts.empty() || now >= next_progress || endurance_done) {
                update({std::move(receipts), std::move(processing), processed, output_count,
                        {}, tuning_report(), 0., endurance_report, fhss_loss_report});
                next_progress = now + progress_interval;
            }
            work.observer_seconds += elapsed(observer_started);
        }
    };

    // The random-access long waveform and declared clocks support independent
    // rendering. Manual carrier and two-ray recurrences stay on their ordered
    // lane. Both paths use the same sample renderer and receiver executor.
    static_assert(batch_blocks * input_chunk == detail::simulation_vulkan_maximum_samples);
    const auto use_batches = uses_batched_channel(profile) && !profile.sub9() && declared && !two_ray;
    const auto batches = use_batches ? batch_blocks : 1u;
    const auto buffer_samples = static_cast<std::size_t>(std::min<SampleIndex>(output_count,
        std::size_t(batches) * render_block_samples));
    const unsigned max_lanes = std::min(batches, receiver.processing().workers);
    std::unique_ptr<OverlapSource> overlap;
    if (settings.wrong_key_overlap_db) {
        const auto started = Clock::now();
        overlap = std::make_unique<OverlapSource>(profile, settings, declared->settings, schedule, output_count,
                                                   max_lanes, payloads.size(), stop);
        const auto seconds = elapsed(started);
        work.source_seconds += seconds;
        work.render_seconds += seconds;
    }
    std::vector<SimulationLane> lanes;
    lanes.reserve(max_lanes);
    for (unsigned i = 0; i < max_lanes; ++i) {
        lanes.emplace_back(settings, noise_config, !impulse_levels.empty());
        if (fhss_loss) lanes.back().fhss_loss.emplace(*fhss_loss);
    }
    std::vector<Sample> input(buffer_samples);
    SimulationPhaseSlab phase_buffer(nominal_diffusion > 0 ? buffer_samples : 0);
    std::unique_ptr<SimulationPhaseSlab> ahead_buffer;
    auto* current_phase = &phase_buffer;
    SimulationPhaseSlab* next_phase = nullptr;
    bool phase_ready = false;
    const auto base_buffer_bytes = input.capacity() * sizeof(Sample) + phase_buffer.diffusion.capacity() * sizeof(double) +
        (tuner ? tuner->working_bytes() : 0) + (auxiliary ? AuxiliaryMonitor::working_bytes(auxiliary_radius) : 0) +
        (pilot_if ? pilot_if->working_bytes() : 0) +
        (ssb_if ? detail::ReceiveIf::workspace_bytes(profile.iq_rate()) : 0);
    work.peak_buffer_bytes = base_buffer_bytes;
    const auto prepare_slab = [&](SimulationPhaseSlab& slab, SampleIndex first, std::size_t count) {
        for (std::size_t position = 0; position < count && !stop.stop_requested(); position += render_block_samples) {
            const auto size = std::min(render_block_samples, count - position);
            slab.blocks[position / render_block_samples] = prepare(first + position, size, slab.phase(position, size));
        }
    };

    std::vector<SimulationVulkanLane> vulkan_lanes;
    std::vector<detail::MatrixVulkanAdapter> waiting_for_workspace;
    const auto render_model = settings.channel == Channel::diffuse
        ? (settings.spread_hz > 0 ? detail::SimulationVulkanChannel::diffuse : detail::SimulationVulkanChannel::diffuse_static)
        : detail::SimulationVulkanChannel::flat;
    const detail::SimulationVulkanChannel render_channel{double(iq_rate), arrival, delay_samples, support_end,
        noise_variance, render_model, static_direct, static_delayed, nominal_diffusion > 0};
    const auto capacity = std::min({maximum_gpu_lanes, max_lanes, search.vulkan_adapter_limit});
    const auto open_renderer = [&](const detail::MatrixVulkanAdapter& adapter, std::string& error, bool& busy) {
        auto device_source = source.long_source->device_source();
        device_source.rolling_glides = profile.long_tone_energy() && profile.smooth_tones();
        device_source.smooth_tones = profile.coded_mfsk || device_source.rolling_glides;
        device_source.restart_phase = data_restarts.has_value();
        device_source.carrier = source.carrier.get();
        device_source.carrier_first_sample = source.data_start;
        device_source.carrier_quiet = source.carrier_quiet;
        auto device = detail::make_simulation_vulkan_device(adapter, device_source, render_channel, error, &busy);
        if (!device) {
            if (busy) ++work.render_workspace_deferrals;
            return false;
        }
        if (device->device_uuid() != adapter.uuid) {
            error = "Vulkan simulation adapter identity changed during setup";
            return false;
        }
        const auto memory = device->memory();
        vulkan_lanes.emplace_back(std::move(device), settings, noise_config);
        work.render_adapters.push_back({adapter.uuid, adapter.name, {}, memory, adapter.pci});
        return true;
    };
    const auto charge_setup = [&](Clock::time_point started) {
        const auto setup = elapsed(started);
        work.vulkan_setup_seconds += setup;
        work.render_seconds += setup;
    };
    const auto report_wait = [&](const std::string& error) {
        if (std::ranges::none_of(vulkan_lanes, [](const auto& lane) { return bool(lane.device); }))
            work.render_status = "CPU render fallback: " + error;
        else if (!waiting_for_workspace.empty())
            work.render_status = "Waiting for Vulkan render workspace: " + error;
        else
            work.render_status = "Vulkan render adapter unavailable: " + error;
    };
    const bool gpu_required = search.compute == Compute::gpu;
    if (!restart && search.compute != Compute::cpu && use_batches && source.long_source && !profile.fhss.enabled() &&
        (gpu_required || output_count >= 3 * buffer_samples)) {
        if (settings.channel == Channel::bounded_rays || !path_levels.empty() || relay_cycle || !impulse_levels.empty() ||
            !emitted_frequency.empty() || !source.power_words.empty()) {
            work.render_status = "CPU renderer for the selected channel effects";
        } else if (static_cast<long double>(source.physical_end) <= detail::simulation_vulkan_maximum_source_samples &&
                   static_cast<long double>(output_count) <= detail::simulation_vulkan_coordinate_limit &&
                   support_end <= double(detail::simulation_vulkan_coordinate_limit)) {
            const auto setup_started = Clock::now();
            vulkan_lanes.reserve(capacity);
            std::string error, workspace_error;
            auto adapters = detail::matrix_vulkan_adapters(error);
            detail::rotate_vulkan_adapters(adapters, search.vulkan_adapter_rotation);
            for (const auto& adapter : adapters) {
                if (vulkan_lanes.size() == capacity || stop.stop_requested()) break;
                if (!adapter.renderer_capable) continue;
                bool busy = false;
                if (!open_renderer(adapter, error, busy) && busy) {
                    waiting_for_workspace.push_back(adapter);
                    workspace_error = adapter.name + ": " + error;
                }
            }
            if (vulkan_lanes.size() == capacity) waiting_for_workspace.clear();
            if (vulkan_lanes.empty() || !waiting_for_workspace.empty())
                report_wait(!workspace_error.empty() ? workspace_error :
                    !error.empty() ? error : "No compatible Vulkan simulation adapter");
            charge_setup(setup_started);
        } else {
            work.render_status = "CPU renderer for this capture length";
        }
    } else if (!restart && settings.fm_relay) {
        work.render_status = "CPU chronological FM relay, receiver scoring retains selected backend";
    } else if (!restart && profile.fhss.enabled() && uses_batched_channel(profile)) {
        work.render_status = "CPU renderer for gated FHSS source; receiver scoring retains selected backend";
    } else if (!restart && search.compute == Compute::automatic && use_batches && source.long_source) {
        work.render_status = "CPU renderer for a capture shorter than three render batches";
    } else if (!restart && gpu_required) {
        work.render_status = "CPU renderer for this simulation model";
    }
    // Successful renderer measurements are separate for DATA and physical
    // quiet. During quiet the shader evaluates just the background noise.
    std::array<SimulationRenderCosts, 2> render_costs{};
    std::optional<detail::SimulationInterferenceSource> interference;
    if (settings.interference)
        interference.emplace(*settings.interference, settings.seed, iq_rate, profile.tone_spacing_hz());
    auto retry_delay = std::chrono::seconds{2};
    auto next_retry = Clock::now() + retry_delay;
    for (SampleIndex offset = 0; offset < output_count && !stop.stop_requested() && !endurance_done;) {
        const bool searching_rf = tuner && !tuner->report().confirmed;
        // An ordinary render slab can span several DATA words. Bound tune
        // feedback latency to part of a word so a measured correction takes
        // effect before later slots are sampled using the old LO.
        const auto tracked_slab = tuner ? std::min(input.size(), profile.block_samples() / 4) : input.size();
        const auto render_limit = searching_rf ? render_block_samples : tracked_slab;
        const auto count = static_cast<std::size_t>(std::min<SampleIndex>(render_limit, output_count - offset));
        const auto blocks = unsigned(1 + (count - 1) / render_block_samples);
        // Sufficient memory can return when another case finishes. Keep
        // consuming input between attempts, and keep setup out of the
        // measured CPU and GPU render-route costs.
        if (!waiting_for_workspace.empty() && (gpu_required || blocks >= minimum_gpu_blocks) &&
            Clock::now() >= next_retry) {
            const auto started = Clock::now();
            const auto previous_recoveries = work.render_workspace_recoveries;
            std::string error, last_failure;
            std::erase_if(waiting_for_workspace, [&](const auto& adapter) {
                if (vulkan_lanes.size() == capacity) return true;
                if (stop.stop_requested()) return false;
                bool busy = false;
                if (open_renderer(adapter, error, busy)) {
                    ++work.render_workspace_recoveries;
                    return true;
                }
                last_failure = adapter.name + ": " + error;
                return !busy;
            });
            if (work.render_workspace_recoveries > previous_recoveries) {
                work.render_status = "Vulkan renderer recovered after workspace pressure";
            } else if (!last_failure.empty()) {
                report_wait(last_failure);
            }
            charge_setup(started);
            retry_delay = std::min(2 * retry_delay, std::chrono::seconds{30});
            next_retry = Clock::now() + retry_delay;
        }
        if (stop.stop_requested()) break;
        const auto chunk = std::span(input).first(count);
        if (wrong_source) {
            const auto prepare_started = Clock::now();
            wrong_source->prepare(double(elapsed_capture(offset) * iq_rate) - arrival,
                                  double(elapsed_capture(offset + count) * iq_rate) - arrival, stop);
            const auto duration = elapsed(prepare_started);
            work.source_seconds += duration;
            work.render_seconds += duration;
        }
        const auto& prepared = current_phase->blocks;
        if (!phase_ready) {
            const auto phase_started = Clock::now();
            prepare_slab(*current_phase, offset, count);
            work.phase_seconds += elapsed(phase_started);
        }
        phase_ready = false;
        if (radio) {
            const auto phase_started = Clock::now();
            // Ahead preparation writes only the next slab's clocks. Resolve
            // radio changes once before handing off to render lanes.
            for (unsigned j = 0; j < blocks; ++j) {
                const auto index = j * render_block_samples;
                auto& block = current_phase->blocks[j];
                if (block.source_finished && !tuner) break;
                block.radio = radio->prepare(j, offset + index, std::min(render_block_samples, count - index),
                    -arrival, delay_samples, block.clock, declared ? &*declared : nullptr, rf_in_carrier, clock_scale);
            }
            work.phase_seconds += elapsed(phase_started);
        }
        if (stop.stop_requested()) break;

        const auto render_started = Clock::now();
        const auto quiet = std::size_t(prepared.front().source_finished);
        const auto available_lanes = detail::SimulationPreparation::lanes(receiver);
        const auto next_offset = offset + count;
        // A keyed receipt can command a new LO before the next block.
        const bool can_prepare_ahead = !tuner && use_batches && blocks > 1 && available_lanes > 1 &&
            !quiet && next_offset < output_count &&
            !current_phase->diffusion.empty();
        double exclusive_phase_seconds = 0;
        const auto run_renderers = [&](unsigned jobs, bool prepare_next, const auto& render_job) {
            const auto render_without_overlap = [&] {
                if (jobs == 1) render_job(0);
                else detail::SimulationPreparation::run(receiver, jobs, stop, render_job);
            };
            if (!prepare_next) {
                render_without_overlap();
                return;
            }
            if (!ahead_buffer) {
                ahead_buffer = std::make_unique<SimulationPhaseSlab>(current_phase->diffusion.size());
                next_phase = ahead_buffer.get();
            }
            using Interval = std::pair<Clock::time_point, Clock::time_point>;
            std::array<Interval, batch_blocks> render_intervals;
            Interval ahead;
            const auto ahead_count = static_cast<std::size_t>(
                std::min<SampleIndex>(buffer_samples, output_count - next_offset));
            const auto prepare_next_phase = [&] {
                ahead.first = Clock::now();
                prepare_slab(*next_phase, next_offset, ahead_count);
                ahead.second = Clock::now();
            };
            Clock::duration overlap{};
            // One lane advances the RNG and phase in their original order.
            // Every renderer reads the current slab while that lane writes the next one.
            if (jobs < available_lanes) {
                detail::SimulationPreparation::run(receiver, jobs + 1, stop, [&](std::size_t index) {
                    if (!index) {
                        prepare_next_phase();
                        return;
                    }
                    auto& interval = render_intervals[index - 1];
                    interval.first = Clock::now();
                    render_job(index - 1);
                    interval.second = Clock::now();
                });
                if (stop.stop_requested()) return;
                const auto dispatched = std::span(render_intervals).first(jobs);
                const auto first = std::ranges::min_element(dispatched, {}, &Interval::first)->first;
                const auto last = std::ranges::max_element(dispatched, {}, &Interval::second)->second;
                overlap = std::max(Clock::duration::zero(), std::min(ahead.second, last) - std::max(ahead.first, first));
            } else {
                render_without_overlap();
                if (stop.stop_requested()) return;
                // Charge serialized preparation to the route that used every lane.
                prepare_next_phase();
                if (stop.stop_requested()) return;
            }
            const auto ahead_seconds = std::chrono::duration<double>(ahead.second - ahead.first).count();
            const auto overlap_seconds = std::chrono::duration<double>(overlap).count();
            exclusive_phase_seconds = ahead_seconds - overlap_seconds;
            work.phase_seconds += exclusive_phase_seconds;
            work.phase_overlap_seconds += overlap_seconds;
            phase_ready = true;
        };
        const auto render_cpu = [&](unsigned begin, unsigned end, bool overlap_phase) {
            const auto started_cpu = Clock::now();
            const auto active = std::min({end - begin, max_lanes, available_lanes - unsigned(overlap_phase)});
            work.render_lanes = std::max(work.render_lanes, active);
            const auto render_lane = [&](std::size_t lane) {
                for (auto block = begin + lane; block < end && !stop.stop_requested(); block += active) {
                    const auto first = block * render_block_samples;
                    const auto size = std::min(render_block_samples, count - first);
                    render(offset + first, chunk.subspan(first, size), current_phase->phase(first, size),
                           prepared[block], lanes[lane]);
                }
            };
            run_renderers(active, overlap_phase, render_lane);
            if (!stop.stop_requested()) {
                const auto samples = std::min(count, end * render_block_samples) - begin * render_block_samples;
                record_render(work.render_cpu, samples, elapsed(started_cpu) -
                    (overlap_phase ? exclusive_phase_seconds : 0.));
            }
        };

        auto& cost = render_costs[quiet];
        const auto gpu_capacity = std::min(available_lanes,
            std::max(gpu_required ? 1u : 0u, blocks / minimum_gpu_blocks));
        std::array<SimulationVulkanJob, maximum_gpu_lanes> jobs{};
        const auto mask = searching_rf ? 0u : cost.choose(vulkan_lanes, gpu_capacity, quiet, !gpu_required);
        const auto gpu_jobs = assign_vulkan_jobs(vulkan_lanes, mask, blocks, quiet, jobs);
        if (!gpu_jobs) {
            render_cpu(0, blocks, can_prepare_ahead);
            if (stop.stop_requested()) break;
            if (!searching_rf) cost.record(0, count, elapsed(render_started));
        } else {
            const auto run_gpu = [&](std::size_t index) {
                auto& job = jobs[index];
                auto& lane = vulkan_lanes[job.lane];
                const auto first = job.first_block * input_chunk;
                const auto size = std::min(count, job.block_end * input_chunk) - first;
                const auto batch = std::span(prepared).subspan(job.first_block, job.block_end - job.first_block);
                job.start = Clock::now();
                try {
                    job.success = lane.render(offset + first, batch, current_phase->phase(first, size), render_channel,
                                              chunk.subspan(first, size), data_restarts, source.physical_end,
                                              stop, job.error, job.stages);
                } catch (const std::exception& failure) {
                    job.error = failure.what();
                }
                job.finish = Clock::now();
            };
            run_renderers(gpu_jobs, can_prepare_ahead, run_gpu);
            if (stop.stop_requested()) break;

            bool complete = true;
            for (auto& job : std::span(jobs).first(gpu_jobs)) {
                auto& lane = vulkan_lanes[job.lane];
                auto& stages = work.render_vulkan_stages;
                ++stages.batches;
                stages.dispatches += job.stages.dispatches;
                stages.submissions += job.stages.submissions;
                stages.timed_submissions += job.stages.timed_submissions;
                stages.mapped_input_bytes += job.stages.mapped_input_bytes;
                stages.mapped_output_bytes += job.stages.mapped_output_bytes;
                stages.ray_seconds += job.stages.ray_seconds;
                stages.entropy_seconds += job.stages.entropy_seconds;
                stages.mapped_input_seconds += job.stages.mapped_input_seconds;
                stages.mapped_output_seconds += job.stages.mapped_output_seconds;
                stages.submit_fence_seconds += job.stages.submit_fence_seconds;
                stages.device_command_seconds += job.stages.device_command_seconds;
                if (!job.success) {
                    complete = false;
                    ++stages.failed_batches;
                    work.render_status = job.error.empty() ? "Vulkan render failed; using CPU" :
                        "CPU render fallback: " + job.error;
                    lane.device.reset();
                    render_cpu(job.first_block, job.block_end, false);
                    continue;
                }
                const auto samples = std::min(count, job.block_end * input_chunk) - job.first_block * input_chunk;
                const auto seconds = std::chrono::duration<double>(job.finish - job.start).count();
                SimulationRenderCosts::update(lane.seconds_per_sample[quiet], samples, seconds);
                record_render(work.render_adapters[job.lane].render, samples, seconds);
                record_render(work.render_vulkan, samples, seconds);
            }
            // Compare wall time with the same next-phase work on both routes.
            if (complete) cost.record(mask, count, elapsed(render_started));
        }
        if (overlap && !stop.stop_requested()) {
            // The wanted renderers have joined, including Vulkan readback
            // and any fallback. Reuse this slab's scratch. Ahead preparation
            // writes a different slab and has already joined here.
            const auto started = Clock::now();
            for (unsigned i = 0; i < blocks && !stop.stop_requested(); ++i) {
                const auto first = i * render_block_samples;
                const auto size = std::min(render_block_samples, count - first);
                auto& block = current_phase->blocks[i];
                block = prepare(offset + first, size, current_phase->phase(first, size), overlap.get());
                if (overlap->radio)
                    block.radio = overlap->radio->prepare(i, offset + first, size, overlap->advance,
                        delay_samples, block.clock, &overlap->clocks, true);
            }
            const auto active = std::min({blocks, max_lanes, available_lanes});
            const auto mix = [&](std::size_t lane) {
                for (auto i = lane; i < blocks && !stop.stop_requested(); i += active) {
                    const auto first = i * render_block_samples;
                    const auto size = std::min(render_block_samples, count - first);
                    overlap->add(offset + first, chunk.subspan(first, size), prepared[i],
                                 current_phase->phase(first, size), lane, iq_rate, delay_samples,
                                 settings.channel == Channel::diffuse, passband);
                }
            };
            if (active == 1) mix(0);
            else detail::SimulationPreparation::run(receiver, active, stop, mix);
            if (stop.stop_requested()) break;
            record_render(work.overlap_mix, count, elapsed(started));
        }
        const auto ahead_bytes = ahead_buffer ? ahead_buffer->diffusion.capacity() * sizeof(double) +
            sizeof(ahead_buffer->blocks) : 0;
        work.peak_buffer_bytes = std::max(work.peak_buffer_bytes, std::accumulate(vulkan_lanes.begin(), vulkan_lanes.end(),
            base_buffer_bytes + ahead_bytes, [](std::size_t sum, const auto& lane) { return sum + lane.staging_bytes(); }));
        work.render_seconds += elapsed(render_started) - exclusive_phase_seconds;
        for (std::size_t first = 0; first < count && !stop.stop_requested() && !endurance_done;) {
            const auto absolute = offset + first;
            const auto until_refresh = static_cast<std::size_t>(refresh_period - absolute % refresh_period);
            const auto size = dated ? std::min(count - first, until_refresh) : count - first;
            auto packet = chunk.subspan(first, size);
            if (interference) {
                const auto started = Clock::now();
                for (std::size_t i = 0; i < packet.size(); ++i) {
                    const auto v = interference->sample(absolute + i);
                    packet[i] += Sample{static_cast<float>(v.real() * capture_gain),
                                        static_cast<float>(v.imag() * capture_gain)};
                }
                work.render_seconds += elapsed(started);
            }
            if (pilot_if) {
                const auto started = Clock::now();
                // Only the selected IF reaches the monitor, display and
                // scorer. Apply feedback chronologically to the complete
                // mixture, including obstructions, other signals and noise.
                std::size_t cursor = 0;
                if (radio && !wrong_sender) {
                    radio->visit_dials(first / render_block_samples,
                        (size + render_block_samples - 1) / render_block_samples, absolute, absolute + size,
                        [&](SampleIndex sample, double hz) {
                            const auto next = std::size_t(sample - absolute);
                            pilot_if->process(packet.subspan(cursor, next - cursor), stop);
                            pilot_if->select_dial(hz);
                            cursor = next;
                        });
                }
                pilot_if->process(packet.subspan(cursor), stop);
                work.receiver_seconds += elapsed(started);
            } else if (ssb_if) {
                // Apply selectivity to the complete noisy mixture after
                // CPU/GPU rendering and overlap, before any receiver sees it.
                const auto started = Clock::now();
                ssb_if->process(packet, stop);
                work.receiver_seconds += elapsed(started);
            }
            if (stop.stop_requested()) break;
            // An entire dated slab can include a minute of blind MFSK
            // acquisition. Publish a real first input and the active
            // projection before the wider interleave search starts.
            // Keep rendering, IF state and clock anchors on their original
            // boundaries. An endurance run only credits *searched* time
            // beyond the longest acquisition aperture. Give it two more
            // full intervals before its first update, instead of waiting
            // for the entire minute. Tuning owns its feedback cadence.
            auto prefix = size;
            if (!absolute && profile.coded_mfsk && !tuner && size > render_block_samples) {
                if (!endurance) prefix = render_block_samples;
                else if (fill_samples < size && profile.block_samples() <= (size - fill_samples) / 2) {
                    const auto target = fill_samples + 2 * profile.block_samples();
                    prefix = ((target + render_block_samples - 1) / render_block_samples) * render_block_samples;
                }
            }
            if (prefix < size) {
                next_progress = Clock::now();
                consume(absolute, packet.first(prefix), first, prepared);
                if (stop.stop_requested() || endurance_done) break;
                consume(absolute + prefix, packet.subspan(prefix), first + prefix, prepared);
            } else {
                consume(absolute, packet, first, prepared);
            }
            first += size;
        }
        if (phase_ready) std::swap(current_phase, next_phase);
        offset += count;
    }
    if (stop.stop_requested()) throw std::runtime_error("Matrix simulation cancelled");
    std::vector<Receipt> final_receipts;
    if (unobserved_samples) {
        const auto receiver_started = Clock::now();
        if (auto missed = finish_capture_gap()) final_receipts.push_back(std::move(*missed));
        work.receiver_seconds += elapsed(receiver_started);
    }
    auto result = snapshot();
    update({std::move(final_receipts), result, processed, output_count,
            oscillator_report(processed), tuning_report(), 0., endurance_report, fhss_loss_report});
    return result;
}

} // namespace datapump::matrix
