#pragma once

#include "datapump/satellite/passes.hpp"
#include "datapump/tunnel/mission.hpp"
#include "datapump/tunnel/sonate_receiver.hpp"
#include "datapump/tunnel/symbols.hpp"
#include "datapump/tunnel/tracking.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace datapump::gui::tunnel_ui {

inline double page_if_window_end(double utc) {
    using namespace tunnel::sonate;
    const double end=slot_at(utc).utc+end_audio;
    return utc<end?end:end+spacing;
}

// IF dial changes flush the radio queue. Prefer the gap between the
// background control and the next reply, and check the *consumed* time
// as well as the station clock before dropping anything. Large prediction changes
// force an explicit gap to preserve the Wide IF residual search margin.
// Only geometric Doppler enters this decision. A displaced reply must
// never cause a sweep or shift the next predicted center.
inline double page_if_dial(double utc,double consumed_until,double now_hz,
                           double end_hz,double held_hz) {
    using namespace tunnel::sonate;
    const double end=page_if_window_end(utc);
    const double key=end-end_audio;
    const double center=held_hz+tunnel::ssb_carrier_hz;
    const double error=std::max(std::abs(now_hz-center),std::abs(end_hz-center));
    if(held_hz>0&&error<=500.) {
        const bool reply=utc>=key+begin_audio;
        const double control_end=key-spacing+end_background;
        const bool pending=utc<control_end||(consumed_until>0&&consumed_until<control_end);
        if(reply||pending||error<=240.)return held_hz;
    }
    return tunnel::sideband_dial(now_hz,end_hz,0.);
}

inline bool packet_edge_mode(const tunnel::Relay& relay,unsigned divider,
        bool ssb,bool wide_if,bool listen_page) {
    if(!tunnel::relay(relay.id)||!tunnel::available(relay,divider))return false;
    if(relay.id=="sonate-2")return listen_page&&ssb&&wide_if;
    return ssb==tunnel::sideband_reception(divider)&&(!ssb||wide_if);
}

// Short, receive-only edge allowance for packet-service audio. Reception
// still depends on captured audio and the ordinary radio receiver. This class
// only decides when to keep listening on the predicted Doppler curve around
// a stale catalog pass.
class PacketListenExtension {
public:
    struct Window {
        double begin_utc=0, end_utc=0;
        bool late=false;
    };

    void reset() {
        previous_.reset(); previous_guard_=0;
        parent_.reset(); station_.reset(); service_=nullptr;
    }

    // A block can be queued across rise or set. Only a whole capture
    // inside the nominal pass may contribute to learning or quiet time.
    static bool in_pass(const satellite::Pass* pass,double first,double duration) {
        return pass&&first>=pass->start_utc&&duration>0.&&first+duration<=pass->end_utc;
    }

    std::optional<Window> update(const tunnel::Mission& mission,
            const tunnel::Forecast& forecast,const tunnel::Relay& relay,double utc,bool enabled) {
        const auto* registered=tunnel::relay(relay.id);
        if(!enabled||!registered||registered->norad!=relay.norad||
           !std::isfinite(utc)||forecast.corrected||
           forecast.observed||forecast.receive_hint||
           !(forecast.element_age_days>0&&forecast.valid_until_utc>0&&
             forecast.probe_until_utc>forecast.valid_until_utc&&
             utc>=forecast.valid_until_utc)) {
            reset();
            return {};
        }
        const auto parent=mission.orbit(relay.norad);
        if(!parent||!parent->published()||mission.correction(relay.norad,utc)) {
            reset();
            return {};
        }
        const auto elements=parent->gp();
        const auto station=mission.station();
        if((service_&&service_!=registered)||(parent_&&*parent_!=elements)||
           (station_&&*station_!=station))reset();
        service_=registered;
        parent_=elements;
        station_=station;
        const auto edge=[&](double at) {
            const double guard=mission.page_guard_seconds(relay.norad,at);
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
    const tunnel::Relay* service_=nullptr; // Static catalog, never the caller's copy.
};

} // namespace datapump::gui::tunnel_ui
