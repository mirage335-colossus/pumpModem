#pragma once

#include <filesystem>
#include <functional>
#include <optional>

namespace datapump::gui {

// A local clock adjustment receipt contains only corrected Unix milliseconds
// and the signed adjustment in milliseconds. The directory is the existing
// satellite predictions directory, separate from orbital event replay.
class SatelliteClockReceipt {
public:
    static std::optional<double> last(const std::filesystem::path& root);
    // utc describes the clock immediately before adjustment. The callback
    // must throw if it cannot perform the requested clock adjustment.
    // A false return means the step succeeded but publication failed.
    static bool apply(const std::filesystem::path& root,double utc,int delta_ms,
                      const std::function<void()>& adjust);
};

} // namespace datapump::gui
