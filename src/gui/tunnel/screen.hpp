#pragma once

#include "../ui_contract.hpp"

namespace datapump::gui::tunnel_ui {
const std::vector<ui::Control>& screen();
ui::Rect bounds(const ui::Control&,ui::Rect page);
bool owns(ui::Field);
bool owns(ui::Command);
}
