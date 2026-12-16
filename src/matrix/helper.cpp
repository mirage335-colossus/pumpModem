#include "datapump/matrix/helper.hpp"

#include "datapump/execution.hpp"
#include "datapump/helper_carrier.hpp"
#include "datapump/types.hpp"
#include "search_fft.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace datapump::matrix {
namespace {

namespace fft = modem::detail::search_fft;
constexpr double tau = 2 * std::numbers::pi;
constexpr double low_baseband_hz = helper::low_pilot_frequency_hz - grid_center_hz;
constexpr double high_baseband_hz = helper_high_audio_hz - grid_center_hz;
constexpr std::size_t survey_samples = helper_observation_samples / 2;
constexpr double bin_hz = double(sample_rate) / survey_samples;
constexpr double pilot_disagreement_limit = 1.25;
using Spectrum = std::array<Sample, survey_samples>;

double checked_duration(double seconds) {
    if (!(seconds >= 0 && seconds <= 20))
        throw std::invalid_argument("Matrix Helper lead and tail must each be between 0 and 20 seconds");
    return seconds;
}

double amplitude(double db) { return std::pow(10., db / 20); }

double power(Sample value) { return std::norm(std::complex<double>(value)); }

constexpr unsigned index_for(int bin) { return unsigned(bin) & (survey_samples - 1); }

bool transform(std::span<const Sample, survey_samples> input, Spectrum& spectrum, std::stop_token stop) {
    static const auto taper = [] {
        std::array<float, survey_samples> result{};
        for (std::size_t i = 0; i < result.size(); ++i)
            result[i] = static_cast<float>(.5 - .5 * std::cos(tau * (double(i) + .5) / double(result.size())));
        return result;
    }();
    double peak = 0;
    for (const auto sample : input) {
        if (!std::isfinite(sample.real()) || !std::isfinite(sample.imag())) return false;
        peak = std::max({peak, std::abs(double(sample.real())), std::abs(double(sample.imag()))});
    }
    if (peak == 0) return false;
    for (std::size_t i = 0; i < spectrum.size(); ++i)
        spectrum[i] = static_cast<Sample>(std::complex<double>(input[i]) * (taper[i] / peak));
    static const fft::FloatPlan plan{survey_samples};
    fft::fft(spectrum, false, plan, stop);
    return true;
}

struct Peak {
    double offset_hz = 0;
    double contrast = 0;
};

std::optional<Peak> pilot_peak(const Spectrum& spectrum, int nominal_bin, int radius_bins) {
    std::array<double, 24> side{};
    for (int i = 0; i < int(side.size()) / 2; ++i) {
        const auto distance = radius_bins + 4 + i;
        side[2 * i] = power(spectrum[index_for(nominal_bin - distance)]);
        side[2 * i + 1] = power(spectrum[index_for(nominal_bin + distance)]);
    }
    const auto median = side.begin() + side.size() / 2;
    std::nth_element(side.begin(), median, side.end());

    int best_bin = nominal_bin;
    double best_power = 0;
    for (int offset = -radius_bins; offset <= radius_bins; ++offset) {
        const int bin = nominal_bin + offset;
        const auto line_power = power(spectrum[index_for(bin)]);
        if (line_power > best_power) {
            best_power = line_power;
            best_bin = bin;
        }
    }
    const double contrast = best_power / std::max(*median, 1.e-9);
    if (contrast <= 24) return {};
    const auto left = power(spectrum[index_for(best_bin - 1)]);
    const auto right = power(spectrum[index_for(best_bin + 1)]);
    if (best_power < left || best_power < right) return {};
    const double left_log = std::log(std::max(left, 1.e-30));
    const double right_log = std::log(std::max(right, 1.e-30));
    const double curvature = left_log + right_log - 2 * std::log(best_power);
    const double frac = curvature < 0 ? std::clamp(.5 * (left_log - right_log) / curvature, -.5, .5) : 0;
    return Peak{(best_bin - nominal_bin + frac) * bin_hz, contrast};
}

std::optional<Peak> track_pilot(const Spectrum& first, const Spectrum& second,
                               int nominal_bin, int radius_bins) {
    const auto a = pilot_peak(first, nominal_bin, radius_bins);
    const auto b = pilot_peak(second, nominal_bin, radius_bins);
    if (!a || !b || std::abs(a->offset_hz - b->offset_hz) > .5 * bin_hz) return {};
    const double coarse = .5 * (a->offset_hz + b->offset_hz);
    const auto bin = index_for(nominal_bin + int(std::lround(coarse / bin_hz)));
    const auto phase_step = std::complex<double>(second[bin]) * std::conj(std::complex<double>(first[bin]));
    const double wrapped = std::arg(phase_step) * bin_hz / tau;
    // Each transform's phase starts at its own aperture start. At this hop,
    // integer FFT bins contribute only whole turns, so the spectral estimate
    // resolves the one ambiguity in the measured residual rotation.
    const double refined = wrapped + std::round((coarse - wrapped) / bin_hz) * bin_hz;
    if (std::abs(refined - coarse) > 1.) return {};
    return Peak{refined, std::min(a->contrast, b->contrast)};
}

} // namespace

void HelperTransmit::validate() const {
    (void)checked_duration(lead_seconds);
    (void)checked_duration(tail_seconds);
    if (!(high_pilot_to_data_db >= -60 && high_pilot_to_data_db <= 60))
        throw std::invalid_argument("Matrix high-pilot power must be -60 through +60 dB relative to DATA");
    if (auxiliary_to_data_db && !(*auxiliary_to_data_db >= -60 && *auxiliary_to_data_db <= 6))
        throw std::invalid_argument("Matrix Auxiliary power must be Off or -60 through +6 dB relative to DATA");
}

std::size_t HelperTransmit::lead_samples() const {
    return static_cast<std::size_t>(std::llround(checked_duration(lead_seconds) * sample_rate));
}

std::size_t HelperTransmit::tail_samples() const {
    return static_cast<std::size_t>(std::llround(checked_duration(tail_seconds) * sample_rate));
}

namespace {
void mix_helper_span(std::span<Sample> composite, const Profile& profile, std::uint64_t first,
                     std::uint64_t begin, bool final, const HelperTransmit& settings, std::stop_token stop) {
    profile.validate();
    settings.validate();
    if (profile.position_pool != PositionPool::hf_guarded_128 || profile.nominal_shift_hz != 0)
        throw std::invalid_argument("Matrix Helper needs the guarded 128-position pool at zero nominal shift");

    if (composite.size() > std::numeric_limits<std::uint64_t>::max() - first)
        throw std::length_error("Matrix Helper sample clock overflow");
    const long double start_seconds = static_cast<long double>(begin) / sample_rate;
    const long double through = static_cast<long double>(first + composite.size()) / sample_rate;
    const auto end_seconds = final ? std::optional{through} : std::nullopt;
    if (settings.auxiliary_to_data_db && (profile.epoch >= 4294967296ULL ||
        through >= 4294967296.L - static_cast<long double>(profile.epoch)))
        throw std::invalid_argument("Matrix Auxiliary timecode exceeds the native Helper calendar");

    // The shared analytic generator has its own unit PCM headroom. Generate
    // basis waveforms at a fixed safe gain, then assign Matrix's independent
    // component levels in linear IQ without scaling the supplied DATA.
    constexpr double basis_gain = .5;
    helper::Plan pair_plan{.frequency_hz = helper_high_audio_hz, .helper_gain = basis_gain, .data_gain = 0,
                           .low_frequency_hz = helper::low_pilot_frequency_hz};
    helper::Options pair_options;
    pair_options.timecode = false;
    const helper::Generator pair(pair_options, pair_plan, profile.epoch);
    std::optional<helper::Generator> with_auxiliary;
    double auxiliary_gain = 0;
    if (settings.auxiliary_to_data_db) {
        auto auxiliary_plan = pair_plan;
        auxiliary_plan.auxiliary_frequency_hz = helper::auxiliary_frequency_hz;
        // The guarded experiment sends an empty public callsign. Its padding
        // still uses the same per-dwell character cipher as the Console.
        with_auxiliary.emplace(helper::Options{}, auxiliary_plan, profile.epoch, true, Crypto::amateur());
        auxiliary_gain = amplitude(*settings.auxiliary_to_data_db) / (basis_gain * helper::auxiliary_amplitude_fraction);
    }
    const double pilot_gain = amplitude(settings.high_pilot_to_data_db) / (basis_gain * helper::pilot_amplitude_fraction);
    for (std::size_t n = 0; n < composite.size(); ++n) {
        if (n % 4096 == 0) {
            if (stop.stop_requested()) throw Error("Matrix Helper generation stopped");
            execution::checkpoint();
        }
        const auto i = first + n;
        const auto seconds = static_cast<long double>(i) / sample_rate;
        const auto pilots = pair.mix_analytic({}, seconds, audio_rate, end_seconds, start_seconds);
        auto value = pilot_gain * pilots;
        if (with_auxiliary) {
            const auto full = with_auxiliary->mix_analytic({}, seconds, audio_rate, end_seconds, start_seconds);
            value += auxiliary_gain * (full - pilots);
        }
        // Shift the canonical audio placement into the same signed IQ band
        // as Matrix DATA. The center is integer Hz, hence the second wrap.
        const double cycles = -double(grid_center_hz) * double(i % sample_rate) / sample_rate;
        composite[n] += static_cast<Sample>(value * std::polar(1., tau * std::remainder(cycles, 1.)));
    }
}
} // namespace

void mix_helper(std::span<Sample> composite, const Profile& profile, std::size_t data_start,
                std::size_t data_end, const HelperTransmit& settings, std::stop_token stop) {
    const auto lead = settings.lead_samples();
    const auto tail = settings.tail_samples();
    if (data_start < lead || data_start > data_end || data_end > composite.size() ||
        tail > composite.size() - data_end)
        throw std::invalid_argument("Matrix composite lacks the configured Helper lead or tail support");
    const auto begin = data_start - lead;
    mix_helper_span(composite.subspan(begin, data_end + tail - begin), profile, begin, begin, true, settings, stop);
}

void mix_streaming_helper(std::span<Sample> composite, const Profile& profile, std::uint64_t first_sample,
                          const HelperTransmit& settings, std::stop_token stop) {
    mix_helper_span(composite, profile, first_sample, 0, false, settings, stop);
}

std::optional<HelperEstimate> estimate_helper(std::span<const Sample> observed,
                                              float carrier_radius_hz, std::stop_token stop) {
    if (!(carrier_radius_hz >= 0 && carrier_radius_hz <= 31.25f) ||
        observed.size() < helper_observation_samples || stop.stop_requested()) return {};
    const auto window = observed.last<helper_observation_samples>();
    Spectrum earlier{}, later{};
    if (!transform(window.first<survey_samples>(), earlier, stop) ||
        !transform(window.last<survey_samples>(), later, stop)) return {};

    constexpr int low_bin = int(low_baseband_hz / bin_hz);
    constexpr int high_bin = int(high_baseband_hz / bin_hz);
    const int radius_bins = int(std::ceil(carrier_radius_hz / bin_hz)) + 1;
    const auto low = track_pilot(earlier, later, low_bin, radius_bins);
    const auto high = track_pilot(earlier, later, high_bin, radius_bins);
    if (!low || !high) return {};
    const double disagreement = std::abs(low->offset_hz - high->offset_hz);
    if (disagreement > pilot_disagreement_limit) return {};
    // Interpolate both pilot errors to the DATA IQ center. This avoids
    // shifting that center under a small differential Doppler/clock slope.
    const double carrier = std::lerp(low->offset_hz, high->offset_hz,
                                      -low_baseband_hz / (high_baseband_hz - low_baseband_hz));
    if (std::abs(carrier) > carrier_radius_hz + .25) return {};
    const double radius = carrier_radius_hz;
    return HelperEstimate{std::clamp(carrier, -radius, radius), disagreement, low->contrast, high->contrast};
}

} // namespace datapump::matrix
