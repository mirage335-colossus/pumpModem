#pragma once

#include "datapump/legacy/session.hpp"

#include <functional>
#include <stop_token>

namespace datapump::legacy {

// Synchronously capture and project the Legacy satellite IF input. The
// Settings object and its callbacks are borrowed for the duration of this
// call. No playback or decoder is started by this entry point.
void capture_if(const Settings& settings, std::stop_token stop,
                std::function<void()> on_ready = {});

}
