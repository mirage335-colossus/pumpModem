#pragma once

// Opt-in field regression through the native dated audio receiver. The RF
// source is the archived OpenWebRX PCM, including its original background.
// Only the receive dial is modeled here. DATA, its onset and the UTC address
// remain unknown to listen(). Expected values appear only after reception.
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

#ifndef AO73_20261231_ARCHIVE
#define AO73_20261231_ARCHIVE "_ref/satellites/AO-73/20261231-1107"
#endif

namespace {
namespace ao73_capture {
using Complex = std::complex<float>;
constexpr double epoch = 1798715515.;
constexpr double recorded_dial_hz = 145947000.;
constexpr double nominal_downlink_hz = 145958000.;
constexpr std::size_t sample_rate = 48000;
constexpr std::size_t seconds = 315;
constexpr double dial_interval = .5;

struct Recording {
    struct OrbitPoint { double utc, rate; };
    std::vector<std::int16_t> pcm;
    std::vector<OrbitPoint> orbit;
    std::size_t first;

    double rf(double utc) const {
        const auto next = std::upper_bound(orbit.begin(), orbit.end(), utc,
            [](double t, const OrbitPoint& p) { return t < p.utc; });
        if (next == orbit.begin() || next == orbit.end())
            throw std::runtime_error("AO-73 IF timestamp exceeds the frozen orbit");
        const auto& previous = *std::prev(next);
        const auto velocity = std::lerp(previous.rate, next->rate, utc - previous.utc);
        return nominal_downlink_hz * (1. - velocity / 299792.458);
    }
    double slope(double utc) const { return rf(utc + .5) - rf(utc - .5); }
};

inline Recording load() {
    namespace fs = std::filesystem;
    const fs::path root{AO73_20261231_ARCHIVE};
    const auto audio = root / "remote/AO73FW-01.s16";
    std::ifstream in(audio, std::ios::binary | std::ios::ate);
    if (!in || in.tellg() != std::streamoff(57737800))
        throw std::runtime_error("AO-73 IF requires the complete archived Fort Worth PCM: " + audio.string());
    Recording source;
    source.pcm.resize(28868900);
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(source.pcm.data()),
                 std::streamsize(source.pcm.size() * sizeof(source.pcm[0]))))
        throw std::runtime_error("AO-73 IF could not read the complete recording");
    std::ifstream packets(root / "remote/AO73FW-01.tsv");
    std::vector<double> origins;
    double arrival, dial;
    std::uint64_t cursor, previous = 0;
    while (packets >> arrival >> cursor >> dial) {
        if (cursor <= previous || cursor > 57737800 || dial != recorded_dial_hz)
            throw std::runtime_error("AO-73 IF packet clock or dial changed");
        origins.push_back(arrival * .001 - double(cursor / 2) / sample_rate);
        previous = cursor;
    }
    if (origins.size() != 9622 || previous != 57737800)
        throw std::runtime_error("AO-73 IF requires the full recording packet clock");
    std::ranges::sort(origins);
    // Frozen retrospective timing assumption from the field record. This
    // is a recording-chain latency estimate, independent of the host clock.
    const auto origin = origins[origins.size() / 100] - .100;
    source.first = std::size_t(std::llround((epoch - origin) * sample_rate));
    if (source.first != 5458004 || source.first + seconds * sample_rate + 65536 >= source.pcm.size())
        throw std::runtime_error("AO-73 IF recording origin or available audio changed");
    std::ifstream orbit(root / "pass/FW39444.orbit.tsv");
    std::string line;
    std::getline(orbit, line);
    double utc, az, el, distance, velocity, sunlight;
    while (orbit >> utc >> az >> el >> distance >> velocity >> sunlight) {
        if ((!source.orbit.empty() && utc != source.orbit.back().utc + 1.) || !std::isfinite(velocity))
            throw std::runtime_error("AO-73 IF orbit has a discontinuity");
        source.orbit.push_back({utc, velocity});
    }
    if (source.orbit.size() != 901 || source.orbit.front().utc != 1798715220.)
        throw std::runtime_error("AO-73 IF requires the frozen one-second Fort Worth orbit");
    return source;
}

struct Dial {
    const Recording* source;
    double placement;
    bool moving;

    double physical(double utc) const {
        // The fixed control centers the predicted nominal RF sweep within
        // the available IF. It has no measured signal offset or payload.
        // The +placement used by moving acquisition would leave the late
        // nominal return below the fixed receiver's lower IF edge.
        if (!moving) return std::round(.5 * (source->rf(epoch) + source->rf(epoch + seconds)));
        const auto step = std::floor(std::max(0., utc - epoch) / dial_interval);
        return std::round(source->rf(epoch + (step + .5) * dial_interval) + placement);
    }
    double boundary(double utc, double acknowledgement_delay) const {
        if (!moving) return utc + .1;
        const auto step = std::floor(std::max(0., utc - epoch - acknowledgement_delay) / dial_interval);
        return epoch + (step + 1.) * dial_interval + acknowledgement_delay;
    }
};

inline std::vector<float> render(const Recording& source, const Dial& dial) {
    // Translate the recorded positive USB band using the canonical FFT.
    // Filter it to the modeled receiver's 4.5--19.5 kHz IF BEFORE taking
    // the real part. Otherwise source frequencies shifted below zero fold
    // extra image noise onto the wanted band. Use every physical dial in
    // the block, independently of the acknowledged-dial timing.
    // Overlapping blocks discard 1,024 edge samples. A 250 Hz cosine edge
    // keeps filter support well inside that padding. No noise is added or
    // replaced in the retained band, and the sample timeline is unchanged.
    constexpr std::size_t n = 65536, pad = 1024, stride = n - 2 * pad;
    constexpr std::size_t count = seconds * sample_rate;
    constexpr double if_low_hz = 4500., if_high_hz = 19500., edge_hz = 250.;
    datapump::modem::detail::search_fft::FloatPlan plan(n);
    std::vector<Complex> fft(n);
    std::vector<float> result(count);
    double phase = 0.;
    for (std::size_t at = 0; at < count; at += stride) {
        for (std::size_t j = 0; j < n; ++j)
            fft[j] = float(source.pcm[source.first + at + j - pad]) / 32768.f;
        datapump::modem::detail::search_fft::fft(fft, false, plan);
        const auto first_utc = epoch + (double(at) - pad) / sample_rate;
        auto minimum_shift = recorded_dial_hz - dial.physical(first_utc) + 12000.;
        auto maximum_shift = minimum_shift;
        // Every .5 s physical step is covered by this .05 s grid, with
        // the block endpoint included. A common passband for this overlap
        // conservatively trims at most one block's ordinary Doppler motion.
        for (std::size_t j = 0; j <= n + sample_rate / 20; j += sample_rate / 20) {
            const auto utc = first_utc + double(std::min(j, n)) / sample_rate;
            const auto shift = recorded_dial_hz - dial.physical(utc) + 12000.;
            minimum_shift = std::min(minimum_shift, shift);
            maximum_shift = std::max(maximum_shift, shift);
        }
        const auto low = std::max(90., if_low_hz - minimum_shift);
        const auto high = std::min(23000., if_high_hz - maximum_shift);
        if (high - low <= 2 * edge_hz)
            throw std::runtime_error("AO-73 IF has no supported band in the recorded USB window");
        const auto shoulder = [](double distance) {
            return distance <= 0. ? 0. : distance >= edge_hz ? 1. :
                .5 - .5 * std::cos(std::numbers::pi * distance / edge_hz);
        };
        fft[0] = {};
        for (std::size_t j = 1; j < n / 2; ++j) {
            const auto hz = double(j) * sample_rate / n;
            fft[j] *= float(2. * shoulder(hz - low) * shoulder(high - hz));
        }
        std::fill(fft.begin() + n / 2, fft.end(), Complex{});
        datapump::modem::detail::search_fft::fft(fft, true, plan);
        const auto used = std::min(stride, count - at);
        for (std::size_t j = 0; j < used; ++j) {
            const auto utc = epoch + double(at + j) / sample_rate;
            const auto shift = recorded_dial_hz - dial.physical(utc) + 12000.;
            const auto z = fft[j + pad];
            const auto value = .5 * (z.real() * std::cos(phase) - z.imag() * std::sin(phase));
            if (!std::isfinite(value) || std::abs(value) > 1.)
                throw std::runtime_error("AO-73 IF translation clipped the preserved recording");
            // The IC-7100 fixture receives signed PCM16. Preserve that
            // conversion independently of the floating-point FFT backend.
            result[at + j] = float(std::lround(value * 32768.)) / 32768.f;
            phase = std::remainder(phase + 2 * std::numbers::pi * shift / sample_rate,
                                   2 * std::numbers::pi);
        }
    }
    return result;
}

inline datapump::matrix::LinkPlan public_plan() {
    using namespace datapump;
    const auto mode = std::ranges::find(satellite::catalog(), 39444, &satellite::Mode::norad);
    if (mode == satellite::catalog().end()) throw std::runtime_error("AO-73 field fixture lacks the public mode");
    gui::matrix_ui::SatelliteSettings settings;
    settings.fill_pass = true;
    const auto plans = gui::matrix_ui::pass_receive_plans(*mode, 435142000., settings);
    const auto choice = std::ranges::find_if(plans, [](const matrix::LinkPlan& p) {
        return std::abs(p.word_seconds - 286.72) < .001;
    });
    if (choice == plans.end()) throw std::runtime_error("AO-73 field fixture lacks the public long word");
    auto result = *choice;
    result.search.compute = matrix::Compute::cpu;
    result.search.workers = 2;
    result.search.workspace_bytes = 1100ULL * 1024 * 1024;
    result.search.keep_detector = false;
    result.search.quiet_slots = matrix::satellite_quiet_slots;
    result.search.track_helper = false;
    result.search.satellite_carrier_tracking = true;
    return result;
}

struct RestoreFixture {
    std::vector<float> previous_pcm = std::exchange(captured, {});
    std::optional<StreamingCaptureFixture> previous_stream = std::exchange(streaming_capture, {});
    std::vector<CaptureFixtureSegment> previous_segments = std::exchange(capture_segments, {});
    double previous_band = capture_passband;
    unsigned previous_rate = fixture_iq_rate;
    ~RestoreFixture() {
        captured = std::move(previous_pcm);
        streaming_capture = std::move(previous_stream);
        capture_segments = std::move(previous_segments);
        capture_passband = previous_band;
        fixture_iq_rate = previous_rate;
    }
};

inline void run(std::string_view selected) {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace std::chrono;
    struct Trial { std::string_view name; bool moving; double ack_delay, date_shift; };
    constexpr std::array trials{
        Trial{"fixed", false, 0., 0.},
        Trial{"stepped", true, 0., 0.},
        Trial{"late-ack", true, .015, 0.},
        Trial{"wrong-utc", true, 0., 31.}
    };
    if (selected != "all" && std::ranges::none_of(trials, [&](const Trial& t) { return t.name == selected; }))
        throw std::invalid_argument("AO-73 IF case must be all, fixed, stepped, late-ack or wrong-utc");
    const auto source = load();
    const auto mode = std::ranges::find(satellite::catalog(), 39444, &satellite::Mode::norad);
    if (mode == satellite::catalog().end()) throw std::runtime_error("AO-73 IF lacks the public satellite mode");
    const auto choice = public_plan();
    const auto& profile = choice.profile;
    const auto& search = choice.search;
    const auto placement = gui::matrix_ui::matrix_if_plan(*mode, 1000., 200., false);
    const auto lead_iq = detail::SatelliteIf::lookahead_samples() * profile.iq_rate() / sample_rate;
    RestoreFixture restore;
    capture_passband = 24000;
    fixture_iq_rate = profile.iq_rate();
    for (const auto& trial : trials) {
        if (selected != "all" && selected != trial.name) continue;
        const Dial dial{&source, placement.shift_hz + placement.dial_bias_hz(), trial.moving};
        auto pcm = render(source, dial);
        capture_segments = {{0, UtcTime{nanoseconds(std::llround((epoch + trial.date_shift) * 1e9))}}};
        streaming_capture = StreamingCaptureFixture{pcm.size(), [&](std::span<float> out, std::size_t first) {
            // The normal mocked source allows one second ahead of scored
            // IQ. The IF scout owns another 2.048 seconds of actual input.
            // Admit that bounded delay before the first filtered output.
            if (!first) processed_iq_samples.store(lead_iq);
            std::copy_n(pcm.begin() + first, out.size(), out.begin());
        }};
        std::vector<Receipt> data;
        unsigned quiet = 0, complete = 0;
        Processing last;
        std::optional<CarrierAcquisition> reported_carrier;
        const auto began = steady_clock::now();
        std::cout << "AO73_IF case=" << trial.name << " seconds=" << seconds
                  << " source=Fort-Worth-original-pcm rate=48000 word=" << choice.word_seconds
                  << " shift=" << placement.shift_hz << " prior=" << placement.band.prior
                  << " ack_delay=" << trial.ack_delay << " utc_shift=" << trial.date_shift
                  << " expected_input=none" << std::endl;
        const audio::ReceiveTuning tuning = [&](double dated) -> std::optional<audio::TuningSegment> {
            const auto utc = dated - trial.date_shift;
            const auto acknowledged = dial.physical(utc - trial.ack_delay);
            return audio::TuningSegment{source.rf(utc) + placement.shift_hz - acknowledged,
                source.slope(utc), dial.boundary(utc, trial.ack_delay) + trial.date_shift,
                1, 0, true, placement.band};
        };
        listen(profile, Crypto::amateur(), search, "satellite-if-fixture", [&](SessionUpdate update) {
            processed_iq_samples.store(update.processing.received + lead_iq);
            last = update.processing;
            if (last.input_gaps) throw std::runtime_error("AO-73 IF lost continuous recording samples");
            if (const auto& carrier = last.carrier_acquisition; carrier &&
                (!reported_carrier || carrier->supported != reported_carrier->supported ||
                 std::abs(carrier->offset_hz - reported_carrier->offset_hz) >= 100.)) {
                std::cout << "AO73_IF_CARRIER case=" << trial.name
                          << " received_seconds=" << double(last.received) / profile.iq_rate()
                          << " prior=" << carrier->prior_hz << " offset=" << carrier->offset_hz
                          << " total_correction=" << placement.shift_hz + carrier->offset_hz
                          << " supported=" << carrier->supported << std::endl;
                reported_carrier = carrier;
            }
            for (const auto& r : update.receipts) {
                if (r.decision == Decision::data) {
                    data.push_back(r);
                    std::cout << "AO73_IF_DATA case=" << trial.name << " word=" << r.payload.value_or(65535)
                              << " ordinal=" << r.ordinal << " score=" << r.score << " cutoff=" << r.cutoff
                              << " first=" << r.first_sample << " missing=" << r.missing_suffix_samples << std::endl;
                } else if (r.decision == Decision::quiet) ++quiet;
                else if (r.decision == Decision::complete) ++complete;
            }
        }, {}, {}, {}, {}, false, tuning, audio::ChannelMode::left_mono);
        streaming_capture.reset();
        std::cout << "AO73_IF_RESULT case=" << trial.name << " data=" << data.size()
                  << " quiet=" << quiet << " complete=" << complete << " received=" << last.received
                  << " scored=" << last.scored_through << " seconds_elapsed="
                  << duration<double>(steady_clock::now() - began).count();
        if (last.energy_maximum && last.energy_maximum_cutoff)
            std::cout << " best_score=" << *last.energy_maximum << " best_cutoff=" << *last.energy_maximum_cutoff;
        if (const auto& carrier = last.carrier_acquisition)
            std::cout << " carrier_offset=" << carrier->offset_hz << " carrier_supported=" << carrier->supported;
        if (const auto& terminal = last.interrupted_search)
            std::cout << " terminal_trials=" << terminal->candidates << " terminal_score=" << terminal->score
                      << " terminal_cutoff=" << terminal->cutoff << " terminal_admitted=" << terminal->admitted;
        std::cout << std::endl;
        if (quiet || complete) throw std::runtime_error("AO-73 IF inferred unobserved message completion");
        // These are assertions about the saved observation, never search
        // inputs. A wrong date must not admit either the true or a false word.
        if (trial.date_shift) {
            if (!data.empty()) throw std::runtime_error("AO-73 IF wrong-UTC control admitted DATA");
        } else if (data.size() != 1 || data.front().payload != 1004 || data.front().ordinal != 878279066 ||
                   data.front().missing_suffix_samples) {
            throw std::runtime_error("AO-73 IF did not recover the complete archived word and UTC address for " +
                                     std::string(trial.name));
        }
    }
}

inline void run_af_cut(const std::filesystem::path& path,bool automatic) {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace std::chrono;
    // The archived demodulator translates the independently truncated IQ
    // to 1,775 Hz PCM with libsamplerate. Keep that dependency outside the
    // normal test build and supply its hash-checked result explicitly.
    constexpr std::size_t frames = 290 * sample_rate;
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input || input.tellg() != std::streamoff(frames * 2))
        throw std::runtime_error("AO-73 AF cutoff requires exactly 290 seconds of reconstructed mono PCM16");
    std::vector<std::int16_t> raw(frames);
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(raw.data()), std::streamsize(frames * 2)))
        throw std::runtime_error("AO-73 AF cutoff could not read the reconstructed PCM");
    auto plan = public_plan();
    std::vector<ReceiveAlternative> alternatives;
    if (automatic) {
        const auto mode = std::ranges::find(satellite::catalog(),39444,&satellite::Mode::norad);
        gui::matrix_ui::SatelliteSettings settings;
        settings.fill_pass = true;
        auto plans = gui::matrix_ui::pass_receive_plans(*mode,435142000.,settings);
        if (plans.size()!=5 || plans.front().word_seconds!=plan.word_seconds)
            throw std::runtime_error("Check archived AO-73 Auto calendar coverage and priority");
        for (auto& p:plans) {
            p.search.compute=Compute::cpu;
            p.search.workers=4;
            p.search.workspace_bytes=3900ULL*1024*1024;
            p.search.quiet_slots=satellite_quiet_slots;
            p.search.track_helper=false;
            p.search.satellite_carrier_tracking=true;
            p.search.clock_sync.reset();
        }
        plan=std::move(plans.front());
        for (std::size_t i=1;i<plans.size();++i)
            alternatives.push_back({std::move(plans[i].profile),std::move(plans[i].search)});
    }
    RestoreFixture restore;
    fixture_iq_rate = plan.profile.iq_rate();
    capture_passband = 24000;
    capture_segments = {{0, UtcTime{std::chrono::seconds(std::llround(epoch))}}};
    streaming_capture = StreamingCaptureFixture{frames, [&](std::span<float> out, std::size_t first) {
        for (std::size_t j = 0; j < out.size(); ++j) out[j] = raw[first + j] / 32768.f;
    }};
    std::vector<Receipt> data;
    unsigned quiet = 0, complete = 0;
    Processing last;
    std::cout << "AO73_AF_CUT source=" << path << " frames=" << frames
              << " center=" << plan.profile.receive_audio_center_hz()
              << " calendars=" << 1+alternatives.size() << " expected_input=none" << std::endl;
    listen(plan.profile, Crypto::amateur(), plan.search, "sub9-buffered-fixture", [&](SessionUpdate update) {
        processed_iq_samples.store(update.processing.received);
        last = update.processing;
        if (last.input_gaps) throw std::runtime_error("AO-73 AF cutoff lost samples before EOF");
        for (const auto& r : update.receipts) {
            if (r.decision == Decision::data) {
                data.push_back(r);
                std::cout << "AO73_AF_DATA word=" << r.payload.value_or(65535) << " ordinal=" << r.ordinal
                          << " score=" << r.score << " cutoff=" << r.cutoff
                          << " missing=" << r.missing_suffix_samples << std::endl;
            } else if (r.decision == Decision::quiet) ++quiet;
            else if (r.decision == Decision::complete) ++complete;
        }
    },{},{},{},{},false,{},audio::ChannelMode::left_mono,{},alternatives);
    streaming_capture.reset();
    std::cout << "AO73_AF_RESULT data=" << data.size() << " quiet=" << quiet << " complete=" << complete
              << " received=" << last.received << " scored=" << last.scored_through;
    if (const auto& terminal = last.interrupted_search)
        std::cout << " terminal_trials=" << terminal->candidates << " terminal_score=" << terminal->score
                  << " terminal_cutoff=" << terminal->cutoff << " terminal_admitted=" << terminal->admitted;
    std::cout << std::endl;
    if (quiet || complete) throw std::runtime_error("AO-73 AF cutoff inferred unobserved message completion");
    if (data.size() != 1 || data.front().payload != 1004 || data.front().ordinal != 878279066 ||
        !data.front().missing_suffix_samples || !last.interrupted_search ||
        !last.interrupted_search->admitted || last.interrupted_search->calendar!=0 ||
        last.interrupted_search->score != data.front().score ||
        last.interrupted_search->missing_suffix_samples != data.front().missing_suffix_samples)
        throw std::runtime_error("AO-73 AF cutoff did not recover the partial word from the reconstructed recording");
}
} // namespace ao73_capture
} // namespace
