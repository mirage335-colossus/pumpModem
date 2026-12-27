#pragma once

#include "datapump/satellite/beacon_acquisition.hpp"
#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/frequency_reference.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <string_view>
#include <vector>

namespace datapump::gui::matrix_ui {

// Freeze a qualified local center for an uninterrupted receive allocation.
// The brief evidence lifetime applies at entry. Expiring a beacon estimate
// halfway through a long interleaved word would break its IQ history.
class MatrixReceiveReference {
    std::optional<double> locked_;
    bool from_survey_=false;
    double first_=0, last_=0;
public:
    void reset() {*this={};}
    std::optional<double> center(const satellite::BeaconTrack& track,const satellite::Mode& mode,
                                 double utc,const satellite::BeaconTrack* survey=nullptr) {
        if(!satellite::rs44_beacon(mode.norad,mode.beacon_hz)||!std::isfinite(utc)||
           track.disputed(utc)||(survey&&survey->disputed(utc))) {
            reset();return {};
        }
        if(utc<last_||utc-last_>5.||utc-first_>=1800.)reset();
        const auto current=[&](const auto& source) {
            return satellite::current_relay_receive_bias(source,mode.norad,mode.beacon_hz,utc);
        };
        const auto direct=current(track);
        const auto scanned=survey?current(*survey):std::nullopt;
        if((direct&&scanned&&std::abs(*direct-*scanned)>24.)||
           (locked_&&((direct&&std::abs(*locked_-*direct)>24.)||
                     (scanned&&std::abs(*locked_-*scanned)>24.)))) {
            reset();return {};
        }
        if(locked_) {
            const auto* source=from_survey_?survey:&track;
            if(!source||!source->matches_reference(mode.norad,mode.beacon_hz)||!source->bias(utc))
                reset();
        }
        if(!locked_) {
            from_survey_=scanned.has_value();
            locked_=scanned?scanned:direct;
            first_=utc;
        }
        last_=utc;
        return locked_;
    }
    // A beacon residual includes this receiver's LO error. A catalog
    // frequency does not. Apply a high USB LO by lowering the receive dial.
    using ReceiverShift=std::function<double(std::string_view,double)>;
    struct Dial {double continuous,radio;};
    static Dial tune(double predicted,std::optional<double> measured,bool controlled,
                     const ReceiverShift& correction,std::string_view serial) {
        const double shift=controlled&&!measured&&correction?correction(serial,predicted):0.;
        const double center=std::isfinite(shift)&&std::abs(shift)<=2000.?predicted-shift:predicted;
        return {center,std::round(center)};
    }
};

// One SSB filter sees only one allocation at a time. These are offsets of the
// *receive dial* from the predicted, calibrated downlink in Hz. They never
// change the public carrier, the peer's waveform selection or the uplink.
class SatelliteAcquisition {
    std::vector<double> offsets_;
    std::size_t index_=0, next_=1, mode_=0;
    double since_=0, last_=0, hold_until_=0, dwell_=0;
    double carrier_=0, reference_=0, radius_=0;
    bool learned_=false;

    void plan(const satellite::Mode& mode,double extra) {
        offsets_={0.};
        // Cover the intervening RS-44 field observations as well as the
        // earlier cluster and nominal translation. A generic beacon error
        // or a cold *uplink* edge is not a known relay translation.
        const bool displaced=mode.norad==44909;
        const auto add=[&](double offset) {
            for(double previous:offsets_)
                if(std::abs(previous-offset)<std::max(101.,radius_*.55))return;
            offsets_.push_back(offset);
        };
        if(displaced) {
            add(satellite::rs44_earlier_rx_trim_hz-reference_);
            add(satellite::rs44_reference_rx_trim_hz-reference_);
            add(-reference_);
        }
        // On an inverting relay a fixed input can return higher if the
        // receiver passband rises. The far edge is irrelevant once that
        // input falls outside the passband. Test the historical 8 kHz
        // example early, then sample the intervening offsets. A peer that
        // already compensates the input is still sought at zero first.
        const double cold=mode.inverting?std::clamp(.5*mode.bandwidth_hz+(carrier_-mode.uplink_hz),
            0.,satellite::cold_uplink_shift_hz(mode.norad)):0.;
        if(cold>radius_)add(std::min(8000.,cold));
        // The generic oscillator budget is already covered by the modem.
        // Avoid repeatedly moving a useful dial for a few Hz of modeled
        // excess. Freeze steps during a sweep so evolving geometry cannot
        // move the center under a word. Bound pathological stale-site cases.
        const double step=std::floor(1.5*radius_);
        const auto reach=std::min(12.*step,std::max(0.,extra));
        const double low=displaced?satellite::rs44_reference_rx_trim_hz-500.-reference_:0.;
        const double high=displaced?satellite::rs44_earlier_rx_trim_hz+500.-reference_:0.;
        if(displaced||reach>radius_*.15) {
            for(int n=1;n<=24;++n) {
                const auto delta=n*step;
                if(delta-step<reach+high)add(delta);
                if(delta-step<reach-low)add(-delta);
            }
        }
        if(cold>radius_) {
            for(int n=1;n<=24&&n*step<cold;++n)add(n*step);
            add(cold);
        }
    }
public:
    struct Window {double offset_hz; bool holding; std::size_t count;};
    void reset() {*this={};}
    // An admitted word can hold the current RX window for the rest of a
    // train. No message content, FT callsign or energy-only hit is used.
    void data(double utc) {
        if(!offsets_.empty()&&utc>=since_&&utc>=last_&&utc-last_<=2.)
            hold_until_=utc+dwell_;
    }
    Window window(std::size_t i,double carrier,double reference,bool learned,
                  double radius,double word_seconds,double excess_hz,double utc,
                  unsigned depth=1,bool completing_rx=false) {
        const auto modes=satellite::catalog();
        if(i>=modes.size()||modes[i].geostationary()||modes[i].matrix_receive_only()||
           !std::isfinite(utc)||!std::isfinite(reference)||!std::isfinite(carrier)||
           !std::isfinite(excess_hz)||!std::isfinite(word_seconds)||word_seconds<=0||
           !std::isfinite(radius)||radius<100.||radius>1000.) {
            reset();return {};
        }
        // Keep the filter on a complete candidate group, with two more
        // word periods for alignment and tracking plus CI-V/pipeline time.
        const double dwell=std::max(20.,(2.+depth)*word_seconds+3.);
        if(offsets_.empty()||mode_!=i||carrier_!=carrier||learned_!=learned||
           radius!=radius_||dwell!=dwell_||std::abs(reference_-reference)>25.||
           utc<last_||utc-last_>dwell) {
            reset();
            mode_=i;carrier_=carrier;reference_=reference;learned_=learned;
            radius_=radius;dwell_=dwell;since_=utc;
            plan(modes[i],excess_hz);
        }
        last_=utc;
        if(!completing_rx&&utc>=hold_until_&&utc-since_>=dwell_*(index_?1.:learned_?4.:2.)) {
            since_=utc;
            if(index_)index_=0;
            else {
                if(next_>=offsets_.size()) {
                    plan(modes[i],excess_hz);
                    next_=1;
                }
                if(next_<offsets_.size())index_=next_++;
            }
        }
        return {offsets_[index_],utc<hold_until_,offsets_.size()};
    }
};
} // namespace datapump::gui::matrix_ui
