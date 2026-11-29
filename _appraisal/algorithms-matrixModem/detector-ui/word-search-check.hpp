#pragma once

#include <optional>

namespace matrix_detector_mockup {

int check_word_search(bool require_gpu);
int measure_word_search_bandwidth(std::optional<bool> resident = {});

} // namespace matrix_detector_mockup
