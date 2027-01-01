#pragma once

#include "datapump/matrix/session.hpp"

#include <cstdint>
#include <filesystem>
#include <string>

namespace datapump::matrix {

// One opt-in public Matrix recording. Thirty minutes covers both guarded
// visibility windows from the Cedar Park–Loveland RS-44 field trial.
inline constexpr std::uint64_t recorded_capture_sample_limit=48'000ULL*1800;

// Opens and validates one saved public Matrix pass capture. The returned
// receive-only source reads unchanged PCM and capture-time metadata; recording
// files never supply a receiver profile, search configuration, or payload.
// If requested, validated_public_manifest receives the bounded session.txt
// snapshot from the same opened file used for format identity validation.
CaptureReplay recorded_capture_source(std::filesystem::path directory,
                                      std::string* validated_public_manifest = nullptr);

} // namespace datapump::matrix
