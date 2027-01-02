// Explicit offline field replay for the SO-50 receive calendars. This binary
// uses the native capture callback and never opens an audio device.
#include "datapump/audio.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/fm.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/matrix/session.hpp"
#include "gui/matrix/satellite_link.hpp"
#include "gui/matrix/satellite_if_plan.hpp"
#include "matrix_field_capture.hpp"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cmath>
#include <complex>
#include <ctime>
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
using FftPair = float[2];
struct fftwf_plan_s;
using FftHandle = fftwf_plan_s*;
FftHandle fftwf_plan_dft_1d(int,FftPair*,FftPair*,int,unsigned);
void fftwf_execute(FftHandle);
void fftwf_destroy_plan(FftHandle);
}

namespace {
using namespace datapump;
using namespace datapump::matrix;
using namespace datapump::gui::matrix_ui;
constexpr std::uint32_t pcm_rate=48000;
constexpr double pi=std::numbers::pi;
std::vector<float> replay_pcm;
double replay_epoch{};
std::size_t callback_frames=2400;

void require(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}
struct Packet {double utc{},dial{};std::size_t cursor{};};
struct Orbit {std::vector<double> t,center;};
double parse_utc(std::string s) {
    std::tm tm{};
    std::istringstream in(s);
    in >> std::get_time(&tm, "%Y-%m-%dT%H:%M:%S");
    if (!in) throw std::runtime_error("invalid capture UTC: " + s);
    double fraction = 0;
    if (in.peek() == '.') {
        in.get();
        std::string digits;
        while (std::isdigit(in.peek())) digits.push_back(char(in.get()));
        if (!digits.empty()) fraction = std::stod("0." + digits);
    }
    using namespace std::chrono;
    const auto date = year{tm.tm_year + 1900}/(tm.tm_mon + 1)/tm.tm_mday;
    require(date.ok(), "invalid packet date");
    return duration<double>((sys_days{date} + hours{tm.tm_hour} + minutes{tm.tm_min} +
                             seconds{tm.tm_sec}).time_since_epoch()).count() + fraction;
}
double interpolate(const Orbit& orbit, double utc) {
    auto i = std::upper_bound(orbit.t.begin(), orbit.t.end(), utc);
    if (i == orbit.t.begin() || i == orbit.t.end())
        throw std::runtime_error("capture is outside orbit table");
    const auto hi = std::size_t(i - orbit.t.begin()), lo = hi - 1;
    const double fraction = (utc - orbit.t[lo]) / (orbit.t[hi] - orbit.t[lo]);
    return orbit.center[lo] + fraction * (orbit.center[hi] - orbit.center[lo]);
}
Orbit read_orbit(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("cannot open orbit table");
    std::string line;
    std::getline(input, line);
    Orbit orbit;
    while (std::getline(input, line)) {
        std::istringstream row(line);
        double utc, azimuth, elevation, range, rate, sun, tx, rx, altitude, dial;
        if (row >> utc >> azimuth >> elevation >> range >> rate >> sun >> tx >> rx >> altitude >> dial) {
            require(std::isfinite(rx) && std::isfinite(utc) &&
                    (orbit.t.empty() || utc > orbit.t.back()), "invalid orbit timeline");
            orbit.t.push_back(utc);
            orbit.center.push_back(rx);
        }
    }
    if (orbit.t.size() < 2) throw std::runtime_error("bad orbit table");
    return orbit;
}
struct Clip {std::vector<std::int16_t> pcm;std::vector<Packet> packets;double origin{};};
Clip read_clip(const std::filesystem::path& stem) {
    std::ifstream input(stem.string() + ".tsv");
    std::string line;
    require(std::getline(input, line) && line.find("arrival_utc") != std::string::npos,
            "missing or unsupported capture TSV header");
    Clip clip;
    std::vector<double> origins;
    while (std::getline(input, line)) {
        std::istringstream row(line);
        std::string utc, bytes, dial, elev, codec;
        require(std::getline(row, utc, '\t') && std::getline(row, bytes, '\t') &&
                std::getline(row, dial, '\t') && std::getline(row, elev, '\t') &&
                std::getline(row, codec, '\t') && codec == "adpcm", "invalid ADPCM timeline row");
        const auto cursor = std::stoull(bytes);
        require(cursor && cursor <= 900ULL * pcm_rate / 2 * 1009 / 1001 + 1009,
                "invalid ADPCM cursor or capture longer than 900 s");
        Packet packet{parse_utc(utc), std::stod(dial), std::size_t(cursor)};
        require(std::isfinite(packet.dial) && (clip.packets.empty() ||
                (packet.utc >= clip.packets.back().utc && cursor > clip.packets.back().cursor)),
                "invalid capture timestamp, cursor or dial");
        clip.packets.push_back(packet);
        // Each 1009-byte block has an eight-byte header, then two
        // samples per byte. Keep the lower percentile of packet delays.
        const auto tail = cursor % 1009;
        const auto frames = (cursor / 1009 * 1001 + (tail > 8 ? tail - 8 : 0)) * 2;
        origins.push_back(packet.utc - double(frames) / pcm_rate);
    }
    require(clip.packets.size() > 1, "capture has too few timestamp rows");
    clip.pcm = matrix_field::read_adpcm(stem.string() + ".adpcm", clip.packets.back().cursor);
    std::ranges::sort(origins);
    clip.origin = origins[origins.size() / 100];
    const auto elapsed = clip.packets.back().utc - clip.packets.front().utc;
    require(std::abs(elapsed - clip.pcm.size() / double(pcm_rate)) < 2.,
            "capture packet clock and decoded PCM length disagree");
    return clip;
}
void analytic(std::vector<std::complex<float>>& signal) {
    const auto size = int(signal.size());
    auto* fft_data = reinterpret_cast<FftPair*>(signal.data());
    for (int sign : {-1, 1}) {
        auto plan = fftwf_plan_dft_1d(size, fft_data, fft_data, sign, 64);
        require(plan != nullptr, "FFTW plan failed");
        fftwf_execute(plan);
        fftwf_destroy_plan(plan);
        if (sign == -1) {
            for (int i = 0; i < size; ++i)
                signal[i] *= i == 0 || 2*i == size ? 1.f / size : 2*i < size ? 2.f / size : 0.f;
        }
    }
}
}

namespace datapump::audio {
double minimum_lead_seconds() { return 0; }
void schedule_output(double, std::stop_token) { throw Error("offline replay has no playback"); }
void playback(std::uint32_t, const std::string&, const PlaybackCallback&, std::stop_token,
              StreamFormatCallback, double, ChannelMode) {
    throw Error("offline replay has no playback");
}
void capture(std::uint32_t rate, const std::string& device, const CaptureCallback& callback,
             std::stop_token stop, StreamFormatCallback format, Options options) {
    require(rate == 48000 && device == "so50-offline" &&
            options.resampling_band == ResamplingBand::wide_audio &&
            options.request_capture_timing && options.request_host_capture_timing,
            "unexpected offline capture policy");
    StreamFormat info;
    info.logical_rate = info.hardware_rate = rate;
    info.usable_passband_hz = 22000;
    info.capture_callback_may_block = true;
    if (format) format(info);
    for (std::size_t offset = 0; offset < replay_pcm.size();) {
        if (stop.stop_requested()) throw Error("offline replay stopped");
        const auto until_dial = 9600 - offset % 9600;
        const auto count = std::min({callback_frames, until_dial, replay_pcm.size() - offset});
        options.capture_timing({replay_epoch + double(offset) / rate, .2, 1. / rate,
                                TimingQuality::estimated});
        if (!callback(std::span<const float>(replay_pcm).subspan(offset, count))) return;
        offset += count;
    }
}
}

int main(int argc, char** argv) try {
    if (argc < 4)
        throw std::runtime_error("usage: test_so50_replay <capture-stem> <orbit.tsv> "
                                 "<full|lead-seconds|B> [--chunk N] [--utc-shift SEC]");
    const auto wall_start = std::chrono::steady_clock::now();
    const std::filesystem::path stem = argv[1];
    const auto orbit = read_orbit(argv[2]);
    const std::string which = argv[3];
    const bool full = which == "full";
    const double lead = full || which == "B" ? 0 : std::stod(which);
    double shift = 0;
    for (int i = 4; i < argc; ++i) {
        const std::string option = argv[i];
        if (option == "--chunk" && i + 1 < argc) callback_frames = std::stoul(argv[++i]);
        else if (option == "--utc-shift" && i + 1 < argc) shift = std::stod(argv[++i]);
        else throw std::runtime_error("unknown option: " + option);
    }
    require(callback_frames > 0 && callback_frames <= 2400, "chunk must be 1..2400 frames");
    require(full || which == "B" || (std::isfinite(lead) && lead > 0 && lead < 900),
            "lead must be full, B or a number of seconds in (0,900)");
    require(std::isfinite(shift), "UTC shift must be finite");

    const auto modes = satellite::catalog();
    const auto mode = std::ranges::find(modes, 27607, &satellite::Mode::norad);
    require(mode != modes.end(), "SO-50 catalog entry missing");
    const auto words = encode_message(MessageKind::text, Bytes{'a','b','3','p','i'});
    require(words.size() == 1 && words[0] == 1004, "ab3pi compression changed");

    // Rebuild the dated capture's published calendars directly. Auto may
    // evolve its simultaneous receiver bank, while an archived transmission
    // still identifies the public waveform that was on air at capture time.
    // These four quotes use the same canonical planner as the live GUI.
    auto gap = matrix_interruption(*mode);
    auto bank = std::vector<matrix::LinkPlan>{};
    for (const double floor : {20., 5., 147.456, 12.288}) {
        gap.minimum_word_seconds = floor;
        auto plan = pass_word_plan(SatelliteChannel::scheduled(mode->norad), mode->uplink_hz,
                                   gap, satellite_page_depth, true);
        require(plan.fits, "Cannot reconstruct a historical SO-50 receive calendar");
        plan.search.quiet_slots = satellite_quiet_slots;
        bank.push_back(std::move(plan));
    }
    require(bank.size() == 4 && bank[0].word_seconds == 20.48 && bank[1].word_seconds == 5.12 &&
            bank[2].word_seconds == 147.456 && bank[3].word_seconds == 12.288,
            "SO-50 historical receive plan bank is incomplete");
    for (auto& link : bank) {
        link.profile.fec_channel = FecChannel::parse("0");
        link.profile.validate();
        link.search.compute = Compute::cpu;
        link.search.workers = 2;
        link.search.keep_detector = false;
        require(link.profile.fm_compact &&
                link.profile.satellite_channel == SatelliteChannel::scheduled(27607),
                "invalid SO-50 calendar");
    }

    auto clip = read_clip(stem);
    auto& primary = bank.front();
    const unsigned slot = which == "B" ? 1u : 0u;
    constexpr double utc_a = 1798568025.;
    constexpr double utc_b = 1798568175.;
    const auto requested = UtcTime(std::chrono::seconds(std::int64_t(slot ? utc_b : utc_a)));
    const auto opening = utc_data_start_at_or_after(requested, primary.profile);
    const double target = std::chrono::duration<double>(opening.time_since_epoch()).count();
    const double start = target - (slot ? 24. : lead);
    // Full capture starts at the first recorded sample, independent of
    // either planned opening. Only the receipt checker knows the schedule.
    const auto first = full ? 0LL : std::llround((start - clip.origin) * pcm_rate);
    const auto frames = full ? std::int64_t(clip.pcm.size()) : std::llround((slot ? 63. : lead + 128.) * pcm_rate);
    require(first >= 0 && first + frames <= std::int64_t(clip.pcm.size()),
            "recording does not cover requested replay interval");

    const double source = clip.origin + double(first) / pcm_rate;
    replay_epoch = source + shift;
    std::vector<std::complex<float>> signal(frames);
    for (std::size_t i = 0; i < signal.size(); ++i)
        signal[i] = {clip.pcm[first + i] / 32768.f, 0};
    analytic(signal);
    replay_pcm.resize(frames);
    std::size_t packet = 0;
    while (packet + 1 < clip.packets.size() && clip.packets[packet + 1].utc <= source) ++packet;

    const auto nominal = [&](double utc) { return interpolate(orbit, utc); };
    const auto if_plan = matrix_if_plan(*mode, 0, 0, false);
    const auto held_dial = [&](std::size_t frame) {
        const double utc = source + double(frame / 9600) * .2;
        return if_plan.tune(nominal(utc) + fm::sideband_center_hz, {}, {}, {}).radio_hz;
    };
    double held = held_dial(0);
    double phase = 0;
    for (std::size_t i = 0; i < signal.size(); ++i) {
        const double utc = source + double(i) / pcm_rate;
        while (packet + 1 < clip.packets.size() && clip.packets[packet + 1].utc <= utc) ++packet;
        if (i % 9600 == 0) held = held_dial(i);
        replay_pcm[i] = std::real(signal[i] * std::polar(1.f, float(phase)));
        phase = std::remainder(phase + 2 * pi * (12000. + clip.packets[packet].dial - held) / pcm_rate,
                               2 * pi);
    }

    std::vector<ReceiveAlternative> alternatives;
    for (std::size_t i = 1; i < bank.size(); ++i)
        alternatives.push_back({bank[i].profile, bank[i].search});
    unsigned data = 0, quiet = 0, complete = 0;
    std::uint64_t gaps = 0;
    double energy_peak = 0, energy_cutoff = 0;
    std::vector<std::uint16_t> payload;
    std::vector<std::uint64_t> ordinals;
    const auto key = Crypto::amateur();
    const auto expected = utc_transmit_word_address(primary.profile, opening, 0);
    std::cout << "SO-50 offline replay, lead=" << which << " input=" << frames / double(pcm_rate)
              << " s chunk=" << callback_frames << " UTC shift=" << shift
              << " alternatives=" << alternatives.size() << '\n';

    audio::ReceiveTuning tuning = [&](double utc) {
        const auto frame = std::llround((utc - replay_epoch) * pcm_rate);
        const double source_utc = utc - shift;
        const auto dial = if_plan.tune(nominal(source_utc) + fm::sideband_center_hz, {}, {}, {});
        const double slope = (nominal(source_utc + .05) - nominal(source_utc)) / .05;
        const auto held_frame = std::max<std::int64_t>(0, frame);
        return audio::TuningSegment{dial.model_hz - held_dial(held_frame), slope,
                                    utc + .05, 1, 0, true, if_plan.band};
    };
    matrix::listen(primary.profile, key, primary.search, "so50-offline", [&](SessionUpdate update) {
        gaps = std::max(gaps, std::uint64_t(update.processing.input_gaps));
        if (update.processing.energy_maximum && *update.processing.energy_maximum > energy_peak) {
            energy_peak = *update.processing.energy_maximum;
            energy_cutoff = update.processing.energy_maximum_cutoff.value_or(0);
        }
        for (const auto& receipt : update.receipts) {
            const char* name = receipt.decision == Decision::data ? "DATA" :
                               receipt.decision == Decision::quiet ? "quiet" :
                               receipt.decision == Decision::complete ? "complete" : "other";
            std::cout << name << " ordinal=" << receipt.ordinal << " score=" << receipt.score;
            if (receipt.decision == Decision::data) {
                require(receipt.payload.has_value() && !quiet, "invalid DATA receipt");
                ++data;
                payload.push_back(*receipt.payload);
                ordinals.push_back(receipt.ordinal);
                std::cout << " payload=" << *receipt.payload;
            }
            if (receipt.decision == Decision::quiet || receipt.decision == Decision::complete) {
                ++quiet;
                require(data == 1 && !complete &&
                        receipt.ordinal == utc_transmit_word_address(primary.profile, opening, quiet) &&
                        (receipt.decision == Decision::complete) == (quiet == satellite_quiet_slots),
                        "incorrect physical quiet interval or completion address");
            }
            if (receipt.decision == Decision::complete) {
                ++complete;
                if (payload.size() == 1 && payload[0] == 1004 && ordinals[0] == expected) {
                    const auto decoded = decode_message(MessageKind::text, payload);
                    require(decoded.text == Bytes{'a','b','3','p','i'}, "decoded text mismatch");
                }
            }
            std::cout << '\n';
        }
    }, {}, {}, {}, {}, true, tuning, audio::ChannelMode::left_mono, {}, alternatives);

    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - wall_start).count();
    std::cout << "summary: DATA=" << data << " quiet/completion receipts=" << quiet
              << " complete=" << complete << " peak=" << energy_peak << " cutoff=" << energy_cutoff
              << " duration=" << frames / double(pcm_rate) << " s gaps=" << gaps
              << " input=" << frames * sizeof(float) << " bytes elapsed=" << elapsed << " s\n";
    require(!gaps, "receiver input gap");
    if (which == "B" || shift != 0) {
        require(data == 0 && complete == 0, "negative control unexpectedly decoded");
    } else {
        require(data == 1 && payload == std::vector<std::uint16_t>{1004} &&
                ordinals == std::vector<std::uint64_t>{expected},
                "SO-50 DATA did not decode at expected slot");
        require(quiet == satellite_quiet_slots && complete == 1,
                "SO-50 completion did not follow five quiet slots");
    }
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 2;
}
