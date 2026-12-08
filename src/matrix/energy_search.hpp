#pragma once

#include "datapump/matrix/receiver.hpp"
#include "matrix/scoring.hpp"

#include <functional>

namespace datapump::matrix::detail {

// One receiver owns the worker lanes and optional accelerator through its
// session. All passed tiles remain borrowed until a call returns.
class EnergySearch {
public:
    EnergySearch(Compute, unsigned workers);
    ~EnergySearch();
    void score(const ScoreBatch&, std::span<Maximum>, Processing&, std::stop_token);
    void parallel(std::size_t count, std::stop_token, const std::function<void(std::size_t)>&);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::matrix::detail
