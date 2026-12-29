// Reconstruct W2NDG "actual-NY" from its archived 12 kHz receiver prefix.
// This file is an offline bridge to the canonical Matrix field and receiver APIs.
#include "matrix_field_capture.hpp"
#include "gui/matrix/satellite_link.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/matrix/receiver.hpp"
#include <iostream>
#include <iomanip>
#include <string>

namespace {
using namespace matrix_field;
using namespace std;
constexpr double cut_utc = 1798452604.;
constexpr size_t sample_count = 239530;

void extract(const fs::path& archive) {
    const auto audio = read_adpcm(archive / "captures/NYssb-02.adpcm", 465271);
    const auto t0 = origin_from_packets(archive / "captures/NYssb-02.tsv", .170, 1222);
    const auto dials = read_dials(archive / "captures/NYssb-02-dial.tsv");
    ifstream input(archive / "orbits/NY.tsv");
    double utc, center, el, up, sun, epoch = 0;
    vector<OrbitPoint> orbit;
    while (input >> utc >> center >> el >> up >> sun) {
        if (orbit.empty()) epoch = utc;
        if (utc != epoch + orbit.size()) throw runtime_error("orbit gap");
        orbit.push_back({center});
    }
    if (orbit.size() < 2) throw runtime_error("no orbit");
    const auto first = size_t(llround((cut_utc - t0) * input_rate));
    if (first < 64 || first + 128 > audio.size()) throw runtime_error("wrong input time");
    const auto count = min<size_t>(33 * input_rate, audio.size() - first - 128);
    // The field run divided by float(RMS). The shared recenter_audio helper
    // multiplies by float(1/RMS), which changes the byte-level digest.
    vector<Complex> samples(count + 128);
    double phase = 0.;
    size_t dial = 0;
    for (size_t i = 0; i < samples.size(); ++i) {
        const auto k = first + i - 64;
        const double stamp = t0 + double(k) / input_rate;
        while (dial + 1 < dials.size() && dials[dial+1].utc <= stamp) ++dial;
        const double hz = interpolated_center(orbit, epoch, stamp) + 2447.;
        samples[i] = Complex(cos(phase), sin(phase)) * (audio.at(k) / 16384.f);
        phase += 2 * pi * (dials[dial].hz - hz) / input_rate;
    }
    const auto filter = make_filter();
    vector<Complex> y(count * 2 / 3);
    double energy = 0.;
    for (size_t j = 0; j < y.size(); ++j) {
        const auto& taps = filter[j%2];
        for (size_t k = 0; k < taps.size(); ++k)
            y[j] += samples[64 + 3*j/2 + k - 47] * taps[k];
        energy += norm(y[j]);
    }
    if (!(energy > 0) || !isfinite(energy)) throw runtime_error("invalid energy");
    for (auto& z : y) z /= float(sqrt(energy / y.size()));
    if (y.size() != sample_count) throw runtime_error("wrong length");
    if (!cout.write(reinterpret_cast<const char*>(y.data()), y.size()*sizeof(Complex)))
        throw runtime_error("output failed");
}
}

namespace {
void replay(const fs::path& file) {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace datapump::gui::matrix_ui;
    const auto catalog = satellite::catalog();
    const auto mode = ranges::find(catalog, 39444, &satellite::Mode::norad);
    if (mode == catalog.end()) throw runtime_error("AO-73 unavailable");
    SatelliteSettings settings;
    settings.fill_pass = true;
    auto plans = pass_receive_plans(*mode, 435142000., settings);
    auto plan = ranges::find_if(plans, [](const auto& p) { return abs(p.word_seconds - 3.072) < .000001; });
    if (plan == plans.end()) throw runtime_error("pass plan unavailable");
    auto& p = plan->profile;
    p.fec_channel = FecChannel::parse("0");
    p.validate();
    auto& s = plan->search;
    s.compute = Compute::cpu;
    s.workers = 2;
    s.keep_detector = false;
    s.quiet_slots = 5;
    s.satellite_carrier_tracking = true;
    s.track_helper = false;
    s.clock_sync = ClockSync{};
    if (p.iq_rate() != modem_rate || p.tone_count() != 96 || p.fsk_rate_hz() != 31.25)
        throw runtime_error("field profile changed");
    ifstream input(file, ios::binary);
    vector<Complex> y(sample_count);
    if (!input.read(reinterpret_cast<char*>(y.data()), y.size()*sizeof(Complex)) || input.peek() != EOF)
        throw runtime_error("expected exactly 239530 complex samples");
    Receiver rx(p, Crypto::amateur(), s);
    rx.set_capture_utc(UtcTime(chrono::nanoseconds(llround((cut_utc + .080)*1e9))));
    vector<uint16_t> words;
    int delivered = 0;
    cout << fixed << setprecision(5);
    for (size_t j = 0; j < y.size(); j += 16000) {
        const auto block = span(y).subspan(j, min<size_t>(16000, y.size() - j));
        for (const auto& r : rx.push(block)) {
            if (r.decision == Decision::data && r.payload) {
                cout << "DATA " << *r.payload << " score=" << r.score << " cutoff=" << r.cutoff << '\n';
                words.push_back(*r.payload);
            }
            if (r.decision == Decision::complete) {
                const auto msg = decode_message(MessageKind::text, words);
                cout << "COMPLETE " << string(msg.text.begin(), msg.text.end()) << '\n';
                ++delivered;
                words.clear();
            }
        }
    }
    cout << "complete=" << delivered << " gaps=" << rx.processing().input_gaps << '\n';
}
}

int main(int argc, char** argv) try {
    if (argc == 3 && string_view(argv[1]) == "extract") extract(argv[2]);
    else if (argc == 3 && string_view(argv[1]) == "replay") replay(argv[2]);
    else throw runtime_error("usage: morning extract archive_dir > output.cf32 | morning replay input.cf32");
    return cout.flush() ? 0 : 1;
} catch (const std::exception& ex) {
    std::cerr << ex.what() << '\n';
    return 1;
}
