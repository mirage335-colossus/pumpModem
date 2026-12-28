#pragma once

#include "datapump/matrix/modem.hpp"
#include "datapump/satellite/so131.hpp"

#include <array>
#include <numbers>
#include <stdexcept>

namespace datapump::matrix::detail {

inline satellite::So131Precompensation so131_precompensation(const Profile& p,bool pcm) {
    if (!p.coded_mfsk || p.fm_compact || p.hopping || p.fhss.enabled() || p.guarded_hops())
        throw std::invalid_argument("SO-131 compensation requires direct, fixed-channel Matrix FSK");
    const auto first=p.position_begin();
    return {pcm ? audio_rate : p.iq_rate_hz(), pcm ? p.transmit_audio_center_hz() : 0.,
            p.position_hz(first),p.position_hz(first+p.position_extent()-1)};
}

// Use the canonical keyed and smoothed signal, including interleaved
// word boundaries. Both quadratures have the same physical time origin.
// The small, fixed block consumes no extra time on the air.
inline std::size_t render_so131(satellite::So131Precompensation& inverse,
                                const AudioWaveform& waveform,std::span<float> output,
                                std::size_t first,std::span<const double> tuning) {
    static constexpr auto quarter=[] {
        std::array<double,1024> values{};
        values.fill(-std::numbers::pi/2.);
        return values;
    }();
    std::array<float,quarter.size()> q;
    const auto n=waveform.render(output.first(std::min(output.size(),q.size())),first);
    if ((!tuning.empty() && tuning.size()<n) ||
        waveform.render(std::span(q).first(n),first,quarter)!=n)
        throw std::invalid_argument("Incomplete SO-131 analytic transmit block");
    for (std::size_t i=0;i<n;++i) {
        const double angle=inverse.correction({output[i],q[i]})+(tuning.empty()?0.:tuning[i]);
        output[i]=static_cast<float>(output[i]*std::cos(angle)-q[i]*std::sin(angle));
    }
    return n;
}

} // namespace datapump::matrix::detail
