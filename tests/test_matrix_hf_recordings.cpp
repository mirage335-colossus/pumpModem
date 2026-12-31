// Optional offline receiver regression. See the Cedar Park HF archive's replay.md.
// The receiver sees recorded IQ and a public search profile, never a reference
// word, transmitted sequence, or measured start. Only the IF test injects DATA.
#include "datapump/crypto.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "datapump/matrix/receiver.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Allow a test host with only the versioned runtime libraries installed.
#if __has_include(<sndfile.h>)
#include <sndfile.h>
#else
extern "C" {
struct SNDFILE_tag;
using SNDFILE = SNDFILE_tag;
using sf_count_t = std::int64_t;
struct SF_INFO { sf_count_t frames; int samplerate, channels, format, sections, seekable; };
SNDFILE* sf_open(const char*, int, SF_INFO*);
int sf_close(SNDFILE*);
sf_count_t sf_seek(SNDFILE*, sf_count_t, int);
sf_count_t sf_read_double(SNDFILE*, double*, sf_count_t);
}
constexpr int SFM_READ = 0x10;
constexpr int SF_FORMAT_SUBMASK = 0x0000ffff;
constexpr int SF_FORMAT_PCM_16 = 0x0002;
#endif

#if __has_include(<fftw3.h>)
#include <fftw3.h>
#else
extern "C" {
using fftw_complex = double[2];
using fftw_plan = struct fftw_plan_s*;
fftw_plan fftw_plan_dft_r2c_1d(int, double*, fftw_complex*, unsigned);
fftw_plan fftw_plan_dft_1d(int, fftw_complex*, fftw_complex*, int, unsigned);
void fftw_execute(fftw_plan);
void fftw_destroy_plan(fftw_plan);
}
constexpr unsigned FFTW_ESTIMATE = 1u << 6;
constexpr int FFTW_BACKWARD = 1;
#endif

namespace {
using namespace datapump::matrix;
using IQ = std::vector<std::complex<double>>;
std::filesystem::path archive = HF_ARCHIVE;
constexpr int rate = 8000;

void transform(fftw_plan plan) {
    if (!plan) throw std::runtime_error("FFT planning failed");
    fftw_execute(plan);
    fftw_destroy_plan(plan);
}

// Reproduce the archived whole-slice conversion before casting to complex
// float. The remote receiver rate can differ from the FLAC header by a
// fraction of a Hz. The nearest spectral bin and edge taper both matter.
IQ translate(std::vector<double> audio, double hz, int center, int seconds) {
    const int n = int(audio.size()), m = rate * seconds;
    IQ spectrum(n / 2 + 1), iq(m);
    transform(fftw_plan_dft_r2c_1d(n, audio.data(), reinterpret_cast<fftw_complex*>(spectrum.data()),
                                   FFTW_ESTIMATE));
    for (int i = -1450 * seconds; i <= 1450 * seconds; ++i) {
        const double offset = double(i) / seconds;
        const int bin = int(std::nearbyint((center + offset) * n / hz));
        const double taper = std::clamp((1450 - std::abs(offset)) * .01, 0., 1.);
        iq[(i + m) % m] = spectrum.at(bin) * (2. / n * taper);
    }
    auto* bins = reinterpret_cast<fftw_complex*>(iq.data());
    transform(fftw_plan_dft_1d(m, bins, bins, FFTW_BACKWARD, FFTW_ESTIMATE));
    return iq;
}

IQ read(const std::string& file, int first, int count, double hz, int center, int seconds,
        int expected_frames = 0) {
    SF_INFO info{};
    std::unique_ptr<SNDFILE, decltype(&sf_close)> f(
        sf_open((archive / file).string().c_str(), SFM_READ, &info), sf_close);
    if (!f || info.channels != 1 || !(hz >= 8000 && hz <= 48000) ||
        info.samplerate != std::lround(hz) ||
        (expected_frames && (info.frames != expected_frames ||
                             (info.format & SF_FORMAT_SUBMASK) != SF_FORMAT_PCM_16)) ||
        seconds < 1 || seconds > (expected_frames ? 666 : 170) ||
        count < 1 || count > (expected_frames ? 8'000'000 : 4'000'000) ||
        first < 0 || info.frames - first < count || sf_seek(f.get(), first, SEEK_SET) != first)
        throw std::runtime_error("Missing or invalid HF recording " + file);
    std::vector<double> audio(count);
    if (sf_read_double(f.get(), audio.data(), count) != count)
        throw std::runtime_error("Short HF recording " + file);
    if (expected_frames) {
        unsigned zeros = 0;
        for (double sample : audio)
            if ((zeros = sample == 0. ? zeros + 1 : 0) > hz / 2)
                throw std::runtime_error("Digital silence in " + file);
    }
    return translate(std::move(audio), hz, center, seconds);
}

IQ traffic(int start, int seconds) {
    return read("if/110451.127-7075500.flac", start * 48000, seconds * 48000, 48000, 12050, seconds);
}

double rms(std::span<const std::complex<double>> x) {
    double power = 0;
    for (auto z : x) power += std::norm(z);
    if (!(power > 0)) throw std::runtime_error("Empty HF control");
    return std::sqrt(power / x.size());
}

Profile profile(char run) {
    return {.copies = run == 'B' || run >= 'E' ? 8u : 4u,
            .waveform = run == 'A' ? Waveform::mid_15_62 : Waveform::mid_15_31,
            .audio_carrier_hz = 1550., .coded_mfsk = true,
            .mfsk_looks = run == 'A' ? 4u : run == 'B' ? 2u : 10u,
            .fm_compact = run != 'A', .mfsk_blind_limit = 1};
}

enum class Expect { complete, absent, measure };
struct Trials {
    bool causal = false;
    unsigned runs = 0, delivered = 0, failed = 0;

    void check(const std::string& name, const Profile& p, const IQ& input, Expect expected,
               bool compare_sections = false, std::optional<Search> planned = {}) {
        const std::vector<Sample> samples(input.begin(), input.end());
        for (bool guard : {false, true}) {
            Search s = planned.value_or(Search{});
            s.compute = Compute::cpu;
            s.workers = 2;
            s.first_ordinal = 0;
            s.ordinal_count = 1;
            s.quiet_slots = 1;
            if (!planned) s.carrier_radius_hz = compare_sections ? 10.2f : 15.f;
            s.keep_detector = false;
            s.suppress_interference = compare_sections || guard;
            if (compare_sections) {
                // Cap phase integration below four looks for the control.
                // Both branches keep the same interference suppression.
                s.mfsk_section_doppler_hz = guard ? .1f : 10.f;
                if (s.mfsk_section_looks(p) != (guard ? 20u : 0u))
                    throw std::runtime_error("Expected a matched section comparison");
            }
            s.configured_start = false;
            s.acquisition_window_samples = 32000;
            Receiver rx(p, datapump::Crypto::amateur(), s);
            bool data = false, closed = false, invalid = false;
            std::uint64_t end = 0;
            std::cout << name << (compare_sections ? (guard ? " sections" : " control") :
                                                       (guard ? " guarded" : " raw"));
            for (std::size_t i = 0; i < samples.size(); i += 800) {
                auto input = std::span(samples).subspan(i, 800);
                for (const auto& r : causal ? rx.push(input) : rx.push_stream(input, i + 800 == samples.size())) {
                    if (r.decision == Decision::data) {
                        invalid |= data || closed || r.ordinal != 0 || r.payload != 1004;
                        data = true;
                        end = r.scored_through;
                        std::cout << " data " << r.score << '@' << end;
                    } else if (r.decision == Decision::complete) {
                        invalid |= !data || closed || r.scored_through <= end ||
                                   i + 800 < 2 * p.block_samples();
                        closed = true;
                        std::cout << " complete " << r.score << '@' << r.scored_through;
                    }
                }
            }
            // A lone DATA decision, a gap or EOF can never satisfy a trial.
            invalid |= data != closed || rx.processing().input_gaps != 0;
            invalid |= expected == Expect::absent && data;
            invalid |= expected == Expect::complete && guard && !closed;
            ++runs;
            delivered += closed && !invalid;
            failed += invalid;
            std::cout << (invalid ? " FAIL" : data ? "" : " no data") << '\n';
        }
    }

    void check(const std::string& name, char run, const IQ& input, Expect expected) {
        check(name, profile(run), input, expected);
    }
};

// Store only the identifiers and measured geometry. Never open a path
// supplied by the manifest or use an arbitrary recording to set the FFT size.
struct Recording { double hz; int frames; };
using Recordings = std::map<std::string, Recording>;

Recordings field_recordings() {
    std::ifstream file(archive / "recordings.tsv");
    std::string line;
    std::getline(file, line);
    Recordings result;
    while (std::getline(file, line)) {
        std::istringstream row(line);
        std::string path, mode, pcm;
        int dial;
        Recording r{};
        if (!(row >> path >> mode >> dial >> r.hz >> r.frames >> pcm))
            throw std::runtime_error("Bad HF manifest row");
        if (mode != "Kiwi-USB") continue;
        if (dial != 10'131'200 || pcm != "s16be" || !(r.hz >= 11997 && r.hz <= 12000) ||
            r.frames < 1 || r.frames > 9'000'000 || !result.emplace(path, r).second)
            throw std::runtime_error("Invalid HF recording " + path);
    }
    return result;
}

IQ field_slice(const Recordings& recordings, const std::string& name, double start, int seconds) {
    const auto path = "air/" + name + ".flac";
    const auto it = recordings.find(path);
    if (it == recordings.end() || !(start >= 0 && start <= 40))
        throw std::runtime_error("Missing recording or invalid start for " + path);
    const auto [hz, frames] = it->second;
    if (name.ends_with("-va") && seconds == 339 && (hz != 12000 || frames != 415 * 12000))
        throw std::runtime_error("Incomplete 30 m Virginia recording " + path);
    return read(path, int(std::lround(start * hz)), int(std::lround(seconds * hz)),
                hz, 1550, seconds, frames);
}

// The originally distributed evidence ZIP used signed big-endian PCM.
IQ raw_virginia(const std::string& run) {
    constexpr int hz = 12000, seconds = 339;
    const auto path = archive / run / "va.be";
    std::ifstream file(path, std::ios::binary);
    if (!file || std::filesystem::file_size(path) != 415 * hz * 2)
        throw std::runtime_error("Missing or incomplete 30 m capture " + path.string());
    std::vector<unsigned char> bytes(2 * hz * seconds);
    file.seekg(24 * hz * 2);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), bytes.size()))
        throw std::runtime_error("Short 30 m capture");
    std::vector<double> audio(hz * seconds);
    unsigned zeros = 0;
    for (std::size_t i = 0; i < audio.size(); ++i) {
        const int raw = bytes[2*i] * 256 + bytes[2*i+1];
        if ((zeros = raw ? 0 : zeros + 1) > hz / 2)
            throw std::runtime_error("Digital silence in 30 m capture");
        audio[i] = (raw >= 32768 ? raw - 65536 : raw) / 32768.;
    }
    return translate(std::move(audio), hz, 1550, seconds);
}

Profile field_profile(unsigned copies, unsigned looks) {
    return {.copies=copies, .waveform=Waveform::mid_15_31, .audio_carrier_hz=1550.,
            .coded_mfsk=true, .mfsk_looks=looks, .fm_compact=true, .mfsk_blind_limit=1};
}

Search planned_sections(const Profile& p, double slew) {
    // The dial sets the oscillator bounds. Never substitute this RF
    // address for the audio address that keyed the recorded transmission.
    auto hf = p;
    hf.rf_shift_hz = 10'131'200.;
    hf.absolute_carrier_hz = hf.rf_shift_hz + hf.transmit_audio_center_hz();
    LinkInputs link{.transmit_dbm=40., .path_loss_db=170.,
                    .shift_hz=hf.rf_shift_hz, .baseband_oscillator="crystal",
                    .shift_oscillator="ic-7100", .spread="hf-best"};
    link.carrier_slew_hz_per_second = slew;
    const auto planned = plan_search_for_profile(link, hf);
    if (planned.mfsk_section_looks(hf) != 20)
        throw std::runtime_error("The planned guarded 30 m section route is unavailable.");
    return planned;
}

// Use the same 339 s slice starting at +24 s on every recording.
void sections(Trials& trials, bool all, bool raw) {
    const auto files = raw ? Recordings{} : field_recordings();
    for (const std::string run : {"A", "B", "B2", "A2"}) {
        const auto p = run.front() == 'B' ? field_profile(2,80) : field_profile(8,20);
        for (const std::string site : {"ak", "ca", "rose", "va"}) {
            const bool virginia = site == "va";
            if ((!all && !virginia) || (run == "A" && virginia)) continue;
            const auto name = run + "-" + site;
            const auto iq = raw ? raw_virginia(run) : field_slice(files, name, 24., 339);
            const auto expected = virginia ? Expect::complete : Expect::measure;
            trials.check(name, p, iq, expected, true);
            for (double slew : {0., .05})
                trials.check(name + " slew " + std::to_string(slew), p, iq, expected, true,
                             planned_sections(p, slew));
        }
    }
}

// Recheck the zero-correction arm of the first seven transmissions.
// Start hints come from packet arrival times, before fitting any waveform.
void early(Trials& trials) {
    const auto files = field_recordings();
    std::ifstream arrivals(archive / "timing/arrivals.tsv");
    std::map<std::string, double> hints;
    std::string line;
    std::getline(arrivals, line);
    while (std::getline(arrivals, line)) {
        std::istringstream row(line);
        std::string run, site;
        double start;
        if (!(row >> run >> site >> start) || !hints.emplace(run + "-" + site, start).second)
            throw std::runtime_error("Invalid 30 m receive timing");
    }
    Search search;
    search.carrier_radius_hz = .49f;
    search.spread = false;
    search.mfsk_coherent_symbol = true;
    search.mfsk_section_doppler_hz = 10.f; // Reproduce the original full-tone detector.
    const auto replay = [&](std::string run, unsigned copies, unsigned looks, int seconds,
                            std::initializer_list<const char*> sites) {
        for (const auto site : sites) {
            const auto name = run + "-" + site;
            const auto iq = field_slice(files, name, hints.at(name) - 1.7, seconds);
            const bool required = name == "third-or2" || name == "fourth-kk" || name == "live-or2";
            trials.check(name, field_profile(copies, looks), iq,
                         required ? Expect::complete : Expect::measure, false, search);
        }
    };
    replay("first", 8, 2, 39, {"oh", "va"});
    replay("second", 4, 10, 88, {"ak", "pa2", "or2"});
    replay("third", 8, 10, 172, {"ak", "kk", "or2"});
    replay("fourth", 8, 20, 338, {"ak", "kk", "or2", "pa2"});
    replay("live", 8, 20, 338, {"ak", "kk", "or2", "pa2"});
    replay("deeper", 16, 20, 666, {"kk", "or2"});
    replay("intermediate", 16, 20, 666, {"kk", "or2"});
}

void injection(Trials& trials) {
    // The archived float word is used only to construct post-capture mixtures.
    std::ifstream file(archive / "tx/injection-A.f32le", std::ios::binary);
    std::vector<double> padded(9 * 48000);
    for (int i = 0; i < 393216; ++i) {
        unsigned char b[4];
        if (!file.read(reinterpret_cast<char*>(b), 4)) throw std::runtime_error("Missing IF reference");
        padded[i] = std::bit_cast<float>(b[0] | b[1] << 8 | b[2] << 16 | std::uint32_t(b[3]) << 24);
    }
    if (file.peek() != EOF) throw std::runtime_error("Oversized IF reference");
    auto word = translate(std::move(padded), 48000, 1550, 9);
    word.resize(65536);
    for (int start : {0, 19}) {
        const std::string label = "IF" + std::to_string(start) + " ";
        const auto noise = traffic(start, 22);
        trials.check(label + "only", 'A', noise, Expect::absent);
        const double scale = rms(std::span(noise).subspan(rate, word.size())) / rms(word);
        for (int db = 6; db >= -36; db -= 3) {
            auto mix = noise;
            const double gain = std::pow(10., db / 20.) * scale;
            for (std::size_t i = 0; i < word.size(); ++i) mix[rate + i] += gain * word[i];
            trials.check(label + std::to_string(db), 'A', mix,
                         db >= (start ? -27 : -24) ? Expect::complete : Expect::measure);
        }
    }
}

void margin(Trials& trials, const IQ& signal, const std::map<std::string, double>& rates) {
    const double level = rms(signal);
    for (int start : {0, 73, 114}) {
        const std::string file = start ? "air/C-MD.flac" : "air/B-MD.flac";
        const double hz = rates.at(file);
        const auto noise = read(file, std::lround(start * hz), std::lround(39 * hz), hz, 1550, 39);
        const double scale = level / rms(noise);
        const auto label = "noise " + std::to_string(start) + " ";
        trials.check(label + "only", 'B', noise, Expect::absent);
        for (double db : {.5, 1., 1.5}) {
            const double a = std::pow(10., -db / 20.), b = std::sqrt(1 - a * a) * scale;
            auto mix = signal;
            for (std::size_t i = 0; i < mix.size(); ++i) mix[i] = a * signal[i] + b * noise[i];
            trials.check(label + std::to_string(db), 'B', mix, Expect::complete);
        }
    }
    const auto background = traffic(0, 42);
    for (int start : {0, 1, 2, 3}) {
        const auto label = "traffic " + std::to_string(start) + " ";
        const auto noise = std::span(background).subspan(start * rate, signal.size());
        const double scale = rms(noise);
        IQ mix(signal.size());
        for (std::size_t i = 0; i < mix.size(); ++i) mix[i] = .02 * noise[i] / scale;
        trials.check(label + "only", 'B', mix, Expect::absent);
        for (int db : {-18, -15, -12}) {
            const double b = std::pow(10., db / 20.) / scale;
            for (std::size_t i = 0; i < mix.size(); ++i) mix[i] = .02 * (signal[i] / level + b * noise[i]);
            trials.check(label + std::to_string(db), 'B', mix, Expect::complete);
        }
    }
}

void air(Trials& trials, bool all_air, bool check_margin) {
    std::ifstream recordings(archive / "recordings.tsv"), windows(archive / "timing/windows.tsv");
    std::string line, name, mode;
    std::map<std::string, double> rates;
    std::getline(recordings, line);
    while (std::getline(recordings, line)) {
        std::istringstream row(line);
        double dial, hz;
        if (row >> name >> mode >> dial >> hz) rates.emplace(name, hz);
    }
    std::getline(windows, line);
    int count = 0;
    IQ b;
    bool saw_c = false;
    while (std::getline(windows, line)) {
        std::istringstream row(line);
        double delay;
        int start, n, seconds;
        if (!(row >> name >> delay >> start >> n >> seconds)) throw std::runtime_error("Bad HF window");
        if (!all_air && name != "B-MD") continue;
        const auto path = "air/" + name + ".flac";
        auto x = read(path, start, n, rates.at(path), 1550, seconds);
        const bool required = name == "B-MD" || name == "C-MD";
        trials.check(name, name.front(), x, required ? Expect::complete : Expect::measure);
        if (name == "B-MD") b = std::move(x);
        if (name == "C-MD") saw_c = true;
        ++count;
    }
    if (b.size() != 39 * rate || (all_air && !saw_c) || count != (all_air ? 25 : 1))
        throw std::runtime_error("Incomplete capture manifest");
    if (check_margin) margin(trials, b, rates);
}
} // namespace

int main(int argc, char** argv) try {
    int arg = 1;
    bool archive_override = false;
    if (argc >= 3 && std::string_view(argv[1]) == "--archive") {
        archive = argv[2];
        archive_override = true;
        arg = 3;
    }
    Trials trials;
    if (arg < argc && std::string_view(argv[arg]) == "--causal") {
        trials.causal = true;
        ++arg;
    }
    const std::string_view mode = arg == argc ? "--all" : argv[arg];
    if (argc > arg + 1 || (mode != "--all" && mode != "--air" && mode != "--margin" &&
                          mode != "--if" && mode != "--early" && mode != "--sections" && mode != "--sections-all"))
        throw std::runtime_error("Usage: test_matrix_hf_recordings [--archive PATH] [--causal] [--all|--air|--margin|--if|--early|--sections|--sections-all]");
    if (mode == "--if" || mode == "--all") injection(trials);
    if (mode == "--sections" || mode == "--sections-all" || mode == "--early") {
        if (!archive_override) archive = HF_SECTION_ARCHIVE;
        if (mode == "--early") early(trials);
        else sections(trials, mode == "--sections-all",
                      archive_override && mode == "--sections" &&
                      !std::filesystem::exists(archive / "recordings.tsv"));
    } else if (mode != "--if") air(trials, mode != "--margin", mode != "--air");
    std::cout << trials.runs << " trials, " << trials.delivered << " delivered, " << trials.failed << " failed\n";
    return trials.failed ? 1 : 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
