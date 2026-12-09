#pragma once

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

// Applies the unscaled forward 1024-bin FFT to each aperture. Each aperture
// consists of 512 complex samples followed by 512 zeros. A false result means
// no physical Vulkan projection was completed; callers may discard the input.
class ProjectionDevice {
public:
    ~ProjectionDevice();
    ProjectionDevice(const ProjectionDevice&) = delete;
    ProjectionDevice& operator=(const ProjectionDevice&) = delete;

    bool project(std::span<Sample> apertures, std::string& route_device, std::string& error);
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
};

// Receiver-owned routing and timing for the existing FFT primitive. The
// caller supplies the number of available coordinators, including itself.
class ProjectionPool {
public:
    explicit ProjectionPool(unsigned adapter_limit);
    ~ProjectionPool();
    ProjectionPool(const ProjectionPool&) = delete;
    ProjectionPool& operator=(const ProjectionPool&) = delete;

    bool ready() const noexcept;
    // On failure, discard all apertures. A device can fail after replacing
    // some rows, so retries need the caller's original samples.
    bool project(std::span<Sample> apertures, std::string& route_device, std::string& error,
                 std::vector<ProjectionAssignment>& assignments, unsigned coordinators);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::matrix::detail
