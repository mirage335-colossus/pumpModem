#pragma once

#include "datapump/matrix/receiver.hpp"
#include "matrix/scoring.hpp"

#include <functional>

namespace datapump::matrix::detail {

// One receiver owns the worker lanes and the optional scoring adapters
// through its session. All passed tiles remain borrowed until a call returns.
class EnergySearch {
public:
    EnergySearch(Compute, unsigned workers, bool require_coherent = false, unsigned adapter_limit = 2,
                 unsigned adapter_rotation = 0);
    ~EnergySearch();
    // Checks an energy batch against its rows and maps before it is scored.
    static void validate(const ScoreBatch&);
    void parallel(std::size_t count, std::stop_token, const std::function<void(std::size_t)>&);
    // Run a scoring round with the lane count already quoted to that round.
    // Its coordinating lanes can depend on one another entering the round.
    void parallel_admitted(unsigned lanes, std::stop_token, const std::function<void(std::size_t)>&);
    void parallel_during(std::size_t count, std::stop_token,
                         const std::function<void(std::size_t)>& cpu, const std::function<void()>& device,
                         unsigned device_lanes = 1);
    void request_accelerator();
    // Scoring adapters whose initialization has finished, in preferred order.
    // Each takes its own share of a scoring round.
    std::span<const std::shared_ptr<DeviceScorer>> scorers();
    const std::string& device_status() const noexcept;
    // Lanes a batch may use now, with room for its own device initializer.
    unsigned available_coordinators() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::matrix::detail
