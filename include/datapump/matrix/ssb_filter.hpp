#pragma once

namespace datapump::matrix {

// Optional simulated radio selectivity, independent of the oscillator model
// and of the bandwidth the link planner requested from the capture device.
enum class SsbFilter { off, sharp_2400, wide_sharp_3000, soft_2400, wide_soft_3000 };

} // namespace datapump::matrix
