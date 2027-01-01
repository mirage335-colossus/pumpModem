#pragma once

#include "packet_carrier.hpp"
#include "datapump/tunnel/sonate_receiver.hpp"
#include <cmath>
#include <optional>

namespace datapump::gui::tunnel_ui {

// One scheduled send only. The RX dial follows the predicted Doppler
// independently of this measured residual. Never feed it back into the
// mission, the TX VFO, or the calendar. Each field still searches the
// complete ±4 kHz around its actual dial on the original IF samples.
class EchoTracking {
    struct Point { double key,hz; };
    std::optional<Point> previous,edge;
    std::optional<double> tried;
    double applied=0,active_key=-1;
    unsigned misses=0,trial_left=0;
    bool observed=false,confirmed=false,trial=false;
public:
    // Prepare on a copy. Commit it only when the key actually played.
    // A missed or unqualified reply cannot move the next dial. After
    // two such gaps reopen the nominal window for a large step or fade.
    double prepare(double key) {
        if(!std::isfinite(key)){reset();return 0.;}
        if(key<=active_key||key-active_key>16.)reset();
        if(edge&&key-edge->key>16.)edge.reset();
        if(trial&&!trial_left&&!confirmed) {
            previous.reset();
            misses=0;
        }
        if(previous&&(key-previous->key>16.||
            (!confirmed&&(!observed||applied!=0.)&&++misses>=2)))reset();
        active_key=key;
        observed=confirmed=false;
        trial=trial_left>0;
        if(trial)--trial_left;
        return dial_offset();
    }
    void reset() { *this={}; }
    bool probing() const {return trial;}
    double dial_offset() const {return trial?std::copysign(2000.,*tried):applied;}

    // A carrier at the filter edge may have only one usable sideband.
    // Two matching bursts may shift the search window for two played
    // replies. They cannot promote themselves to a confirmed correction.
    bool observe_edge(const tunnel::sonate::Reception& field,const PacketCarrierMeasurement& m,
                      double dial,double predicted) {
        const double residual=m.absolute_rf_hz-predicted;
        const double offset=m.absolute_rf_hz-dial;
        if(active_key<0||observed||previous||trial||applied!=0.||field.quiet||field.slot.utc!=active_key||
           !(m.utc>=active_key+1.33&&m.utc<=active_key+tunnel::sonate::end_audio&&
             dial>0&&predicted>0&&std::abs(offset)>4000.&&std::abs(offset)<=6000.&&
             offset*residual>0.&&std::abs(residual)<=6000.)||
           (tried&&std::abs(*tried-residual)<=250.))return false;
        if(edge&&std::abs(edge->hz-residual)<=250.) {
            trial_left=2;
            tried=residual;
            edge.reset();
        } else edge=Point{active_key,residual};
        observed=true;
        return true;
    }

    // Require independent agreement between the raw field search and
    // a modulation-qualified spectral measurement from that reply.
    // No sent or received byte is needed. Two different keys must agree
    // before moving hardware, even if a single interferer is very strong.
    bool observe(const tunnel::sonate::Reception& field,const PacketCarrierMeasurement& m,
                 double dial,double predicted) {
        if(active_key<0||observed||field.quiet||field.slot.utc!=active_key||!field.if_offset_hz||
           !(m.utc>=active_key+1.33&&m.utc<=active_key+tunnel::sonate::end_audio&&
             dial>0&&predicted>0&&std::abs(*field.if_offset_hz)<=4000.&&
             std::abs(m.absolute_rf_hz-dial-*field.if_offset_hz)<=100.))return false;
        const double residual=m.absolute_rf_hz-predicted;
        if(!(std::abs(residual)<=6000.))return false;
        edge.reset();
        if(previous&&std::abs(previous->hz-residual)<=250.) {
            applied=std::round(residual);
            confirmed=true;
            misses=0;
        }
        previous=Point{active_key,residual};
        observed=true;
        return true;
    }
};

} // namespace datapump::gui::tunnel_ui
