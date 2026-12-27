#pragma once

#include "datapump/matrix/session.hpp"

namespace datapump::matrix::fm {
// One shared physical reference for live playback, the sampled relay and
// link admission. These are model assumptions, not measured radio gains.
inline constexpr double audio_center_hz=1650.;
inline constexpr double ssb_half_width_hz=1100.;
// Keep the ordinary Matrix decoder at 1650 Hz. Move only the FM-D
// deviation waveform and corresponding USB-D dial toward lower RF.
inline constexpr double translation_hz=-750.;
inline constexpr double full_grid_translation_hz=-250.; // full-span simulation control
inline constexpr double sideband_center_hz=audio_center_hz+translation_hz;
inline constexpr double deviation_hz=2500.;
inline constexpr double access_deviation_hz=400.;
inline constexpr float playback_amplitude=(deviation_hz-access_deviation_hz)/deviation_hz;
inline constexpr double capture_cn0_db_hz=53.;
inline constexpr double sideband_loss_db=7.25; // ~3.5 dB compact mean loss plus ~3.7 dB reserve
inline constexpr double half_khz_loss_db=6.5; // ~2.7 dB mean loss, same engineering reserve
inline constexpr double renewal_seconds=2.; // SO-131 squelch reacquisition hypothesis
// Includes the fixed-channel simulation source, chronological relay scratch
// and dense downlink samples. The receiver's own workspace is separate.
std::uint64_t source_workspace_bytes(const Profile&,std::size_t payload_count,FmPath,
                                     SsbFilter filter=SsbFilter::off);
} // namespace datapump::matrix::fm
