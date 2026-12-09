#pragma once

#include "datapump/matrix/receiver.hpp"
#include "matrix/scoring.hpp"

#include <functional>

namespace datapump::matrix::detail {

// One receiver owns the worker lanes and optional accelerator through its
// session. All passed tiles remain borrowed until a call returns.
class EnergySearch {
public:
    EnergySearch(Compute, unsigned workers, bool require_coherent = false);
    ~EnergySearch();
    void score(const ScoreBatch&, std::span<Maximum>, Processing&, std::stop_token, bool under_pressure = false);
    void parallel(std::size_t count, std::stop_token, const std::function<void(std::size_t)>&);
    void parallel_during(std::size_t count, std::stop_token,
                         const std::function<void(std::size_t)>& cpu, const std::function<void()>& device);
    void request_accelerator();
    bool coherent_ready();
    bool score_coherent(const CoherentScoreBatch&, std::span<CoherentMaximum>,
                        Processing&, std::stop_token, std::string& error);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::matrix::detail
