#pragma once

#include <span>
#include <string_view>

namespace matrix_detector_mockup {

// Pass the capture path or --help first, followed by named receiver options.
int receive_long_fsk(std::span<const std::string_view> args);
bool check_long_capture();

} // namespace matrix_detector_mockup
