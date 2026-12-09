#pragma once

#include "coherent.hpp"

#include <stop_token>
#include <memory>
#include <string>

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
    std::unique_ptr<Impl> impl_;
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

} // namespace datapump::matrix::detail
