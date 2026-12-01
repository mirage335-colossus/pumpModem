#pragma once

#include "fast/single_carrier_waveform.hpp"
#include <algorithm>
#include <array>
#include <complex>
#include <stdexcept>
#include <string_view>

namespace fast_historical {
// The archived v6 reference data used by the retained matrix and observer
// calculations. Operating Fast Modem obtains fresh keyed references.
inline constexpr std::string_view frame_quadrants=
    "2302031032320131321202302302101202013023230232102323121313231230"
    "1201230323031321310132012313120323010230203032131310213020130231"
    "0103231321021021320301313023131032131302313120203013202101313130"
    "1301010312123212130212132323131020310210232121323212032313230120";
inline constexpr std::array<unsigned,16> timing_quadrants{0,0,3,1,0,2,1,3,1,3,0,2,3,2,0,1};
static_assert(frame_quadrants.size()==256);

inline std::complex<double> point(unsigned order,unsigned quadrant,bool swapped) {
    if(order!=4&&order!=256)throw std::invalid_argument("Unsupported historical QAM fixture");
    const auto side=order==4?2U:16U;
    const auto axis_bits=order==4?1U:4U;
    const auto positive_i=side/2+(order==4?0U:(swapped?5U:3U));
    const auto positive_q=side/2+(order==4?0U:(swapped?3U:5U));
    const auto i=quadrant&1U?side-1-positive_i:positive_i;
    const auto q=quadrant&2U?side-1-positive_q:positive_q;
    const auto gray=[](unsigned value){return value^(value>>1U);};
    return datapump::fast::detail::square_qam_point(order,(gray(i)<<axis_bits)|gray(q));
}
inline std::complex<double> training(unsigned order,std::size_t position) {
    const auto k=(position*17+9)%64;
    const auto value=point(order,frame_quadrants[k]-'0',k%2!=0);
    return {-value.imag(),value.real()};
}
inline datapump::fast::detail::SingleCarrierSchedule::Position position(
    const datapump::fast::detail::SingleCarrierSchedule& schedule,std::size_t ordinal,std::size_t k) {
    using Kind=datapump::fast::detail::SingleCarrierSchedule::Kind;
    auto out=schedule.position(ordinal,k);
    if(out.kind==Kind::marker) {
        out.known_value=point(schedule.constellation,frame_quadrants[k]-'0',k%2!=0);
    } else if(out.kind==Kind::pilot) {
        const auto local=k-schedule.marker_symbols(ordinal);
        const auto group=local/(schedule.pilot_stride+schedule.pilot_count);
        const auto members=std::min(schedule.pilot_stride,schedule.data_symbols-group*schedule.pilot_stride);
        const auto pilot=local%(schedule.pilot_stride+schedule.pilot_count)-members;
        out.known_value=point(schedule.constellation,timing_quadrants[pilot],pilot>1&&pilot%2!=0);
    }
    return out;
}
}
