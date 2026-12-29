#include "audio.hpp"
#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <string>
#include <utility>
#include <algorithm>
#include <array>
#include <numeric>
#include <map>
#include <sstream>

constexpr double pi = std::numbers::pi;
namespace {
constexpr double nominal_downlink = 145925000.;
constexpr double speed_of_light_km_s = 299792.458;
constexpr int output_rate = 8000;

struct Capture {
    std::vector<std::int16_t> audio;
    std::vector<std::pair<double, double>> commands;
    std::vector<double> range_rates;
    double epoch = 0;
    double orbit_epoch = 0;
    int sample_rate = 0;
};

std::size_t samples_from_bytes(std::size_t bytes, bool compressed) {
    if (!compressed) return bytes / sizeof(std::int16_t);
    const auto remainder = bytes % 1009;
    return 2 * (bytes / 1009 * 1001 + (remainder > 8 ? remainder - 8 : 0));
}

Capture load_capture(const fs::path& directory, std::string station) {
    if(station!="NM"&&station!="FW"&&station!="NTX"&&station!="FW-high"&&station!="FW-low"&&station!="FW-bottom"&&station!="NM-beacon")throw std::runtime_error("bad station");
    const auto name = station.find("-")!=std::string::npos?station:station+"-wide";
    if(station.find("-")!=std::string::npos)station.resize(station.find("-"));
    const auto prefix = (directory / (std::string(name) + "-1")).string();
    bool fort_worth=fs::exists(prefix + ".s16");
    Capture capture;
    capture.sample_rate = 48000;
    if (fort_worth) {
        const auto path = prefix + ".s16";
        std::ifstream input(path, std::ios::binary);
        capture.audio.resize(fs::file_size(path) / sizeof(std::int16_t));
        if (!input.read(reinterpret_cast<char*>(capture.audio.data()),
                        capture.audio.size() * sizeof(std::int16_t)))
            throw std::runtime_error("Incomplete FW capture prefix");
    } else {
        capture.audio = read_audio(prefix + ".adpcm");
    }

    std::ifstream packets(prefix + ".packets.tsv");
    std::string line;
    std::getline(packets, line);
    double arrival_ms, dial, latest_ms = 0, largest_gap_ms = 0;
    std::size_t cursor;
    std::vector<double> estimates;
    while (packets >> arrival_ms >> cursor >> dial) {
        const auto samples = samples_from_bytes(cursor, !fort_worth);
        if (samples > capture.audio.size()) break;
        estimates.push_back(arrival_ms / 1000. - double(samples) / capture.sample_rate);
        if (latest_ms > 0) largest_gap_ms = std::max(largest_gap_ms, arrival_ms - latest_ms);
        latest_ms = arrival_ms;
    }
    if (estimates.size() < 20) throw std::runtime_error("Insufficient packet timing prefix");
    std::sort(estimates.begin(), estimates.end());
    const double p01 = estimates[estimates.size() / 100];
    const double p50 = estimates[estimates.size() / 2];
    const double p99 = estimates[estimates.size() * 99 / 100];
    capture.epoch = p01 - (fort_worth ? .100 : .170);
    std::cout << std::fixed << std::setprecision(4) << station << " rate=" << capture.sample_rate
              << " first_utc=" << capture.epoch
              << " last_utc=" << capture.epoch + double(capture.audio.size()) / capture.sample_rate
              << " p50_minus_p01_s=" << p50 - p01 << " p99_minus_p01_s=" << p99 - p01
              << " max_gap_ms=" << largest_gap_ms << " packets=" << estimates.size()
              << " input_frames=" << capture.audio.size() << '\n';

    std::ifstream commands(directory / (std::string(name) + ".monitor"));
    while (std::getline(commands, line)) {
        std::istringstream record(line);
        std::string site, session, kind;
        if (record >> arrival_ms >> site >> session >> kind && kind == "dial" && record >> dial)
            capture.commands.emplace_back(arrival_ms / 1000. + .115, dial);
    }
    if (capture.commands.empty()) throw std::runtime_error("No receiver dial commands");

    std::ifstream orbit(directory / (station + ".orbit.tsv"));
    std::getline(orbit, line);
    double t, azimuth, elevation, range, range_rate, sunlight;
    while (orbit >> t >> azimuth >> elevation >> range >> range_rate >> sunlight) {
        if (capture.range_rates.empty()) capture.orbit_epoch = t;
        else if (t != capture.orbit_epoch + capture.range_rates.size())
            throw std::runtime_error("Unexpected orbital prediction timestamp");
        capture.range_rates.push_back(range_rate);
    }
    if (capture.range_rates.size() < 2) throw std::runtime_error("No orbital prediction");
    return capture;
}

std::vector<float> make_filter(int taps, int sample_rate, double shift) {
    constexpr double cutoff = 1925.;
    std::vector<float> filter(taps);
    for (int k = 0; k < taps; ++k) {
        const double u = k - (taps / 2 - 1) - shift;
        const double sinc_arg = 2. * pi * cutoff * u / sample_rate;
        const double sinc = sinc_arg == 0. ? 1. : std::sin(sinc_arg) / sinc_arg;
        const double win_arg = 2. * pi * u / taps;
        filter[k] = 2. * cutoff / sample_rate * sinc *
                    (.42 + .50 * std::cos(win_arg) + .08 * std::cos(2 * win_arg));
    }
    return filter;
}

void project(const Capture& capture, double start, double duration, int center_offset,
             const std::string& output_prefix) {
    using Complex = std::complex<float>;
    const int sample_rate = capture.sample_rate;
    const int taps = sample_rate == 12000 ? 96 : 384;
    const int half = taps / 2;
    const auto first = std::llround((start - capture.epoch) * sample_rate);
    const auto requested = std::llround(duration * sample_rate);
    const auto count = std::min(requested, static_cast<long long>(capture.audio.size()) - first - half - 1);
    if (first < half || count < sample_rate) throw std::runtime_error("Capture does not cover requested interval");

    std::vector<float> real(count + taps), imag(count + taps);
    double phase = 0.;
    std::size_t command = 0;
    for (long long relative = -half; relative < count + half; ++relative) {
        const double utc = capture.epoch + double(first + relative) / sample_rate;
        const double pos = utc - capture.orbit_epoch;
        const auto second = static_cast<long long>(std::floor(pos));
        const auto velocity = std::lerp(capture.range_rates.at(second),
                                        capture.range_rates.at(second + 1), pos - second);
        while (command + 1 < capture.commands.size() && capture.commands[command + 1].first <= utc)
            ++command;
        const auto frequency = (nominal_downlink + center_offset) * (1. - velocity / speed_of_light_km_s);
        const auto value = capture.audio[first + relative] / 16384.f;
        real[relative + half] = value * std::cos(phase);
        imag[relative + half] = value * std::sin(phase);
        phase += 2. * pi * (capture.commands[command].second - frequency) / sample_rate;
        if (std::abs(phase) > pi) phase = std::remainder(phase, 2. * pi);
    }

    const auto even = make_filter(taps, sample_rate, 0.);
    const auto odd = make_filter(taps, sample_rate, .5);
    std::vector<Complex> projected(count * output_rate / sample_rate);
    double norm2 = 0.;
    for (std::size_t i = 0; i < projected.size(); ++i) {
        const auto numerator = i * sample_rate;
        const auto source = numerator / output_rate + 1;
        const auto& coefficients = numerator % output_rate ? odd : even;
        float re = 0., im = 0.;
        for (int k = 0; k < taps; ++k) {
            re += coefficients[k] * real[source + k];
            im += coefficients[k] * imag[source + k];
        }
        projected[i] = Complex(re, im);
        norm2 += std::norm(projected[i]);
    }
    const auto rms = float(std::sqrt(norm2 / projected.size()));
    if (!std::isfinite(rms) || rms <= 0.f) throw std::runtime_error("Empty projected audio");
    for (auto& sample : projected) sample /= rms;
    const auto path = output_prefix + "-" + std::to_string(center_offset) + ".cf32";
    std::ofstream output(path, std::ios::binary);
    if (!output.write(reinterpret_cast<const char*>(projected.data()), projected.size() * sizeof(Complex)))
        throw std::runtime_error("Could not write projection");
    std::cout << "offset=" << center_offset << " start=" << start
              << " duration=" << double(projected.size()) / output_rate << " prefix=" << path << '\n';
}
}  // namespace

int main(int argc, char** argv) try {
    if (argc < 7) throw std::runtime_error("usage: margin-live-project capture-dir FW|NM|NTX start duration output-prefix offset...");
    const std::string site(argv[2]);

    const auto start = std::stod(argv[3]);
    const auto duration = std::stod(argv[4]);
    if (!std::isfinite(start) || !std::isfinite(duration) || duration < 2 || duration > 800)
        throw std::runtime_error("Invalid time bounds");
    const auto capture = load_capture(argv[1], site);
    for (int i = 6; i < argc; ++i) project(capture, start, duration, std::stoi(argv[i]), argv[5]);
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
