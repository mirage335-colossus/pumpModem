#pragma once

#include "coherent.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <stop_token>
#include <string>
#include <vector>

namespace datapump::matrix::detail {

// Receiver-owned reusable CUDA workspace. Construction is cheap and does not
// touch CUDA; the device state is created on the first eligible score call.
class TensorCoherentDevice {
public:
    TensorCoherentDevice();
    ~TensorCoherentDevice();
    TensorCoherentDevice(const TensorCoherentDevice&) = delete;
    TensorCoherentDevice& operator=(const TensorCoherentDevice&) = delete;
    TensorCoherentDevice(TensorCoherentDevice&&) noexcept;
    TensorCoherentDevice& operator=(TensorCoherentDevice&&) noexcept;

private:
    struct Impl;
    struct Deleter { void operator()(Impl*) const noexcept; };
    explicit TensorCoherentDevice(int device_index);
    std::unique_ptr<Impl, Deleter> impl_;
    [[maybe_unused]] int device_index_ = -1;
    friend class TensorCoherentPool;
    friend bool score_coherent_tensor(TensorCoherentDevice&, const CoherentGather&,
                                      std::span<const Tone>, std::size_t,
                                      std::span<const PhaseTrial>,
                                      std::span<CoherentMaximum>, std::string&,
                                      std::string&, std::stop_token);
};

// Scores a bounded batch of coherent fine-phase trials with FP16 Tensor Core
// operands and FP32 accumulation. False means the caller should use its
// ordinary CPU path; `error` explains an unavailable or rejected request.
bool score_coherent_tensor(TensorCoherentDevice&, const CoherentGather&, std::span<const Tone>,
                           std::size_t tone_samples, std::span<const PhaseTrial>,
                           std::span<CoherentMaximum>, std::string& device,
                           std::string& error, std::stop_token);

struct TensorCoherentAssignment {
    std::array<std::uint8_t, 16> uuid;
    std::string name;
    std::size_t trials;
    double seconds;
    bool first_use;
};

// An arrival group reuses one prepared A matrix, so only complete groups
// are assigned to another device. The calling coordinator owns the first
// slot in the supplied budget. Results commit in the original trial order.
class TensorCoherentPool {
public:
    TensorCoherentPool();
    ~TensorCoherentPool();

    unsigned coordinator_limit(unsigned budget);
    bool score(const CoherentGather&, std::span<const Tone>, std::size_t tone_samples,
               std::span<const PhaseTrial>, std::span<CoherentMaximum>, std::string& device,
               std::string& error, std::stop_token, unsigned coordinators,
               std::vector<TensorCoherentAssignment>&, bool under_pressure = false);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::matrix::detail
