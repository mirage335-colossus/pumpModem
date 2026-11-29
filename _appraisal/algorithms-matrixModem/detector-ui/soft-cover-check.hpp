#pragma once

namespace matrix_detector_mockup {

bool check_soft_cover(bool smoke);
bool confirm_soft_cover();
bool measure_high_cover();
bool confirm_high_cover(bool disturbed_only = false);

} // namespace matrix_detector_mockup
