#include "datapump/audio.hpp"

#if defined(_WIN32)
#include <mmsystem.h>
#else
#include "alsa_stub.hpp"
#endif

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <stop_token>
#include <vector>

// Compile this same contract against the existing ALSA or WinMM stub and the
// actual audio.cpp. No device, independent converter, modem or waveform runs.
namespace {
namespace audio = datapump::audio;
unsigned assertions = 0;
void require(bool condition, const char* message) {
    ++assertions;
    if (!condition) throw std::runtime_error(message);
}
template<class F> void rejects(F&& action, const char* message) {
    bool failed = false;
    try { action(); } catch (const std::exception&) { failed = true; }
    require(failed, message);
}
std::int16_t sample(std::size_t frame, unsigned) {
    return static_cast<std::int16_t>(static_cast<int>((73 * frame + 19) % 8191) - 4095);
}

#if defined(_WIN32)
constexpr const char* backend = "WinMM_stub";
constexpr const char* device = "7";
void setup(std::vector<unsigned> rates = {48000}) {
    winmm_test::reset();
    winmm_test::state.supported_rates = std::move(rates);
    winmm_test::state.sample = sample;
}
bool started() { return winmm_test::state.started; }
std::size_t captured() { return winmm_test::state.captured; }
std::vector<unsigned> attempts() { return winmm_test::state.attempted_rates; }
void clean() {
    const auto& state = winmm_test::state;
    require(!state.opened && !state.events && !state.prepared && state.pending.empty(),
        "Native-rate WinMM capture retained device/event/buffer ownership");
}
#else
constexpr const char* backend = "ALSA_stub";
constexpr const char* device = "capture-rate-card";
void setup(std::vector<unsigned> rates = {48000}) {
    alsa_test::reset();
    auto& state = alsa_test::state;
    state.available = {device};
    state.supported_rates = std::move(rates);
    state.sample = sample;
    state.raw_capture_start = true;
    state.read_limit = 128;
}
bool started() { return alsa_test::state.capture_starts != 0; }
std::size_t captured() { return alsa_test::state.captured; }
std::vector<unsigned> attempts() {
    std::vector<unsigned> result;
    for (const auto& entry : alsa_test::state.configured) result.push_back(entry.second);
    return result;
}
void clean() {
    const auto& state = alsa_test::state;
    require(!state.live && !state.parameter_objects && state.opens == state.closes,
        "Native-rate ALSA capture retained device/parameter ownership");
}
#endif

audio::Options native_options() {
    audio::Options options;
    options.capture_rate_mode = audio::CaptureRateMode::native;
    options.minimum_hardware_rate = 44100;
    options.maximum_hardware_rate = 192000;
    return options;
}

struct Capture {
    audio::StreamFormat format;
    std::vector<float> delivered, monitored;
    std::vector<std::size_t> chunks;
    unsigned formats = 0, monitor_calls = 0;
};
Capture capture(audio::Options options, bool monitor) {
    Capture result;
    bool prepared = false;
    if (monitor) options.capture_monitor = [&](std::span<const float> input, std::uint32_t rate) {
        require(prepared && rate == result.format.hardware_rate,
            "CaptureMonitor ran before preparation or changed the hardware clock");
        ++result.monitor_calls;
        result.monitored.insert(result.monitored.end(), input.begin(), input.end());
    };
    audio::capture(6000, device, [&](std::span<const float> input) {
        require(prepared && !input.empty(), "Operating capture callback preceded format/preparation");
        result.chunks.push_back(input.size());
        result.delivered.insert(result.delivered.end(), input.begin(), input.end());
        return false;
    }, {}, [&](const audio::StreamFormat& format) {
        require(!started() && captured() == 0, "Provider capture started before its format callback completed");
        ++result.formats;
        result.format = format;
        prepared = true;
    }, options);
    require(result.formats == 1 && !result.delivered.empty(), "Capture did not publish exactly one operating format");
    clean();
    return result;
}

void native_exact_samples_and_observer() {
    setup();
    const auto plain = capture(native_options(), false);
    setup();
    const auto monitored = capture(native_options(), true);
    require(plain.format.logical_rate == 48000 && plain.format.hardware_rate == 48000,
        "Native capture exposed the requested6000 clock instead of actual48000 hardware");
    const auto& recipe = plain.format.capture_transport;
    require(recipe.kind == audio::CaptureTransportKind::fixed_nominal_audio &&
        recipe.raw_rate == 48000 && recipe.logical_rate == 48000 && !recipe.raw_zero && !recipe.logical_zero,
        "Native capture did not publish a fixed identity transport recipe");
    for (std::size_t i = 0; i < plain.delivered.size(); ++i)
        require(plain.delivered[i] == sample(i, 48000) / 32768.f,
            "Native operating callback filtered, resampled, reordered or scaled selected mono samples");
    require(plain.delivered == monitored.delivered && plain.chunks == monitored.chunks,
        "CaptureMonitor altered operating PCM or its callback boundaries");
    require(monitored.monitor_calls > 0 && monitored.monitored.size() >= monitored.delivered.size() &&
        std::equal(monitored.delivered.begin(), monitored.delivered.end(), monitored.monitored.begin()),
        "CaptureMonitor lost or transformed native selected-mono observations");
#if !defined(_WIN32)
    setup();
    alsa_test::state.supported_channels = {2};
    alsa_test::state.channel_sample = [](std::size_t i, unsigned channel, unsigned rate) {
        return channel == 0 ? sample(i, rate) : static_cast<std::int16_t>(24000);
    };
    const auto stereo = capture(native_options(), true);
    require(stereo.format.hardware_channels == 2 && stereo.format.logical_channels == 1 &&
        stereo.format.selected_capture_channel == 0 && stereo.delivered == plain.delivered,
        "Native multichannel capture changed the selected mono channel");
#endif
}

void logical_default_is_preserved() {
    require(audio::Options{}.capture_rate_mode == audio::CaptureRateMode::logical &&
        audio::Options{}.maximum_hardware_rate == 0, "Default capture mode or hardware ceiling changed");
    setup();
    const auto defaulted = capture({}, false);
    setup();
    audio::Options explicit_logical;
    explicit_logical.capture_rate_mode = audio::CaptureRateMode::logical;
    const auto explicit_result = capture(explicit_logical, true);
    require(defaulted.format.logical_rate == 6000 && defaulted.format.hardware_rate == 48000 &&
        defaulted.format.capture_transport.raw_rate == 48000 &&
        defaulted.format.capture_transport.logical_rate == 6000,
        "Default logical capture stopped preserving its requested conversion rate");
    require(defaulted.delivered == explicit_result.delivered && defaulted.chunks == explicit_result.chunks,
        "Explicit logical capture or its monitor changed default behavior");
}

void declared_hardware_interval_is_applied_before_open() {
    for (const auto hardware : {44100u, 192000u}) {
        setup({hardware});
        const auto result = capture(native_options(), false);
        require(result.format.logical_rate == hardware && result.format.hardware_rate == hardware,
            "Native capture did not admit an exact FSK hardware-rate endpoint");
        const auto tried = attempts();
        require(!tried.empty() && std::all_of(tried.begin(), tried.end(), [](unsigned rate) {
            return rate >= 44100 && rate <= 192000;
        }), "A native hardware candidate escaped the declared44100..192000 interval");
    }
    for (const auto unsupported : {8000u, 384000u}) {
        setup({unsupported});
        unsigned formats = 0, callbacks = 0;
        rejects([&] {
            audio::capture(6000, device, [&](auto) { ++callbacks; return false; }, {},
                [&](const auto&) { ++formats; }, native_options());
        }, "Out-of-range-only hardware was accepted by native capture");
        const auto tried = attempts();
        require(!formats && !callbacks && !started() && !captured() &&
            std::all_of(tried.begin(), tried.end(), [](unsigned rate) { return rate >= 44100 && rate <= 192000; }),
            "Unsupported hardware reached format/start/PCM or was attempted outside its rate interval");
        clean();
    }
    setup();
    auto reversed = native_options();
    reversed.minimum_hardware_rate = 96000;
    reversed.maximum_hardware_rate = 48000;
    rejects([&] { (void)capture(reversed, false); }, "Reversed native hardware bounds were accepted");
    require(attempts().empty() && !captured(), "Invalid hardware bounds reached device configuration");
    clean();
}

void preparation_failure_and_cancellation_do_not_start_capture() {
    for (const bool cancel : {false, true}) {
        setup();
        std::stop_source stop;
        unsigned formats = 0, callbacks = 0, monitors = 0;
        auto options = native_options();
        options.capture_monitor = [&](auto, auto) { ++monitors; };
        rejects([&] {
            audio::capture(6000, device, [&](auto) { ++callbacks; return false; }, stop.get_token(),
                [&](const auto&) {
                    ++formats;
                    require(!started() && !captured(), "Preparation was invoked after capture had started");
                    if (cancel) stop.request_stop();
                    else throw std::runtime_error("intentional receiver preparation failure");
                }, options);
        }, "Failed/cancelled receiver preparation returned successful capture");
        require(formats == 1 && !callbacks && !monitors && !started() && !captured(),
            "Failed/cancelled preparation still started or delivered capture data");
        clean();
    }
    for (unsigned mode = 0; mode < 3; ++mode) {
        setup();
        auto options = native_options();
        if (mode == 0) options.follow_system_clock = true;
        if (mode == 1) {
            options.continuous_clock.emplace();
            options.continuous_clock_report = [](const auto&) {};
        }
        if (mode == 2) {
            options.maximum_timing_rate_correction = 1.e-4;
            options.timing_stop_duration_seconds = .1;
        }
        // These values are otherwise valid for playback. Capture-only mode
        // restrictions must not leak into generic option-value validation;
        // provider clock capability is a separate contract.
        bool generic_values_valid = true;
        try { audio::validate_option_values(options); }
        catch (const std::exception&) { generic_values_valid = false; }
        require(generic_values_valid, "Valid playback option values were rejected by a capture-only restriction");
        rejects([&] { audio::validate_capture_options(options); },
            "Capture-specific validation accepted native capture with an adjustable clock");
        rejects([&] { (void)capture(options, false); }, "Native capture admitted an adjustable transport");
        require(attempts().empty() && !captured(), "Invalid native timing policy opened capture hardware");
        clean();
    }
}

void finite_record_uses_the_actual_clock_before_start() {
    constexpr double duration = .002;
    constexpr std::size_t actual_frames = 96;
    setup();
    bool prepared = false;
    const auto recorded = audio::record(duration, 6000, device, actual_frames * sizeof(float), {},
        [&](const auto& format) {
            require(format.logical_rate == 48000 && !started() && !captured(),
                "Finite native record prepared against the wrong clock or after start");
            prepared = true;
        }, native_options());
    require(prepared && recorded.size() == actual_frames,
        "Finite native record used requested logical rate for its physical duration");
    for (std::size_t i = 0; i < recorded.size(); ++i)
        require(recorded[i] == sample(i, 48000) / 32768.f, "Finite native record changed actual hardware samples");
    clean();
    setup();
    rejects([&] {
        (void)audio::record(duration, 6000, device, (actual_frames - 1) * sizeof(float), {}, {}, native_options());
    }, "Native record ignored the actual-rate memory quota");
    require(!started() && !captured(), "Native record discovered its actual-rate quota only after provider start");
    clean();
}
}

int main() {
    try {
        native_exact_samples_and_observer();
        logical_default_is_preserved();
        declared_hardware_interval_is_applied_before_open();
        preparation_failure_and_cancellation_do_not_start_capture();
        finite_record_uses_the_actual_clock_before_start();
        std::cout << "Native capture backend contract passed: backend=" << backend << " assertions=" << assertions << '\n';
    } catch (const std::exception& error) {
        std::cerr << "Native capture backend contract failed: backend=" << backend << " assertions=" << assertions
            << " reason=" << error.what() << '\n';
        return 1;
    }
}
