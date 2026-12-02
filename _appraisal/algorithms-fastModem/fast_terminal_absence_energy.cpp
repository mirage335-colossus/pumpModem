#include "fast/fsk_parallel.hpp"
#include "fast/short_tile_transform.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
namespace bank = datapump::fast::fsk::parallel;
using Transform = datapump::fast::acoustic_ofdm::ThreePlaneTileTransform<512>;
constexpr unsigned aperture = bank::observation_samples;
constexpr unsigned tone_bins = 2 * bank::group_count;
constexpr unsigned guard_bins = bank::group_count;
constexpr std::array looks_seconds{6U, 12U, 16U, 24U, 32U, 48U};
constexpr double alpha_per_look = .05 / looks_seconds.size();
constexpr double window_energy = 3. * aperture / 8.;
constexpr double model_noise_sigma = .0263107;
// Prior ideal-marker reference per lane, not a native lockability floor.
constexpr double marker_floor = bank::group_count * 4.1641412;
constexpr double weaker_floor = .1 * marker_floor;
constexpr double guard_leakage_limit = .1;

struct Power {
    double tone = 0.;
    double guard = 0.;
    Power& operator+=(const Power& other) {
        tone += other.tone;
        guard += other.guard;
        return *this;
    }
};

std::size_t apertures(unsigned seconds) {
    return seconds * bank::audio_rate / aperture;
}

std::vector<float> read_pcm(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("could not open PCM");
    std::vector<float> pcm;
    for (float value; file.read(reinterpret_cast<char*>(&value), sizeof(value));)
        pcm.push_back(value);
    if (!file.eof() || file.gcount() != 0)
        throw std::runtime_error("incomplete f32 PCM sample");
    return pcm;
}

Power project(std::span<const float> pcm) {
    static const Transform fft;
    static const auto hann = [] {
        std::array<double, aperture> window{};
        for (unsigned i = 0; i < window.size(); ++i)
            window[i] = .5 - .5 * std::cos(2. * std::numbers::pi * i / window.size());
        return window;
    }();
    std::array<Transform::Complex, Transform::size> bins{};
    for (unsigned i = 0; i < hann.size(); ++i) bins[i] = hann[i] * pcm[i];
    fft.apply(bins, false);
    Power power;
    for (unsigned lane = 0; lane < bank::group_count; ++lane) {
        power.tone += std::norm(bins[bank::tone_bin(lane, 0)]);
        power.tone += std::norm(bins[bank::tone_bin(lane, 1)]);
        power.guard += std::norm(bins[bank::center_bin(lane) + 5]);
    }
    return power;
}

Power integrate(std::span<const float> pcm, std::size_t origin, std::size_t count) {
    if (origin > pcm.size() || count > (pcm.size() - origin) / aperture)
        throw std::runtime_error("insufficient disjoint PCM support");
    Power power;
    for (std::size_t i = 0; i < count; ++i)
        power += project(pcm.subspan(origin + i * aperture, aperture));
    return power;
}

double tone_ratio(Power power) {
    if (!(power.tone > 0.) || !(power.guard > 0.) ||
        !std::isfinite(power.tone) || !std::isfinite(power.guard))
        throw std::runtime_error("nonfinite or zero observed energy");
    const auto ratio = power.tone / power.guard;
    if (!(ratio > 0.) || !std::isfinite(ratio))
        throw std::runtime_error("invalid energy ratio");
    return ratio;
}

// Conditional model: white Gaussian noise with unknown common variance,
// independent of a fixed mean signal. Every selected FFT bin is at least three
// bins from the others. Squared periodic Hann has harmonics only through two,
// making the selected projections independent in disjoint white-noise apertures.
// The active family has accumulated tone noncentrality at least n*floor and
// guard noncentrality at most guard_leakage_limit times its tone noncentrality.
// The ratio test uses a Chernoff bound for tone-r*guard <= 0, scaled by the
// unknown common variance. A fixed r's tilt may be optimized without changing
// that probability bound. This is a research model, not an operating gate.
double active_log_p(std::size_t n, double ratio, double floor) {
    double best = 0.;
    for (unsigned i = 1; i < 512; ++i) {
        const auto tilt = (.99 / ratio) * i / 512.;
        const auto guard_tilt = tilt * ratio;
        const auto noncentrality = tilt / (1. + tilt) -
            guard_leakage_limit * guard_tilt / (1. - guard_tilt);
        if (noncentrality < 0.) continue;
        const auto evidence = n * (tone_bins * std::log1p(tilt) +
            guard_bins * std::log1p(-guard_tilt) + floor * noncentrality);
        best = std::max(best, evidence);
    }
    return -best;
}

// Diagnostic only. When both bands contain white background, tone and guard
// sums are central Gamma(n*64,1) and Gamma(n*32,1) after noise normalization.
// The upper tail of their ratio has this Chernoff bound at the optimal tilt.
double white_background_log_p(std::size_t n, double ratio) {
    if (ratio <= 2.) return 0.;
    const auto tilt = (ratio - 2.) / (3. * ratio);
    return -static_cast<double>(n) * (tone_bins * std::log1p(-tilt) +
        guard_bins * std::log1p(ratio * tilt));
}

void report(std::string_view scope, unsigned requested_seconds, unsigned active_ms,
            double scale, Power power) {
    const auto n = apertures(requested_seconds);
    const auto ratio = tone_ratio(power);
    const auto weak_log_p = active_log_p(n, ratio, weaker_floor);
    const auto cutoff = std::log(alpha_per_look);
    std::cout << "scope=" << scope << " requested_seconds=" << requested_seconds
              << " held_seconds=" << n * aperture / double(bank::audio_rate)
              << " active_ms=" << active_ms << " applied_B_scale=" << scale
              << " ratio=" << ratio << " log_alpha=" << cutoff
              << " log_p_marker_leak10=" << active_log_p(n, ratio, marker_floor)
              << " log_p_tenth_leak10=" << weak_log_p
              << " white_background_log_p_upper=" << white_background_log_p(n, ratio)
              << " evidence_limit=" << (weak_log_p <= cutoff ? "covered-model-excluded" : "pending")
              << " native_lock_coverage=unverified\n";
}

void raw(std::span<const float> pcm, std::size_t origin) {
    if (origin > pcm.size()) throw std::runtime_error("invalid PCM anchor");
    for (const auto seconds : looks_seconds) {
        const auto count = apertures(seconds);
        if (count > (pcm.size() - origin) / aperture) {
            std::cout << "status=incomplete-support end_tick=" << pcm.size() << '\n';
            break;
        }
        report("white-conditional", seconds, 0, 1., integrate(pcm, origin, count));
    }
}

std::vector<float> model_ambient() {
    std::mt19937_64 rng(20261202);
    std::normal_distribution<float> normal(0.F, model_noise_sigma);
    std::vector<float> pcm(looks_seconds.back() * bank::audio_rate);
    std::ranges::generate(pcm, [&] { return normal(rng); });
    return pcm;
}

void late(std::span<const float> source, std::size_t source_start, std::span<const float> ambient,
          std::size_t ambient_start, bool match_noise, std::string_view scope) {
    const auto sample_count = [](unsigned ms) { return ms * (bank::audio_rate / 1000); };
    constexpr std::array durations_ms{0U, 19U, 64U, 128U};
    if (source_start > source.size() || sample_count(durations_ms.back()) > source.size() - source_start ||
        ambient_start > ambient.size())
        throw std::runtime_error("missing source or ambient PCM");
    double scale = 1.;
    if (match_noise) {
        constexpr auto reference_count = 2 * bank::audio_rate / aperture;
        const auto reference_start = ambient_start + 52 * bank::audio_rate;
        const auto guard = integrate(ambient, reference_start, reference_count).guard;
        if (!(guard > 0.) || !std::isfinite(guard))
            throw std::runtime_error("invalid room reference energy");
        scale = std::sqrt(guard / (reference_count * guard_bins * model_noise_sigma *
            model_noise_sigma * window_energy));
    }
    for (const auto seconds : {6U, 12U, 24U, 48U}) {
        const auto count = apertures(seconds);
        const auto length = count * aperture;
        if (length > ambient.size() - ambient_start) {
            std::cout << "status=incomplete-support end_tick=" << ambient.size() << '\n';
            break;
        }
        const auto background = ambient.subspan(ambient_start, length);
        for (const auto ms : durations_ms) {
            std::vector<float> mixed(background.begin(), background.end());
            const auto samples = sample_count(ms);
            for (unsigned i = 0; i < samples; ++i)
                mixed[length - samples + i] += static_cast<float>(scale * source[source_start + i]);
            report(scope, seconds, ms, scale, integrate(mixed, 0, count));
        }
    }
}
} // namespace

int main(int argc, char** argv) try {
    std::cout << std::setprecision(10);
    if (argc == 4 && std::string_view(argv[1]) == "raw") {
        raw(read_pcm(argv[2]), std::stoull(argv[3]));
        return 0;
    }
    if ((argc == 4 || argc == 6 || argc == 7) && std::string_view(argv[1]) == "late") {
        const auto has_room = argc >= 6;
        const auto match_noise = argc == 7 && std::string_view(argv[6]) == "match";
        if (argc == 7 && !match_noise) throw std::runtime_error("expected match option");
        const auto background = has_room ? read_pcm(argv[4]) : model_ambient();
        const std::size_t background_start = has_room ? std::stoull(argv[5]) : 0;
        late(read_pcm(argv[2]), std::stoull(argv[3]), background, background_start,
            match_noise, has_room ? "late-room" : "late-white");
        return 0;
    }
    std::cerr << "usage: fast_terminal_absence_energy raw PCM start_tick\n"
              << "       fast_terminal_absence_energy late signal_PCM signal_tick [room_PCM room_tick [match]]\n";
    return 2;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
