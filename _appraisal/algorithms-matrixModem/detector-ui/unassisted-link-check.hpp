#pragma once

namespace matrix_detector_mockup {

bool check_unassisted_link(bool smoke);
bool measure_long_unassisted_link();
bool measure_quiet_unassisted_link();
bool measure_unassisted_sync_link();
bool measure_unassisted_arrival_link();
bool calibrate_unassisted_arrival();
bool qualify_unassisted_arrival(double frozen_cutoff);
bool measure_unassisted_clock_link();
bool screen_unassisted_clock();
bool calibrate_wide_unassisted_clock();
bool qualify_wide_unassisted_clock(double frozen_cutoff);

}
