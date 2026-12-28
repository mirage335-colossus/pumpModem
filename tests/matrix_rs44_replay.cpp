// Opt-in offline replay tool for the archived RS-44 public Matrix capture.
// No network, radio, payload oracle or saved-file output is used by the modem.
#include "../src/gui/matrix/satellite_link.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/receiver.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using namespace datapump;
using namespace datapump::matrix;
using namespace datapump::gui::matrix_ui;
using Complex = std::complex<float>;
constexpr double pi = std::numbers::pi;
constexpr int input_rate = 12000;
constexpr int modem_rate = 8000;

namespace {
constexpr std::array<int, 8> index_delta{-1,-1,-1,-1,2,4,6,8};
constexpr std::array<int, 89> steps{
    7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,
    73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,
    408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,
    1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,
    7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,
    22385,24623,27086,29794,32767};

std::vector<std::int16_t> read_adpcm(const fs::path& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) throw std::runtime_error("cannot open ADPCM capture");
    const auto end = in.tellg();
    if (end < 0) throw std::runtime_error("cannot size ADPCM capture");
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(end));
    in.seekg(0);
    if (!bytes.empty() && !in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(end)))
        throw std::runtime_error("short ADPCM read");
    std::vector<std::int16_t> audio;
    audio.reserve(bytes.size() * 2);
    int step = 0;
    for (std::size_t pos = 0; pos + 8 <= bytes.size();) {
        if (std::string_view(reinterpret_cast<const char*>(bytes.data() + pos), 4) != "SYNC" ||
            bytes[pos + 4] > 88)
            throw std::runtime_error("invalid ADPCM sync block");
        int index = bytes[pos + 4];
        int value = static_cast<std::int16_t>(bytes[pos + 6] + 256 * bytes[pos + 7]);
        pos += 8;
        for (int n = 0; n < 1001 && pos < bytes.size(); ++n, ++pos) {
            for (int shift : {0, 4}) {
                const int code = (bytes[pos] >> shift) & 15;
                const int diff = (step >> 3) + ((code & 1) ? step >> 2 : 0) +
                    ((code & 2) ? step >> 1 : 0) + ((code & 4) ? step : 0);
                value = std::clamp(value + ((code & 8) ? -diff : diff), -32768, 32767);
                index = std::clamp(index + index_delta[code & 7], 0, 88);
                step = steps[index];
                audio.push_back(static_cast<std::int16_t>(value));
            }
        }
    }
    return audio;
}

struct OrbitPoint { double center{}; };
struct DialPoint { double utc{}, hz{}; };

std::vector<OrbitPoint> read_orbit(const fs::path& path, double& epoch) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open orbit table");
    std::vector<OrbitPoint> out;
    long long utc{};
    double beacon{}, center{}, elevation{}, range_rate{};
    while (in >> utc >> beacon >> center >> elevation >> range_rate) {
        if (out.empty()) epoch = static_cast<double>(utc);
        if (utc != epoch + out.size() || !std::isfinite(center))
            throw std::runtime_error("orbit table has a missing or invalid sample");
        out.push_back({center});
    }
    if (out.size() < 2) throw std::runtime_error("orbit table is incomplete");
    return out;
}

std::vector<DialPoint> read_dials(const fs::path& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open dial timeline");
    std::vector<DialPoint> out;
    double ms{}, hz{};
    unsigned long long bytes{};
    while (in >> ms >> hz >> bytes) out.push_back({ms * .001 + .115, hz});
    if (out.empty()) throw std::runtime_error("dial timeline is empty");
    return out;
}

double interpolated_center(const std::vector<OrbitPoint>& orbit, double epoch, double utc) {
    const double sec = utc - epoch;
    if (!(sec >= 0. && sec < orbit.size() - 1)) throw std::runtime_error("capture outside orbit table");
    const auto k = static_cast<std::size_t>(std::floor(sec));
    const double f = sec - static_cast<double>(k);
    return orbit[k].center + f * (orbit[k + 1].center - orbit[k].center);
}

double origin_from_packets(const fs::path& path, double packet_lag_seconds) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open packet timeline");
    std::vector<double> estimates;
    double ms{};
    unsigned long long cumulative{};
    double requested_hz{};
    while (in >> ms >> cumulative >> requested_hz) {
        const auto decoded_samples = (cumulative / 1009 * 1001 + (cumulative % 1009 > 8 ? cumulative % 1009 - 8 : 0)) * 2;
        estimates.push_back(ms * .001 - static_cast<double>(decoded_samples) / input_rate - packet_lag_seconds);
    }
    if (estimates.empty()) throw std::runtime_error("packet timeline is empty");
    std::sort(estimates.begin(), estimates.end());
    return estimates[estimates.size() / 100];
}

std::array<std::array<float, 96>, 2> make_filter() {
    std::array<std::array<float, 96>, 2> filter{};
    for (int half = 0; half < 2; ++half) for (int k = -47; k <= 48; ++k) {
        const double u = k - half * .5;
        const double a = pi * u * 2. * 1925. / input_rate;
        filter[half][k + 47] = static_cast<float>(2. * 1925. / input_rate *
            (u == 0 ? 1. : std::sin(a) / a) *
            (.42 + .50 * std::cos(pi * u / 48) + .08 * std::cos(2 * pi * u / 48)));
    }
    return filter;
}

std::vector<Complex> recenter_audio(const std::vector<std::int16_t>& audio, double t0,
        const std::vector<DialPoint>& dials, const std::vector<OrbitPoint>& orbit, double epoch) {
    const auto filter = make_filter();
    std::vector<Complex> out(audio.size() * 2 / 3);
    std::vector<Complex> corrected(audio.size());
    double phase = 0.;
    std::size_t di = 0;
    for (std::size_t i = 0; i < audio.size(); ++i) {
        const double utc = t0 + static_cast<double>(i) / input_rate;
        while (di + 1 < dials.size() && dials[di + 1].utc <= utc) ++di;
        const double error = dials[di].hz - interpolated_center(orbit, epoch, utc);
        const float x = audio[i] / 16384.f;
        corrected[i] = Complex(static_cast<float>(std::cos(phase)), static_cast<float>(std::sin(phase))) * x;
        phase += 2 * pi * error / input_rate;
    }
    for (std::size_t j = 0; j < out.size(); ++j) {
        Complex y{};
        for (int k = 0; k < 96; ++k) {
            const auto index = static_cast<long long>(3 * j / 2) + k - 47;
            if (index < 0 || static_cast<std::size_t>(index) >= audio.size()) continue;
            y += corrected[static_cast<std::size_t>(index)] * filter[j % 2][k];
        }
        out[j] = y;
    }
    // Normalize using the full recorded excerpt, with no injected samples.
    double energy = 0.;
    for (const auto z : out) energy += std::norm(z);
    if (!(energy > 0) || !std::isfinite(energy)) throw std::runtime_error("invalid converted audio");
    const float scale = static_cast<float>(std::sqrt(out.size() / energy));
    for (auto& z : out) z *= scale;
    return out;
}

LinkPlan rs44_plan() {
    const auto modes = satellite::catalog();
    const auto it = std::ranges::find(modes, 44909, &satellite::Mode::norad);
    if (it == modes.end()) throw std::runtime_error("RS-44 is missing from catalog");
    // Pin the archived Dec 26 capture's on-air geometry. In particular, do
    // not select an Auto pass-calendar entry here: its selected duration and
    // current interleave depth are allowed to evolve. The current receiver
    // searches every interleave width through its declared maximum, including
    // the contiguous (width 1) layout used by this recording.
    const double carrier = it->uplink_hz + matrix_channel(*it).offset_hz;
    LinkInputs inputs{.shift_hz = carrier - 1650., .shift_oscillator = "ic-7100",
        .spread = "hf-best", .carrier_hz = carrier,
        .nominal_rf_shift_hz = carrier - 1650.,
        .rf_reference_hz = .5 * (carrier + it->downlink_hz - matrix_channel(*it).offset_hz)};
    LinkPlan out;
    out.profile = Profile{.copies = 3, .address_mode = AddressMode::utc,
        .waveform = Waveform::mid_15_31, .coded_mfsk = true, .mfsk_looks = 40};
    out.profile.fec_channel = FecChannel::parse("0");
    inputs.apply_channel(out.profile);
    out.profile.validate();
    if (std::abs(out.profile.mean_word_seconds() - 122.88) > .001 ||
        std::abs(out.profile.tone_spacing_hz() - 31.25) > .001 ||
        std::abs(out.profile.fsk_rate_hz() - .78125) > .001 ||
        out.profile.copies != 3 || out.profile.mfsk_looks != 40)
        throw std::runtime_error("pinned RS-44 replay geometry changed");
    out.search = plan_search_for_profile(inputs, out.profile);
    out.search.compute = Compute::cpu;
    out.search.workers = 2;
    out.search.keep_detector = false;
    out.search.quiet_slots = satellite_quiet_slots;
    out.search.satellite_carrier_tracking = true;
    out.search.track_helper = false;
    out.search.clock_sync = ClockSync{};
    return out;
}

void decode(std::vector<Complex> audio, double capture_utc, double correction_hz,
            bool carrier_tracking, bool isolate = false) {
    auto plan = rs44_plan();
    plan.search.satellite_carrier_tracking = carrier_tracking;
    plan.search.suppress_interference = carrier_tracking;
    // 2 Hz/s over two 122.88 s words exceeds the entire aperture. This
    // disables only the pre-existing DATA continuation predictor in both
    // runs without dropping the mandatory guarded MFSK slew declaration.
    if (isolate) plan.search.carrier_slew_hz_per_second = 2.f;
    plan.search.validate(plan.profile.iq_rate());
    if (correction_hz != 0.) for (std::size_t i = 0; i < audio.size(); ++i) {
        const double phase = -2 * pi * correction_hz * static_cast<double>(i) / modem_rate;
        audio[i] *= Complex(static_cast<float>(std::cos(phase)), static_cast<float>(std::sin(phase)));
    }
    const auto begin = std::chrono::steady_clock::now();
    Receiver rx(plan.profile, Crypto::amateur(), plan.search);
    rx.set_capture_utc(UtcTime(std::chrono::nanoseconds(std::llround(capture_utc * 1e9))));
    unsigned data = 0, quiet = 0, complete = 0;
    for (std::size_t at = 0; at < audio.size(); at += 16000) {
        const auto n = std::min<std::size_t>(16000, audio.size() - at);
        for (const auto& r : rx.push(std::span<const Complex>(audio).subspan(at, n))) {
            if (r.decision == Decision::data) {
                ++data;
                std::cout << std::fixed << std::setprecision(3)
                          << "DATA utc=" << capture_utc + r.first_sample / double(modem_rate)
                          << " score=" << r.score << " cutoff=" << r.cutoff
                          << " residual_hz=" << correction_hz + r.carrier_hz;
                if (r.payload) std::cout << " payload=" << *r.payload;
                std::cout << '\n';
            } else if (r.decision == Decision::quiet || r.decision == Decision::complete) {
                ++quiet;
                if (r.decision == Decision::complete) ++complete;
                std::cout << std::fixed << std::setprecision(3)
                          << (r.decision == Decision::complete ? "COMPLETE" : "QUIET")
                          << " utc=" << capture_utc + r.first_sample / double(modem_rate)
                          << " score=" << r.score << " cutoff=" << r.cutoff << '\n';
            }
        }
    }
    std::cout << "summary correction_hz=" << correction_hz << " seconds="
              << audio.size() / static_cast<double>(modem_rate) << " DATA=" << data
              << " quiet=" << quiet << " complete=" << complete
              << " receiver_ms=" << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count()
              << " input_gaps=" << rx.processing().input_gaps << '\n';
}
} // namespace

int main(int argc, char** argv) try {
    if (argc < 4 || argc > 6) throw std::runtime_error(
        "usage: matrix_rs44_replay <archive-dir> <NM|NY|WV> <seconds> [residual-hz|survey] [control|compare]");
    const fs::path dir = argv[1];
    const std::string site = argv[2];
    const double seconds = std::stod(argv[3]);
    const bool survey = argc >= 5 && std::string_view(argv[4]) == "survey";
    const double offset = argc >= 5 && !survey ? std::stod(argv[4]) : 0.;
    const bool tracking = argc != 6;
    const bool compare = argc == 6 && std::string_view(argv[5]) == "compare";
    if (compare && survey) throw std::runtime_error("compare requires one fixed center");
    if (!tracking && !compare && std::string_view(argv[5]) != "control")
        throw std::runtime_error("expected control or compare");
    if (!(seconds > 0. && seconds <= 2000. && std::abs(offset) < modem_rate / 2))
        throw std::runtime_error("invalid duration or offset");
    if (site != "NM" && site != "NY" && site != "WV") throw std::runtime_error("site must be NM, NY or WV");
    const std::string stem = site == "NM" ? "NM-MATRIX-01" : site == "NY" ? "NY-MATRIX-01" : "WV-RS-01";
    const auto packet = dir / (stem + ".tsv");
    const auto adpcm_path = dir / (stem + ".adpcm");
    const double packet_lag = site == "WV" ? .100 : .170;
    const double recording_utc = origin_from_packets(packet, packet_lag);
    double orbit_epoch{};
    const auto orbit = read_orbit(dir / (site + ".orbit"), orbit_epoch);
    const auto dials = read_dials(dir / (stem + "-dial.tsv"));
    const auto audio = read_adpcm(adpcm_path);
    const auto converted = recenter_audio(audio, recording_utc, dials, orbit, orbit_epoch);
    // The public-word opening predates these SDR streams. A 52-second
    // zero interval models only unavailable recorded input. No tail is
    // added, so it cannot manufacture quiet-slot completion.
    const double missing_lead = site == "NM" ? 52. : 0.;
    const auto skip = site == "WV" ? 0LL : std::llround((1798292156. - recording_utc) * modem_rate);
    if (skip < 0 || std::size_t(skip) >= converted.size()) throw std::runtime_error("missing reference epoch");
    const double first = recording_utc + double(skip) / modem_rate;
    std::vector<Complex> complex(static_cast<std::size_t>(missing_lead * modem_rate), Complex{});
    complex.insert(complex.end(), converted.begin() + skip, converted.end());
    // NM retuned at 13:50:32. Never count off-channel time as observed quiet.
    const double start = first - missing_lead;
    const double duration = site == "NM" ? std::min(seconds, 1798293032. - start) : seconds;
    if (duration <= missing_lead) throw std::runtime_error("no recorded input in requested interval");
    complex.resize(std::min(complex.size(), static_cast<std::size_t>(duration * modem_rate)));
    std::cout << std::fixed << std::setprecision(6) << "capture_start_utc=" << start
              << " recorded_start_utc=" << first << " missing_lead_s=" << missing_lead
              << " radius_hz=" << rs44_plan().search.carrier_radius_hz << '\n';
    // These are independent diagnostic trials on *recorded* input. Each uses
    // the complete native search. Do not combine or select decoded words.
    if (survey) {
        for (int hz = -1750; hz <= 1750; hz += 250)
            decode(complex, start, hz, tracking);
    } else if (compare) {
        for (bool enabled : {false, true, true, false}) {
            std::cout << "conditioning=" << enabled << " continuation=0\n";
            decode(complex, start, offset, enabled, true);
        }
    } else decode(std::move(complex), start, offset, tracking);
    return 0;
} catch (const std::exception& e) {
    std::cerr << "matrix_rs44_replay: " << e.what() << '\n';
    return 1;
}
