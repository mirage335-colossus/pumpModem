#pragma once

#include "../ui_contract.hpp"
#include <array>

namespace datapump::gui::matrix_ui {
const std::vector<ui::Control>& screen();
std::array<ui::Control,2> satellite_view_choices();
ui::Rect satellite_tab_cell(ui::Command,bool developer);
constexpr bool satellite_developer_action(ui::Command command) {
    using C=ui::Command;
    return command==C::satellite_show_model||command==C::satellite_show_calibration||
           command==C::satellite_reset_calibration;
}
bool owns(ui::Field);
bool satellite_field(ui::Field);
bool owns(ui::Command);
}
