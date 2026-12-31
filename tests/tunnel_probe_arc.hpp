#pragma once

#include "gui/tunnel/probe.hpp"
#include "datapump/tunnel/transmit.hpp"
#include "datapump/tunnel/tracking.hpp"

#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

// Optimistic numeric boundary experiment. Each permitted packet reaches the
// spacecraft and returns once, with correct UTC and a stable radio intercept.
// The companion waveform check covers the burst estimator separately.
inline void test_probe_fit() {
    using namespace datapump;
    using namespace datapump::gui::tunnel_ui;
    const auto* r=tunnel::relay("sonate-2");
    tunnel::Mission mission;
    // High-latitude Tromsø geometry gives this near-polar orbit enough
    // visits to train on four passes and check two more before expiry.
    const satellite::Site site{69.65,18.96,240.};
    mission.station(site);
    mission.receiver(5678);
    const auto parent=mission.orbit(r->norad).value();
    auto elements=parent.gp();
    elements.mean_anomaly_deg=std::fmod(elements.mean_anomaly_deg+
        elements.revs_per_day*360./86400.,360.);
    const satellite::Orbit truth(elements);
    const auto carrier=[&](const satellite::Orbit& orbit,double utc) {
        return r->downlink_hz*(1.-orbit.at(utc,site)->range_rate_km_s/299792.458);
    };
    constexpr double bias=31.;
    const double start=parent.epoch_utc();
    MaintenanceProbe scheduler;
    ProbeHistory history;
    unsigned visits=0,packets=0;
    double after=start;
    while(after<start+7.*86400. && visits<50) {
        const auto forecast=mission.forecast(r->id,after,5.,86400.);
        if(!forecast.next)break;
        const auto& p=*forecast.next;
        after=p.end_utc+1.;
        if(forecast.observed) {
            // No sample from this later pass is exposed to the learner.
            const auto operational=mission.tracking_orbit(r->norad,p.peak_utc).value();
            if(!mission.reference_current(r->norad,p.start_utc,p.end_utc))
                throw std::runtime_error("Recovered trajectory expired before the unseen pass");
            double original=0.,corrected=0.;
            for(int i=-5;i<=5;++i) {
                const double utc=p.peak_utc+10.*i;
                const double rf=carrier(truth,utc);
                original+=std::pow(carrier(parent,utc)-rf,2);
                corrected+=std::pow(carrier(operational,utc)-rf,2);
            }
            std::cout<<"Probe-only fit: "<<packets<<" packets across "<<visits
                     <<" visits, next pass "<<std::sqrt(original/11.)<<" to "
                     <<std::sqrt(corrected/11.)<<" Hz orbital RMS\n";
            if(packets<18||corrected>=original||
               std::abs(mission.receive_bias(r->id,p.peak_utc)-bias)>6.)
                throw std::runtime_error("Probes did not separate orbit from carrier intercept");
            return;
        }
        ++visits;
        const auto at=[&](double utc) {
            ProbeContext c;
            c.utc_now=utc;
            c.quiet_passes=visits-1;
            c.mono_now=ProbeMonoClock::time_point{}+
                std::chrono::duration_cast<ProbeMonoClock::duration>(std::chrono::duration<double>(utc-start));
            c.pass_id=visits;
            c.pass_start_utc=p.start_utc;
            c.pass_peak_utc=p.peak_utc;
            c.pass_end_utc=p.end_utc;
            c.relay_id=r->id;
            c.callsign="AB3PI";
            c.live_probe_enabled=c.operator_approval=c.pinned_supported_target=c.operator_monitoring=true;
            c.useful_passive_rf_age_seconds=history.age(utc,mission.last_observation(r->norad));
            c.maintenance_window(mission.forecast(r->id,utc,5.,86400.));
            c.prediction_valid=mission.probe_prediction_valid(r->norad,utc,utc+6.);
            return c;
        };
        const auto plan=scheduler.update(at(p.start_utc+25.));
        if(!plan.planned)continue;
        for(unsigned slot=0;slot<plan.planned_utc.size();++slot) {
            const double utc=plan.planned_utc[slot];
            const auto c=at(utc);
            const auto frame=scheduler.prepare(c,slot);
            if(!frame) continue;
            const auto& text=frame->status_text;
            const std::vector<std::uint8_t> bytes(text.begin(),text.end());
            const double duration=tunnel::transmit(frame->callsign,frame->via,bytes).size()/48000.;
            if(!scheduler.reserve(c,slot,frame->sequence,duration))
                throw std::runtime_error("Scheduled probe did not fit its duty budget");
            ++packets;
            const double time=utc+duration+.35;
            history.expect_return(utc,time+2.);
            const double rf=carrier(truth,time)+bias;
            const auto dial=tunnel::sideband_dial(carrier(parent,time)+probe_rx_offset(slot),carrier(parent,time+2.5)+probe_rx_offset(slot),0.);
            if(rf-dial<200.||rf-dial>3450.)continue;
            mission.observe({r->id,time,rf,rf-dial,-12.});
            mission.poll_learning();
        }
        mission.finish_learning();
    }
    throw std::runtime_error("No probe-only fit before expiry: "+std::to_string(packets)+
        " packets, "+std::to_string(mission.observation_count(r->id))+" retained samples");
}
