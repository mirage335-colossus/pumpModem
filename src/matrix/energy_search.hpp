#pragma once

#include "datapump/matrix/receiver.hpp"
#include "matrix/scoring.hpp"

#include <functional>

namespace datapump::matrix::detail {

// One receiver owns the worker lanes and optional accelerator through its
// session. All passed tiles remain borrowed until a call returns.
class EnergySearch {
public:
    EnergySearch(Compute, unsigned workers, bool require_coherent = false, unsigned adapter_limit = 2);
    ~EnergySearch();
    void score(const ScoreBatch&, std::span<Maximum>, Processing&, std::stop_token, bool under_pressure = false);
    void parallel(std::size_t count, std::stop_token, const std::function<void(std::size_t)>&);
    void parallel_during(std::size_t count, std::stop_token,
                         const std::function<void(std::size_t)>& cpu, const std::function<void()>& device,
                         unsigned device_lanes = 1);
    void request_accelerator();
    bool coherent_ready();
    bool energy_comparison_ready(const ScoreBatch&) const;
    bool score_energy_device(const ScoreBatch&, std::span<Maximum>, Processing&, std::stop_token,
                             unsigned device_lanes, bool under_pressure);
    unsigned device_lanes(bool cpu_concurrent) const noexcept;
    unsigned available_coordinators() const;
    bool score_coherent(const CoherentScoreBatch&, std::span<CoherentMaximum>,
                        Processing&, std::stop_token, std::string& error, unsigned device_lanes = 1,
                        bool under_pressure = false);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::matrix::detail
