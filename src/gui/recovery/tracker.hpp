#pragma once

#include "datapump/legacy/ft4_recovery.hpp"
#include <array>
#include <optional>
#include <span>
#include <vector>

namespace datapump::gui::recovery_ui {

// A local RF intercept for the next receiving window. Nothing about a
// fitted trajectory establishes the caller, spacecraft, range or orbit.
struct Forecast {
    double tone0_hz=0, drift_hz_s=0, error_hz=0;
    unsigned bursts=0, validations=0;
};

class Tracker {
public:
    Tracker();
    // A visit contains simultaneous alternatives. Supply each visit once,
    // in capture order. The target is the receiver's catalog hypothesis.
    void observe(unsigned target,std::span<const legacy::Ft4Evidence> hits);
    std::optional<Forecast> predict(unsigned target,double utc) const;
    void clear();
private:
    struct Track {
        double utc=0,hz=0,rate=0,acceleration=0,residual=0;
        unsigned bursts=0,validations=0,symbols=0;
        bool decoded=false,combined=false,ft8=false;
        std::optional<Forecast> project(double when) const;
        double priority(double when) const;
    };
    using Bank=std::array<Track,8>;
    std::vector<std::array<Bank,2>> banks_;
};

}
