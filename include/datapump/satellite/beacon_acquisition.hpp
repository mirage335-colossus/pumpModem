#pragma once

#include "datapump/satellite/beacon_track.hpp"
#include "datapump/satellite/catalog.hpp"
#include <algorithm>
#include <cmath>
#include <optional>

namespace datapump::satellite {

// Account for the possible *union* of Doppler and frequency errors in
// blind search. The tracker still receives the original, absolute RF.
inline bool beacon_candidate(int norad,double reference,double rf,double q,bool scan) {
    if(!(reference>0&&std::isfinite(reference)&&std::isfinite(rf)&&std::isfinite(q)))return false;
    const double delta=rf-reference*(scan?1.:q);
    if(!scan)return beacon_bias_in_window(norad,reference,delta,beacon_search_radius_hz);
    const double reach=reference*30e-6;
    // The two RS-44 windows overlap after dilation by ±13 kHz. Testing
    // only the nearest geometric offset would leave a false 900 Hz hole.
    return delta>=beacon_search_low_hz(norad,reference)-reach&&delta<=reach+beacon_search_radius_hz;
}

// A manually tuned receive-only beacon can be outside the raw acquisition
// window. This is activity evidence at the operator's requested dial only.
// Never pass this result to a frequency tracker or orbital fit. Scans use
// absolute RF, and a transponder's receive trim does not move its beacon.
inline bool trimmed_beacon_activity(const Mode& m,double reference,double rf,double q,
                                    bool scan,std::optional<double> trim) {
    return !scan&&m.beacon_only&&reference>0&&reference==m.beacon_hz&&trim&&
        std::isfinite(*trim)&&std::abs(*trim)<=20000&&std::isfinite(rf)&&
        q>0&&std::isfinite(q)&&std::abs(rf-(reference+*trim)*q)<=beacon_search_radius_hz;
}

// Keep listening outside the previous lock when the line has disappeared.
// Three 30 s windows cover the displaced RS-44 cluster and one revisits
// nominal. Stay on an active coherent arc. The search gate stays open for
// competing evidence, even when a narrow center is available.
inline double beacon_tuning_bias(const BeaconTrack& track,int norad,double reference,double utc) {
    const auto arc=track.bias(utc);
    if(track.recent(utc))return *arc;
    const auto preferred=track.stable_bias(utc).value_or(arc.value_or(0.));
    if(!rs44_beacon(norad,reference)||!std::isfinite(utc))return preferred;
    const bool other=std::fmod(std::floor(utc/30.),4.)==3.;
    if(arc&&!other)return preferred;
    const bool field=arc?std::abs(*arc)<=500.:!other;
    return field?-2250.:0.;
}

// Only RS-44 has a local comparison between a direct beacon and the
// independently recorded transponder return. Transfer a repeatable
// displaced estimate to RX only, never to an uplink or the orbit model.
inline std::optional<double> relay_receive_bias(const BeaconTrack& track,int norad,double reference,double utc) {
    if(!rs44_beacon(norad,reference))return {};
    const auto stable=track.stable_bias(utc);
    return stable&&*stable<=-1400.&&*stable>=-3100.?stable:std::nullopt;
}

// A current RS-44 pass may provide enough independent moving-line evidence to
// center the local Matrix receiver before a second pass has accumulated. The
// live arc requires six distinct peaks over at least 15 s, consistent
// with a resolved Doppler sweep. Keep this short-lived path receiver-local, restricted
// to the known RS-44 CW beacon, and reject disputed, stale, wrong-identity, or
// out-of-field results. A single spectral peak or power rise cannot qualify.
inline std::optional<double> current_relay_receive_bias(const BeaconTrack& track,int norad,
        double reference,double utc) {
    if(!rs44_beacon(norad,reference)||!track.matches_reference(norad,reference)||
       !std::isfinite(utc)||track.disputed(utc)||!track.recent(utc))return {};
    const auto current=track.current_pass_bias(utc);
    return current&&*current<=-1400.&&*current>=-3100.?current:std::nullopt;
}
}
