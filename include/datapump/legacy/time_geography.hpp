#pragma once
#include "datapump/legacy/time_admission.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>

namespace datapump::legacy::detail {

// Approximate ground distance for ranking references only. No coordinates
// come from the air. See docs/legacy-time-geography.md for site provenance.
// Supply the RF carrier in Hz (not the USB dial) when known.
inline std::optional<double> time_distance_km(TimePreset preset,TimeSource source,
                                              double lat,double lon,std::uint64_t rf_hz=0) noexcept {
    using P=TimePreset;
    using S=TimeSource;
    if(!std::isfinite(lat)||!std::isfinite(lon)||std::abs(lat)>90||std::abs(lon)>180||
       (source!=S::unknown&&!source_allowed(preset,source)))return {};
    constexpr double rad=std::numbers::pi/180.;
    const auto distance=[&](double north,double east) {
        const auto a=std::sin((north-lat)*rad/2),b=std::sin((east-lon)*rad/2);
        const auto h=a*a+std::cos(lat*rad)*std::cos(north*rad)*b*b;
        return 2*6371.*std::asin(std::sqrt(std::clamp(h,0.,1.)));
    };
    const auto colorado=[&]{return distance(40.683,-105.050);};
    switch(preset) {
    case P::wwv:case P::wwv_usb:
        if(rf_hz==20000000||rf_hz==25000000)return colorado();
        return std::min(colorado(),distance(21.983,-159.767)); // WWVH
    case P::lf60: {
        const auto msf=distance(54.900,-3.267),jjy=distance(33.467,130.183);
        if(source==S::msf)return msf;
        if(source==S::jjy)return jjy;
        if(source==S::wwvb_am||source==S::wwvb_pm)return colorado();
        return std::min({msf,jjy,colorado()});
    }
    case P::jjy:return distance(37.367,140.850); // 40 kHz
    case P::dcf:return distance(50.017,9.000);
    case P::hla:return distance(36.383,127.367);
    case P::mikes:return distance(60.183,24.833);
    case P::bpc:return distance(34.450,115.833);
    case P::als:return distance(47.167,2.200);
    case P::pcsk:return distance(53.017,18.267);
    case P::rbu: {
        const auto rbu=distance(56.733,37.667),rtz=distance(52.433,103.683);
        if(rf_hz==50000)return rtz;
        if(rf_hz==66667)return rbu;
        return std::min(rbu,rtz);
    }
    case P::bpl:return distance(34.933,109.533);
    case P::bpm:return distance(35.000,109.517);
    case P::lol:return distance(-34.60,-58.45);
    case P::rwm:return distance(56.733,37.633);
    case P::vlf: // Six services share the same set of frequencies.
        return std::min({distance(48.500,134.833),distance(44.767,39.567),
                         distance(54.467,26.783),distance(64.367,41.583),
                         distance(43.050,73.617),distance(56.183,43.950)});
    default:return {};
    }
}
} // namespace datapump::legacy::detail
