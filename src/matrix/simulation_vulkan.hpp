#pragma once

#include "datapump/matrix/receiver.hpp"
#include "datapump/matrix/carrier.hpp"
#include "matrix/fractional.hpp"

#include <memory>
#include <optional>
#include <stop_token>
#include <string>

namespace datapump::matrix::detail {

struct MatrixVulkanAdapter;

inline constexpr std::size_t simulation_vulkan_block_samples = 4096;
inline constexpr std::size_t simulation_vulkan_maximum_samples = 1u << 20;
inline constexpr std::size_t simulation_vulkan_maximum_ray_knots = (1u << 19) + 64;
// Leave room for rounding the interpolation center and applying its taps
// while every integer sample coordinate is still exactly representable.
inline constexpr std::uint64_t simulation_vulkan_coordinate_limit = std::uint64_t{1} << 53;
inline constexpr auto simulation_vulkan_maximum_source_samples =
    simulation_vulkan_coordinate_limit - 2 * fractional_support_samples;
inline constexpr std::uint32_t simulation_muted_tone = 0xffffffffu;
// Receiver-side synthetic obstruction preserves the underlying transmitted
// tone, so neighboring emitted transitions do not acquire a quiet-slot fade.
inline constexpr std::uint32_t simulation_outage_flag = std::uint32_t{1} << 31;
inline constexpr std::size_t simulation_vulkan_maximum_carrier_records = 1024;
inline constexpr std::size_t simulation_vulkan_maximum_carrier_quiet = 512;
// A maximal receive batch, 1000 ppm source-clock stretch, the maximum
// 0.5-second delay at 32 kHz, and alignment/interpolation support.
inline constexpr std::size_t simulation_vulkan_maximum_source_phase_cells =
    (simulation_vulkan_maximum_samples + simulation_vulkan_maximum_samples / 1000 + 16000 +
     2 * fractional_support_samples + cell_samples - 1) / cell_samples + 2;

// Phase radians at the start of a source cell, followed by the linear and
// quadratic coefficients in source samples measured from that start.
using SimulationSourcePhase = std::array<double, 3>;

struct SimulationVulkanSource {
    std::uint64_t extent, tone_samples;
    // Each selected tone packs position in the low nine bits and phase above.
    // The reserved simulation_muted_tone value emits silence for the visit.
    std::span<const std::uint32_t> tones;
    std::span<const std::complex<double>> phases;
    std::span<const std::array<std::complex<double>, interpolation_phases>> response;
    bool restart_phase = false;
    const CarrierWaveform* carrier = nullptr;
    std::uint64_t carrier_first_sample = 0;
    std::span<const std::pair<std::uint64_t, std::uint64_t>> carrier_quiet = {};
    // Coded MFSK uses continuous-frequency transitions and finite-train fades.
    bool smooth_tones = false;
    // Tight-margin plans can opt down to the original 1.5 ms phase glide.
    // Keep adaptive support enabled for simulations unless the profile opts out.
    bool mfsk_adaptive_glide = true;
};

struct SimulationVulkanChannel {
    enum Model { flat, diffuse_static, diffuse };
    double iq_rate, arrival, delay_samples, support_end, noise_variance;
    Model model = flat;
    std::complex<double> static_direct{}, static_delayed{};
    bool phase_staging = true;
};

struct SimulationVulkanBlock {
    std::array<double, 4> clock, carrier;
    std::uint32_t source_finished;
    std::uint32_t padding = 0;
};

struct SimulationVulkanRay {
    double origin = 0, rate = 0;
    std::int64_t first = 0;
    std::array<double, 4> covariance{};
    std::span<const double> knots;
};

struct SimulationVulkanBatch {
    std::size_t first_sample;
    std::span<const SimulationVulkanBlock> blocks;
    // The host supplies oscillator diffusion in chronological order. Empty
    // means disabled. Ray order is direct I/Q, then delayed I/Q.
    std::span<const double> phase;
    std::array<SimulationVulkanRay, 4> rays;
    // Two AES-CTR draws per complex sample. The host retains the AES key.
    std::span<const std::uint8_t> entropy;
    // Table origin is an absolute transmitter sample aligned to cell_samples.
    std::uint64_t source_phase_first = 0;
    std::span<const SimulationSourcePhase> source_phase = {};
};

class SimulationVulkanDevice {
public:
    ~SimulationVulkanDevice();
    SimulationVulkanDevice(const SimulationVulkanDevice&) = delete;
    SimulationVulkanDevice& operator=(const SimulationVulkanDevice&) = delete;

    std::optional<std::array<std::uint8_t, 16>> device_uuid() const;
    SimulationAdapterWork::Memory memory() const;
    std::size_t host_staging_bytes() const;
    // Non-reentrant per renderer. A failed assignment never modifies
    // output and can be rendered by the existing CPU path.
    bool render(const SimulationVulkanBatch&, std::span<Sample> output, std::stop_token, std::string& error,
                SimulationWork::VulkanStages* stages = nullptr);

private:
    struct Impl;
    explicit SimulationVulkanDevice(std::unique_ptr<Impl>);
    std::unique_ptr<Impl> impl_;
    friend std::unique_ptr<SimulationVulkanDevice> make_simulation_vulkan_device(
        const MatrixVulkanAdapter&, const SimulationVulkanSource&, const SimulationVulkanChannel&, std::string&, bool*);
};

std::unique_ptr<SimulationVulkanDevice> make_simulation_vulkan_device(
    const MatrixVulkanAdapter&, const SimulationVulkanSource&, const SimulationVulkanChannel&,
    std::string& error, bool* workspace_busy = nullptr);

} // namespace datapump::matrix::detail
