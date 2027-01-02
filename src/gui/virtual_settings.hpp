#pragma once

#include "datapump/virtual_radio/frame.hpp"
#include <string_view>

namespace datapump::gui {
namespace fast_ui { class Controller; }
namespace legacy_ui { class Controller; }
namespace matrix_ui { class Controller; }
namespace tunnel_ui { class Controller; }

// The tuning owner supplies the station and antenna. The listening
// modem supplies its receiver budget or ordinary Legacy practice mode.
virtual_radio::Radio virtual_settings(const legacy_ui::Controller& legacy,
    const matrix_ui::Controller& matrix, const fast_ui::Controller& fast,
    const tunnel_ui::Controller& tunnel, std::string_view modem, bool satellite, bool matrix_satellite);
}
