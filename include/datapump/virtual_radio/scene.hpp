#pragma once

#include "satellite.hpp"
#include <memory>
#include <span>

namespace datapump::virtual_radio {

// A bounded, synchronous RF scene. Each invocation processes one contiguous
// 20 ms block for all stations. Station ids, rather than array positions,
// carry oscillator, filter and propagation history across calls.
class Scene {
public:
    explicit Scene(RelayTranslation translation=RelayTranslation::random());
    ~Scene();
    Scene(Scene&&) noexcept;
    Scene& operator=(Scene&&) noexcept;
    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;

    void mix(std::span<const Input> stations, std::span<Output> receivers,
             double utc);
    // Close any pending RF observation even when no radio needs samples.
    void idle(double utc);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::virtual_radio
