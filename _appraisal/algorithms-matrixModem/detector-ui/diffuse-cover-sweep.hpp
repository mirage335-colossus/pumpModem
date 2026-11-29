#pragma once

namespace matrix_detector_mockup {

// Runs the same native receiver as Simulation. Smoke exercises the pipeline
// and counts only. The full sweep compares fixed matched experiments.
bool run_diffuse_cover_sweep(bool smoke);

// Uses fresh seeds and calibrates false admissions across the entire null burst.
bool run_diffuse_cover_confirmation();

} // namespace matrix_detector_mockup
