#pragma once

#include "tunnel_sonate_recording_input.hpp"
#include "tunnel/if_filter.hpp"
#include <sstream>

namespace sonate_capture {
// Native, whole-capture impairment only. Never pass the signal translation,
// orbit, carrier measurements or any page information to the decoder.
namespace detail {
inline void filter_if(std::vector<C>& iq,const std::vector<C>& taps) {
    using namespace datapump::modem::detail::search_fft;
    constexpr std::size_t n=32768;
    const auto overlap=taps.size()-1,stride=n-overlap;
    FloatPlan plan(n);
    std::vector<C> kernel(n),buf(n),previous(overlap);
    std::copy(taps.begin(),taps.end(),kernel.begin());
    fft(kernel,false,plan);
    for(std::size_t at=0;at<iq.size();at+=stride) {
        const auto count=std::min(stride,iq.size()-at);
        std::copy(previous.begin(),previous.end(),buf.begin());
        std::copy_n(iq.begin()+at,count,buf.begin()+overlap);
        std::fill(buf.begin()+overlap+count,buf.end(),C{});
        std::copy_n(buf.begin()+stride,overlap,previous.begin());
        fft(buf,false,plan);
        for(std::size_t k=0;k<n;++k)buf[k]*=kernel[k];
        fft(buf,true,plan);
        std::copy_n(buf.begin()+overlap,count,iq.begin()+at);
    }
}

// The archived web radios tracked 145.813 MHz to put the downlink at
// 12 kHz. Restore that nominal motion from the preserved one-second orbit
// model. Receiver command latency and oscillator error remain in the audio.
inline std::array<double,385> restore_doppler(std::string_view site) {
    std::array<double,385> offsets{};
    const auto file=site=="nm"?"NM59112.orbit.tsv":"FW59112.orbit.tsv";
    std::ifstream in(fs::path(SONATE_IF_ARCHIVE)/"orbit"/file);
    std::string row;
    std::size_t n=0;
    while(n<offsets.size()&&std::getline(in,row)) {
        double utc,az,el,range,speed;
        if(!(std::istringstream(row)>>utc>>az>>el>>range>>speed)||utc<opening)continue;
        if(utc!=opening+n||!(std::abs(speed)<10.))throw std::runtime_error("bad archived Doppler row");
        offsets[n++]=-145813000.*speed/299792.458;
    }
    if(n!=offsets.size())throw std::runtime_error("missing archived Doppler row");
    return offsets;
}
} // namespace detail

inline std::vector<float> model_if(std::span<const std::int16_t> input,std::string_view site,
                                  bool moving,double shift,double noise_db,unsigned seed,
                                  std::span<const double> dials={}) {
    if(!dials.empty()&&(!moving||dials.size()!=pass_samples/(4*rate)))
        throw std::invalid_argument("tracked IF needs a dial per key and orbital motion");
    if(input.size()!=pass_samples||!(std::abs(shift)<=10000.))
        throw std::invalid_argument("invalid IF impairment");
    using namespace datapump::tunnel;
    using detail::C;
    constexpr std::array<C,4> osc{{{1,0},{0,1},{-1,0},{0,-1}}};
    std::vector<C> iq(input.size());
    for(std::size_t k=0;k<iq.size();++k)iq[k]=std::conj(osc[k%4])*(input[k]/32768.f);
    // Reject the real-input image before moving anything. Compensate the
    // conversion filter's group delay only. Retain the simulated radio
    // filter's delay and continuous state, also across later PTT cuts.
    detail::filter_if(iq,rf_filter::lowpass_taps(255,10800.));
    constexpr std::size_t delay=127;
    const auto offsets=moving?detail::restore_doppler(site):std::array<double,385>{};
    double phase=0;
    for(std::size_t k=0;k<iq.size();++k) {
        const auto i=k/rate;
        // Restore the SDR correction first, then mix against the simulated
        // radio dial. No correction derived from measured replies is used.
        const double tuning=dials.empty()?0.:dials[i/4]-145825000.;
        const auto hz=shift-tuning+std::lerp(offsets[i],offsets[i+1],double(k%rate)/rate);
        iq[k]=k+delay<iq.size()?iq[k+delay]*std::polar(1.f,float(phase)):C{};
        phase=std::remainder(phase+2.*std::numbers::pi*hz/rate,2.*std::numbers::pi);
    }
    detail::filter_if(iq,rf_filter::if12_taps());
    auto pcm=prepare(input,noise_db,seed,false,true);
    for(std::size_t k=0;k<iq.size();++k)pcm[k]+=2.f*(iq[k]*osc[k%4]).real();
    return pcm;
}
} // namespace sonate_capture
