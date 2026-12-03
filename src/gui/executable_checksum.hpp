#pragma once

#include <string_view>

namespace datapump::gui {

// Lowercase SHA-256 of the running program. Empty if unavailable.
std::string_view executable_sha256();

#ifdef __EMSCRIPTEN__
// The local Worker computes this from the exact module bytes it instantiates.
bool set_wasm_executable_sha256(std::string_view checksum);
#endif

} // namespace datapump::gui
