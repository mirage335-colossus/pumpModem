#pragma once
#include "../overlay.hpp"
namespace datapump::gui::legacy_ui {
const std::vector<ui::Control>& screen();
ui::OverlayDefinition distress_overlay(bool morse);
ui::OverlayDefinition practice_guide(bool reversed);
bool owns(ui::Field);
bool owns(ui::Command);
}
