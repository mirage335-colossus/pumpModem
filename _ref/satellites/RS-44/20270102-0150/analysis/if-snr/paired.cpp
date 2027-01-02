// Offline measurement of the two +3000 Hz IF projections of the LV2 recording.
// The target coordinates are retrospective. No decoder consumes this report.
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

extern "C" {
    void* fftwf_plan_dft_r2c_1d(int, float*, void*, unsigned);
    void fftwf_execute(void*);
    void fftwf_destroy_plan(void*);
}

namespace {
namespace fs = std::filesystem;
constexpr int nfft = 12000, bins = nfft/2 + 1;
constexpr double df = 48000. / nfft;
constexpr double lag_adjust = .1716;
constexpr double displacement = 3000., frozen = -352., gain = .25;

using Row = std::vector<std::string>;
using Spectrum = std::array<float, bins>;

// These two study files use unquoted numeric fields.
template<class Consumer>
void read_rows(const fs::path& name, char separator, Consumer consume) {
    std::ifstream input(name);
    std::string line;
    if (!std::getline(input, line)) throw std::runtime_error("Cannot open " + name.string());
    while (std::getline(input, line)) {
        if (line.empty()) continue;
        std::istringstream stream(line);
        Row row;
        for (std::string field; std::getline(stream, field, separator);)
            row.push_back(field);
        consume(row);
    }
    if (!input.eof()) throw std::runtime_error("Read error in " + name.string());
}

struct Block {
    double utc, seconds_per_frame, center;
    std::uint64_t sample_offset, samples;
    bool operator==(const Block&) const = default;
};

std::vector<Block> read_map(const fs::path& dir) {
    std::vector<Block> map;
    read_rows(dir/"capture.tsv", '\t', [&](const Row& row) {
        // first_frame is the original web frame. sample_offset indexes this PCM file.
        if (row.at(7) == "1" && row.at(9) == "0") return; // terminal marker
        Block b{std::stod(row.at(2)), std::stod(row.at(3)), std::stod(row.at(26)),
                std::stoull(row.at(8)), std::stoull(row.at(9))};
        if (b.seconds_per_frame != 1./48000. || !b.samples ||
            b.sample_offset != (map.empty() ? 0 : map.back().sample_offset + map.back().samples) ||
            (!map.empty() && b.utc <= map.back().utc))
            throw std::runtime_error("Unexpected sample map");
        map.push_back(b);
    });
    if (map.empty()) throw std::runtime_error("Empty sample map");
    return map;
}

double aperture(const Spectrum& power, double hz, int width) {
    double sum = 0.;
    for (double delta = (df-width)/2; delta < width/2.; delta += df) {
        const double bin = (hz+delta)/df;
        if (!(bin >= 1 && bin < bins-2)) throw std::runtime_error("Invalid frequency");
        const int i = int(bin);
        sum += std::lerp(power[i], power[i+1], float(bin-i));
    }
    return sum;
}

struct Powers {
    double target = 0., noise = 0.;
    std::size_t count = 0;
    double snr() const {
        if (!count || !(target > noise && noise > 0))
            throw std::runtime_error("No measurable excess");
        return 10*std::log10((target-noise)/noise);
    }
    void add(const Spectrum& power, double hz, int width, std::initializer_list<double> offsets) {
        double flanks = 0.;
        for (double offset : offsets) flanks += aperture(power, hz+offset, width);
        target += aperture(power, hz, width);
        noise += flanks / offsets.size();
        ++count;
    }
};

struct Window {
    std::uint64_t first;
    double hz;
};

std::vector<Window> windows(const fs::path& series, const std::vector<Block>& tracked,
                            const std::vector<Block>& raw) {
    if (tracked.size() != raw.size()) throw std::runtime_error("Unequal map sizes");
    std::vector<Window> result;
    read_rows(series, ',', [&](const Row& row) {
        if (row.at(22) != "1" || row.at(27) != "1") return; // both frozen apertures valid
        if (row.at(15) != "1") throw std::runtime_error("Unqualified source fit");
        const double t = std::stod(row.at(0)) + lag_adjust;
        auto next = std::upper_bound(tracked.begin(), tracked.end(), t,
                                     [](double time, const Block& b) { return time < b.utc; });
        if (next == tracked.begin()) throw std::runtime_error("Missing signal at start");
        const auto& b = *--next;
        const auto& ref = raw.at(next-tracked.begin());
        if (b.utc != ref.utc || b.sample_offset != ref.sample_offset || b.samples != ref.samples ||
            t >= b.utc + b.samples*b.seconds_per_frame)
            throw std::runtime_error("Unpaired source and tracked maps");
        const auto mid = std::llround(double(b.sample_offset)+(t-b.utc)/b.seconds_per_frame);
        if (mid < nfft/2) throw std::runtime_error("Insufficient window history");
        // Remove the adaptive estimate in expected_audio_hz, then apply the frozen
        // offset, known test shift and change of dial at the same source sample.
        const double hz = std::stod(row.at(4))-std::stod(row.at(5))+frozen+
                          displacement+b.center-ref.center;
        result.push_back({std::uint64_t(mid-nfft/2), hz});
    });
    return result;
}

struct Measurement { Powers narrow, wide; };

Measurement measure(const fs::path& pcm, const std::vector<Window>& views) {
    std::ifstream file(pcm, std::ios::binary);
    std::array<float, nfft> data{}, hann;
    std::array<std::complex<float>, bins> spectrum;
    double energy = 0.;
    for (int i=0; i<nfft; ++i) {
        hann[i] = .5-.5*std::cos(2*std::numbers::pi*(i+.5)/nfft);
        energy += hann[i]*hann[i];
    }
    const float scale = float(2./(nfft*energy));
    constexpr unsigned estimate = 64;
    auto plan = fftwf_plan_dft_r2c_1d(nfft, data.data(), spectrum.data(), estimate);
    if (!plan) throw std::runtime_error("FFTW plan failed");
    struct PlanOwner { void* plan; ~PlanOwner() { fftwf_destroy_plan(plan); } } owner{plan};
    Measurement m;
    Spectrum power;
    for (const auto& view : views) {
        file.seekg(std::streamoff(view.first*sizeof(float)));
        if (!file.read(reinterpret_cast<char*>(data.data()), nfft*sizeof(float)))
            throw std::runtime_error("Short PCM read");
        for (int i=0; i<nfft; ++i) data[i] *= hann[i];
        fftwf_execute(plan);
        for (int i=0; i<bins; ++i) power[i] = std::norm(spectrum[i])*scale;
        m.narrow.add(power, view.hz, 20, {-64,-88,-112,-136,64,88,112,136});
        m.wide.add(power, view.hz, 48, {-192,-96,96,192});
    }
    return m;
}

void report_noise(const fs::path& base, const fs::path& stress) {
    std::ifstream a(base, std::ios::binary), b(stress, std::ios::binary);
    long double signal = 0., noise = 0., composite = 0., cross = 0.;
    float peak = 0.;
    std::uint64_t frames = 0;
    std::array<float, 16384> x, y;
    while (true) {
        a.read(reinterpret_cast<char*>(x.data()), sizeof(x));
        b.read(reinterpret_cast<char*>(y.data()), sizeof(y));
        if (a.gcount() != b.gcount() || a.gcount()%sizeof(float))
            throw std::runtime_error("Pair size mismatch");
        if (!a.gcount()) break;
        for (std::size_t i=0; i<std::size_t(a.gcount())/sizeof(float); ++i) {
            const double s = x[i], c = y[i], n = c/gain-s;
            signal += s*s;
            noise += n*n;
            composite += c*c;
            cross += s*n;
            peak = std::max(peak, std::abs(y[i]));
            ++frames;
        }
    }
    if (!frames || !a.eof() || !b.eof()) throw std::runtime_error("Incomplete PCM pair");
    std::cout << "paired PCM samples=" << frames << " baseline_rms=" << std::sqrt(double(signal/frames))
              << " reconstructed_added_noise_rms_before_gain=" << std::sqrt(double(noise/frames))
              << " composite_rms=" << std::sqrt(double(composite/frames))
              << " base_noise_correlation=" << double(cross/std::sqrt(signal*noise))
              << " noisy_peak=" << peak << '\n';
}

void report(int width, const Powers& x, const Powers& y) {
    std::cout << "valid_windows_" << width << "hz baseline=" << x.count << " noisy=" << y.count << '\n';
    auto describe = [width](const char* name, const Powers& p) {
        std::cout << width << "hz " << name << " mean_C=" << p.target/p.count
                  << " mean_flanks=" << p.noise/p.count
                  << " signed_excess=" << (p.target-p.noise)/p.count
                  << " excess_snr_db=" << p.snr() << '\n';
    };
    describe("baseline", x);
    describe("noisy", y);
    std::cout << width << "hz delta_db=" << y.snr()-x.snr() << '\n';
}
} // namespace

int main(int argc, char** argv) try {
    if (argc != 5) throw std::runtime_error("Usage: paired BASELINE_DIR NOISY_DIR RAW_DIR LV2-SERIES.csv");
    const fs::path base = argv[1], stress = argv[2], raw = argv[3];
    const auto map = read_map(base);
    if (map != read_map(stress)) throw std::runtime_error("Tuning metadata differs");
    const auto views = windows(argv[4], map, read_map(raw));
    const auto a = base/"capture.f32le", b = stress/"capture.f32le";
    const auto x = measure(a, views), y = measure(b, views);
    std::cout << std::setprecision(12)
              << "method=native FFTW float 12000-sample Hann, 4 Hz-bin power, 250 ms windows at the source LV2 series' valid frozen tone centers\n"
              << "window_center_alignment=source series UTC + 0.1716 s (prior tone_snr assumed packet lag 0.170 s; fixture origin has +0.0016 s p01 adjustment)\n"
              << "tone_coordinate=expected_audio_hz + (-352 Hz - series residual_hz) + 3000 Hz + stress applied_audio_center_hz - raw applied_audio_center_hz\n";
    report(20, x.narrow, y.narrow);
    report(48, x.wide, y.wide);
    report_noise(a, b);
    std::cout << "added_noise_expected_rms=0.26\ninput_assumption=expected tone bins are retrospective only; source GUI/receiver input is unchanged\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
