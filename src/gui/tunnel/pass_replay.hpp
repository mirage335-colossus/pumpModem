#pragma once

#include "session.hpp"

#include <filesystem>
#include <stop_token>

namespace datapump::gui::tunnel_ui {

// Receive-only, using the operator's locally selected keys/channel and
// profile(s). No pass prediction, recorded decision or live station state.
std::string replay_pass(const std::filesystem::path& index,const Settings&,
                        const Events&,std::stop_token);

} // namespace datapump::gui::tunnel_ui
