#pragma once

#include <string_view>

namespace datapump::gui::legacy_ui {

// Atomically replace the user's GNSS-community snapshot. The destination is
// fixed by the platform and is never read by this API.
bool write_gnss_file(std::string_view record) noexcept;

} // namespace datapump::gui::legacy_ui
