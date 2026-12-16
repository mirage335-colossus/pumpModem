#pragma once

#include "datapump/execution_resources.hpp"
#include "datapump/matrix/modem.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace datapump::matrix::detail {

struct LongDiffuseDevicePlan;

// Applies an unscaled forward FFT to each aperture. Ordinary apertures
// have 1024 bins, and coded MFSK apertures have 256 bins. A false result means
// no physical Vulkan projection was completed; callers may discard the input.
class ProjectionDevice {
public:
    ~ProjectionDevice();
    ProjectionDevice(const ProjectionDevice&) = delete;
    ProjectionDevice& operator=(const ProjectionDevice&) = delete;

    bool project(std::span<Sample> apertures, std::string& route_device, std::string& error,
                 unsigned fft_bins = 1024);
    // One to sixteen complete 16-cell checkpoints. Each cell has 512 raw
    // samples. Return exactly 1024 modular power deltas per checkpoint.
    // The raw input and output remain unchanged if the assignment fails.
    // requires_reference distinguishes data-dependent conditioning from a
    // failed or unavailable adapter. The next assignment remains eligible.
    bool project_long(std::span<const Sample> input, std::span<std::uint32_t> increments,
                      bool tensor, std::string& route_device, std::string& error,
                      bool* requires_reference = nullptr, const LongDiffuseDevicePlan* diffuse = nullptr);
    bool supports_long_tensor() const noexcept;
    bool supports_long_diffuse() const noexcept;
    std::optional<std::array<std::uint8_t, 16>> device_uuid() const;

private:
    struct Impl;
    explicit ProjectionDevice(std::unique_ptr<Impl>);
    std::unique_ptr<Impl> impl_;
    friend std::shared_ptr<ProjectionDevice> make_projection_device(
        std::string& error, std::optional<unsigned> physical_index);
};

// Reuses a backend only while at least one receiver owns it. The returned
// handle must be stored by the Receiver so Vulkan is torn down with it.
std::shared_ptr<ProjectionDevice> make_projection_device(
    std::string& error, std::optional<unsigned> physical_index = {});

struct ProjectionAssignment {
    std::array<std::uint8_t, 16> uuid;
    std::string name;
    std::size_t rows;
    double seconds;
    std::optional<execution::PciAddress> pci_address = {};
};

// Receiver-owned routing and timing for the existing FFT primitive. The
// caller supplies the number of available coordinators, including itself.
class ProjectionPool {
public:
    explicit ProjectionPool(unsigned adapter_limit, unsigned adapter_rotation = 0);
    ~ProjectionPool();
    ProjectionPool(const ProjectionPool&) = delete;
    ProjectionPool& operator=(const ProjectionPool&) = delete;

    bool ready() const noexcept;
    bool has_rolling_fft_adapter() const noexcept;
    bool has_rolling_tensor_adapter() const noexcept;
    void retire_rolling_tensor(const std::array<std::uint8_t, 16>& uuid);
    void retire_rolling_diffuse(const std::array<std::uint8_t, 16>& uuid);
    // On failure, discard all apertures. A device can fail after replacing
    // some rows, so retries need the caller's original samples.
    bool project(std::span<Sample> apertures, std::string& route_device, std::string& error,
                 std::vector<ProjectionAssignment>& assignments, unsigned coordinators, unsigned fft_bins = 1024);
    // Shard samples and results only on complete checkpoints. False means
    // every candidate increment must be discarded before retrying on CPU.
    bool project_long(std::span<const Sample> input, std::span<std::uint32_t> increments,
                      bool tensor, std::string& route_device, std::string& error,
                      std::vector<ProjectionAssignment>& assignments, unsigned coordinators,
                      bool* requires_reference = nullptr, const LongDiffuseDevicePlan* diffuse = nullptr);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::matrix::detail
