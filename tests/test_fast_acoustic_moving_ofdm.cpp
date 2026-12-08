#include "datapump/fast/codec.hpp"
#include "datapump/fast/compression.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/fast/simulation.hpp"
#include "datapump/tuning.hpp"
#include "fast/moving_ofdm_schedule.hpp"
#include "channel_random_process.hpp"
#include "fast_test_key.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <iostream>
#include <memory>
#include <numbers>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace datapump::fast;

namespace {

using datapump::Bytes;
using datapump::channel_model::detail::FixedGaussianRay;
using Schedule = acoustic_ofdm::MovingOfdmSchedule;

constexpr std::size_t maximum_test_bytes = 384 * 1024;
constexpr std::uint64_t source_quota = 512 * 1024;
constexpr double delay_ms = 6.;
constexpr double doppler_hz = 10.;

enum class Paths { direct, two, four, weak, late, room, eight, sixteen, dense };
enum class Notch { upper, center, lower };
enum class Reception { complete, no_terminal, early_eof, busy_quiet, wrong_key, wrong_epoch,
    continued, single_terminal_bank, timeout, foreign, occupied_noise, guards, clean_signed_terminal, opening_display,
    opening_eof };
enum class Security { private_encryption, amateur_zeros, amateur_signature };
constexpr std::array path_names{"direct", "two", "four", "weak", "late", "room", "eight", "sixteen", "dense"};
constexpr std::array reception_names{"complete", "no-terminal", "early-eof", "busy-quiet",
    "wrong-key", "wrong-epoch", "continued", "single-terminal-bank", "timeout", "foreign", "occupied-noise",
    "guards", "clean-signed-terminal", "opening-display", "opening-eof"};
constexpr std::array security_names{"private", "amateur-zeros", "amateur-signature"};

struct Options {
    bool short_profile = true;
    bool acoustic_worst = false;
    bool acoustic_worst_weak = false;
    Notch notch = Notch::upper;
    Paths paths = Paths::two;
    Reception reception = Reception::complete;
    std::uint64_t seed = 417;
    unsigned lead_ms = 631;
    std::optional<unsigned> depth;
    std::optional<std::size_t> bytes;
    std::optional<Security> security;
    bool random_nonce = false;
    bool example_message = false;
    bool preamble_reserve = false;
    bool late_nonce_gap = false;
    bool receive_time = false;
};

void require(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

template<class Integer>
Integer positive_integer(std::string_view value) {
    Integer result{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    require(error == std::errc{} && end == value.data() + value.size(), "invalid test integer");
    return result;
}

Options options(int argc, char** argv) {
    Options result;
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        if (argument == "--short") result.short_profile = true;
        else if (argument == "--bulk") result.short_profile = false;
        else if (argument == "--acoustic-worst") result.acoustic_worst = true;
        else if (argument == "--acoustic-worst-weak") {
            result.acoustic_worst = true;
            result.acoustic_worst_weak = true;
            result.paths = Paths::sixteen;
        } else if (argument == "--centered-notch") result.notch = Notch::center;
        else if (argument == "--lower-notch") result.notch = Notch::lower;
        else if (argument == "--random-nonce") result.random_nonce = true;
        else if (argument == "--example-message") result.example_message = true;
        else if (argument == "--preamble-reserve") result.preamble_reserve = true;
        else if (argument == "--late-nonce-gap") result.late_nonce_gap = true;
        else if (argument == "--receive-time") result.receive_time = true;
        else {
            require(i + 1 < argc, "missing test option value");
            const std::string_view value = argv[++i];
            if (argument == "--seed") result.seed = positive_integer<std::uint64_t>(value);
            else if (argument == "--depth") {
                result.depth = positive_integer<unsigned>(value);
                require(*result.depth >= 1 && *result.depth <= 16, "test interleave depth must be in 1..16");
            } else if (argument == "--bytes") {
                result.bytes = positive_integer<std::size_t>(value);
                require(*result.bytes >= 1 && *result.bytes <= maximum_test_bytes,
                    "test source size must be between 1 byte and 384 KiB");
            } else if (argument == "--lead-ms") {
                result.lead_ms = positive_integer<unsigned>(value);
                require(result.lead_ms <= 2000, "test capture lead must be at most two seconds");
            } else if (argument == "--paths") {
                const auto found = std::ranges::find(path_names, value);
                require(found != path_names.end(), "unknown test path mixture");
                result.paths = static_cast<Paths>(found - path_names.begin());
            } else if (argument == "--case") {
                const auto found = std::ranges::find(reception_names, value);
                require(found != reception_names.end(), "unknown test reception case");
                result.reception = static_cast<Reception>(found - reception_names.begin());
            } else if (argument == "--security") {
                const auto found = std::ranges::find(security_names, value);
                require(found != security_names.end(), "unknown test security mode");
                result.security = static_cast<Security>(found - security_names.begin());
            } else throw std::runtime_error("unknown moving OFDM test option");
        }
    }
    require(result.short_profile || !result.depth, "the depth override applies only to acoustic Short");
    require(result.notch == Notch::upper || result.acoustic_worst_weak,
        "the notch placement needs the weak Acoustic worst fixture");
    if (result.acoustic_worst) {
        const bool short_negative = result.reception == Reception::wrong_key || result.reception == Reception::wrong_epoch;
        const bool bulk_negative = result.reception == Reception::opening_eof && !result.acoustic_worst_weak;
        require((result.paths == Paths::sixteen || result.paths == Paths::dense) && !result.depth &&
            (result.short_profile ? result.reception == Reception::complete || short_negative : bulk_negative),
            "the Acoustic worst fixture requires uniform diffuse paths and a matching reception case");
    }
    require(!result.example_message || (result.acoustic_worst && !result.bytes),
        "the latency fixture uses Acoustic worst and the fixed example message");
    require(!result.receive_time || (!result.acoustic_worst && !result.random_nonce &&
        result.reception == Reception::complete), "Receive time evidence needs a complete moving waveform with a known nonce");
    return result;
}

void stationary_opening_display(bool reserve) {
    auto p=profile(Channel::acoustic);
    p.extended_training=true;
    require(p.acoustic_ofdm&&!p.ofdm_long_delay&&!Schedule::matches(p)&&minimum_preamble_seconds(p)==40,
        "opening display fixture requires the long stationary OFDM geometry");
    const auto baseline=preamble_symbols(p);
    p.generous_preamble=reserve;
    require(preamble_symbols(p)==(baseline*(reserve?7:5)+4)/5,
        "stationary Bulk OFDM preamble did not round its requested reserve to whole tiles");
    WaveformSettings waveform{fast_test::sequence_key(13),1800000123};
    waveform.nonce.emplace();
    std::ranges::fill(*waveform.nonce,17);
    const auto expected_intervals=cycle_intervals(p);
    std::uint64_t interval=0;
    std::mt19937_64 random(93219);
    Transmitter transmitter(p,[&](auto bits) {
        if(interval==expected_intervals)return false;
        ++interval;
        for(auto& bit:bits)bit=random()&1;
        return true;
    },{},waveform);

    std::vector<float> received,control;
    std::uint64_t copied=0,raw_at=0,candidate_at=0,fit_at=0,acquired_at=0;
    Receiver* inspected=nullptr;
    Receiver viewer(p,[&](auto bits){received.insert(received.end(),bits.begin(),bits.end());},{},
        [&](auto value) {
            if(!raw_at&&std::abs(value)>1e-8&&inspected->progress().opening.stage==OpeningStage::searching)raw_at=copied;
        },{},ReceiverInputModel::unknown,waveform,[&](auto value) {
            if(!std::isfinite(std::abs(value)))return;
            const auto& progress=inspected->progress();
            if(progress.acquired)return;
            if(!candidate_at&&progress.opening.stage==OpeningStage::timing_candidate)candidate_at=copied;
            if(!fit_at&&progress.opening.stage==OpeningStage::tracking&&progress.opening.clock_error_ppm)fit_at=copied;
        });
    inspected=&viewer;
    Receiver untouched(p,[&](auto bits){control.insert(control.end(),bits.begin(),bits.end());},
        {},{},{},ReceiverInputModel::unknown,waveform);
    auto wrong_waveform=waveform;
    wrong_waveform.key=fast_test::sequence_key(29);
    std::size_t foreign_intervals=0,foreign_raw=0;
    Receiver wrong(p,[&](auto){++foreign_intervals;},{},[&](auto){++foreign_raw;},
        {},ReceiverInputModel::unknown,wrong_waveform,[](auto){});
    const auto feed=[&](std::span<const float> samples) {
        copied+=samples.size();
        viewer.push(samples);untouched.push(samples);wrong.push(samples);
        if(!acquired_at&&viewer.progress().acquired)acquired_at=copied;
    };
    std::array<float,8192> block;
    while(const auto count=transmitter.read(block))feed(std::span(block).first(count));
    block.fill(0.);
    for(std::size_t left=end_silence_samples(p);left;) {
        const auto count=std::min(left,block.size());
        feed(std::span(block).first(count));left-=count;
    }
    const auto seconds=[&](auto at){return double(at)/p.sample_rate;};
    std::cout<<"Stationary bulk OFDM opening observed at "<<seconds(raw_at)<<" s; timing "<<seconds(candidate_at)
        <<" s; fit "<<seconds(fit_at)<<" s; acquired "<<seconds(acquired_at)<<" s\n";
    require(raw_at&&raw_at<p.sample_rate*5&&raw_at<candidate_at&&candidate_at<fit_at&&fit_at<acquired_at,
        "stationary opening display skipped its raw, timed or fitted stages before acquisition");
    require(received.size()==expected_intervals*physical_interval_bits&&received==control&&
            viewer.progress().physical_complete&&viewer.physical_completion_input_tick()==untouched.physical_completion_input_tick(),
        "stationary opening display changed DATA or terminal timing");
    require(foreign_raw&&!foreign_intervals&&!wrong.progress().acquired&&!wrong.progress().physical_complete&&
            wrong.progress().opening.stage==OpeningStage::searching,
        "unaddressed audio did not stay visible and unverified");
}

void clean_signed_terminal() {
    const ChannelAssumptions assumptions{.baseband_ppm=100.,
        .baseband_phase_rad_sqrt_s=.5*std::numbers::pi/180.,.delay_ms=35.,.doppler_hz=.5};
    const auto profile=resolve_snr_preset(Channel::acoustic_short,22.,assumptions).profile;
    const Bytes message(129,'a');
    const auto source=prepare_xz_source(byte_source(message));
    const auto signer=std::optional{AmateurKey::generate()};
    const auto estimate=estimate_transmission(profile,false,source.encoded.size(),true,false,source.source_description());
    const auto active=transmission_samples(profile,estimate.intervals);
    const std::array cases{std::pair{2U,true},std::pair{3U,true},std::pair{7U,true},
        std::pair{9U,true},std::pair{3U,false}};
    for(const auto [seed,keep_terminal]:cases) {
        WaveformSettings waveform;
        waveform.epoch=1800000123;
        waveform.nonce.emplace();
        std::mt19937_64 random(seed);
        for(auto& byte:*waveform.nonce)byte=static_cast<std::uint8_t>(random());
        StreamEncoder encoder(profile,{},source.encoded,source.source_description(),SourceEncoding::xz,signer);
        StreamDecoder decoder(profile,{},source_quota,SourceEncoding::xz,signer);
        Transmitter transmitter(profile,[&](auto bits){return encoder.next_interval(bits);},{},waveform);
        Receiver receiver(profile,[&](std::span<const float> bits,bool feedback) {
            return decoder.push_interval(bits,feedback);
        },{},{},{},assumptions,{},ReceiverInputModel::unknown,waveform);
        std::array<float,1024> pcm;
        const auto terminal_start=active-profile.ofdm_fft_size;
        std::uint64_t transmitted=0;
        while(const auto count=transmitter.read(pcm)) {
            auto samples=std::span(pcm).first(count);
            if(!keep_terminal&&transmitted+count>terminal_start) {
                const auto terminal_offset=std::max(transmitted,terminal_start)-transmitted;
                std::ranges::fill(samples.subspan(terminal_offset),0.f);
            }
            receiver.push(samples);
            transmitted+=count;
        }
        pcm.fill(0);
        for(auto left=end_silence_samples(profile);left&&!receiver.progress().physical_complete;) {
            const auto count=std::min<std::uint64_t>(left,pcm.size());
            receiver.push(std::span(pcm).first(count));
            left-=count;
        }
        const auto tick=receiver.physical_completion_input_tick();
        require(receiver.progress().intervals==estimate.intervals,
            "clean signed source lost DATA intervals");
        require(!decoder.result(),"clean signed source appeared before physical completion was committed");
        if(!keep_terminal) {
            require(!tick&&!receiver.progress().physical_complete,
                "clean signed transfer completed during nominal drain without its terminal");
            continue;
        }
        require(tick&&*tick>=active&&*tick<=estimate.samples,
            "clean signed source missed its observed terminal");
        decoder.finish(true);
        const auto result=decoder.result();
        require(result&&result->authenticated()&&std::ranges::equal(result->bytes(),message),
            "clean signed transfer did not recover the exact authenticated source");
    }
}

Profile fixture_profile(bool short_profile, std::optional<unsigned> depth) {
    auto profile = capacity_profile(short_profile ? Channel::acoustic_short : Channel::acoustic);
    profile.constellation = 4;
    profile.code_rate = CodeRate::half;
    profile.interleave_depth = depth.value_or(short_profile ? 4 : 1);
    if (short_profile) profile.ldpc_frame_bits = 1944;
    profile.ofdm_fft_size = Schedule::samples_per_tile;
    profile.ofdm_receiver_memory_samples = Schedule::delay_support;
    profile.ofdm_pilot_stride = 2;
    profile.ofdm_low_hz = 500.;
    profile.ofdm_high_hz = 18000.;
    require(profile.sample_rate == Schedule::audio_rate &&
        profile.acoustic_ofdm && profile.modulation == ModulationFamily::qam,
        "fixture is not the moving 4-QAM production geometry");
    return profile;
}

SimulationSettings fixture_effects(Channel channel, std::uint64_t seed, double modeled_snr) {
    SimulationSettings effects;
    effects.seed = seed;
    effects.delay_ms = delay_ms;
    effects.doppler_hz = doppler_hz;
    effects.baseband_ppm = 100.;
    effects.baseband_phase_rad_sqrt_s = .5 * std::numbers::pi / 180.;
    const auto band = expected_snr_reference_band(channel).bandwidth_hz();
    require(band == 17500., "test SNR must use the original acoustic reference bandwidth");
    const auto received_power = 30. + 10. * std::log10(effects.transmit_watts) - effects.path_loss_db;
    effects.noise_dbm_hz = received_power - modeled_snr - 10. * std::log10(band);
    return effects;
}

bool uniform_diffuse(Paths paths) {
    return paths == Paths::eight || paths == Paths::sixteen || paths == Paths::dense;
}

class DiffusePath {
public:
    DiffusePath(Paths paths, std::uint64_t seed, double delay, double width)
        : geometry_(geometry(paths, delay)), history_(tail_samples() + 1) {
        constexpr std::array old_salts{0x0d7368b1ULL, 0x411ed45aULL, 0x5a440252ULL, 0x50ff3d97ULL};
        rays_.reserve(geometry_.count);
        for (std::size_t i = 0; i < geometry_.count; ++i) {
            const auto salt = uniform_diffuse(paths) ? (i + 1) * 0x9e3779b97f4a7c15ULL : old_salts[i];
            rays_.emplace_back(width, seed ^ salt);
        }
    }

    std::size_t tail_samples() const { return geometry_.lags[geometry_.count - 1]; }
    std::size_t path_count() const { return geometry_.count; }

    void apply(std::span<std::complex<float>> pcm) {
        for (auto& input : pcm) {
            const auto cursor = sample_ % history_.size();
            history_[cursor] = input;
            const auto time = static_cast<long double>(sample_) / Schedule::audio_rate;
            std::complex<double> mixed{};
            for (std::size_t ray = 0; ray < geometry_.count; ++ray) {
                const auto index = (cursor + history_.size() - geometry_.lags[ray]) % history_.size();
                mixed += std::sqrt(geometry_.power[ray]) * rays_[ray].value(time) *
                    static_cast<std::complex<double>>(history_[index]);
            }
            input = static_cast<std::complex<float>>(mixed);
            ++sample_;
        }
    }

private:
    struct Geometry {
        std::size_t count;
        std::array<std::size_t, 128> lags;
        std::array<double, 128> power;
    };

    static Geometry geometry(Paths paths, double delay) {
        constexpr auto tail_samples = Schedule::delay_support;
        if (uniform_diffuse(paths)) {
            const auto last = static_cast<std::size_t>(std::floor(delay * Schedule::audio_rate / 1000.));
            const std::size_t count = paths == Paths::dense ? 128 : paths == Paths::eight ? 8 : 16;
            Geometry result{count, {}, {}};
            // Spread unit expected power over independent diffuse taps.
            for (std::size_t i = 0; i < result.count; ++i) {
                result.lags[i] = i * last / (result.count - 1);
                result.power[i] = 1. / result.count;
            }
            return result;
        }
        if (paths == Paths::four) return {4, {0, 60, 153, tail_samples}, {.45, .25, .20, .10}};
        if (paths == Paths::weak) return {2, {0, tail_samples}, {.99, .01}};
        return {2, {0, tail_samples}, {.10, .90}};
    }

    Geometry geometry_;
    std::vector<FixedGaussianRay> rays_;
    std::vector<std::complex<float>> history_;
    std::uint64_t sample_ = 0;
};

class RoomPath {
public:
    static constexpr std::size_t tail_samples = Schedule::delay_support;

    RoomPath() {
        // Broad, overlapping low-pass reflections model a room plus audio
        // hardware. One stationary FIR covers the full declared 6 ms support.
        constexpr std::array centers{18, 39, 61, 95, 132, 165, 198, 231, 270};
        constexpr std::array gains{.74, -.37, .20, .26, -.24, .18, .16, -.21, .15};
        constexpr auto radius = 18;
        for (std::size_t path = 0; path < centers.size(); ++path) {
            for (int offset = -radius; offset <= radius; ++offset) {
                const auto angle = std::numbers::pi * offset;
                const auto window = .54 + .46 * std::cos(angle / radius);
                const auto lowpass = offset == 0 ? .64 : std::sin(.64 * angle) / angle;
                response_[centers[path] + offset] += static_cast<float>(gains[path] * window * lowpass);
            }
            response_[centers[path]] += static_cast<float>(.28 * gains[path]);
        }
    }

    void apply(std::span<std::complex<float>> pcm) {
        for (auto& input : pcm) {
            history_[cursor_] = history_[cursor_ + response_.size()] = input;
            std::complex<float> filtered{};
            for (std::size_t lag = 0; lag < response_.size(); ++lag)
                filtered += response_[lag] * history_[cursor_ + response_.size() - lag];
            input = filtered;
            if (++cursor_ == response_.size()) cursor_ = 0;
        }
    }

private:
    std::array<float, tail_samples + 1> response_{};
    std::array<std::complex<float>, 2 * (tail_samples + 1)> history_{};
    std::size_t cursor_ = 0;
};

class BandReject {
public:
    static constexpr std::size_t radius = 96;
    static constexpr std::size_t tail_samples = 2 * radius;

    BandReject(double low_hz, double high_hz) {
        const auto low = low_hz / Schedule::audio_rate;
        const auto high = high_hz / Schedule::audio_rate;
        constexpr auto pi = std::numbers::pi;
        for (std::size_t i = 0; i < coefficients_.size(); ++i) {
            const auto tap = static_cast<double>(i) - radius;
            const auto angle = pi * tap / radius;
            const auto window = .42 + .5 * std::cos(angle) + .08 * std::cos(2. * angle);
            const auto pass = tap == 0. ? 2. * (high - low) :
                (std::sin(2. * pi * high * tap) - std::sin(2. * pi * low * tap)) / (pi * tap);
            coefficients_[i] = static_cast<float>((tap == 0. ? 1. : 0.) - window * pass);
        }
    }

    void apply(std::span<std::complex<float>> samples) {
        for (auto& sample : samples) {
            history_[cursor_ + coefficients_.size()] = history_[cursor_] = sample;
            std::complex<float> filtered{};
            for (std::size_t i = 0; i < coefficients_.size(); ++i)
                filtered += history_[cursor_ + 1 + i] * coefficients_[i];
            sample = filtered;
            if (++cursor_ == coefficients_.size()) cursor_ = 0;
        }
    }

private:
    std::array<float, tail_samples + 1> coefficients_{};
    std::array<std::complex<float>, 2 * (tail_samples + 1)> history_{};
    std::size_t cursor_ = 0;
};

void transfer(const Options& option, Reception test, Security security = Security::private_encryption) {
    constexpr std::uint64_t epoch = 1745780025;
    const auto start = std::chrono::steady_clock::now();
    const auto channel_profile = option.short_profile ? Channel::acoustic_short : Channel::acoustic;
    const auto tested_snr = option.short_profile ? 22. : 25.;
    auto expected_snr = tested_snr;
    const bool stress_diffuse = option.paths == Paths::eight;
    auto modeled_snr = stress_diffuse ? tested_snr - 2. : tested_snr;
    auto effects = fixture_effects(channel_profile, option.seed, modeled_snr);
    if (option.acoustic_worst) {
        const auto spread = datapump::tuning::fast_acoustic_worst_spread;
        effects.delay_ms = spread.delay_ms;
        effects.doppler_hz = spread.doppler_hz;
    }
    if (stress_diffuse || option.acoustic_worst_weak) effects.margin = 1.2;
    const auto declaration = channel_assumptions(effects);
    auto profile = fixture_profile(option.short_profile, option.depth);
    if (option.acoustic_worst) {
        const auto tested = resolve_snr_preset(channel_profile, tested_snr, declaration);
        if (option.acoustic_worst_weak) {
            const auto generous = resolve_generous_snr_preset(tested, 10., 20, declaration);
            profile = generous.profile;
            expected_snr = generous.expected_snr_db;
            require(profile.generous_preamble && profile.ofdm_low_hz == tested.profile.ofdm_low_hz &&
                profile.ofdm_high_hz < tested.profile.ofdm_high_hz,
                "the weak Acoustic worst profile lost its preamble reserve or concentrated passband");
            const auto width = profile.ofdm_high_hz - profile.ofdm_low_hz;
            const auto reference = expected_snr_reference_band(channel_profile).bandwidth_hz();
            // Air-channel noise includes the padded ambient PSD and the
            // residual error budget spread across the occupied frequencies.
            // The separate FIR then applies 40% frequency loss to the signal.
            modeled_snr = -10. * std::log10(std::pow(10., (7. - 10.) / 10.) +
                std::pow(10., -19.6 / 10.) * reference / width);
            effects.noise_dbm_hz = fixture_effects(channel_profile, option.seed, modeled_snr).noise_dbm_hz;
        } else profile = tested.profile;
        require(profile.ofdm_long_delay && profile.acoustic_ofdm && profile.constellation == 4,
            "Acoustic worst Auto did not select long-delay 4-QAM OFDM");
    } else if (uniform_diffuse(option.paths)) {
        // Exercise the explicit moving QAM receiver at the declared SNR,
        // even when a Short room preset or the injected SNR differs.
        const auto qam = spread_acoustic_ofdm_profile(channel_profile, expected_snr, declaration);
        require(qam && qam->acoustic_ofdm && qam->constellation == 4 &&
                qam->ofdm_fft_size == Schedule::samples_per_tile &&
                qam->ofdm_receiver_memory_samples == Schedule::delay_support,
            "The moving 4-QAM geometry is unavailable at the declared SNR for the diffuse fixture");
        profile = *qam;
        if (option.depth) profile.interleave_depth = *option.depth;
    }
    if (option.preamble_reserve) profile.generous_preamble = true;
    validate_fast_expected_snr(profile, expected_snr, declaration);
    validate_receiver_assumptions(profile, declaration);
    const auto rate = static_cast<std::uint64_t>(profile.sample_rate);
    auto baseline = profile;
    baseline.generous_preamble = false;
    const auto baseline_tiles = preamble_symbols(baseline);
    const auto cadence = Schedule::matches(profile) ? Schedule::cadence : 1;
    const auto fifths = profile.generous_preamble ? (option.short_profile ? 6 : 7) : 5;
    require(preamble_symbols(profile) == cadence * ((baseline_tiles / cadence * fifths + 4) / 5),
        "OFDM did not scale the actual pre-DATA airtime with its required tile cadence");
    const auto baseline_preamble_samples = baseline_tiles * profile.ofdm_fft_size;
    const auto preamble_samples = preamble_symbols(profile) * profile.ofdm_fft_size;
    const auto nonce_gap_begin = (baseline_tiles - 2) * profile.ofdm_fft_size;
    if (option.late_nonce_gap) require(profile.generous_preamble && uses_fast_acoustic_opening(profile),
        "late nonce outage requires the compact long-delay preamble reserve");
    const auto intervals_per_cycle = cycle_intervals(profile);
    require(transmission_samples(profile, intervals_per_cycle) ==
        transmission_samples(baseline, intervals_per_cycle) + preamble_samples - baseline_preamble_samples,
        "OFDM preamble reserve changed the DATA or terminal duration");
    const auto minimum_preamble = (uses_fast_acoustic_opening(profile) ? 3 : 40) * rate;
    const auto preamble_rounding = option.acoustic_worst ?
        (uses_fast_acoustic_opening(profile) ? 1 : 7) * profile.ofdm_fft_size : rate / 10;
    require(baseline_preamble_samples >= minimum_preamble &&
        baseline_preamble_samples < minimum_preamble + preamble_rounding,
        "moving OFDM preamble missed the configured minimum airtime");
    const auto terminal_samples = (option.acoustic_worst ? 1 : Schedule::terminal_tiles) * profile.ofdm_fft_size;

    // Bulk exercises the attachment envelope. Short exercises text. Both
    // use production XZ interpretation and the selected security mode.
    constexpr std::string_view message = "the quick brown fox jumps over the lazy dog Lorem ipsum dolor sit amet, "
        "consectetur adipiscing elit, sed do eiusmod tempor";
    std::mt19937_64 fixture_random(option.seed ^ 0x71616d5f7061796cULL);
    Bytes original(option.bytes.value_or(option.short_profile ? 53 : 1800));
    if (option.example_message) original.assign(message.begin(), message.end());
    else for (auto& byte : original) byte = static_cast<std::uint8_t>(fixture_random());
    constexpr std::string_view filename = "moving-ofdm-fixture.bin";
    const auto prepare = [&](const Bytes& bytes) {
        return option.short_profile ? prepare_xz_source(byte_source(bytes), source_quota) :
            prepare_xz_attachment(byte_source(bytes), filename, source_quota);
    };
    auto source = prepare(original);
    require(source.source_bytes == original.size(), "source fixture changed the original byte count");

    const auto key = security == Security::private_encryption ? std::optional{fast_test::sequence_key(9)} : std::nullopt;
    const auto signer = security == Security::amateur_signature ? std::optional{AmateurKey::generate()} : std::nullopt;
    WaveformSettings sending{key, epoch};
    if (!option.random_nonce) {
        sending.nonce.emplace();
        for (auto& byte : *sending.nonce) byte = static_cast<std::uint8_t>(fixture_random());
    }
    std::uint64_t interruption_start = 0;
    std::size_t initial_intervals = 0;
    if (test == Reception::continued) {
        initial_intervals = estimate_transmission(profile, true, source.encoded.size()).intervals;
        interruption_start = transmission_samples(profile, initial_intervals) - terminal_samples;
        const auto extend = std::max<std::size_t>(1536, 2 * capacity_source_bytes_per_cycle(profile, true));
        auto longer = original;
        longer.resize(original.size() + extend);
        for (auto& byte : std::span(longer).subspan(original.size()))
            byte = static_cast<std::uint8_t>(fixture_random());
        source = prepare(longer);
    }
    const auto description = source.source_description();
    const auto estimate = estimate_transmission(profile, key.has_value(), source.encoded.size(), signer.has_value(),
                                               false, description);
    const auto waveform_samples = transmission_samples(profile, estimate.intervals);
    require(estimate.intervals > 0 && waveform_samples + end_silence_samples(profile) == estimate.samples,
        "moving OFDM estimate disagrees with its complete wire geometry");
    const bool cut_terminal = test == Reception::no_terminal || test == Reception::continued ||
        test == Reception::single_terminal_bank || test == Reception::early_eof ||
        test == Reception::busy_quiet || test == Reception::timeout;
    const auto keep_terminal = test == Reception::single_terminal_bank ?
        Schedule::terminal_bank_tiles * Schedule::samples_per_tile : 0;
    auto receive_samples = cut_terminal ? waveform_samples - terminal_samples + keep_terminal : waveform_samples;
    if (test == Reception::opening_eof) {
        require(profile.generous_preamble && profile.ofdm_long_delay && !option.short_profile,
            "opening EOF requires the full-length Generous long-delay opening");
        // End before the ordinary opening begins. The additional pair
        // can nominate a timing origin while the nonce is entirely absent.
        constexpr auto nonce_tiles = 6;
        receive_samples = preamble_samples - (profile.ofdm_training_blocks + nonce_tiles) * profile.ofdm_fft_size;
    }
    if (interruption_start) require(receive_samples > interruption_start + rate / 2,
        "continuation fixture has no later fully addressed DATA region");
    auto encoder = signer ? StreamEncoder(profile, key, std::move(source.encoded), description, SourceEncoding::xz, signer) :
        testing::deterministic_encoder(profile, key, byte_source(std::move(source.encoded)), option.seed, SourceEncoding::xz);
    Transmitter transmitter(profile, [&](std::span<std::uint8_t> out) { return encoder.next_interval(out); },
        {}, sending);

    // The direct path declares the same maximum spread as the other paths.
    // Custom paths apply a fixed-delay bank or a stationary room response
    // before the native simulator adds clock distortion and noise.
    std::optional<DiffusePath> diffuse;
    std::optional<RoomPath> room;
    if (option.paths == Paths::room) room.emplace();
    else if (option.paths != Paths::direct && option.paths != Paths::two)
        diffuse.emplace(option.paths, option.seed, effects.delay_ms * effects.margin, effects.doppler_hz * effects.margin);
    if (option.paths != Paths::two) effects.delay_ms = effects.doppler_hz = 0.;
    std::optional<BandReject> notch;
    if (option.acoustic_worst_weak) {
        const auto width = profile.ofdm_high_hz - profile.ofdm_low_hz;
        if (option.notch == Notch::center)
            notch.emplace(profile.ofdm_low_hz + .3 * width, profile.ofdm_low_hz + .7 * width);
        else if (option.notch == Notch::lower)
            notch.emplace(50., profile.ofdm_low_hz + .4 * width);
        else notch.emplace(profile.ofdm_low_hz + .6 * width, 21000.);
    }
    const auto apply_path = [&](std::span<std::complex<float>> samples) {
        if (diffuse) diffuse->apply(samples);
        if (room) room->apply(samples);
        if (notch) notch->apply(samples);
    };
    const auto lead_samples = rate * option.lead_ms / 1000;
    auto lead = lead_samples;
    const auto path_tail = diffuse ? diffuse->tail_samples() : room ? RoomPath::tail_samples : 0;
    auto tail = path_tail + (notch ? BandReject::tail_samples : 0U);
    std::uint64_t emitted = 0;
    SimulationChannel simulation(profile, effects, [&](std::span<std::complex<float>> out) {
        if (lead) {
            const auto count = std::min<std::uint64_t>(out.size(), lead);
            std::fill_n(out.begin(), count, std::complex<float>{});
            apply_path(out.first(count));
            lead -= count;
            return static_cast<std::size_t>(count);
        }
        const auto available = std::min<std::uint64_t>(out.size(), receive_samples - emitted);
        if (available) {
            const auto count = transmitter.read_analytic(out.first(available));
            if (option.late_nonce_gap && emitted + count > nonce_gap_begin && emitted < preamble_samples) {
                const auto from = std::max(emitted, nonce_gap_begin) - emitted;
                const auto to = std::min(emitted + count, preamble_samples) - emitted;
                std::fill(out.begin() + from, out.begin() + to, std::complex<float>{});
            }
            if (interruption_start && emitted + count > interruption_start &&
                emitted < interruption_start + rate / 2) {
                const auto from = std::max(emitted, interruption_start) - emitted;
                const auto to = std::min(emitted + count, interruption_start + rate / 2) - emitted;
                std::fill(out.begin() + from, out.begin() + to, std::complex<float>{});
            }
            apply_path(out.first(count));
            emitted += count;
            return count;
        }
        const auto count = std::min(out.size(), tail);
        if (count) {
            std::fill_n(out.begin(), count, std::complex<float>{});
            apply_path(out.first(count));
            tail -= count;
        }
        return count;
    });
    if (test != Reception::complete)
        simulation.reserve_quiet_observation((test == Reception::timeout ? 47 : 3) * rate);

    auto capture_clock = std::make_shared<std::atomic<double>>();
    WaveformSettings receiving{test == Reception::wrong_key ? std::optional{fast_test::sequence_key(10)} : key,
        std::nullopt, capture_clock};
    StreamDecoder decoder(profile, receiving.key, source_quota, SourceEncoding::xz, signer);
    Receiver* receiver_for_diagnostics = nullptr;
    bool saw_preamble_before_lock = false;
    bool saw_timing_candidate = false;
    std::size_t preamble_points = 0;
    Receiver receiver(profile, [&](std::span<const float> soft, bool feedback) {
        return decoder.push_interval(soft, feedback);
    }, {}, {}, {}, declaration, {}, ReceiverInputModel::unknown, receiving, [&](std::complex<float>) {
        ++preamble_points;
        if(receiver_for_diagnostics&&!receiver_for_diagnostics->progress().acquired)
            saw_preamble_before_lock = true;
    });
    receiver_for_diagnostics = &receiver;
    const auto capture_start = static_cast<double>(epoch) + .25 - static_cast<double>(lead_samples) / rate +
        (test == Reception::wrong_epoch ? 10. : 0.);
    std::array<float, 1531> pcm{};
    std::uint64_t received = 0;
    std::uint64_t busy_samples = 0;
    while (auto count = simulation.read(pcm)) {
        const auto quiet_start = simulation.report().quiet_start_sample;
        if (quiet_start && test == Reception::early_eof) {
            const auto eof = *quiet_start + 2 * rate;
            count = std::min<std::uint64_t>(count, eof - received);
        }
        if (!count) break;
        if (quiet_start && test == Reception::busy_quiet) {
            const auto busy_start = *quiet_start + 2 * rate;
            for (std::size_t i = 0; i < count; ++i) {
                if (received + i < busy_start || received + i >= busy_start + rate / 4) continue;
                // An interfering legal-band tone occupies OFDM bin 64. The
                // disturbance exists only in this independent receiver test.
                const auto phase = 2. * std::numbers::pi * 64. * (received + i - busy_start) / Schedule::samples_per_tile;
                pcm[i] += static_cast<float>(profile.amplitude * .25 * std::cos(phase));
                ++busy_samples;
            }
        }
        received += count;
        capture_clock->store(capture_start + static_cast<double>(received - 1) / rate, std::memory_order_relaxed);
        receiver.push(std::span<const float>(pcm).first(count));
        saw_timing_candidate |= receiver.progress().opening.stage == OpeningStage::timing_candidate;
        if (receiver.progress().physical_complete) break;
    }

    const auto& channel = simulation.report();
    const auto completion = receiver.physical_completion_input_tick();
    const auto progress = receiver.progress();
    const auto known_quiet = channel.quiet_start_sample && received >= *channel.quiet_start_sample ?
        received - *channel.quiet_start_sample : 0;
    require(channel.cn0_db_hz &&
        std::abs(*channel.cn0_db_hz - 10. * std::log10(17500.) - modeled_snr) < 1e-9,
        "test simulation did not apply its specified reference-band SNR");
    require(!decoder.result(), "receiver published data before physical completion was committed");
    receiver.finish();
    require(receiver.progress().physical_complete == progress.physical_complete &&
        receiver.physical_completion_input_tick() == completion,
        "transport EOF changed the OFDM physical completion decision");
    decoder.finish(progress.physical_complete);
    const auto status = decoder.snapshot();
    const auto result = decoder.result();
    const auto exact = result && std::ranges::equal(original, result->bytes());
    const auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::cout << "profile=" << channel_name(profile.channel) << " seed=" << option.seed
        << " paths=" << path_names[static_cast<unsigned>(option.paths)];
    if (uniform_diffuse(option.paths)) {
        std::cout << " rays=" << diffuse->path_count() << " spread_margin=" << declaration.margin
            << " modeled_snr=" << modeled_snr
            << " injected_delay_ms=" << 1000. * path_tail / rate
            << " injected_B_Hz=" << declaration.doppler_hz * declaration.margin;
    }
    std::cout << " case=" << reception_names[static_cast<unsigned>(test)]
        << " security=" << security_names[static_cast<unsigned>(security)]
        << " lead_ms=" << option.lead_ms << " depth=" << profile.interleave_depth
        << " actual_clock_ppm=" << channel.sample_clock_error_ppm
        << " expected_snr=" << expected_snr << " preamble=" << static_cast<double>(preamble_samples) / rate
        << " bytes=" << original.size() << " acquired=" << progress.acquired
        << " intervals=" << progress.intervals << '/' << estimate.intervals
        << " erased=" << progress.erased_intervals << " failed_cycles=" << status.failed_cycles
        << " complete=" << progress.physical_complete << " authenticated=" << status.authenticated
        << " exact=" << exact << " end_tick=" << completion.value_or(0)
        << " quiet_start=" << channel.quiet_start_sample.value_or(0) << " received=" << received
        << " cpu_wall_s=" << elapsed << " status=" << status.status << std::endl;

    require(!lead && !tail && emitted == receive_samples,
        "fixture did not render the required waveform and channel delay tail");
    if (test != Reception::complete && test != Reception::timeout)
        require(known_quiet >= rate / 2, "fixture did not offer post-waveform input");
    if (test == Reception::busy_quiet) require(busy_samples == rate / 4, "missing in-band activity control");

    if (test == Reception::complete || test == Reception::timeout) {
        require(preamble_points>0&&saw_preamble_before_lock,
            "moving OFDM did not expose received preamble constellation points before lock");
        require(progress.acquired && progress.intervals == estimate.intervals,
            "moving OFDM did not process all the expected coding intervals");
        require(progress.physical_complete && completion && *completion <= received,
            "moving OFDM did not produce an observed completion tick");
        if (test == Reception::complete) {
            require(*completion >= lead_samples + waveform_samples - terminal_samples - rate / 10 &&
                *completion <= lead_samples + waveform_samples + rate,
                "verified moving OFDM marker did not complete within DSP lookahead");
        } else {
            require(channel.quiet_start_sample&&*completion >= *channel.quiet_start_sample + 44 * rate &&
                *completion <= *channel.quiet_start_sample + 46 * rate,
                "missing moving OFDM marker did not complete near 45 seconds of observed unlock");
        }
        const bool authenticated = key.has_value() || signer.has_value();
        require(exact && status.encrypted == key.has_value() && status.authenticated == authenticated &&
            result->authenticated() == authenticated, "moving OFDM did not recover the exact payload under the selected security mode");
        if (option.example_message) {
            const auto added_preamble = preamble_samples - baseline_preamble_samples;
            const auto active_budget = 10 * rate + added_preamble;
            require(waveform_samples <= active_budget, "the Acoustic worst message exceeded its adjusted active audio budget");
            const auto lookahead = option.acoustic_worst_weak ? rate / 4 : 0;
            require(*completion <= lead_samples + active_budget + lookahead,
                "the Acoustic worst example message exceeded the terminal completion budget");
        }
        require(result->is_attachment() == !option.short_profile &&
            (option.short_profile || result->filename() == filename),
            "moving OFDM changed the decoded attachment metadata");
        if (option.receive_time) {
            const auto& timing = progress.waveform_timing;
            require(timing && timing->epoch == epoch && timing->nonce == *sending.nonce,
                "moving OFDM did not retain the recovered waveform identity through its terminal");
            const auto expected_origin = lead_samples / (1. + channel.sample_clock_error_ppm * 1e-6);
            const auto origin_error = (timing->input_origin - expected_origin) / rate;
            const auto origin_allowance = declaration.delay_ms * declaration.margin * .001 +
                std::max(2., timing->origin_uncertainty_samples) / rate;
            std::cout << "waveform_origin_error_s=" << origin_error << " origin_allowance_s=" << origin_allowance
                << " verified_lock_s=" << static_cast<double>(timing->locked_samples) / rate << std::endl;
            require(std::abs(origin_error) <= origin_allowance,
                "moving OFDM clock origin fell outside its modeled capture allowance");
            require(timing->locked_samples >= 5 * rate,
                "moving OFDM did not retain five seconds of continuous verified lock through its terminal");
        }
    } else {
        require(!progress.physical_complete && !completion && !result && !status.authenticated,
            "moving OFDM accepted incomplete or incorrectly addressed input");
        const bool no_lock = test == Reception::wrong_key || test == Reception::wrong_epoch ||
            test == Reception::opening_eof;
        require(progress.acquired != no_lock, "negative case failed to exercise the expected acquisition decision");
        if (!no_lock) require(progress.intervals > 0, "negative case did not reach the DATA stage");
        if (test == Reception::opening_eof) require(saw_timing_candidate && !progress.intervals,
            "truncated reserve failed to exercise the provisional candidate without DATA");
        if (test == Reception::continued) require(progress.intervals > initial_intervals,
            "loss of lock masked later addressed DATA");
    }
}

void unaddressed_grid(bool moving,bool modulated) {
    constexpr auto rate=Schedule::audio_rate;
    const auto p=moving?fixture_profile(true,{}):resolve_snr_preset(Channel::acoustic_short,22.).profile;
    require(p.constellation==4&&p.acoustic_ofdm&&Schedule::matches(p)==moving,
        "unaddressed-grid fixture no longer uses its 4-QAM geometry");
    const auto first_key=fast_test::sequence_key(9);
    const auto second_key=fast_test::sequence_key(10);
    const WaveformSettings first_waveform{first_key,319834,{},detail::WireNonce{1,2,3,4,5}};
    const WaveformSettings second_waveform{second_key,319840,{},detail::WireNonce{6,7,8,9,10}};
    const auto first_intervals=cycle_intervals(p);
    auto remaining=first_intervals;
    std::mt19937 random(312419);
    const auto next_bits=[&](std::span<std::uint8_t> bits) {
        for(auto& bit:bits)bit=random()&1;
    };
    Transmitter first(p,[&](std::span<std::uint8_t> bits) {
        if (!remaining) return false;
        --remaining;
        next_bits(bits);
        return true;
    },{},first_waveform);
    std::array<Bytes,2> independent_bits;
    std::size_t stored_intervals=0;
    Transmitter second(p,[&](std::span<std::uint8_t> bits) {
        next_bits(bits);
        if(stored_intervals<independent_bits.size())
            independent_bits[stored_intervals++].assign(bits.begin(),bits.end());
        return true;
    },{},second_waveform);
    const auto terminal=moving?Schedule::terminal_tiles*p.ofdm_fft_size:p.ofdm_fft_size;
    auto first_samples=transmission_samples(p,first_intervals)-terminal;
    std::uint64_t gap=p.ofdm_fft_size*3+p.ofdm_fft_size/5;
    auto second_samples=108*rate;
    auto effects=fixture_effects(p.channel,417,22.);
    if(!moving)effects.delay_ms=effects.doppler_hz=0.;
    auto bounds=channel_assumptions(effects);
    std::normal_distribution<float> gaussian(0.F,.10F);
    std::complex<float> previous_noise{},highpass{},band_limited{};
    const auto highpass_decay=static_cast<float>(std::exp(-2*std::numbers::pi*p.ofdm_low_hz/rate));
    const auto lowpass_alpha=static_cast<float>(1-std::exp(-2*std::numbers::pi*p.ofdm_high_hz/rate));
    SimulationChannel channel(p,effects,[&](std::span<std::complex<float>> out) {
        if(first_samples) {
            const auto count=first.read_analytic(out.first(std::min<std::uint64_t>(first_samples,out.size())));
            first_samples-=count;
            return count;
        }
        if(gap) {
            const auto count=std::min<std::uint64_t>(gap,out.size());
            std::fill_n(out.begin(),count,std::complex<float>{});
            gap-=count;
            return static_cast<std::size_t>(count);
        }
        const auto capacity=std::min<std::uint64_t>(second_samples,out.size());
        auto count=static_cast<std::size_t>(capacity);
        if(modulated) count=second.read_analytic(out.first(count));
        else for(auto& sample:out.first(count)) {
            const std::complex<float> white{gaussian(random),gaussian(random)};
            highpass=highpass_decay*(highpass+white-previous_noise);
            previous_noise=white;
            band_limited+=lowpass_alpha*(highpass-band_limited);
            sample=band_limited;
        }
        second_samples-=count;
        return count;
    });
    auto receiving=first_waveform;
    receiving.nonce.reset();
    std::size_t intervals=0;
    Receiver receiver(p,[&](std::span<const float>,bool)->std::optional<ValidatedCapacityCycle> {
        ++intervals;
        return {};
    },{},{},{},bounds,{},ReceiverInputModel::unknown,receiving);
    std::unique_ptr<Receiver> addressed;
    std::size_t addressed_intervals=0,addressed_errors=0;
    if(modulated) {
        auto independent_waveform=second_waveform;
        independent_waveform.nonce.reset();
        addressed=std::make_unique<Receiver>(p,[&](std::span<const float> soft,bool)->std::optional<ValidatedCapacityCycle> {
            if(addressed_intervals<independent_bits.size()) {
                const auto& expected=independent_bits[addressed_intervals];
                require(expected.size()==soft.size(),"independent OFDM control decoded an unsupported interval");
                for(std::size_t i=0;i<soft.size();++i)
                    addressed_errors+=soft[i]==0.F||(soft[i]>0.F)!=bool(expected[i]);
            }
            ++addressed_intervals;
            return {};
        },SymbolObserver{},SymbolObserver{},std::stop_token{},bounds,std::nullopt,
            ReceiverInputModel::unknown,std::move(independent_waveform));
    }
    std::array<float,1531> pcm{};
    while(const auto count=channel.read(pcm)) {
        const auto observed=std::span(pcm).first(count);
        if(addressed&&addressed_intervals<independent_bits.size())addressed->push(observed);
        receiver.push(observed);
        if(receiver.progress().physical_complete)break;
    }
    const auto tick=receiver.physical_completion_input_tick();
    std::cout<<"unaddressed OFDM moving="<<moving<<" modulated="<<modulated<<" acquired="<<receiver.progress().acquired
        <<" intervals="<<intervals<<" remaining_foreign_samples="<<second_samples
        <<" terminal_tick="<<tick.value_or(0)<<" addressed_intervals="<<addressed_intervals
        <<" addressed_bit_errors="<<addressed_errors<<'\n';
    require(receiver.progress().acquired&&intervals==first_intervals,
        "different-key waveform changed first transfer DATA evidence");
    if(modulated) {
        require(addressed->progress().acquired&&addressed_intervals>=independent_bits.size()&&
            addressed_errors*20<independent_bits.size()*physical_interval_bits,
            "independent receiver did not recover the different-key OFDM signal from identical PCM");
        require(!second_samples&&!receiver.progress().physical_complete,
            "a live different-key OFDM waveform failed to hold physical lock beyond 90 seconds");
    } else {
        require(tick&&second_samples>15*rate&&second_samples<20*rate,
            "filter-shaped noise did not complete near 90 seconds of uncertain lock");
    }
}

} // namespace

int main(int argc, char** argv) try {
    const auto option = options(argc, argv);
    if (option.reception == Reception::foreign) {
        unaddressed_grid(false,true);
    } else if (option.reception == Reception::occupied_noise) {
        unaddressed_grid(option.paths!=Paths::direct,false);
    } else if (option.reception == Reception::guards) {
        for (const auto test : {Reception::complete, Reception::no_terminal, Reception::early_eof,
                 Reception::busy_quiet, Reception::wrong_key, Reception::wrong_epoch}) transfer(option, test);
    } else if (option.reception == Reception::clean_signed_terminal) {
        clean_signed_terminal();
    } else if (option.reception == Reception::opening_display) {
        stationary_opening_display(option.preamble_reserve);
    } else if (option.security) {
        transfer(option, option.reception, *option.security);
    } else if (option.example_message) {
        for (const auto security : {Security::private_encryption, Security::amateur_zeros, Security::amateur_signature})
            transfer(option, option.reception, security);
    } else transfer(option, option.reception);
    return 0;
} catch (const std::exception& error) {
    std::cerr << "moving acoustic OFDM contract: " << error.what() << '\n';
    return 1;
}
