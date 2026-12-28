// Opt-in offline replay tool for the archived RS-44 public Matrix capture.
// No network, radio, payload oracle or saved-file output is used by the modem.
#include "matrix_field_capture.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/link_plan.hpp"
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
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using namespace datapump;
using namespace datapump::matrix;
using namespace matrix_field;

namespace {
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

LinkPlan rs44_plan() {
    // Pin the archived Dec 26 capture's on-air geometry. In particular, do
    // not select an Auto pass-calendar entry here: its selected duration and
    // current interleave depth are allowed to evolve. The current receiver
    // searches every interleave width through its declared maximum, including
    // the contiguous (width 1) layout used by this recording.
    // The recording predates the change to 145.969 / 435.636 MHz.
    constexpr double carrier = 145981000., downlink = 435624000.;
    LinkInputs inputs{.shift_hz = carrier - 1650., .shift_oscillator = "ic-7100",
        .spread = "hf-best", .carrier_hz = carrier,
        .nominal_rf_shift_hz = carrier - 1650.,
        .rf_reference_hz = .5 * (carrier + downlink)};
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
