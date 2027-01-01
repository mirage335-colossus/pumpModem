#include "datapump/crypto.hpp"
#include "datapump/matrix/modem.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "datapump/matrix/receiver.hpp"
#include "datapump/resampler.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <numbers>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

using namespace datapump;
using namespace datapump::matrix;

static std::uint32_t u32(const unsigned char* p) {
    return std::uint32_t(p[0]) | (std::uint32_t(p[1])<<8) |
        (std::uint32_t(p[2])<<16) | (std::uint32_t(p[3])<<24);
}
static std::uint16_t u16(const unsigned char* p) {
    return std::uint16_t(p[0]) | (std::uint16_t(p[1])<<8);
}

int main(int argc, char** argv) try {
    if (argc != 2) throw std::runtime_error("usage: rs44_probe playback.wav");
    std::ifstream in(argv[1], std::ios::binary);
    std::array<unsigned char,44> h{};
    in.read(reinterpret_cast<char*>(h.data()),h.size());
    if (!in || std::string(reinterpret_cast<char*>(h.data()),4)!="RIFF" ||
        std::string(reinterpret_cast<char*>(h.data()+8),4)!="WAVE" ||
        u32(h.data()+24)!=48000 || u16(h.data()+34)!=16 || u16(h.data()+22)!=1)
        throw std::runtime_error("expected 48 kHz mono PCM16 WAV");
    const auto bytes=u32(h.data()+40);
    if (bytes%2) throw std::runtime_error("odd PCM data length");

    Profile p{.copies=6,.address_mode=AddressMode::utc,.waveform=Waveform::mid_15_62,
              .audio_carrier_hz=1650.,.rf_shift_hz=145967350.,.coded_mfsk=true,.mfsk_looks=160,
              .mfsk_blind_limit=7};
    p.fec_channel=FecChannel::parse("0");
    p.satellite_channel=SatelliteChannel::scheduled(44909);
    p.validate();
    LinkInputs link{.shift_hz=145967350.,.shift_oscillator="ic-7100",.spread="hf-best",
                    .carrier_hz=145969000.,.nominal_rf_shift_hz=145967350.,
                    .rf_reference_hz=.5*(145969000.+435636000.)};
    Search s=plan_search_for_profile(link,p);
    s.compute=Compute::cpu; s.workers=1; s.keep_detector=false;
    s.quiet_slots=satellite_quiet_slots;
    s.validate(p.iq_rate());
    Receiver rx(p,Crypto::amateur(),s);
    constexpr double first_utc=1798767070.0;
    rx.set_capture_utc(UtcTime(std::chrono::nanoseconds(std::llround(first_utc*1e9))));
    audio::Resampler ri(48000,8000), rq(48000,8000);

    std::array<std::int16_t,12000> pcm{};
    std::array<float,12000> re{},im{};
    std::array<float,4096> rr{},ii{};
    std::vector<Sample> iq;
    iq.reserve(4096);
    std::uint64_t input_frame=0;
    unsigned data=0, quiet=0, complete=0;
    auto consume=[&](std::span<const float> a,std::span<const float> b,bool drain) {
        for (std::size_t n=0;n<a.size();++n) iq.emplace_back(a[n],b[n]);
        while (iq.size()>=2048 || (drain && !iq.empty())) {
            const auto n=std::min<std::size_t>(iq.size(),2048);
            for (const auto& r:rx.push_stream(std::span<const Sample>(iq).first(n))) {
                if (r.decision==Decision::data) {
                    ++data;
                    std::cout<<"DATA sample="<<r.first_sample<<" score="<<r.score
                             <<" cutoff="<<r.cutoff<<" carrier_hz="<<r.carrier_hz;
                    if(r.payload) std::cout<<" payload="<<*r.payload;
                    std::cout<<'\n';
                } else if(r.decision==Decision::quiet || r.decision==Decision::complete) {
                    ++quiet; if(r.decision==Decision::complete) ++complete;
                    std::cout<<(r.decision==Decision::complete?"COMPLETE":"QUIET")
                             <<" sample="<<r.first_sample<<" score="<<r.score<<'\n';
                }
            }
            iq.erase(iq.begin(),iq.begin()+n);
        }
    };
    auto run_resampler=[&](std::span<const float> a,std::span<const float> b,bool end) {
        std::size_t used=0;
        do {
            const auto x=ri.process(a.subspan(used),rr,end);
            const auto y=rq.process(b.subspan(used),ii,end);
            if(x.consumed!=y.consumed || x.produced!=y.produced)
                throw std::runtime_error("I/Q resampler lost alignment");
            used+=x.consumed;
            if(x.produced) consume(std::span<const float>(rr).first(x.produced),std::span<const float>(ii).first(x.produced),false);
            if(!x.consumed && !x.produced) break;
        } while(used<a.size() || (end && (!ri.finished() || !rq.finished())));
        if(used!=a.size()) throw std::runtime_error("resampler input remainder");
    };

    std::uint64_t seen=0;
    const auto t0=std::chrono::steady_clock::now();
    while (seen<bytes/2) {
        const auto n=std::min<std::uint64_t>(pcm.size(),bytes/2-seen);
        in.read(reinterpret_cast<char*>(pcm.data()),static_cast<std::streamsize>(n*2));
        if (std::uint64_t(in.gcount())!=n*2) throw std::runtime_error("truncated WAV");
        for(std::size_t k=0;k<n;++k) {
            const float x=float(pcm[k])/32768.f;
            const double phase=2*std::numbers::pi*1650.0*double(input_frame++)/48000.0;
            re[k]=2*x*float(std::cos(phase));
            im[k]=-2*x*float(std::sin(phase));
        }
        run_resampler(std::span<const float>(re).first(n),std::span<const float>(im).first(n),false);
        seen+=n;
    }
    run_resampler({}, {}, true);
    consume({}, {}, true);
    for(const auto& r:rx.push_stream({},true)) {
        if(r.decision==Decision::data) { ++data; if(r.payload) std::cout<<"DATA payload="<<*r.payload<<'\n'; }
        else if(r.decision==Decision::quiet || r.decision==Decision::complete) {
            ++quiet; if(r.decision==Decision::complete) ++complete;
            std::cout<<(r.decision==Decision::complete?"COMPLETE":"QUIET")<<" sample="<<r.first_sample<<'\n';
        }
    }
    auto interrupted=rx.interrupted_data();
    if(interrupted) std::cout<<"INTERRUPTED sample="<<interrupted->first_sample
                             <<" score="<<interrupted->score<<" cutoff="<<interrupted->cutoff<<'\n';
    const auto proc=rx.processing();
    if(proc.energy_maximum) std::cout<<"ENERGY_MAXIMUM="<<*proc.energy_maximum<<'\n';
    if(proc.energy_maximum_cutoff) std::cout<<"ENERGY_CUTOFF="<<*proc.energy_maximum_cutoff<<'\n';
    if(proc.acquisition_observation)
        std::cout<<"ACQUISITION score="<<proc.acquisition_observation->score
                 <<" cutoff="<<proc.acquisition_observation->cutoff
                 <<" decision="<<int(proc.acquisition_observation->decision)<<'\n';
    const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t0).count();
    std::cout<<"SUMMARY seconds="<<double(bytes/2)/48000.0<<" data="<<data<<" quiet="<<quiet
             <<" complete="<<complete<<" input_gaps="<<rx.processing().input_gaps
             <<" cpu_wall_ms="<<ms<<" receiver_workers="<<s.workers<<'\n';
    return 0;
} catch (const std::exception& e) { std::cerr<<"error: "<<e.what()<<'\n'; return 2; }
