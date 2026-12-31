#include "audio.hpp"
#include <bit>
#include <cstdint>
#include <limits>

using Sample = std::complex<float>;

extern "C" {
void* fftwf_plan_dft_1d(int, Sample*, Sample*, int, unsigned);
void fftwf_execute(void*);
void fftwf_destroy_plan(void*);
}

class Fft {
public:
    std::vector<Sample> input, output;

    explicit Fft(int count, int direction)
        : input(count), output(count),
          plan(fftwf_plan_dft_1d(count, input.data(), output.data(), direction, 64)) {
        if (!plan) throw std::runtime_error("Cannot create FFTW plan");
    }

    ~Fft() { fftwf_destroy_plan(plan); }
    Fft(const Fft&) = delete;
    Fft& operator=(const Fft&) = delete;
    void run() { fftwf_execute(plan); }

private:
    void* plan;
};

struct Power {
    double band;
    double median_bin;
    double peak_bin;
    double peak_hz;
};

double db(double value) { return 10. * std::log10(std::max(1e-20, value)); }

double median(std::vector<double> values) {
    if (values.empty()) return std::numeric_limits<double>::quiet_NaN();
    auto middle = values.begin() + values.size() / 2;
    std::nth_element(values.begin(), middle, values.end());
    return *middle;
}

Power measure(const Fft& fft, double low, double high) {
    constexpr int bins_per_20_hz = 5;
    const int first = static_cast<int>(std::ceil(low / 4.));
    const int stop = static_cast<int>(std::floor(high / 4.));
    if (first <= 0 || stop > int(fft.output.size()/2) || stop - first < 10)
        throw std::runtime_error("Measurement band outside FFT input");
    double band = 0, peak = -1, peak_hz = 0;
    std::vector<double> bins;
    for (int bin = first; bin <= stop - bins_per_20_hz; bin += bins_per_20_hz) {
        double power = 0;
        for (int i = 0; i < bins_per_20_hz; ++i) power += std::norm(fft.output[bin+i]);
        band += power;
        bins.push_back(power);
        if (power > peak) {
            peak = power;
            peak_hz = 4. * (bin + 2);
        }
    }
    constexpr double hann_mean_square = 3./8.;
    const double scaling = 2. / (double(fft.output.size()) * double(fft.output.size()) * hann_mean_square);
    return {band * scaling, median(bins) * scaling, peak * scaling, peak_hz};
}

std::vector<std::int16_t> read_pcm(const fs::path& path) {
    const auto bytes = fs::file_size(path);
    std::vector<std::int16_t> samples(bytes/sizeof(std::int16_t));
    std::ifstream file(path, std::ios::binary);
    if (!file.read(reinterpret_cast<char*>(samples.data()), samples.size() * sizeof(std::int16_t)))
        throw std::runtime_error("Cannot read PCM");
    return samples;
}

int main(int argc, char** argv) try {
    static_assert(std::endian::native == std::endian::little);
    if (argc != 3 && argc != 4) throw std::runtime_error("Usage: analysis-spectrum audio rate [beacon_grid]; read offset unix_utc center_audio_hz low high from stdin");
    const fs::path path(argv[1]);
    const int rate = std::stoi(argv[2]);
    if (rate != 12000 && rate != 48000) throw std::runtime_error("Unsupported sample rate");
    const auto samples = path.extension() == ".adpcm" ? read_audio(path) : read_pcm(path);
    const int count = rate / 4;
    const int narrow_count = 3000;
    constexpr int narrow_half_bins = 512;
    constexpr int residual_limit_hz = 1100;
    Fft spectrum(count, -1), raw(count, -1), analytic(narrow_count, 1), squared(narrow_count, -1);
    std::ofstream grid;
    if (argc == 4) {
        grid.open(argv[3], std::ios::binary);
        if (!grid) throw std::runtime_error("Cannot write squared-spectrum grid");
    }
    std::vector<float> window(count), narrow_window(narrow_count);
    constexpr int grid_half = residual_limit_hz/2 + 80;
    std::array<double,2*grid_half+2> cumulative{};
    std::array<float,residual_limit_hz+1> ratios{};
    for (int i = 0; i < count; ++i)
        window[i] = .5 - .5 * std::cos(2 * pi * i / count);
    for (int i = 0; i < narrow_count; ++i)
        narrow_window[i] = .5 - .5 * std::cos(2 * pi * i / narrow_count);
    std::size_t offset = 0;
    double utc, center, low, high;
    std::cout << "unix_utc,dial_band_power_dbfs,noise_median_20hz_dbfs,peak_over_band_median_db,peak_audio_hz,beacon_test_center_audio_hz,peak_squared_residual_hz,peak_squared_contrast_db,beacon_near_power_dbfs,beacon_near_median_20hz_dbfs,beacon_candidate_band_dbfs,beacon_noise_low_dbfs,beacon_noise_high_dbfs,clipped_samples\n"
              << std::fixed << std::setprecision(4);
    while (std::cin >> offset >> utc >> center >> low >> high) {
        if (offset > samples.size() || size_t(count) > samples.size() - offset) break;
        int clipped = 0;
        for (int i = 0; i < count; ++i) {
            const int value = samples[offset+i];
            clipped += std::abs(value) >= 32767;
            spectrum.input[i] = (value/32768.f) * window[i];
            raw.input[i] = value/32768.f;
        }
        spectrum.run();
        const auto power = measure(spectrum, low, high);
        std::cout << utc << ',' << db(power.band) << ',' << db(power.median_bin) << ','
                  << db(power.peak_bin/power.median_bin) << ',' << power.peak_hz << ',';
        if (center && center - 3600. > 4. && center + 4700. < rate / 2.) {
            const int nearest = std::lround(center/4.);
            raw.run();
            for (int i = -narrow_half_bins; i <= narrow_half_bins; ++i) {
                analytic.input[(narrow_count+i)%narrow_count] = raw.output[nearest+i]/float(count);
            }
            analytic.run();
            for (int i = 0; i < narrow_count; ++i)
                squared.input[i] = analytic.output[i]*analytic.output[i]*narrow_window[i];
            squared.run();
            // A phase reversal vanishes after squaring. The resulting carrier
            // frequency relative to the analysis center is doubled.
            int best_offset = 0;
            double best = -1.;
            for (int i = -residual_limit_hz/2; i <= residual_limit_hz/2; ++i) {
                const double result = std::norm(squared.output[(narrow_count+i)%narrow_count]);
                if (result > best) {
                    best = result;
                    best_offset = i;
                }
            }
            double noise = 0;
            for (int step = 10; step <= 80; ++step) {
                noise += std::norm(squared.output[(narrow_count+best_offset-step)%narrow_count]);
                noise += std::norm(squared.output[(narrow_count+best_offset+step)%narrow_count]);
            }
            if (grid.is_open()) {
                for (int i = -grid_half; i <= grid_half; ++i) {
                    cumulative[i+grid_half+1] = cumulative[i+grid_half] +
                        std::norm(squared.output[(narrow_count+i)%narrow_count]);
                }
                for (int i = -residual_limit_hz/2; i <= residual_limit_hz/2; ++i) {
                    const auto index = i+grid_half;
                    const auto neighbors = cumulative[index-9]-cumulative[index-80] +
                                           cumulative[index+81]-cumulative[index+10];
                    const auto bin_power = std::norm(squared.output[(narrow_count+i)%narrow_count]);
                    ratios[i+residual_limit_hz/2] = neighbors > 0. ? float(142.*bin_power/neighbors) : 0.f;
                }
                const double center_error = nearest*4.-center;
                grid.write(reinterpret_cast<const char*>(&utc),sizeof(utc));
                grid.write(reinterpret_cast<const char*>(&center_error),sizeof(center_error));
                grid.write(reinterpret_cast<const char*>(ratios.data()),sizeof(ratios));
            }
            const auto near = measure(spectrum, center-800., center+800.);

            const double feature = nearest*4.+2.*best_offset;
            const auto beacon_band = measure(spectrum, feature-1050., feature+1050.);
            const auto beacon_low = measure(spectrum, feature-2400., feature-1450.);
            const auto beacon_high = measure(spectrum, feature+1450., feature+2400.);
            std::cout << center << ',' << feature-center << ',' << db(best/(noise/142.))
                      << ',' << db(near.band) << ',' << db(near.median_bin) << ','
                      << db(beacon_band.band) << ',' << db(beacon_low.band) << ',' << db(beacon_high.band) << ',';
        } else {
            std::cout << ",,,,,,,,";
        }
        std::cout << clipped << '\n';
    }
    if (grid.is_open() && !grid) throw std::runtime_error("Squared-spectrum grid output failed");
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
