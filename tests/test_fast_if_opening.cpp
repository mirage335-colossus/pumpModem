#include "datapump/fast/modem.hpp"
#include "fast/fsk_parallel.hpp"
#include "fast/ssb_carrier.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <random>
#include <complex>
#include <cstdint>
#include <iostream>
#include <numbers>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

using namespace datapump::fast;
namespace carrier=datapump::fast::detail::ssb_carrier;
namespace {
constexpr std::uint64_t fixed_epoch=0x2671;
constexpr double if_shift=carrier::satellite_if_shift_hz;
constexpr double search_radius=6000.;
const WaveformSettings fixed_waveform{std::nullopt,fixed_epoch,{},
    detail::WireNonce{0x97,0x12,0xaf}};

void require(bool ok,const std::string& why) {
    if(!ok)throw std::runtime_error(why);
}

std::vector<float> transmitted_if(const Profile& p,double residual,bool strong_birdie=false,
                                  double if_frequency=if_shift) {
    Transmitter tx(p,[](std::span<std::uint8_t> bits) {
        for(std::size_t i=0;i<bits.size();++i)bits[i]=static_cast<std::uint8_t>(i&1U);
        return true;
    },{},fixed_waveform);
    std::vector<std::complex<float>> analytic(2048);
    std::vector<float> result;
    const auto horizon=p.modulation==ModulationFamily::fsk?carrier::fsk_search_samples(p,48000):
        p.acoustic_ofdm?carrier::ofdm_search_samples(p,48000):carrier::qam_search_samples(p,48000);
    const auto needed=horizon+9600;
    result.reserve(needed+analytic.size());
    std::uint64_t tick=0;
    const auto mixer_step=std::polar(1.,2.*std::numbers::pi*(if_frequency+residual)/48000.);
    auto mixer=std::complex<double>{1.,0.};
    while(result.size()<needed) {
        const auto count=tx.read_analytic(analytic);
        require(count!=0,"Fast opening source ended early");
        for(std::size_t i=0;i<count;++i,++tick) {
            result.push_back(static_cast<float>((std::complex<double>(analytic[i])*mixer).real()));
            mixer*=mixer_step;
            if((tick&4095U)==4095U)mixer/=std::abs(mixer);
        }
    }
    if(strong_birdie) {
        // Keep the interferer inside the searched IF, even at either edge.
        const auto hz=if_frequency+residual+(residual>0.?-5000.:5000.);
        const auto step=std::polar(1.,2.*std::numbers::pi*hz/48000.);
        auto phase=.6*step;
        for(auto& sample:result) {sample+=static_cast<float>(phase.real());phase*=step;}
    }
    return result;
}

std::optional<carrier::Proposal> open(const Profile& p,std::span<const float> pcm,
                                      double if_frequency=if_shift,double bound=search_radius) {
    const std::array<std::uint64_t,3> epochs{fixed_epoch-1,fixed_epoch,fixed_epoch+1};
    const ChannelAssumptions assumptions{};
    const carrier::Search query{p,48000,pcm,0,9599,epochs,fixed_waveform,assumptions,
        bound,{},if_frequency};
    if(p.modulation==ModulationFamily::fsk)return carrier::find_fsk(query);
    if(p.acoustic_ofdm)return carrier::find_ofdm(query);
    return carrier::find_qam(query);
}

Profile single_qam() {return capacity_profile(Channel::ssb);}

Profile compact_qam() {
    auto p=capacity_profile(Channel::ssb);
    p.symbol_rate=64.;p.carrier_hz=1500.;p.rolloff=.10;p.pilot_spacing_symbols=16;
    p.ldpc_frame_bits=1944;p.code_rate=CodeRate::half;p.interleave_depth=1;
    p.marker_spacing_intervals=1;
    validate(p);
    return p;
}

Profile narrow_fsk() {
    auto p=capacity_profile(Channel::ssb);
    apply_fsk_mode(p,"4-31.25spacing_31.25rate-FSK");
    validate(p);
    return p;
}

Profile bank_fsk() {
    auto p=capacity_profile(Channel::ssb);
    apply_fsk_mode(p,fsk::parallel::ssb_mode_id);
    validate(p);
    return p;
}

Profile ssb_ofdm() {
    auto p=capacity_profile(Channel::ssb);
    p.acoustic_ofdm=true;p.ofdm_long_delay=true;p.ofdm_interleaved=true;
    p.constellation=4;p.code_rate=CodeRate::half;p.interleave_depth=1;
    p.ldpc_frame_bits=16200;p.ofdm_fft_size=16384;p.ofdm_receiver_memory_samples=4096;
    p.ofdm_pilot_stride=2;p.ofdm_low_hz=300.;p.ofdm_high_hz=2700.;
    validate(p);
    return p;
}

void recovered(const std::string& name,const Profile& p,double residual,bool birdie=false) {
    auto pcm=transmitted_if(p,residual,birdie);
    constexpr std::size_t delay=4131;
    pcm.insert(pcm.begin(),delay,0.F);
    std::minstd_rand rng(937);
    std::normal_distribution<float> noise(0,.003F);
    for(auto& v:pcm)v+=noise(rng);
    const auto start=std::chrono::steady_clock::now();
    const auto proposal=open(p,pcm);
    std::cout<<name<<" · "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()
             <<" ms / 200 ms origin search\n";
    require(proposal.has_value(),name+" failed keyed opening at residual "+std::to_string(residual)+" Hz");
    require(proposal->epoch==fixed_epoch,name+" selected the wrong epoch");
    require(std::abs(double(proposal->origin)-delay)<(p.acoustic_ofdm?p.ofdm_fft_size/8.:fsk::parallel::uses_bank(p)?fsk::parallel::cell_samples/2.:p.modulation==ModulationFamily::fsk?576.:96.),name+" selected a displaced opening origin: "+std::to_string(proposal->origin));
    require(std::abs(proposal->offset_hz-residual)<28.,name+" reported residual "+
        std::to_string(proposal->offset_hz)+" Hz, expected "+std::to_string(residual)+" Hz");
}

void rejected_birdie() {
    const auto p=single_qam();
    auto pcm=transmitted_if(p,0.);
    std::ranges::fill(pcm,0.F);
    const auto step=std::polar(1.,2.*std::numbers::pi*(if_shift+p.carrier_hz+1375.)/48000.);
    auto phase=std::complex<double>{1.,0.};
    for(auto& sample:pcm) {sample=static_cast<float>(.9*phase.real());phase*=step;}
    require(!open(p,pcm),"unkeyed in-band birdie was accepted as a keyed opening");
}

void compare_ofdm_if_sensitivity() {
    const auto p=ssb_ofdm();
    // Compare the same keyed OFDM opening, same receiver and same sample-rate
    // noise at ordinary AF and near the wide-IF acquisition edge. Keep the
    // tests at moderate SNR, where aperture normalization can decide whether
    // a real proposal survives the keyed thresholds.
    for(const auto noise_sigma:{.01F,.1F,.25F}) {
        auto af=transmitted_if(p,0.,false,0.);
        auto wide_if=transmitted_if(p,5750.);
        constexpr std::size_t delay=4131;
        af.insert(af.begin(),delay,0.F);
        wide_if.insert(wide_if.begin(),delay,0.F);
        std::minstd_rand rng(6721);
        std::normal_distribution<float> noise(0.F,noise_sigma);
        for(std::size_t i=0;i<af.size();++i) {
            const auto n=noise(rng);
            af[i]+=n;
            wide_if[i]+=n;
        }
        const auto af_proposal=open(p,af,0.,120.);
        const auto if_proposal=open(p,wide_if,if_shift,search_radius);
        std::cout<<"OFDM AF/IF sensitivity σ="<<noise_sigma<<" · AF="
                 <<(af_proposal?"keyed":"miss")<<" · wide IF="
                 <<(if_proposal?"keyed":"miss")<<'\n';
        require(af_proposal.has_value(),"ordinary AF OFDM control failed at moderate noise");
        require(if_proposal.has_value(),"wide-IF OFDM opening missed at a noise level where AF succeeds");
        require(af_proposal->epoch==fixed_epoch&&if_proposal->epoch==fixed_epoch,
                "AF/IF sensitivity comparison selected a wrong epoch");
        require(std::abs(af_proposal->offset_hz)<15.,"ordinary AF control reported a large residual");
        require(std::abs(if_proposal->offset_hz-5750.)<28.,"wide-IF control reported a wrong residual");
    }
    auto interfered=transmitted_if(p,5750.,true);
    constexpr std::size_t delay=4131;
    interfered.insert(interfered.begin(),delay,0.F);
    std::minstd_rand rng(6721);
    std::normal_distribution<float> noise(0.F,.03F);
    for(auto& sample:interfered)sample+=noise(rng);
    const auto proposal=open(p,interfered,if_shift,search_radius);
    require(proposal.has_value()&&proposal->epoch==fixed_epoch&&
            std::abs(proposal->offset_hz-5750.)<28.,
            "wide-IF OFDM opening failed with a disjoint stronger tone");
}

void all_waveform_families() {
    recovered("single QAM + near upper bound",single_qam(),5900.);
    recovered("single QAM - near lower bound",single_qam(),-5900.);
    recovered("compact QAM + near upper bound",compact_qam(),5750.);
    recovered("compact QAM - near lower bound",compact_qam(),-5750.);
    recovered("31.25 baud FSK + near upper bound",narrow_fsk(),5900.);
    recovered("31.25 baud FSK - near lower bound",narrow_fsk(),-5900.);
    recovered("bank FSK + near upper bound",bank_fsk(),5750.);
    recovered("bank FSK - near lower bound",bank_fsk(),-5750.);
    recovered("SSB OFDM + near upper bound",ssb_ofdm(),5750.);
    recovered("SSB OFDM - near lower bound",ssb_ofdm(),-5750.);
    compare_ofdm_if_sensitivity();
    recovered("single QAM with stronger off-channel tone",single_qam(),1200.,true);
    recovered("single QAM centered",single_qam(),0.);
    rejected_birdie();
    std::minstd_rand rng(99);
    std::normal_distribution<float> noise(0,.1F);
    for(const auto& p:{single_qam(),compact_qam(),narrow_fsk(),bank_fsk(),ssb_ofdm()}) {
        auto samples=transmitted_if(p,0.);
        for(auto& x:samples)x=noise(rng);
        const auto start=std::chrono::steady_clock::now();
        const auto proposal=open(p,samples);
        std::cout<<"Noise-only · "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()
                 <<" ms / 200 ms origin search\n";
        require(!proposal,"False proposal on noise background");
    }
}
}

int main() try {
    all_waveform_families();
    std::cout<<"Fast wide-IF keyed opening regressions passed\n";
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
