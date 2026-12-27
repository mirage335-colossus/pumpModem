#pragma once

#include "datapump/matrix/session.hpp"

namespace datapump::matrix::fm {
// One shared physical reference for live playback, the sampled relay and
// link admission. These are model assumptions, not measured radio gains.
inline constexpr double audio_center_hz=1650.;
inline constexpr float playback_amplitude=.7f;
inline constexpr double capture_cn0_db_hz=53.;
inline constexpr double sideband_loss_db=11.; // 9.17 dB simulated mean plus implementation reserve
inline constexpr double renewal_seconds=2.; // SO-131 squelch reacquisition hypothesis
// Includes the fixed-channel simulation source, chronological relay scratch
// and dense downlink samples. The receiver's own workspace is separate.
std::uint64_t source_workspace_bytes(const Profile&,std::size_t payload_count,FmPath,
                                     SsbFilter filter=SsbFilter::off);
} // namespace datapump::matrix::fm
