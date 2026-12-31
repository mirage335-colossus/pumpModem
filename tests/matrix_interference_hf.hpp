#pragma once

// Paired, fixed-calendar receiver trials for strong narrow and mixed
// interference. Both receiver variants see the same complete IQ buffer,
// including the same wanted waveform, noise and interfering samples.
#include "datapump/crypto.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/matrix/modem.hpp"
#include "datapump/matrix/receiver.hpp"
#include "matrix/simulation_interference.hpp"
#include "matrix/tone_observation.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <iostream>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace hf_trials {
using namespace datapump::matrix;
inline void check(bool ok,std::string_view why) {
    if(!ok)throw std::runtime_error(std::string(why));
}
struct Outcome {
    bool exact_data=false,any_data=false,complete=false;
    double seconds=0.;
    std::uint64_t backlog=0;
    std::uint64_t projection_units=0;
    std::uint64_t conditioned_samples=0;
    unsigned max_lines=0;
    std::uint64_t pulses=0, swept=0;
    std::vector<Receipt> receipts;
};
inline Outcome receive(std::span<const Sample> iq,bool suppress,bool blind=false,bool wrong_key=false,
                       bool causal=false) {
    const auto right_key=datapump::Crypto::amateur();
    std::array<std::uint8_t,64> wrong_serpent{},wrong_aes{};
    wrong_serpent.fill(0x5a);
    wrong_aes.fill(0xa5);
    const datapump::Crypto key=wrong_key?
        datapump::Crypto::from_independent_roots(wrong_serpent,wrong_aes):right_key;
    Profile p{.copies=4,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=4};
    Search s;
    s.compute=Compute::cpu;
    s.workers=2;
    s.first_ordinal=1;
    s.ordinal_count=1;
    s.quiet_slots=2;
    s.carrier_radius_hz=0.f;
    s.configured_start=!blind;
    if(blind) s.acquisition_window_samples=unsigned(3*p.iq_rate_hz()/4);
    s.suppress_interference=suppress;
    s.keep_detector=false;
    Receiver rx(p,key,s);
    const auto before=std::chrono::steady_clock::now();
    Outcome out;
    out.receipts=causal ? rx.push(iq) : rx.push_stream(iq,true);
    out.seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-before).count();
    const auto stats=rx.processing();
    out.backlog=stats.backlog_samples;
    out.projection_units=stats.projection.units;
    out.conditioned_samples=stats.interference.conditioned_samples;
    out.max_lines=stats.interference.max_lines;
    out.pulses=stats.interference.transient_samples;
    out.swept=stats.interference.swept_samples;
    constexpr std::uint16_t expected=0x3ec;
    for(const auto& r:out.receipts) {
        out.any_data|=r.decision==Decision::data;
        out.exact_data|=r.decision==Decision::data&&r.payload==expected&&r.ordinal==1;
        out.complete|=r.decision==Decision::complete;
        if(r.decision==Decision::data&&(r.payload!=expected||r.ordinal!=1))
            throw std::runtime_error("Matrix interference trial admitted a wrong DATA word");
    }
    return out;
}
enum class Pattern { randomized, on_grid, drifting_off_grid };
inline std::vector<Sample> fixture(bool message,int power_db,InterferenceKind kind,
                                   bool missed_begin,std::uint64_t seed,
                                   Pattern pattern=Pattern::randomized,bool blind_lead=false,
                                   double cn0_db_hz=23.) {
    const auto key=datapump::Crypto::amateur();
    Profile p{.copies=4,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=4};
    constexpr unsigned quiet_slots=2;
    const auto block=p.block_samples();
    const auto lead=blind_lead?std::size_t(p.iq_rate_hz()/4):std::size_t(0);
    // Interference remains present through the expected physical quiet slots.
    // A short tail supplies the last window's right support. There are
    // no additional pristine slots available after the interference.
    const auto active=block*(1+quiet_slots);
    std::vector<Sample> iq(lead+active+p.tone_samples()*2);
    std::vector<Sample> reference(block);
    modulate_into(p,make_schedule(p,key,1),0x3ec,reference);
    if(message)std::copy(reference.begin(),reference.end(),iq.begin()+std::ptrdiff_t(lead));
    double signal_power=0.;
    for(const auto z:reference)signal_power+=std::norm(z);
    signal_power/=block;
    check(signal_power>0.,"Matrix interference fixture has no transmitted energy");
    std::mt19937_64 rng(seed^0x48462d524649ULL);
    const float noise_sigma=float(std::sqrt(signal_power*p.iq_rate_hz()*.5*std::pow(10.,-cn0_db_hz/10.)));
    std::normal_distribution<float> gaussian(0.f,noise_sigma);
    for(auto& z:iq)z+=Sample{gaussian(rng),gaussian(rng)};
    if(missed_begin&&message)
        for(std::size_t i=lead;i<lead+block/12;++i) iq[i]-=reference[i-lead];
    if(power_db>0) {
        const float gain=float(std::sqrt(signal_power));
        if(pattern==Pattern::randomized) {
            detail::SimulationInterferenceSource source({kind,double(power_db)},seed,
                                                        p.iq_rate_hz(),p.tone_spacing_hz());
            for(std::size_t i=0;i<iq.size();++i)
                iq[i]+=static_cast<Sample>(source.sample(i))*gain;
        } else {
            // A single deterministic line gives a controlled on-grid case and
            // a separate off-grid, linearly moving case. Both use the same
            // requested mean-square ratio as the randomized source.
            constexpr double tau=6.2831853071795864769;
            const double amplitude=gain*std::sqrt(std::pow(10.,power_db/10.));
            const double f0=pattern==Pattern::on_grid?2.*p.tone_spacing_hz():
                                                        2.*p.tone_spacing_hz()+7.3;
            const double drift=pattern==Pattern::on_grid?0.:.55;
            for(std::size_t i=0;i<iq.size();++i) {
                const double t=double(i)/p.iq_rate_hz();
                const double phase=tau*(f0*t+.5*drift*t*t)+.17320508075688773;
                iq[i]+=Sample{float(amplitude*std::cos(phase)),
                                   float(amplitude*std::sin(phase))};
            }
        }
    }
    return iq;
}
inline void print(std::string_view kind,int db,bool missed,bool blind,
                  const Outcome& raw,const Outcome& filtered) {
    std::cout<<"HF-RFI kind="<<kind<<" aggregate_db="<<db
             <<" power_reference=wanted_DATA_mean_square_before_noise_and_fading"
             <<" missed_begin="<<missed
             <<" blind="<<blind
             <<" raw_data="<<raw.exact_data<<" raw_complete="<<raw.complete
             <<" raw_s="<<raw.seconds<<" raw_backlog="<<raw.backlog
             <<" filtered_data="<<filtered.exact_data
             <<" filtered_complete="<<filtered.complete
             <<" filtered_s="<<filtered.seconds<<" filtered_backlog="<<filtered.backlog
             <<" raw_conditioned_samples="<<raw.conditioned_samples
             <<" filtered_conditioned_samples="<<filtered.conditioned_samples
             <<" raw_max_lines="<<raw.max_lines
             <<" filtered_max_lines="<<filtered.max_lines
             <<"\n";
}
// A small paired response curve, for diagnosis rather than certification.
// Reuse each realization as C/N0 varies so random changes in line frequency
// don't dominate the comparison. Half of the words lose the first 1/12.
inline void sweep() {
    for (int mode=0; mode<4; ++mode) for (int cn0:{13,15,17,19,21,23,25,27}) {
        unsigned baseline=0, filtered=0, lost=0;
        double sec=0., raw_sec=0.;
        for (unsigned i=0; i<8; ++i) {
            const auto iq=fixture(true,mode==0?0:mode==1?30:mode==2?10:20,
                mode<2?InterferenceKind::carriers:InterferenceKind::mixed, i%2,
                0x3369134+i,Pattern::randomized,false,cn0);
            const auto a=receive(iq,false), b=receive(iq,true);
            const bool before=a.exact_data&&a.complete, after=b.exact_data&&b.complete;
            baseline+=before;
            filtered+=after;
            lost+=before&&!after;
            sec+=b.seconds;
            raw_sec+=a.seconds;
        }
        std::cout<<std::array{"clean","carriers30","mixed10","mixed20"}[mode]
                 <<" cn0="<<cn0<<" raw="<<baseline<<" guarded="<<filtered
                 <<" lost="<<lost<<" raw_s="<<raw_sec<<" guarded_s="<<sec<<std::endl;
    }
}
inline constexpr std::array disturbances{
    std::pair{InterferenceKind::whistle,"whistle"},
    std::pair{InterferenceKind::comb,"comb"},
    std::pair{InterferenceKind::am_harmonics,"am"},
    std::pair{InterferenceKind::lightning,"lightning"},
    std::pair{InterferenceKind::ignition,"ignition"},
    std::pair{InterferenceKind::mixed,"mixed"},
};

// Preserve the noise, onset, payload and line placement when comparing
// treatments. The separate validation seeds span three wanted levels.
enum class Series { quick, validation, holdout, replication };
inline void families(Series series) {
    const int trials=series==Series::quick?2:4;
    const auto first=series==Series::replication?0x332c130ull:
                     series==Series::holdout?0x7d1803ull:
                     series==Series::validation?0x58a923ull:0x45c021ull;
    for(const auto& [kind,name]:disturbances) {
        for(int cn0 : {19,21,23,27}) {
            if((cn0==21)!=(series==Series::holdout || series==Series::replication))continue;
            if(series==Series::quick && cn0!=23)continue;
            for(int db:{3,10,20,30,40}) {
                unsigned raw=0,treated=0,peaks=0;
                double sec=0.,untreated=0.;
                std::uint64_t swept=0,pulses=0;
                for(int i=0;i<trials;++i) {
                    const auto seed=first+i;
                    const auto iq=fixture(true,db,kind,i%2,seed,Pattern::randomized,false,cn0);
                    const auto a=receive(iq,false), b=receive(iq,true);
                    raw|=unsigned(a.exact_data&&a.complete)<<i;
                    treated|=unsigned(b.exact_data&&b.complete)<<i;
                    swept+=b.swept;
                    pulses+=b.pulses;
                    peaks=std::max(peaks,b.max_lines);
                    sec+=b.seconds;
                    untreated+=a.seconds;
                }
                std::cout<<name<<" "<<cn0<<" "<<db<<" "<<raw<<" "<<treated<<" "
                         <<peaks<<" "<<swept<<" "<<pulses<<" "<<untreated<<" "<<sec<<std::endl;
            }
        }
        for(bool wrong:{false,true}) {
            const auto iq=fixture(wrong,30,kind,false,0x971cc,Pattern::randomized,true);
            for(bool enabled:{false,true}) {
                const auto result=receive(iq,enabled,true,wrong);
                check(!result.any_data && !result.complete,"Interference admitted a false message");
            }
        }
    }
}
// Admit DATA before injecting two full occupied slots of interference.
// No delayed closure or vanished middle words may hide behind a successful
// acquisition at the end. Genuine quiet starts only after the fifth word.
inline void occupied_slots() {
    const auto key=datapump::Crypto::amateur();
    Profile p{.copies=4,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=4};
    p.mfsk_blind_limit=1;
    const auto block=p.block_samples();
    const Search s{.first_ordinal=1,.ordinal_count=1,.quiet_slots=2,.carrier_radius_hz=0,
                   .workers=2,.compute=Compute::cpu,.keep_detector=false,.configured_start=true};
    constexpr std::array<std::uint16_t,5> payload{83,39,832,12,291};
    std::vector<Sample> iq((payload.size()+2)*block+p.tone_samples()*2);
    for(unsigned j=0;j<payload.size();++j)
        modulate_into(p,make_schedule(p,key,1+j),payload[j],std::span(iq).subspan(j*block,block));
    double power=0;
    for(auto z:iq) power+=std::norm(z);
    power/=block*payload.size();
    const detail::SimulationInterferenceSource comb({InterferenceKind::comb,30.},0x37822,
                                                     p.iq_rate_hz(),p.tone_spacing_hz());
    const detail::SimulationInterferenceSource pulses({InterferenceKind::ignition,20.},0x95331,
                                                       p.iq_rate_hz(),p.tone_spacing_hz());
    std::mt19937 rng(44691);
    std::normal_distribution<float> noise(0.f,float(std::sqrt(.5*p.iq_rate_hz()*power*.001)));
    for(std::size_t i=0;i<iq.size();++i) {
        iq[i]+=Sample{noise(rng),noise(rng)};
        if(i>=2*block && i<4*block)
            iq[i]+=Sample(std::sqrt(power)*(comb.sample(i)+pulses.sample(i)));
    }
    Receiver rx(p,key,s);
    unsigned next=0,quiet=0,closed=0;
    for(std::size_t offset=0;offset<iq.size();) {
        const auto n=std::min<std::size_t>({2048,iq.size()-offset,block-offset%block});
        if(offset==2*block) check(next>0,"No DATA admitted before interference");
        const auto receipts=rx.push_stream(std::span(iq).subspan(offset,n),offset+n==iq.size());
        offset+=n;
        for(const auto& r:receipts) {
            if(r.decision==Decision::data) {
                check(!quiet && !closed && next<payload.size() && r.ordinal==next+1 &&
                      r.payload==payload[next],"Lost DATA around two occupied slots");
                ++next;
            } else if(r.decision==Decision::quiet && !closed) {
                check(next==payload.size() && offset>=(payload.size()+1)*block,
                      "Interference manufactured a quiet slot");
                ++quiet;
            } else if(r.decision==Decision::complete) {
                check(next==payload.size() && quiet==1 && !closed && offset>=(payload.size()+2)*block,
                      "Premature closure in occupied slots");
                ++closed;
            }
        }
    }
    const auto report=rx.processing().interference;
    check(next==payload.size() && closed==1 && report.max_lines>8 && report.transient_samples,
          "DATA did not continue through two slots of compound interference");
}

// Unknown onset, word count and carrier. Use the ordinary interleaver,
// rebalancer and incremental receive path through physical quiet.
enum class Background { carrier, comb_and_ignition, sweep_and_crashes, no_page };
inline void blind_page(Background background=Background::carrier) {
    using namespace std::chrono_literals;
    const auto key=datapump::Crypto::amateur();
    const Profile p{.copies=4,.address_mode=AddressMode::utc,
                    .waveform=Waveform::mid_15_62,.audio_carrier_hz=1850.,
                    .rf_shift_hz=14'074'000.,.absolute_carrier_hz=14'075'850.,
                    .coded_mfsk=true,.mfsk_looks=4};
    constexpr std::array<std::uint16_t,5> payload{23,975,134,892,7};
    const auto start=utc_data_start_at_or_after(UtcTime{1798078283776ms},p);
    detail::TransmissionWordContext tx(p,key,utc_transmit_word_address(p,start,0),
                                       utc_opening_address(start,p),payload);
    const std::size_t lead=2000, length=payload.size()*p.block_samples();
    std::vector<Sample> iq(lead+length+p.mfsk_history_span()+2048);
    for(std::size_t i=0;i<payload.size();++i) {
        const auto word=tx.prepare(i);
        modulate_into(p,word.schedule,word.payload,std::span(iq).subspan(
            lead+i*p.block_samples(),p.block_samples()),1.f,word.adjacent);
    }
    double mean=0.;
    for(const auto z:iq)mean+=std::norm(z);
    mean/=length;
    const double rate=p.iq_rate_hz();
    std::mt19937 engine(0x2b139);
    std::normal_distribution<float> noise(0.f,float(std::sqrt(.5*rate*mean*std::pow(10.,-3.))));
    const bool comb=background==Background::comb_and_ignition;
    const detail::SimulationInterferenceSource ridge(
        {comb?InterferenceKind::comb:InterferenceKind::whistle,30.},0x37822,rate,p.tone_spacing_hz());
    const detail::SimulationInterferenceSource pulses(
        {comb?InterferenceKind::ignition:InterferenceKind::lightning,20.},0x95331,rate,p.tone_spacing_hz());
    for(std::size_t i=0;i<iq.size();++i) {
        const double phase=2.*std::numbers::pi*i/rate;
        if(i<lead+length/12 || background==Background::no_page ||
           (background!=Background::carrier && i>=lead+length/2 && i<lead+length/2+length/20))iq[i]={};
        const Sample interference=background==Background::carrier ?
            Sample(std::polar(std::sqrt(1000.*mean),-538.7*phase)):
            Sample(std::sqrt(mean)*(ridge.sample(i)+pulses.sample(i)));
        iq[i]=iq[i]*Sample(std::polar(1.,172.4*phase))+Sample{noise(engine),noise(engine)}+interference;
    }
    Search s{.quiet_slots=2,.carrier_radius_hz=291.16f,.wide_offset_guard_hz=105.f,
             .workers=2,.compute=Compute::cpu,.keep_detector=false,.spread=true,.spread_bins=11};
    s.acquisition_window_samples=6000;
    s.carrier_slew_hz_per_second=.05f;
    s.mfsk_offset_windows=true;
    for(const bool enabled:{false,true}) {
        s.suppress_interference=enabled;
        Receiver rx(p,key,s);
        rx.set_capture_utc(start-250ms);
        std::size_t count=0,closures=0;
        auto input=std::span<const Sample>(iq);
        const auto began=std::chrono::steady_clock::now();
        while(!input.empty()) {
            const auto batch=input.first(std::min<std::size_t>(4096,input.size()));
            for(const auto& r:rx.push_stream(batch,batch.size()==input.size())) {
                if(r.decision==Decision::data) {
                    check(count<payload.size() && r.payload==payload[count] && !closures &&
                          r.ordinal==utc_transmit_word_address(p,start,count),
                          "Blind HF page delivered a wrong word or address");
                    ++count;
                }
                if(r.decision==Decision::complete) {
                    check(count==payload.size() && !closures,"False quiet closure in an HF page");
                    ++closures;
                }
            }
            input=input.subspan(batch.size());
        }
        const auto service=std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count();
        std::cout<<"HF page case="<<int(background)<<" filtered="<<enabled<<" words="<<count<<" closures="<<closures
                 <<" service="<<service<<" input="<<iq.size()/rate
                 <<" backlog="<<rx.processing().backlog_samples<<std::endl;
        if(background==Background::no_page)
            check(count==0 && closures==0,"Acquisition without a page delivered DATA or closed");
        else if(enabled)check(closures==1,"Blind HF page failed beside +30 dB interference");
    }
}
inline void run(bool extended) {
    const std::vector<int> powers=extended?std::vector<int>{3,10,20,30,40}:
                                           std::vector<int>{20};
    auto clean=fixture(true,0,InterferenceKind::carriers,false,0x81234);
    const auto clean_raw=receive(clean,false),clean_filtered=receive(clean,true);
    check(clean_raw.exact_data&&clean_filtered.exact_data,
          "Matrix RFI clean-channel reference failed");
    check(clean_raw.complete&&clean_filtered.complete,
          "Matrix RFI clean-channel quiet completion failed");
    print("clean",0,false,false,clean_raw,clean_filtered);
    const std::vector<InterferenceKind> kinds=extended?
        std::vector<InterferenceKind>{InterferenceKind::carriers,InterferenceKind::mixed}:
        std::vector<InterferenceKind>{InterferenceKind::carriers};
    for(const auto kind:kinds) {
        const auto name=kind==InterferenceKind::carriers?"carriers":"mixed";
        const std::vector<bool> starts=extended?std::vector<bool>{false,true}:
                                                std::vector<bool>{false};
        for(const int db:powers) for(const bool late:starts) {
            auto input=fixture(true,db,kind,late,0x81300+std::uint64_t(db)*31+
                               unsigned(kind)*7+late);
            const auto raw=receive(input,false),filtered=receive(input,true);
            print(name,db,late,false,raw,filtered);
            if (kind==InterferenceKind::carriers || db<=10)
                check(filtered.exact_data&&filtered.complete,
                      "HF interference cost the wanted word or physical completion");
        }
        auto absent=fixture(false,20,kind,false,0x81444+unsigned(kind));
        const auto raw=receive(absent,false),filtered=receive(absent,true);
        print(kind==InterferenceKind::carriers?"carriers-no-data":"mixed-no-data",20,
              false,false,raw,filtered);
        check(!raw.any_data&&!filtered.any_data,
              "Interference without a wanted transmission produced Matrix DATA");
        check(!raw.complete&&!filtered.complete,
              "Interference alone caused Matrix physical quiet completion");
    }
    auto wrong_iq=fixture(true,20,InterferenceKind::carriers,false,0x81494,
                          Pattern::on_grid);
    const auto wrong_raw=receive(wrong_iq,false,false,true);
    const auto wrong_filtered=receive(wrong_iq,true,false,true);
    print("wrong-key",20,false,false,wrong_raw,wrong_filtered);
    check(!wrong_raw.any_data&&!wrong_filtered.any_data,
          "Wrong Matrix key admitted a public DATA word");
    check(!wrong_raw.complete&&!wrong_filtered.complete,
          "Wrong-key carrier caused Matrix physical completion");
    if(extended) {
        blind_page();
        for(const auto pattern:{Pattern::on_grid,Pattern::drifting_off_grid}) {
            const auto name=pattern==Pattern::on_grid?"on-grid":"drifting-off-grid";
            for(const int db:{20,30}) {
                auto input=fixture(true,db,InterferenceKind::carriers,false,
                    0x81500+std::uint64_t(db)*17+unsigned(pattern),pattern);
                const auto raw=receive(input,false),filtered=receive(input,true);
                print(name,db,false,false,raw,filtered);
                check(filtered.exact_data&&filtered.complete,"Lost a controlled stationary or moving line trial");
            }
        }
        // One bounded acquisition case adds a quarter-second of unknown
        // leading history, omits configured_start, and leaves two actual quiet
        // slots for physical closure. A configured case remains the control.
        auto blind_iq=fixture(true,20,InterferenceKind::carriers,false,0x81620,
                              Pattern::on_grid,true);
        const auto blind_raw=receive(blind_iq,false,true),blind_filtered=receive(blind_iq,true,true);
        print("on-grid-blind",20,false,true,blind_raw,blind_filtered);
        check(blind_filtered.exact_data&&blind_filtered.complete,"Blind opening lost beside a strong tone");
    }
}
} // namespace hf_trials
