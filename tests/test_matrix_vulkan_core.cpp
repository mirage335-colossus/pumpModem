#include "vulkan_core.hpp"
#include "matrix/score_mfsk_shader.hpp"
#include "matrix/vulkan_shader.hpp"

#include <atomic>
#include <charconv>
#include <complex>
#include <iostream>
#include <numbers>

namespace {
namespace vk = datapump::gpu::vulkan;

template<class Error = datapump::Error, class Run>
void rejects(Run run, const char* message) {
    bool rejected = false;
    try { run(); } catch (const Error&) { rejected = true; }
    vk::require(rejected, message);
}

void arithmetic_contract() {
    vk::require(vk::add(SIZE_MAX - 1, 1) == SIZE_MAX && vk::mul(SIZE_MAX, 0) == 0 &&
        vk::narrow(UINT32_MAX) == UINT32_MAX && vk::ceil_div(17, 8) == 3,
        "Matrix Vulkan changed exact workspace or index arithmetic");
    rejects<vk::ReceiverWorkspaceError>([] { (void)vk::add(SIZE_MAX, 1); },
        "Matrix Vulkan accepted overflowing workspace addition");
    rejects<vk::ReceiverWorkspaceError>([] { (void)vk::mul(SIZE_MAX, 2); },
        "Matrix Vulkan accepted overflowing workspace multiplication");
    if constexpr (SIZE_MAX > UINT32_MAX)
        rejects([] { (void)vk::narrow(std::size_t{UINT32_MAX} + 1); },
            "Matrix Vulkan truncated an oversized dispatch index");
    vk::require(vk::lut_upload_bytes(4096, true) == 2 * vk::lut_upload_bytes(4096, false),
        "Matrix Vulkan FP64 lookup-table bound does not scale with element size");
}

constexpr std::string_view products_shader = R"glsl(#version 450
layout(local_size_x=256) in;
layout(set=0,binding=0,std430) readonly buffer A { vec2 a[]; };
layout(set=0,binding=1,std430) readonly buffer B { vec2 b[]; };
layout(set=0,binding=2,std430) writeonly buffer C { vec2 c[]; };
layout(push_constant) uniform Shape { uint count; } shape;
void main() {
    uint i=gl_GlobalInvocationID.x;
    if(i>=shape.count) return;
    c[i]=vec2(a[i].x*b[i].x+a[i].y*b[i].y, a[i].x*b[i].y-a[i].y*b[i].x);
}
)glsl";

void pipelines_and_cancellation(const std::shared_ptr<vk::Shared>& shared) {
    constexpr unsigned pipeline_count = 9;
    constexpr unsigned rows = 1024;
    vk::Context context(shared, {pipeline_count, pipeline_count * vk::maximum_bindings});
    const auto binary = datapump::matrix::detail::compile_vulkan_shader(products_shader);
    std::array<std::unique_ptr<vk::Pipeline>, pipeline_count> pipelines;
    for (auto& p : pipelines)
        p = std::make_unique<vk::Pipeline>(context, binary, vk::maximum_bindings, sizeof(unsigned));
    rejects([&] { vk::Pipeline too_wide(context, binary, vk::maximum_bindings + 1, sizeof(unsigned)); },
        "Matrix Vulkan accepted a descriptor count beyond its fixed binding bound");
    vk::Buffer a(context, rows * sizeof(vk::FloatComplex)), b(context, rows * sizeof(vk::FloatComplex));
    vk::Buffer c(context, rows * sizeof(vk::FloatComplex), true);
    std::array<std::unique_ptr<vk::Buffer>, vk::maximum_bindings - 3> unused;
    for (auto& buffer : unused) buffer = std::make_unique<vk::Buffer>(context, 16);
    const std::array<vk::Buffer*, vk::maximum_bindings> bindings{
        &a, &b, &c, unused[0].get(), unused[1].get(), unused[2].get()};
    rejects([&] { context.bind(*pipelines.back(), std::span(bindings).first(3)); },
        "Matrix Vulkan accepted fewer descriptors than the pipeline layout");
    context.bind(*pipelines.back(), bindings);
    auto* av = static_cast<vk::FloatComplex*>(a.mapped);
    auto* bv = static_cast<vk::FloatComplex*>(b.mapped);
    for (unsigned i = 0; i < rows; ++i) {
        av[i] = {static_cast<float>(std::sin(.37 * i)), static_cast<float>(std::cos(.11 * i))};
        bv[i] = {static_cast<float>(std::cos(.23 * i + 1)), static_cast<float>(std::sin(.53 * i))};
    }
    const auto dispatch = [&](vk::Receipt& receipt) {
        context.dispatch(*pipelines.back(), rows, vk::ceil_div(rows, 256), receipt);
    };
    std::stop_source cancelled;
    cancelled.request_stop();
    rejects([&] { context.run(cancelled.get_token(), dispatch); },
        "Matrix Vulkan accepted an already cancelled submission");
    vk::require(!context.submitted && context.receipt().synchronizations == 0,
        "Matrix Vulkan credited a cancelled, unsubmitted command");
    context.submit({}, dispatch);
    rejects([&] { context.submit({}, dispatch); },
        "Matrix Vulkan accepted a second command while its first remained pending");
    context.finish({});
    const auto* cv = static_cast<const vk::FloatComplex*>(c.mapped);
    for (unsigned i = 0; i < rows; ++i) {
        const float real = av[i].real * bv[i].real + av[i].imag * bv[i].imag;
        const float imag = av[i].real * bv[i].imag - av[i].imag * bv[i].real;
        vk::require(std::abs(cv[i].real - real) <= 1e-6 && std::abs(cv[i].imag - imag) <= 1e-6,
            "Matrix Vulkan six-binding pipeline differs from independent product arithmetic");
    }
    const auto completed = context.receipt();
    vk::require(completed.executed && completed.synchronizations == 1 && completed.vulkan_dispatches == 1 &&
        completed.vulkan_timed_submissions == (context.timestamps ? 1u : 0u) &&
        std::isfinite(completed.vulkan_device_command_seconds),
        "Matrix Vulkan lost device execution or timing credit");
    // A late cancellation must wait for the device before returning its buffers.
    context.submit({}, dispatch);
    rejects([&] { context.finish(cancelled.get_token()); },
        "Matrix Vulkan failed to report cancellation after draining an accepted command");
    vk::require(!context.submitted && context.receipt().synchronizations == 2,
        "Matrix Vulkan cancellation left a command pending or lost completed work");
    const auto allocated = context.allocated;
    rejects<vk::ReceiverWorkspaceError>([&] {
        vk::Buffer oversized(context, std::size_t{shared->properties.limits.maxStorageBufferRange} + 1);
    }, "Matrix Vulkan allocated beyond the storage-buffer limit");
    vk::require(context.allocated == allocated,
        "Matrix Vulkan charged a buffer rejected before allocation");
}

template<class Scalar, class Packed>
void fft_round_trip(const std::shared_ptr<vk::Shared>& shared, unsigned rows, double tolerance) {
    constexpr unsigned batches = 2;
    const auto samples = rows * batches;
    vk::Context context(shared);
    vk::Buffer data(context, samples * sizeof(Packed), true), temporary(context, samples * sizeof(Packed));
    const auto initial = context.allocated;
    const bool fp64 = sizeof(Scalar) == sizeof(double);
    const auto quote = vk::lut_quote(*shared, rows, fp64);
    vk::require(quote.has_value(), "Matrix Vulkan declined a small lookup-table quote");
    std::vector<std::complex<Scalar>> input(samples);
    auto* values = static_cast<Packed*>(data.mapped);
    for (unsigned i = 0; i < samples; ++i) {
        input[i] = {Scalar(std::sin(.013 * i * i + .5)), Scalar(std::cos(.7 * i) - .25)};
        values[i] = {input[i].real(), input[i].imag()};
    }
    vk::FftWork work;
    {
        auto forward = context.make_plan(rows, batches, false, data, temporary, {}, true, fp64);
        auto inverse = context.make_plan(rows, batches, true, data, temporary, {}, true, fp64);
        vk::require(forward->lut_charge == *quote && inverse->lut_charge == *quote &&
            context.allocated == initial + 2 * *quote,
            "Matrix Vulkan omitted a live FFT lookup-table reservation");
        context.run({}, [&](vk::Receipt&) { context.append(*forward, rows, batches, false, work); });
        long double output_power = 0;
        double error = 0;
        for (unsigned batch = 0; batch < batches; ++batch)
            for (unsigned k = 0; k < rows; ++k) {
                std::complex<long double> expected{};
                for (unsigned n = 0; n < rows; ++n) {
                    const long double angle = -2 * std::numbers::pi_v<long double> * ((k * n) % rows) / rows;
                    expected += std::complex<long double>(input[batch * rows + n]) *
                        std::complex<long double>(std::cos(angle), std::sin(angle));
                }
                output_power += std::norm(expected);
                const auto got = values[batch * rows + k];
                vk::require(std::isfinite(got.real) && std::isfinite(got.imag),
                    "Matrix Vulkan FFT returned a nonfinite value");
                error = std::max(error, double(std::abs(std::complex<long double>(got.real, got.imag) - expected)));
            }
        vk::require(error / std::sqrt(output_power / samples) < tolerance,
            "Matrix Vulkan FFT differs from the independently reduced host DFT");
        context.run({}, [&](vk::Receipt&) { context.append(*inverse, rows, batches, true, work); });
        double input_power = 0;
        error = 0;
        for (unsigned i = 0; i < samples; ++i) {
            input_power += std::norm(input[i]);
            vk::require(std::isfinite(values[i].real) && std::isfinite(values[i].imag),
                "Matrix Vulkan inverse FFT returned a nonfinite value");
            error = std::max(error, double(std::abs(std::complex<Scalar>(values[i].real, values[i].imag) - input[i])));
        }
        vk::require(error / std::sqrt(input_power / samples) < tolerance,
            "Matrix Vulkan normalized inverse failed to restore its source");
    }
    vk::require(context.allocated == initial && work.forward_ffts == batches && work.inverse_ffts == batches &&
        work.fft_rows == 2 * samples && work.fft_row_stages == 2 * samples * std::bit_width(rows - 1),
        "Matrix Vulkan FFT work or lookup-table lifetime differs from its geometry");
    const auto lookups = context.receipt();
    vk::require(lookups.vulkan_fft_cache_hits + lookups.vulkan_fft_cache_misses == 2,
        "Matrix Vulkan FFT plans bypassed serialized-cache accounting");
}

template<class Ready>
void wait_until(Ready ready, const char* message) {
    const auto until = vk::Clock::now() + std::chrono::seconds(3);
    while (!ready() && vk::Clock::now() < until) std::this_thread::yield();
    vk::require(ready(), message);
}

void lease_queue(const std::shared_ptr<vk::Shared>& shared) {
    shared->initialize_workspace();
    const auto limit = shared->receipt().vulkan_shared_workspace_limit_bytes;
    vk::require(limit >= vk::mib, "Matrix Vulkan could not admit a bounded lease fixture");
    shared->acquire(limit, {});
    std::atomic<unsigned> entered{0};
    std::jthread first([&](std::stop_token stop) {
        try {
            shared->acquire(limit, stop);
            entered.store(1);
            while (entered.load() == 1 && !stop.stop_requested()) std::this_thread::yield();
            shared->release_lease(limit);
        } catch (const datapump::Error&) {}
    });
    wait_until([&] { return shared->receipt().vulkan_waiting_sessions == 1; },
        "Matrix Vulkan failed to queue a blocked lease owner");
    std::atomic<bool> successor_entered{false};
    std::jthread successor([&](std::stop_token stop) {
        try {
            shared->acquire(limit / 2, stop);
            successor_entered.store(true);
            shared->release_lease(limit / 2);
        } catch (const datapump::Error&) {}
    });
    wait_until([&] { return shared->receipt().vulkan_waiting_sessions == 2; },
        "Matrix Vulkan failed to queue the FIFO successor");
    vk::require(!shared->try_acquire(1), "Matrix Vulkan optional lease passed a queued owner");
    shared->release_lease(limit);
    wait_until([&] { return entered.load() == 1; }, "Matrix Vulkan failed to resume a waiting owner");
    vk::require(!successor_entered.load() && shared->receipt().vulkan_waiting_sessions == 1,
        "Matrix Vulkan resumed a later smaller owner ahead of the oldest full-size lease");
    entered.store(2);
    first.join();
    successor.join();
    vk::require(successor_entered.load(), "Matrix Vulkan failed to resume the FIFO successor");
    shared->acquire(limit, {});
    std::jthread cancelled([&](std::stop_token stop) {
        try { shared->acquire(limit / 2, stop); shared->release_lease(limit / 2); }
        catch (const datapump::Error&) {}
    });
    wait_until([&] { return shared->receipt().vulkan_waiting_sessions == 1; },
        "Matrix Vulkan failed to queue a cancellation fixture");
    cancelled.request_stop();
    cancelled.join();
    shared->release_lease(limit);
    const auto after = shared->receipt();
    vk::require(after.vulkan_leased_bytes == 0 && after.vulkan_waiting_sessions == 0,
        "Matrix Vulkan cancellation retained a lease or a queue entry");
    vk::require(shared->try_acquire(1), "Matrix Vulkan cancellation blocked later optional owners");
    shared->release_lease(1);
}
} // namespace

int main(int argc, char** argv) {
    try {
        arithmetic_contract();
        if (argc == 2 && std::string_view(argv[1]) == "--plan") {
            using namespace datapump::matrix::detail;
            vk::require(!compile_vulkan_shader(score_mfsk_shader).empty(),
                        "Matrix Vulkan MFSK scorer did not compile");
            std::cout << "Matrix Vulkan workspace, index and MFSK shader contracts passed\n";
            return 0;
        }
        unsigned index = 0;
        if (argc > 2) throw datapump::Error("Expected an optional physical Vulkan device index");
        if (argc == 2) {
            const std::string_view value(argv[1]);
            const auto parsed = std::from_chars(value.data(), value.data() + value.size(), index);
            vk::require(parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size(),
                "Invalid physical Vulkan device index");
        }
        auto shared = std::make_shared<vk::Shared>(vk::DeviceOptions{index, 32 * vk::mib});
        pipelines_and_cancellation(shared);
        fft_round_trip<float, vk::FloatComplex>(shared, 256, 1e-5);
        if (!shared->host_scoring) fft_round_trip<double, vk::DoubleComplex>(shared, 64, 1e-13);
        vk::require(shared->receipt().reserved_bytes == 0 && shared->receipt().vulkan_active_sessions == 0,
            "Matrix Vulkan retained session allocations after completion");
        lease_queue(shared);
        std::cout << "Matrix Vulkan core passed on " << shared->properties.deviceName << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
