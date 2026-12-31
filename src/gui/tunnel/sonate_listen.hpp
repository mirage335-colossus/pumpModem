#pragma once

#include "datapump/satellite/passes.hpp"
#include "datapump/tunnel/mission.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace datapump::gui::tunnel_ui {

// Short, receive-only edge allowance for scheduled SONATE-2 audio. The
// receiver still uses the measured audio and the ordinary public pilot
// calendar. This class only decides when to keep the receiver on
// the predicted Doppler curve just before or after a stale catalog pass.
class SonateListenExtension {
public:
    struct Window {
        double begin_utc=0, end_utc=0;
        bool late=false;
    };

    void reset() { previous_.reset(); previous_guard_=0; }

    // A block can be queued across rise or set. Only a whole capture
    // inside the nominal pass may contribute to learning or quiet time.
    static bool in_pass(const satellite::Pass* pass,double first,double duration) {
        return pass&&first>=pass->start_utc&&duration>0.&&first+duration<=pass->end_utc;
    }

    std::optional<Window> update(const tunnel::Mission& mission,
            const tunnel::Forecast& forecast,int norad,double utc,bool enabled) {
        if(!enabled||!std::isfinite(utc)||norad!=59112||forecast.corrected||
           forecast.observed||forecast.receive_hint||
           !(forecast.element_age_days>0&&forecast.valid_until_utc>0&&
             forecast.probe_until_utc>forecast.valid_until_utc&&
             utc>=forecast.valid_until_utc)) {
            reset();
            return {};
        }
        const auto parent=mission.orbit(norad);
        if(!parent||!parent->published()||mission.correction(norad,utc)) {
            reset();
            return {};
        }
        const auto elements=parent->gp();
        const auto station=mission.station();
        if((parent_&&*parent_!=elements)||(station_&&*station_!=station))reset();
        parent_=elements;
        station_=station;
        const auto edge=[&](double at) {
            const double guard=mission.page_guard_seconds(norad,at);
            return std::isfinite(guard)&&guard>0?std::min(tunnel::packet_phase_limit_s,guard):0.;
        };
        if(forecast.current) {
            previous_=forecast.current;
            previous_guard_=edge(forecast.current->end_utc);
            return {};
        }
        if(forecast.next) {
            const auto guard=edge(forecast.next->end_utc);
            const double begin=forecast.next->start_utc-guard;
            if(guard>0&&utc>=begin&&utc<forecast.next->start_utc)
                return Window{begin,forecast.next->start_utc,false};
        }
        if(previous_&&previous_guard_>0&&utc>=previous_->end_utc&&
           utc<previous_->end_utc+previous_guard_)
            return Window{previous_->end_utc,previous_->end_utc+previous_guard_,true};
        if(previous_&&utc>=previous_->end_utc+previous_guard_) {
            previous_.reset();
            previous_guard_=0;
        }
        return {};
    }

private:
    std::optional<satellite::Pass> previous_;
    double previous_guard_=0;
    std::optional<satellite::GeneralPerturbations> parent_;
    std::optional<satellite::Site> station_;
};

} // namespace datapump::gui::tunnel_ui
