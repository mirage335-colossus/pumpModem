#pragma once

#include "datapump/matrix/modem.hpp"
#include "datapump/satellite/so131.hpp"
#include "tone_transition.hpp"

#include <array>
#include <numbers>
#include <stdexcept>

namespace datapump::matrix::detail {

inline satellite::So131Precompensation so131_precompensation(const Profile& p,bool pcm) {
    if (!p.coded_mfsk || p.fm_compact || p.hopping || p.fhss.enabled() || p.guarded_hops())
        throw std::invalid_argument("SO-131 compensation requires direct, fixed-channel Matrix FSK");
    if (p.so131_narrow) {
        p.validate();
        return {pcm ? audio_rate : p.iq_rate_hz(), pcm ? p.transmit_audio_center_hz() : 0.,
                satellite::so131_low_hz,satellite::so131_high_hz,true};
    }
    const auto first=p.position_begin();
    return {pcm ? audio_rate : p.iq_rate_hz(), pcm ? p.transmit_audio_center_hz() : 0.,
            p.position_hz(first),p.position_hz(first+p.position_extent()-1)};
}

// A word's frequency area is known from the already interleaved tones.
// The symmetric frequency glide preserves area. The phase glide contributes
// the shortest keyed turn. Ignore the partial glides at the two ends of
// the preview only. The sample-level inverse still follows both exactly.
// Try one offset for the entire word before moving the received grid
// between sections. Each predicted command is affine in that offset.
// Intersect its feasible intervals at the two ends of each hold. This
// forecast does not replace the sample-by-sample physical command limit.
template<class Select,class Emit>
void so131_sections(satellite::So131Precompensation& inverse,std::size_t tones,
                    std::size_t hold,unsigned rate,std::size_t first,std::size_t count,
                    Select select,Emit emit) {
    const auto limit=std::max<std::size_t>(1,(rate*1024/100)/hold);
    const auto sections=(tones+limit-1)/limit;
    const auto width=(tones+sections-1)/sections;
    const auto frames=width*hold;
    const double duration=double(hold)/rate;
    const auto plan=[&](std::size_t start,std::size_t end,bool whole) {
        constexpr double gain=satellite::so131_fitted_gain;
        constexpr double tau=satellite::so131_fitted_tau_seconds;
        const auto base=inverse.background_hz();
        double cycles=0.,low=-satellite::so131_max_bias_hz,high=satellite::so131_max_bias_hz;
        int last=0;
        for (auto i=start;i<end;++i) {
            const auto tone=select(i);
            const double hz=(first_bin+int(tone.position))*(8000./cell_samples);
            if (i!=start) cycles+=.25*shortest_turn(int(tone.phase_quarters)-last);
            last=tone.phase_quarters;
            const auto constrain=[&](double t) {
                const double u=base+(hz+cycles/tau)/gain;
                const double slope=(1.+t/tau)/gain;
                low=std::max(low,(satellite::so131_low_hz-u)/slope);
                high=std::min(high,(satellite::so131_high_hz-u)/slope);
            };
            constrain((i-start)*duration);
            cycles+=hz*duration;
            constrain((i+1-start)*duration);
            if (whole && low>high) return false;
        }
        if (low<=high) inverse.center_section(cycles,(end-start)*duration,whole,low,high);
        else inverse.center_section(cycles,(end-start)*duration);
        return true;
    };
    // Bound the lookahead even for manually configured long trains.
    if (!first && tones<=3*limit && plan(0,tones,true)) return emit(0,count);
    if (first && inverse.whole_word()) return emit(0,count);
    for (std::size_t at=first;at<first+count;) {
        if (at%frames==0) {
            const auto start=at/hold;
            plan(start,std::min(tones,start+width),false);
        }
        const auto n=std::min(first+count-at,frames-at%frames);
        emit(at-first,n);
        at+=n;
    }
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
    const auto render=[&](std::size_t at,std::size_t count) {
        for (std::size_t i=at;i<at+count;++i) {
            const double angle=inverse.correction({output[i],q[i]})+(tuning.empty()?0.:tuning[i]);
            output[i]=static_cast<float>(output[i]*std::cos(angle)-q[i]*std::sin(angle));
        }
    };
    if (inverse.narrow() && n) {
        const auto tones=waveform.tones();
        so131_sections(inverse,tones.size(),waveform.size_samples()/tones.size(),audio_rate,first,n,
                       [&](std::size_t i) {return tones[i];},render);
    } else render(0,n);
    return n;
}

} // namespace datapump::matrix::detail
