#pragma once

#include "plan.hpp"
#include "tracker.hpp"
#include <string>

namespace datapump::gui::recovery_ui {

// Anonymous, short-lived RF paths. A local number never identifies a
// satellite or transmitting site. Only measurements go into the bank.
class Discovery {
public:
    explicit Discovery(Window window);
    void observe(std::span<const legacy::Ft4Evidence> observations,bool reversed=false);
    std::optional<Forecast> follow(double utc);
    unsigned candidates() const {return confirmed_;}
    std::string summary(double utc) const;
    void discontinuity();
private:
    struct Path {
        unsigned id=0,slots=0,checks=0;
        bool ft8=false;
        double start_hz=0,utc=0,hz=0,rate=0,last_support=0,measured_rate=0;
        bool reversed=false;
        bool moving() const;
        std::optional<Forecast> predict(double t) const;
    };
    void add(const legacy::Ft4Evidence& hit,bool reversed);
    Window window_;
    std::array<Path,24> paths_{};
    std::array<Path,12> recent_{};
    unsigned serial_=0,confirmed_=0,turn_=0;
};
}
