#pragma once

#include "datapump/legacy/ft4_recovery.hpp"
#include <array>
#include <optional>
#include <span>
#include <vector>

namespace datapump::gui::recovery_ui {

// Local activity can repeat even when the element set no longer predicts
// visibility. Keep this receiver-only cue separate from orbital corrections.
// One owner per listening site and uninterrupted clock, including quiet gaps.
class Recurrence {
public:
    Recurrence();
    void observe(unsigned target,std::span<const legacy::Ft4Evidence> hits);
    std::string summary(unsigned target,double now) const;
    std::optional<double> hint(unsigned target,double now) const;
    void clear();
private:
    struct Arc {
        double first=0,last=0;
        std::array<double,16> tones{};
        unsigned count=0;
    };
    struct History {
        std::array<Arc,12> closed{};
        unsigned size=0;
        Arc current;
        double last_utc=0,last_hz=0,last_drift=0;
    };
    struct Prediction {
        unsigned arcs=0;
        double utc=0,width=0,hz=0,period=0;
        bool ft8=false;
        enum State { collecting,ambiguous,missed,expired,checked } state=collecting;
    };
    Prediction predict(unsigned target,double now) const;
    static constexpr unsigned paths=8;
    std::vector<std::array<std::array<History,paths>,2>> history_;
};
}
