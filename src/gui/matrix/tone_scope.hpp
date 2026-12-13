#pragma once

#include "../bitmap.hpp"
#include "datapump/matrix/receiver.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace datapump::gui::matrix_ui {

std::string scope_downmix_caption(const matrix::ScopeTimebase& timebase);
std::string scope_duration_caption(double seconds, const matrix::ScopeTimebase& timebase);

BitmapSource tone_scope_source(std::vector<std::shared_ptr<const matrix::Receipt>> receipts,
                               std::uint64_t end_sample, std::uint64_t window_samples,
                               unsigned requested_width = 640, unsigned requested_height = 112,
                               bool allow_partial_end = false, unsigned excerpt_zoom = 0);
BitmapSource transmit_tone_scope_source(std::vector<std::shared_ptr<const matrix::ScopeTone>> tones,
                                       std::uint64_t end_sample, std::uint64_t window_samples,
                                       unsigned requested_width = 640, unsigned requested_height = 112,
                                       bool allow_partial_end = false, unsigned excerpt_zoom = 0);

} // namespace datapump::gui::matrix_ui
