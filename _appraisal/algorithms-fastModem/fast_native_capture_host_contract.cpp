#include "datapump/host/audio.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <future>
#include <iostream>
#include <semaphore>
#include <stdexcept>
#include <stop_token>
#include <thread>
#include <vector>

// Actual host endpoint lifecycle, with no browser/device or modem DSP. Gates
// establish ordering; deadlines only prevent a broken lifecycle hanging CI.
namespace {
namespace audio = datapump::audio;
using Endpoint = datapump::host::AudioEndpoint;
using namespace std::chrono_literals;
std::atomic<unsigned> assertions{0};
void require(bool condition, const char* message) {
    ++assertions;
    if (!condition) throw std::runtime_error(message);
}
template<class F> void rejects(F&& action, const char* message) {
    bool failed = false;
    try { action(); } catch (const std::exception&) { failed = true; }
    require(failed, message);
}

class Task {
public:
    template<class F> Task(F action, std::function<void()> cleanup) : cleanup_(std::move(cleanup)) {
        std::packaged_task<void()> task(std::move(action));
        done_ = task.get_future();
        thread_ = std::thread(std::move(task));
    }
    ~Task() {
        cleanup_();
        if (thread_.joinable()) thread_.join();
    }
    void finish() {
        if (done_.wait_for(3s) != std::future_status::ready) {
            cleanup_();
            throw std::runtime_error("Host capture fixture exceeded its completion watchdog");
        }
        done_.get();
        thread_.join();
    }
private:
    std::function<void()> cleanup_;
    std::future<void> done_;
    std::thread thread_;
};

Endpoint::Event start_event(Endpoint& endpoint) {
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    while (std::chrono::steady_clock::now() < deadline) {
        for (const auto& event : endpoint.take_events())
            if (event.kind == Endpoint::Kind::capture_start) return event;
        std::this_thread::sleep_for(1ms);
    }
    throw std::runtime_error("Host capture fixture did not publish its start event");
}
bool has_start(const std::vector<Endpoint::Event>& events) {
    return std::any_of(events.begin(), events.end(), [](const auto& event) {
        return event.kind == Endpoint::Kind::capture_start;
    });
}
audio::Options native_options() {
    audio::Options options;
    options.capture_rate_mode = audio::CaptureRateMode::native;
    options.minimum_hardware_rate = 44100;
    options.maximum_hardware_rate = 192000;
    return options;
}
std::vector<float> samples(std::size_t count) {
    std::vector<float> result(count);
    for (std::size_t i = 0; i < count; ++i)
        result[i] = float(static_cast<int>((11 * i + 7) % 127) - 63) / 128.f;
    return result;
}
void identity(const audio::StreamFormat& format, std::uint32_t rate) {
    require(format.logical_rate == rate && format.hardware_rate == rate &&
        format.capture_transport.kind == audio::CaptureTransportKind::fixed_nominal_audio &&
        format.capture_transport.raw_rate == rate && format.capture_transport.logical_rate == rate &&
        !format.capture_transport.raw_zero && !format.capture_transport.logical_zero,
        "Host native capture lost actual-rate identity transport");
}

void format_preparation_precedes_provider_start() {
    Endpoint endpoint;
    endpoint.configure(1, 48000);
    std::binary_semaphore entered(0), release(0);
    std::atomic<bool> released{false}, prepared{false};
    const auto open_gate = [&] { if (!released.exchange(true)) release.release(); };
    const auto input = samples(193);
    std::vector<float> operating, monitored, fresh;
    Task task([&] {
        endpoint.capture(6000, [&](std::span<const float> chunk) {
            require(prepared, "Operating host callback preceded receiver preparation");
            operating.insert(operating.end(), chunk.begin(), chunk.end());
            return false;
        }, {}, [&](const auto& format) {
            identity(format, 48000);
            entered.release();
            require(release.try_acquire_for(3s), "Receiver-preparation gate was not released");
            prepared = true;
        }, [&](std::span<const float> chunk, std::uint32_t rate) {
            require(prepared && rate == 48000, "Host monitor preceded preparation or changed hardware rate");
            monitored.insert(monitored.end(), chunk.begin(), chunk.end());
        }, [&](std::span<const float> chunk, std::uint32_t rate) {
            require(prepared && rate == 48000, "Fresh-input observer preceded native preparation");
            fresh.insert(fresh.end(), chunk.begin(), chunk.end());
        }, native_options());
    }, [&] { open_gate(); endpoint.close(); });
    require(entered.try_acquire_for(3s), "Host did not enter actual-rate preparation");
    require(!has_start(endpoint.take_events()) && operating.empty() && monitored.empty() && fresh.empty(),
        "Host started its provider or delivered samples while receiver preparation was blocked");
    open_gate();
    const auto start = start_event(endpoint);
    require(start.rate == 48000 && prepared, "Host start advertised the requested logical rate or preceded preparation");
    endpoint.capture_samples(1, start.stream, 0, input);
    task.finish();
    require(operating == input && monitored == input && fresh == input,
        "Host native operating/observer callbacks changed, omitted or duplicated selected mono samples");
    const auto finished = endpoint.take_events();
    require(std::count_if(finished.begin(), finished.end(), [](const auto& event) {
        return event.kind == Endpoint::Kind::capture_stop;
    }) == 1, "Host capture did not retire exactly one started provider subscription");
}

struct CaptureResult { audio::StreamFormat format; std::vector<float> output; };
CaptureResult run(Endpoint& endpoint, audio::Options options, std::uint32_t hardware) {
    CaptureResult result;
    const auto input = samples(4096);
    Task task([&] {
        endpoint.capture(6000, [&](std::span<const float> chunk) {
            result.output.assign(chunk.begin(), chunk.end());
            return false;
        }, {}, [&](const auto& format) { result.format = format; }, {}, {}, options);
    }, [&] { endpoint.close(); });
    const auto start = start_event(endpoint);
    require(start.rate == hardware, "Host start lost its configured hardware rate");
    endpoint.capture_samples(1, start.stream, 0, input);
    task.finish();
    require(!result.output.empty(), "Host capture delivered no operating samples");
    return result;
}

void logical_default_and_native_rate_bounds() {
    Endpoint default_endpoint;
    default_endpoint.configure(1, 48000);
    const auto defaulted = run(default_endpoint, {}, 48000);
    Endpoint explicit_endpoint;
    explicit_endpoint.configure(1, 48000);
    audio::Options logical;
    logical.capture_rate_mode = audio::CaptureRateMode::logical;
    const auto explicit_logical = run(explicit_endpoint, logical, 48000);
    require(defaulted.format.logical_rate == 6000 && defaulted.format.hardware_rate == 48000 &&
        defaulted.output == explicit_logical.output,
        "Host default capture no longer matches explicit logical-rate conversion");
    for (const auto rate : {44100u, 192000u}) {
        Endpoint endpoint;
        endpoint.configure(1, rate);
        const auto result = run(endpoint, native_options(), rate);
        identity(result.format, rate);
        const auto input = samples(4096);
        require(result.output.size() <= input.size() &&
            std::equal(result.output.begin(), result.output.end(), input.begin()),
            "Host native endpoint-rate capture transformed its actual samples");
    }
    for (const auto rate : {8000u, 192000u}) {
        Endpoint endpoint;
        endpoint.configure(1, rate);
        auto options = native_options();
        // Both configured rates are valid host inputs. The upper case must
        // reach capture's tighter ceiling rather than fail during configure.
        if (rate == 192000) options.maximum_hardware_rate = 96000;
        unsigned callbacks = 0, formats = 0;
        rejects([&] {
            endpoint.capture(6000, [&](auto) { ++callbacks; return false; }, {},
                [&](const auto&) { ++formats; }, {}, {}, options);
        }, "Host accepted an actual rate outside its declared FSK interval");
        require(!callbacks && !formats && !has_start(endpoint.take_events()),
            "Rejected host hardware reached preparation, provider start or PCM");
    }
}

void failed_format_releases_capture_ownership() {
    Endpoint endpoint;
    endpoint.configure(1, 48000);
    unsigned callbacks = 0;
    rejects([&] {
        endpoint.capture(6000, [&](auto) { ++callbacks; return false; }, {},
            [](const auto&) { throw std::runtime_error("intentional native preparation failure"); },
            {}, {}, native_options());
    }, "Failed host receiver preparation returned successful capture");
    require(!callbacks && !has_start(endpoint.take_events()),
        "Failed host preparation started a provider or delivered PCM");
    const auto recovered = run(endpoint, native_options(), 48000);
    identity(recovered.format, 48000);
}

void stop_and_close_are_capture_failures() {
    for (const bool close : {false, true}) {
        Endpoint endpoint;
        endpoint.configure(1, 48000);
        std::stop_source stop;
        unsigned callbacks = 0, formats = 0;
        rejects([&] {
            endpoint.capture(6000, [&](auto) { ++callbacks; return false; }, stop.get_token(),
                [&](const auto&) {
                    ++formats;
                    if (close) endpoint.close();
                    else stop.request_stop();
                }, {}, {}, native_options());
        }, "Host preparation cancellation/close returned successful capture");
        require(formats == 1 && !callbacks && !has_start(endpoint.take_events()),
            "Cancelled/closed host preparation still started capture");
    }
    for (unsigned terminal = 0; terminal < 3; ++terminal) {
        Endpoint endpoint;
        endpoint.configure(1, 48000);
        std::stop_source stop;
        std::atomic<unsigned> callbacks{0};
        Task task([&] {
            rejects([&] {
                endpoint.capture(6000, [&](auto) { ++callbacks; return true; }, stop.get_token(),
                    [](const auto& format) { identity(format, 48000); }, {}, {}, native_options());
            }, "Stopped/closed/interrupted host capture returned successful input completion");
        }, [&] { stop.request_stop(); endpoint.close(); });
        (void)start_event(endpoint);
        if (terminal == 0) stop.request_stop();
        if (terminal == 1) endpoint.close();
        if (terminal == 2) endpoint.interrupted(1, "deterministic provider end without modem evidence");
        task.finish();
        require(callbacks == 0, "Provider termination manufactured a final modem sample block");
    }
    // These are provider outcomes only. A modem's physical-completion state
    // is tested through its own canonical receiver; none is inferred here.
}
}

int main() {
    try {
        format_preparation_precedes_provider_start();
        logical_default_and_native_rate_bounds();
        failed_format_releases_capture_ownership();
        stop_and_close_are_capture_failures();
        std::cout << "Native host capture contract passed: assertions=" << assertions.load() << '\n';
    } catch (const std::exception& error) {
        std::cerr << "Native host capture contract failed: assertions=" << assertions.load()
            << " reason=" << error.what() << '\n';
        return 1;
    }
}
