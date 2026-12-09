#pragma once

#include "datapump/matrix/modem.hpp"

#include <span>
#include <array>
#include <optional>
#include <memory>
#include <optional>
#include <string>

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

} // namespace datapump::matrix::detail
