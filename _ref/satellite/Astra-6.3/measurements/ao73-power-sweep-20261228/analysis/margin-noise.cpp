#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <vector>

using Sample = std::complex<float>;
extern "C" {
void* fftwf_plan_dft_1d(int, Sample*, Sample*, int, unsigned);
void fftwf_execute(void*);
void fftwf_destroy_plan(void*);
}

namespace {
constexpr int sample_rate = 8000;
constexpr int fft_size = 512;
constexpr int band_edge_hz = 1400;
constexpr std::size_t quiet_begin = 15 * sample_rate;
constexpr std::size_t quiet_end = 29 * sample_rate;
constexpr unsigned fft_estimate = 64;

std::vector<double> quiet_spectrum(const std::vector<Sample>& recording,
                                   std::size_t begin, std::size_t end) {
    std::vector<Sample> input(fft_size), output(fft_size);
    auto* fft = fftwf_plan_dft_1d(fft_size, input.data(), output.data(), -1, fft_estimate);
    if (!fft) throw std::runtime_error("FFT creation failed");
    std::vector<float> window(fft_size);
    for (int i = 0; i < fft_size; ++i)
        window[i] = 0.5f * (1.0f - std::cos(2 * std::numbers::pi * i / fft_size));

    std::vector<double> spectrum(fft_size);
    unsigned frames = 0;
    for (std::size_t offset = begin; offset + fft_size <= end; offset += fft_size / 2) {
        for (int i = 0; i < fft_size; ++i)
            input[i] = recording[offset + i] * window[i];
        fftwf_execute(fft);
        for (int i = 0; i < fft_size; ++i)
            spectrum[i] += std::norm(output[i]);
        ++frames;
    }
    fftwf_destroy_plan(fft);
    for (double& power : spectrum) power /= frames;
    return spectrum;
}

// The same window and bins are used for all ratios, so their common normalization cancels.
double in_band_power(const std::vector<double>& spectrum) {
    double power = 0;
    constexpr int edge = band_edge_hz * fft_size / sample_rate;
    for (int bin = -edge; bin <= edge; ++bin)
        power += spectrum[(bin + fft_size) % fft_size];
    return power;
}

std::vector<Sample> colored_noise(std::size_t count, const std::vector<double>& spectrum,
                                  unsigned seed) {
    std::vector<Sample> frequency(count), time(count);
    std::mt19937 engine(seed);
    std::normal_distribution<float> gaussian;
    for (std::size_t i = 0; i < count; ++i) {
        const double bin = double(i) * fft_size / count;
        const auto low = static_cast<std::size_t>(bin);
        const double power = std::lerp(spectrum[low], spectrum[(low + 1) % fft_size], bin - low);
        frequency[i] = Sample(gaussian(engine), gaussian(engine)) * float(std::sqrt(power));
    }
    auto* fft = fftwf_plan_dft_1d(count, frequency.data(), time.data(), 1, fft_estimate);
    if (!fft) throw std::runtime_error("Inverse FFT creation failed");
    fftwf_execute(fft);
    fftwf_destroy_plan(fft);
    return time;
}
}

int main(int argc, char** argv) try {
    if (argc != 5) throw std::runtime_error("usage: margin-noise recording.cf32 noise-rise-dB seed output.cf32");
    std::ifstream input(argv[1], std::ios::binary | std::ios::ate);
    const std::streamoff bytes = input.tellg();
    constexpr auto minimum_bytes = static_cast<std::streamoff>(quiet_end * sizeof(Sample));
    constexpr auto maximum_bytes = static_cast<std::streamoff>(40 * sample_rate * sizeof(Sample));
    if (!input || bytes < minimum_bytes || bytes > maximum_bytes ||
        bytes % static_cast<std::streamoff>(sizeof(Sample)))
        throw std::runtime_error("Expected 29–40 seconds of 8 ksps complex float recording");
    std::vector<Sample> original(static_cast<std::size_t>(bytes) / sizeof(Sample));
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(original.data()), bytes))
        throw std::runtime_error("Could not read recording");
    const double requested_db = std::stod(argv[2]);
    const auto seed = std::stoul(argv[3]);
    if (!std::isfinite(requested_db) || requested_db <= 0 || requested_db > 12 || seed > UINT32_MAX)
        throw std::runtime_error("Expected bounded positive background increase and uint32 seed");

    const auto quiet = quiet_spectrum(original, quiet_begin, quiet_end);
    const double original_power = in_band_power(quiet);
    auto noise = colored_noise(original.size(), quiet, seed);
    const double noise_power = in_band_power(quiet_spectrum(noise, quiet_begin, quiet_end));
    const double increase = std::pow(10., requested_db / 10.) - 1.;
    const float scale = std::sqrt(increase * original_power / noise_power);
    const double first_power = in_band_power(quiet_spectrum(original, quiet_begin, 22 * sample_rate));
    const double second_power = in_band_power(quiet_spectrum(original, 22 * sample_rate, quiet_end));
    for (std::size_t i = 0; i < original.size(); ++i) original[i] += scale * noise[i];
    const double combined_power = in_band_power(quiet_spectrum(original, quiet_begin, quiet_end));

    std::ofstream output(argv[4], std::ios::binary);
    if (!output.write(reinterpret_cast<const char*>(original.data()), bytes))
        throw std::runtime_error("Could not write mixed recording");
    std::cout << std::fixed << std::setprecision(3) << "target_noise_rise_dB=" << requested_db
              << " observed_quiet_power_rise_dB=" << 10 * std::log10(combined_power / original_power)
              << " second_quiet_half_relative_dB=" << 10 * std::log10(second_power / first_power)
              << " seed=" << seed << '\n';
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
