#pragma once

#include "datapump/crypto.hpp"
#include "datapump/matrix/receiver.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>

namespace matrix_sub9_interference {
using namespace datapump::matrix;

enum class Background { clean, carrier, drifting, impulses, two_carriers, reversed, accelerating };

struct Result { bool data{}, complete{}; float score{}; unsigned quiet{}; double seconds{}; };

inline std::vector<Sample> fixture(const Profile& p, Background kind, int strength,
                                   unsigned seed, bool message, bool missed) {
    const auto key = datapump::Crypto::amateur();
    const auto tx = modulate(p,make_schedule(p,key,1),341);
    std::vector<Sample> input(3*tx.size()+2*cell_samples), interference(input.size());
    if (message) std::copy(tx.begin(),tx.end(),input.begin());
    if (message && missed) std::fill_n(input.begin(),2*p.tone_samples(),Sample{});
    double energy=0., nuisance=0.;
    for (const auto z:tx) energy+=std::norm(z);
    energy/=tx.size();
    for (std::size_t i=0;i<input.size();++i) {
        const double t=i/p.iq_rate_hz(), tau=2*std::numbers::pi;
        switch(kind) {
        case Background::clean: break;
        case Background::carrier: interference[i]=std::polar(1.,tau*.01317*t); break;
        case Background::drifting:
            interference[i]=std::polar(1.,tau*(-.0073*t+.00000011*t*t)); break;
        case Background::reversed:
            interference[i]=std::polar(1.,tau*(.0091*t-.000000085*t*t)); break;
        case Background::accelerating:
            interference[i]=std::polar(1.,tau*(-.014*t+.00000015*t*t+1.e-12*t*t*t)); break;
        case Background::impulses:
            interference[i]={(i%870<12)?12.f:0.f,(i%1378<18)?10.f:0.f}; break;
        case Background::two_carriers:
            interference[i]=std::polar(1.,tau*.01317*t)+std::polar(.7,tau*(-.01829*t)); break;
        }
        if(i<tx.size()) nuisance+=std::norm(interference[i]);
    }
    nuisance/=tx.size();
    const float gain=nuisance>0?float(std::sqrt(energy*std::pow(10.,strength/10.)/nuisance)):0.f;
    std::mt19937_64 random(seed);
    constexpr double cn0=-15.;
    std::normal_distribution<float> noise(0.f,float(std::sqrt(.5*energy*p.iq_rate_hz()*std::pow(10.,-cn0/10.))));
    for(std::size_t i=0;i<input.size();++i)
        input[i]+=Sample{noise(random),noise(random)}+gain*interference[i];
    return input;
}

inline Result receive(const Profile& p,std::span<const Sample> input,bool enabled,bool message,
                       bool wrong=false,std::size_t chunk=8192) {
    Search s{.first_ordinal=1,.ordinal_count=1,.quiet_slots=2,.carrier_radius_hz=.005f,.workers=2,
        .compute=Compute::cpu,.keep_detector=false,.spread=true,.spread_bins=1,.configured_start=true};
    s.suppress_interference=enabled;
    const std::array<std::uint8_t,64> serpent{17}, aes{29};
    Receiver rx(p,wrong?datapump::Crypto::from_independent_roots(serpent,aes):datapump::Crypto::amateur(),s);
    Result result;
    const auto start=std::chrono::steady_clock::now();
    for(std::size_t i=0;i<input.size();i+=chunk) {
        const auto count=std::min(chunk,input.size()-i);
        for(const auto& r:rx.push_stream(input.subspan(i,count),i+count==input.size())) {
            if(r.decision==Decision::data) {
                if(!message || wrong || result.data || r.payload!=341 || r.ordinal!=1 || result.complete)
                    throw std::runtime_error("Sub9 interference admitted unexpected DATA");
                result.data=true;result.score=r.score;
            } else if(r.decision==Decision::complete) {
                if(!result.data || result.quiet!=1 || result.complete || r.scored_through<3*p.block_samples())
                    throw std::runtime_error("Sub9 interference closed without physical quiet");
                result.complete=true;++result.quiet;
            } else if(result.data && !result.complete) {
                if(r.decision==Decision::quiet)++result.quiet;
                else result.quiet=0;
            }
        }
    }
    result.seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    const auto processing=rx.processing();
    if(processing.received!=input.size() || processing.input_gaps ||
       processing.interference.pending_samples || (enabled && !processing.interference.lookahead_samples))
        throw std::runtime_error("Sub9 interference lost samples");
    return result;
}

inline void run(bool report=false) {
    const Profile p{.copies=1,.cells_per_tone=2,.waveform=Waveform::sub9,.audio_carrier_hz=8125.};
    unsigned before=0,after=0;
    for(const auto kind:{Background::clean,Background::carrier,Background::drifting,
                         Background::impulses,Background::two_carriers})
        for(int db:{10,20,30}) for(unsigned seed:{1u,2u,3u}) {
            if(kind==Background::clean && db!=10)continue;
            const auto iq=fixture(p,kind,db,seed,true,seed==3);
            const auto raw=receive(p,iq,false,true), treated=receive(p,iq,true,true);
            before+=raw.complete;after+=treated.complete;
            if(raw.complete && !treated.complete)
                throw std::runtime_error("Sub9 interference lost a paired prior success");
            if(!treated.complete)
                throw std::runtime_error("Sub9 interference failed a required DATA/quiet replay");
            if(report)std::cout<<"Sub9 kind="<<unsigned(kind)<<" aggregate_db="<<db<<" seed="<<seed
                              <<" missed="<<(seed==3)<<" raw="<<raw.complete<<" filtered="<<treated.complete
                              <<" raw_s="<<raw.seconds<<" filtered_s="<<treated.seconds<<'\n';
        }
    // Opposite drift and changing velocity use fresh noise realizations.
    // Both must retain the wanted word while the ridge moves through it.
    for(const auto kind:{Background::reversed,Background::accelerating})
        for(unsigned seed:{4u,5u,6u}) {
            const auto iq=fixture(p,kind,30,seed,true,seed==6);
            const auto raw=receive(p,iq,false,true), treated=receive(p,iq,true,true);
            if(!treated.complete)
                throw std::runtime_error("Sub9 moving-line holdout failed DATA or physical quiet");
            if(report)std::cout<<"Sub9 drift holdout kind="<<unsigned(kind)<<" seed="<<seed
                              <<" raw="<<raw.complete<<" filtered="<<treated.complete<<'\n';
        }
    for(const auto kind:{Background::carrier,Background::drifting,Background::impulses,Background::two_carriers,
                         Background::reversed,Background::accelerating}) {
        const auto absent=fixture(p,kind,30,71,false,false);
        const auto wanted=fixture(p,kind,30,72,true,false);
        for(bool guard:{false,true}) {
            receive(p,absent,guard,false);
            receive(p,wanted,guard,true,true);
        }
    }
    // Protect the longest supported held tone and continuity at tiny reads.
    auto slow=p;slow.cells_per_tone=sub9_cells_per_tone;
    const auto quiet=fixture(slow,Background::clean,0,73,true,false);
    const auto a=receive(slow,quiet,true,true), b=receive(slow,quiet,true,true,false,113);
    if(!a.complete || !b.complete || a.score!=b.score)
        throw std::runtime_error("Sub9 long clean tone or input segmentation changed reception");
    if(report)std::cout<<"Sub9 paired completions "<<before<<" -> "<<after<<" /39; long hold and controls passed\n";
}
} // namespace matrix_sub9_interference
