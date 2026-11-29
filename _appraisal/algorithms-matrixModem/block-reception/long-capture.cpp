#include "long-capture.hpp"
#include "long-receiver.hpp"
#include "../calc/mm_common.hpp"

#include "datapump/resampler.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace matrix_detector_mockup {
namespace {

using Sample = std::complex<float>;
using Resampler = datapump::audio::Resampler;
struct CloseFile {
    void operator()(std::FILE* file) const { std::fclose(file); }
};
using File = std::unique_ptr<std::FILE, CloseFile>;
constexpr std::size_t capture_chunk = 2048;
constexpr std::size_t clock_preroll = 64;
constexpr std::uint32_t affine_rate = 3200;

constexpr char usage[] =
    "Usage: matrix-detector-mockup --receive-long-fsk CAPTURE --first-ordinal N --blocks N --cutoff SCORE\n"
    "CAPTURE is little-endian float32 I,Q pairs. Use - to read stdin.\n"
    "Supply complex baseband at 512 samples per tone and start 64 real samples before the first block.\n"
    "Supply real right guard samples after the final block. EOF leaves unfinished words pending.\n"
    "The cutoff applies to the full configured word and selected aperture search.\n"
    "Options:\n"
    "  --key N                 Schedule key, decimal or 0x hex\n"
    "  --dwell-ms N            Tone duration in milliseconds (160)\n"
    "  --doppler-hz N          Full Gaussian width (0.5)\n"
    "  --delay-ms N            Differential path delay (1)\n"
    "  --lags N                Covariance lag support, zero selects from spread (0)\n"
    "  --positions N           Centered tone grid, 32, 64, 128, 256 or 352 (352)\n"
    "  --evidence MODE         energy, covariance, coherent or segmented-coherent (covariance)\n"
    "  --coherent-blocks N     Coherent segment length in physical blocks (1), for segmented-coherent\n"
    "  --partial-cutoff SCORE  Separately calibrated positive decision with missing blocks\n"
    "  --normalization MODE    row-reference, robust-reference or legacy (row-reference)\n"
    "                          Row-reference assumes white noise. Robust-reference estimates a colored\n"
    "                          floor before recentering and requires matched cutoff calibration.\n"
    "  --apertures N           Center aperture only (1) or search 3 apertures (3)\n"
    "  --clock-ppm N           Supplied constant capture-clock correction, from -1000 through +1000\n"
    "                          Positive uses more raw samples per corrected sample.\n"
    "  --clock-phase N         Fractional raw sample coordinate for preroll start, [0,1) (0)\n"
    "  --frequency-offset-hz HZ  Supplied constant carrier offset (0). Positive mixes downward after\n"
    "                            clock correction.\n"
    "Clock correction requires 64 additional corrected preroll samples before the normal left guard.\n"
    "Supply at least 49 raw samples of real filter lookahead after the source coordinate of the final\n"
    "right guard sample. Nonfinite IQ stops clock conversion.\n"
    "Receipts report present, absent and unavailable opportunities. Exit status reports input processing.\n";

struct CaptureConfig {
    std::string_view path;
    LongReceiverConfig receiver;
    std::optional<double> clock_ppm;
    double clock_phase{};
    double frequency_offset_hz{};
};

template<class T>
T number(std::string_view value, std::string_view option, int base = 10) {
    const auto invalid = [&] { throw std::invalid_argument("Invalid value for " + std::string(option)); };
    if (value.starts_with('+')) {
        value.remove_prefix(1);
        if (value.starts_with('-')) invalid();
    }
    if (value.empty()) invalid();
    T result{};
    const auto parsed = [&] {
        if constexpr (std::is_floating_point_v<T>)
            return std::from_chars(value.data(), value.data() + value.size(), result);
        else
            return std::from_chars(value.data(), value.data() + value.size(), result, base);
    }();
    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) invalid();
    if constexpr (std::is_floating_point_v<T>) {
        if (!std::isfinite(result)) invalid();
    }
    return result;
}

CaptureConfig parse_capture(std::span<const std::string_view> args) {
    if (args.empty() || args.front().empty() || args.front().starts_with("--"))
        throw std::invalid_argument("Supply a capture path or - as the first argument.");
    if ((args.size() - 1) % 2 != 0)
        throw std::invalid_argument("Every receiver option requires a value.");

    CaptureConfig config;
    config.path = args.front();
    bool ordinal{}, blocks{}, cutoff{}, phase{}, segment_blocks{};
    for (std::size_t i = 1; i < args.size(); i += 2) {
        const auto option = args[i];
        const auto value = args[i + 1];
        if (option == "--first-ordinal") {
            config.receiver.first_ordinal = number<std::uint64_t>(value, option);
            ordinal = true;
        } else if (option == "--blocks") {
            config.receiver.blocks_per_word = number<std::uint64_t>(value, option);
            blocks = true;
        } else if (option == "--cutoff") {
            config.receiver.cutoff = number<double>(value, option);
            cutoff = true;
        } else if (option == "--partial-cutoff") {
            config.receiver.partial_cutoff = number<double>(value, option);
        } else if (option == "--key") {
            const bool hex = value.starts_with("0x") || value.starts_with("0X");
            config.receiver.key = number<std::uint64_t>(hex ? value.substr(2) : value, option, hex ? 16 : 10);
        } else if (option == "--dwell-ms") {
            config.receiver.tone_seconds = number<double>(value, option) * .001;
        } else if (option == "--doppler-hz") {
            config.receiver.doppler_width_hz = number<double>(value, option);
        } else if (option == "--delay-ms") {
            config.receiver.excess_delay_seconds = number<double>(value, option) * .001;
        } else if (option == "--lags") {
            config.receiver.covariance_lags = number<std::size_t>(value, option);
        } else if (option == "--positions") {
            config.receiver.tone_positions = number<std::size_t>(value, option);
        } else if (option == "--evidence") {
            if (value == "energy") config.receiver.evidence = LongEvidence::Energy;
            else if (value == "covariance") config.receiver.evidence = LongEvidence::Covariance;
            else if (value == "coherent") config.receiver.evidence = LongEvidence::Coherent;
            else if (value == "segmented-coherent") config.receiver.evidence = LongEvidence::SegmentedCoherent;
            else throw std::invalid_argument("Select energy, covariance, coherent or segmented-coherent evidence.");
        } else if (option == "--coherent-blocks") {
            config.receiver.coherent_segment_blocks = number<std::uint64_t>(value, option);
            if (!config.receiver.coherent_segment_blocks)
                throw std::invalid_argument("Coherent segments require at least one physical block.");
            segment_blocks = true;
        } else if (option == "--normalization") {
            if (value != "row-reference" && value != "robust-reference" && value != "legacy")
                throw std::invalid_argument("Select row-reference, robust-reference or legacy normalization.");
            config.receiver.row_reference = value != "legacy";
            config.receiver.whiten_reference = value == "robust-reference";
        } else if (option == "--apertures") {
            if (value != "1" && value != "3") throw std::invalid_argument("Select 1 or 3 apertures.");
            config.receiver.search_apertures = value == "3";
        } else if (option == "--clock-ppm") {
            config.clock_ppm = number<double>(value, option);
            if (std::abs(*config.clock_ppm * 1e-6) > Resampler::maximum_rate_correction)
                throw std::invalid_argument("Clock correction must be within +/-1000 ppm.");
        } else if (option == "--clock-phase") {
            config.clock_phase = number<double>(value, option);
            if (config.clock_phase < 0. || config.clock_phase >= 1.)
                throw std::invalid_argument("Clock phase must lie in [0,1).");
            phase = true;
        } else if (option == "--frequency-offset-hz") {
            config.frequency_offset_hz = number<double>(value, option);
        } else {
            throw std::invalid_argument("Unknown receiver option " + std::string(option));
        }
    }
    if (!ordinal || !blocks || !cutoff)
        throw std::invalid_argument("Supply --first-ordinal, --blocks and --cutoff.");
    if (phase && !config.clock_ppm)
        throw std::invalid_argument("--clock-phase requires --clock-ppm.");
    if (segment_blocks && config.receiver.evidence != LongEvidence::SegmentedCoherent)
        throw std::invalid_argument("--coherent-blocks requires --evidence segmented-coherent.");
    return config;
}

// Equal nominal rates use only the dimensionless supplied clock correction.
// Discarding these corrected preroll frames avoids the FIR's left zero extension.
class ClockAlignedLongInput {
public:
    ClockAlignedLongInput(double ppm, double phase, std::size_t preroll = clock_preroll)
        : remaining_preroll_(preroll) {
        real_.initialize_timing(phase, ppm * 1e-6);
        imag_.initialize_timing(phase, ppm * 1e-6);
    }

    template<class Consume>
    void push(std::span<const Sample> samples, const Consume& consume) {
        if (samples.size() > capture_chunk)
            throw std::logic_error("Clock input exceeds the fixed capture buffer.");
        for (std::size_t i = 0; i < samples.size(); ++i) {
            if (!std::isfinite(samples[i].real()) || !std::isfinite(samples[i].imag()))
                throw std::runtime_error("Clock conversion requires finite complex input.");
            input_real_[i] = samples[i].real();
            input_imag_[i] = samples[i].imag();
        }
        std::size_t consumed = 0;
        for (;;) {
            // Keep end=false even while draining. Only the real filter support
            // may supply corrected IQ to the receiver's last scored aperture.
            const auto count = samples.size() - consumed;
            const auto r = real_.process(std::span(input_real_).subspan(consumed, count), output_real_);
            const auto q = imag_.process(std::span(input_imag_).subspan(consumed, count), output_imag_);
            if (r.consumed != q.consumed || r.produced != q.produced)
                throw std::logic_error("Clock conversion lost I/Q alignment.");
            if (!r.consumed && !r.produced) {
                if (consumed != samples.size())
                    throw std::logic_error("Clock conversion stopped before consuming its input.");
                break;
            }
            consumed += r.consumed;
            const auto skip = std::min(remaining_preroll_, r.produced);
            remaining_preroll_ -= skip;
            for (std::size_t i = skip; i < r.produced; ++i)
                aligned_[i - skip] = {output_real_[i], output_imag_[i]};
            if (r.produced > skip) consume(std::span(aligned_).first(r.produced - skip));
        }
    }

private:
    Resampler real_{affine_rate, affine_rate, true}, imag_{affine_rate, affine_rate, true};
    std::array<float, capture_chunk> input_real_{}, input_imag_{}, output_real_{}, output_imag_{};
    std::array<Sample, capture_chunk> aligned_{};
    std::size_t remaining_preroll_;
};

class CarrierCorrection {
public:
    CarrierCorrection(double offset_hz, double tone_seconds) {
        constexpr long double samples_per_tone = long_block_samples / long_tones;
        const long double cycles = -static_cast<long double>(offset_hz) * (tone_seconds / samples_per_tone);
        if (!std::isfinite(cycles))
            throw std::invalid_argument("Frequency offset and dwell exceed the representable phase step.");
        const auto increment = std::remainder(cycles, 1.L);
        step_ = phasor(increment);
        anchor_step_ = std::remainder(increment * anchor_period, 1.L);
    }

    void apply(std::span<Sample> samples) {
        for (auto& sample : samples) {
            // A bad sample still occupies its original time in the capture.
            if (std::isfinite(sample.real()) && std::isfinite(sample.imag()))
                sample = static_cast<Sample>(std::complex<double>(sample) * rotation_);
            rotation_ *= step_;
            if (--remaining_ == 0) {
                // Keep the re-anchor angle bounded over long captures and
                // independent of where capture reads end.
                anchor_phase_ = std::remainder(anchor_phase_ + anchor_step_, 1.L);
                rotation_ = phasor(anchor_phase_);
                remaining_ = anchor_period;
            }
        }
    }

private:
    static constexpr std::size_t anchor_period = 4096;

    static std::complex<double> phasor(long double cycles) {
        return std::polar(1., static_cast<double>(2.L * std::numbers::pi_v<long double> * cycles));
    }

    std::complex<double> step_{}, rotation_{1., 0.};
    long double anchor_step_{}, anchor_phase_{};
    std::size_t remaining_{anchor_period};
};

template<class Consume>
void stream_capture(std::FILE* file, const Consume& consume) {
    static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
    static_assert(sizeof(Sample) == 2 * sizeof(float));
    static_assert(std::endian::native == std::endian::little || std::endian::native == std::endian::big);
    std::array<Sample, capture_chunk> samples;
    auto bytes = std::as_writable_bytes(std::span(samples));
    std::size_t tail = 0;
    for (;;) {
        const auto count = std::fread(bytes.data() + tail, 1, bytes.size() - tail, file);
        const auto total = tail + count;
        const auto whole = total - total % sizeof(Sample);
        if constexpr (std::endian::native == std::endian::big) {
            for (std::size_t i = 0; i < whole; i += sizeof(float))
                std::reverse(bytes.begin() + i, bytes.begin() + i + sizeof(float));
        }
        if (whole) consume(std::span(samples).first(whole / sizeof(Sample)));
        tail = total - whole;
        if (std::ferror(file)) throw std::runtime_error("Reading the IQ capture failed.");
        if (std::feof(file)) {
            if (tail) throw std::runtime_error("Capture ended partway through a complex float32 sample.");
            return;
        }
        if (!count) throw std::runtime_error("Reading the IQ capture made no progress.");
        if (tail) std::memmove(bytes.data(), bytes.data() + whole, tail);
    }
}

template<class OnReceipt>
void feed(LongReceiver& receiver, std::span<const Sample> samples, const OnReceipt& receive) {
    while (!samples.empty()) {
        const auto progress = receiver.push(samples);
        if (progress.receipt) receive(*progress.receipt);
        if (progress.consumed == 0 || progress.consumed > samples.size())
            throw std::logic_error("Long receiver made no input progress.");
        samples = samples.subspan(progress.consumed);
    }
}

const char* outcome(LongOutcome state) {
    switch (state) {
    case LongOutcome::Present: return "present";
    case LongOutcome::Absent: return "absent";
    case LongOutcome::Unavailable: return "unavailable";
    }
    return "unavailable";
}

void report_receipt(const LongReceipt& receipt) {
    if (std::printf("%" PRIu64 "\t%" PRIu64 "\t%" PRIu64 "\t%s\t%d\t%.17g\t%d\t%d\t%" PRIu64 "\t%" PRIu64 "\n",
                    receipt.first_ordinal, receipt.blocks, receipt.observed_blocks, outcome(receipt.outcome),
                    receipt.candidate_word, receipt.score, receipt.aperture_samples,
                    int(receipt.completed), receipt.completions, receipt.erasures) < 0 ||
        std::fflush(stdout) != 0)
        throw std::runtime_error("Writing the long receiver receipt failed.");
}

void require(bool condition, const char* reason) {
    if (!condition) throw std::runtime_error(reason);
}

template<class Consume>
void chunks(std::span<Sample> samples, const Consume& consume) {
    constexpr std::size_t stride = capture_chunk - 13;
    while (!samples.empty()) {
        const auto count = std::min(stride, samples.size());
        consume(samples.first(count));
        samples = samples.subspan(count);
    }
}

void check_parser_and_file() {
    constexpr std::array<std::string_view, 29> arguments{
        "-", "--first-ordinal", "4294967309", "--blocks", "8438", "--cutoff", "6.4", "--key", "0x17",
        "--dwell-ms", "40", "--doppler-hz", "2.25", "--delay-ms", "0.5", "--lags", "3",
        "--positions", "128", "--normalization", "legacy", "--apertures", "1",
        "--evidence", "energy", "--clock-ppm", "-800", "--frequency-offset-hz", "+23.4375"};
    const auto config = parse_capture(arguments);
    require(config.receiver.first_ordinal == 4294967309ULL && config.receiver.blocks_per_word == 8438 &&
            config.receiver.cutoff == 6.4 && config.receiver.key == 0x17 && config.receiver.tone_seconds == .04 &&
            config.receiver.doppler_width_hz == 2.25 && config.receiver.excess_delay_seconds == .0005 &&
            config.receiver.covariance_lags == 3 && config.receiver.tone_positions == 128 &&
            !config.receiver.row_reference && !config.receiver.whiten_reference && !config.receiver.search_apertures &&
            config.receiver.evidence == LongEvidence::Energy && config.clock_ppm == -800. &&
            config.frequency_offset_hz == 23.4375,
            "Long capture parser changed the declared profile.");
    auto robust = arguments;
    robust[20] = "robust-reference";
    const auto normalization = parse_capture(robust).receiver;
    require(normalization.row_reference && normalization.whiten_reference,
            "Long capture parser did not enable robust same-row reference normalization.");
    constexpr std::array<std::string_view, 11> segments{
        "-", "--first-ordinal", "0", "--blocks", "91", "--evidence", "segmented-coherent",
        "--cutoff", "6.4", "--coherent-blocks", "7"};
    const auto segmented = parse_capture(segments).receiver;
    require(segmented.evidence == LongEvidence::SegmentedCoherent && segmented.coherent_segment_blocks == 7,
            "Long capture parser changed the coherent segment configuration.");
    auto mixed_modes = segments;
    mixed_modes[6] = "coherent";
    try {
        parse_capture(mixed_modes);
        throw std::runtime_error("Long capture parser accepted segment length in whole-word coherent mode.");
    } catch (const std::invalid_argument&) {
    }
    auto bad = arguments;
    bad[6] = "nan";
    try {
        parse_capture(bad);
        throw std::runtime_error("Long capture parser accepted a nonfinite cutoff.");
    } catch (const std::invalid_argument&) {
    }

    File wire(std::tmpfile());
    require(bool(wire), "Cannot open the temporary long capture test stream.");
    constexpr std::array<unsigned char, 12> data{0, 0, 128, 63, 0, 0, 0, 192, 0, 0, 64, 64};
    require(std::fwrite(data.data(), 1, data.size(), wire.get()) == data.size(),
            "Cannot write the temporary long capture test stream.");
    std::rewind(wire.get());
    bool truncated = false;
    std::size_t frames = 0;
    try {
        stream_capture(wire.get(), [&](std::span<const Sample> samples) {
            require(samples.size() == 1 && samples.front() == Sample{1.f, -2.f},
                    "Long capture changed little-endian IQ.");
            frames += samples.size();
        });
    } catch (const std::runtime_error& error) {
        truncated = std::string_view(error.what()) == "Capture ended partway through a complex float32 sample.";
    }
    require(truncated && frames == 1, "Long capture failed its partial-sample EOF check.");
}

void check_clock_tone(double ppm) {
    constexpr double phase = .375;
    constexpr double angular = .29 * 2 * std::numbers::pi;
    const double raw_per_output = 1. + ppm * 1e-6;
    std::vector<Sample> raw(3 * long_block_samples + 2 * long_guard_samples);
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const double corrected = (static_cast<double>(i) - phase) / raw_per_output - clock_preroll;
        raw[i] = static_cast<Sample>(std::polar(1., angular * corrected));
    }
    ClockAlignedLongInput converter(ppm, phase);
    std::size_t produced = 0;
    float maximum = 0.f;
    const auto consume = [&](std::span<const Sample> aligned) {
        for (const auto sample : aligned) {
            const auto expected = static_cast<Sample>(std::polar(1., angular * produced++));
            maximum = std::max(maximum, std::abs(sample - expected));
        }
    };
    chunks(raw, [&](std::span<const Sample> chunk) { converter.push(chunk, consume); });
    const auto before = produced;
    converter.push({}, consume);
    require(produced == before && produced > 3 * long_block_samples - 256 &&
            std::abs(ppm * 1e-6) * produced > long_guard_samples && maximum < .001f,
            "Trusted clock correction lost alignment or supplied synthetic EOF samples.");
}

void check_clock_reception() {
    constexpr double ppm = 800.;
    constexpr std::uint64_t first = 4294967401ULL;
    constexpr std::size_t data_slot = 3;
    constexpr int word = 173;
    constexpr std::size_t slots = data_slot + 3;
    std::vector<Sample> nominal(clock_preroll + 2 * long_guard_samples + slots * long_block_samples + 128);
    mm::Rng rng(7491);
    for (auto& sample : nominal) {
        const double radius = std::sqrt(rng.exp1());
        sample = static_cast<Sample>(std::polar(radius, 2 * std::numbers::pi * rng.uniform()));
    }
    std::vector<Sample> signal(long_block_samples);
    render_long_fsk_block(first + data_slot, long_default_key, word, signal);
    for (std::size_t i = 0; i < signal.size(); ++i)
        nominal[clock_preroll + long_guard_samples + data_slot * long_block_samples + i] += .1f * signal[i];

    LongReceiverConfig config{.first_ordinal = first, .cutoff = 22.,
                              .evidence = LongEvidence::Coherent, .search_apertures = false};
    LongReceiver receiver(config);
    LongReceiver truncated(config);
    const double inverse_ppm = (1. / (1. + ppm * 1e-6) - 1.) * 1e6;
    ClockAlignedLongInput distort(inverse_ppm, 0., 0);
    ClockAlignedLongInput restore(ppm, 0.);
    std::size_t receipts = 0;
    std::size_t truncated_receipts = 0;
    std::size_t before_final_guard = long_guard_samples + slots * long_block_samples;
    chunks(nominal, [&](std::span<const Sample> data) {
        distort.push(data, [&](std::span<const Sample> raw) {
            restore.push(raw, [&](std::span<const Sample> aligned) {
                feed(receiver, aligned, [&](const LongReceipt& receipt) {
                    require(receipt.first_ordinal == first + receipts &&
                            receipt.outcome == (receipts == data_slot ? LongOutcome::Present : LongOutcome::Absent) &&
                            (receipts != data_slot || receipt.candidate_word == word) &&
                            receipt.completed == (receipts + 1 == slots),
                            "Trusted clock correction changed a DATA or quiet receipt.");
                    ++receipts;
                });
                const auto available = std::min(before_final_guard, aligned.size());
                before_final_guard -= available;
                feed(truncated, aligned.first(available), [&](const LongReceipt& receipt) {
                    require(!receipt.completed, "An unfinished guard closed the truncated capture.");
                    ++truncated_receipts;
                });
            });
        });
    });
    require(receipts == slots && truncated_receipts == slots - 1 && !before_final_guard &&
            ppm * 1e-6 * data_slot * long_block_samples > long_guard_samples,
            "Long capture did not complete its beyond-guard clock test.");
}

void check_carrier_reception() {
    constexpr std::uint64_t first = 4294967901ULL;
    constexpr int word = 405;
    constexpr std::size_t slots = 3;
    constexpr std::size_t available = 2 * long_guard_samples + slots * long_block_samples;
    constexpr double dwell = .04;
    constexpr double offset_hz = 93.7; // Fractional FFT bin and fractional phase at each recurrence anchor.
    constexpr double radians = 2 * std::numbers::pi * offset_hz * dwell / (long_block_samples / long_tones);
    std::vector<Sample> nominal(available + 5);
    mm::Rng rng(0xbfc09ae074543c0aULL);
    for (auto& sample : nominal) {
        const double radius = std::sqrt(rng.exp1());
        sample = static_cast<Sample>(std::polar(radius, 2 * std::numbers::pi * rng.uniform()));
    }
    std::vector<Sample> signal(long_block_samples);
    render_long_fsk_block(first, long_default_key, word, signal);
    for (std::size_t i = 0; i < signal.size(); ++i) nominal[long_guard_samples + i] += .1f * signal[i];

    auto shifted = nominal;
    for (std::size_t i = 0; i < shifted.size(); ++i)
        shifted[i] *= static_cast<Sample>(std::polar(1., radians * i));
    shifted[available + 1] = {std::numeric_limits<float>::quiet_NaN(), -.25f};
    LongReceiverConfig config{.first_ordinal = first, .tone_seconds = dwell, .cutoff = 22.,
                              .evidence = LongEvidence::Coherent, .search_apertures = false};
    LongReceiver uncorrected(config), corrected(config);
    CarrierCorrection align(offset_hz, dwell);
    std::size_t samples = 0, receipts = 0, raw_receipts = 0;
    chunks(shifted, [&](std::span<Sample> chunk) {
        feed(uncorrected, chunk, [&](const LongReceipt& receipt) {
            if (raw_receipts == 0)
                require(receipt.outcome != LongOutcome::Present || receipt.candidate_word != word,
                        "The carrier offset control recovered DATA before correction.");
            ++raw_receipts;
        });
        align.apply(chunk);
        for (const auto sample : chunk) {
            if (samples == available + 1)
                require(std::isnan(sample.real()) && sample.imag() == -.25f,
                        "Carrier correction changed an unavailable sample.");
            else
                require(std::abs(sample - nominal[samples]) < 2e-6f,
                        "Carrier correction lost phase at a chunk boundary or re-anchor.");
            ++samples;
        }
        feed(corrected, chunk, [&](const LongReceipt& receipt) {
            require(receipt.first_ordinal == first + receipts &&
                    receipt.outcome == (receipts == 0 ? LongOutcome::Present : LongOutcome::Absent) &&
                    (receipts != 0 || receipt.candidate_word == word) &&
                    receipt.completed == (receipts + 1 == slots),
                    "Carrier correction changed a DATA or quiet receipt.");
            ++receipts;
        });
    });
    require(samples == shifted.size() && receipts == slots && raw_receipts == slots,
            "Carrier correction did not preserve guarded sample and receipt counts.");
}

} // namespace

int receive_long_fsk(std::span<const std::string_view> args) {
    if (args.size() == 1 && args.front() == "--help") {
        std::fputs(usage, stdout);
        return 0;
    }
    try {
        const auto config = parse_capture(args);
        LongReceiver receiver(config.receiver);
        File owned;
        auto* file = stdin;
        if (config.path != "-") {
            owned.reset(std::fopen(std::string(config.path).c_str(), "rb"));
            if (!owned) throw std::runtime_error("Cannot open the IQ capture.");
            file = owned.get();
        }
#ifdef _WIN32
        else if (_setmode(_fileno(stdin), _O_BINARY) == -1) {
            throw std::runtime_error("Cannot read standard input in binary mode.");
        }
#endif
        std::unique_ptr<ClockAlignedLongInput> clock;
        if (config.clock_ppm) clock = std::make_unique<ClockAlignedLongInput>(*config.clock_ppm, config.clock_phase);
        std::optional<CarrierCorrection> carrier;
        if (config.frequency_offset_hz != 0.)
            carrier.emplace(config.frequency_offset_hz, config.receiver.tone_seconds);
        if (std::puts("first_ordinal\tblocks\tobserved_blocks\toutcome\tcandidate_word\tscore\taperture_samples\tcompleted\tcompletions\terasures") < 0 ||
            std::fflush(stdout) != 0)
            throw std::runtime_error("Writing the long receiver heading failed.");
        const auto submit = [&](std::span<Sample> samples) {
            if (carrier) carrier->apply(samples);
            feed(receiver, samples, report_receipt);
        };
        stream_capture(file, [&](std::span<Sample> samples) {
            if (clock) clock->push(samples, submit);
            else submit(samples);
        });
        return 0;
    } catch (const std::invalid_argument& error) {
        std::fprintf(stderr, "%s\n%s", error.what(), usage);
        return 2;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Matrix FSK capture failed. %s\n", error.what());
        return 1;
    }
}

bool check_long_capture() {
    try {
        check_parser_and_file();
        check_clock_tone(-800.);
        check_clock_tone(800.);
        check_clock_reception();
        check_carrier_reception();
        return true;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Long capture check failed. %s\n", error.what());
        return false;
    }
}

} // namespace matrix_detector_mockup
