#pragma once

#include "../ui_contract.hpp"
#include <array>

namespace datapump::gui::matrix_ui {
const std::vector<ui::Control>& screen();
std::array<ui::Control,3> satellite_view_choices();
bool owns(ui::Field);
bool satellite_field(ui::Field);
bool owns(ui::Command);
}
