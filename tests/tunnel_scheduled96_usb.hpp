#pragma once

// Bounded synthetic RF replay. Only a public ordinal and a fixed interval
// of USB audio enter the receiver. No framing or received length is used.
#include "tunnel_scheduled96_replay.hpp"
#include "search_fft.hpp"
#include <iostream>
#include <random>
#include <string_view>

namespace scheduled96::usb {
namespace fft=datapump::modem::detail::search_fft;
namespace tunnel=datapump::tunnel;
constexpr unsigned input_count=46272, fft_size=65536;
constexpr double step=48000./fft_size;
constexpr double tau=2*std::numbers::pi;
static_assert(tunnel::sample_rate==48000&&sample_rate==12000);

class Projection {
    fft::FloatPlan plan{fft_size};
    std::vector<Complex> bins=std::vector<Complex>(fft_size),side=std::vector<Complex>(fft_size/4);
    std::array<float,input_count/4> pcm{};
public:
    double carrier_hz=0;  // Estimated separately for each field.
    std::span<const float> audio() const {return pcm;}
    Decision operator()(unsigned slot,std::span<const float> input) {
        if(input.size()!=input_count)throw std::invalid_argument("fixed USB recording size");
        std::copy(input.begin(),input.end(),bins.begin());
        std::fill(bins.begin()+input.size(),bins.end(),Complex{});
        fft::fft(bins,false,plan);
        // Estimate the FM carrier independently of the modulation. As in
        // receiver.cpp, retain just the upper sideband at 500–2800 Hz.
        int carrier=int(std::ceil(350./step));
        for(int i=carrier+1;i<=int(std::floor(750./step));++i)
            if(std::norm(bins[i])>std::norm(bins[carrier]))carrier=i;
        std::fill(side.begin(),side.end(),Complex{});
        for(int i=int(std::ceil(500./step));i<=int(std::floor(2800./step));++i)
            side[i]=bins[i+carrier];
        fft::fft(side,true,plan);
        for(unsigned i=0;i<pcm.size();++i)pcm[i]=side[i].real();

        // Public 247–324 ms search, with an independent line estimate for
        // each interval. The normal detector searches -20 through -8 Hz
        // and zero, then refines by 0.5 Hz. No prior tone lock is assumed.
        auto d=Detector{}.decide(slot,pcm,0.,.2855,.0385,-14.,false);
        carrier_hz=carrier*step;d.hz+=carrier_hz;
        // Approximate white-noise normalization for the retained bandwidth.
        d.vote*=2300./6000.;
        return d;
    }
};

// Fresh page, no earlier coordinates. The sender and the final evaluator
// share the reference. The receiver never gets the reference or the mask.
inline void run(const Record& record,const Bytes& expected,std::int64_t utc,
                double cn0,std::uint64_t seed,std::string_view mode,double shift,
                std::ostream& out=std::cout,std::ostream& summary=std::cerr) {
    const bool blank=mode=="blank",shortened=mode=="short",blocked=mode=="blocked";
    if(!std::isfinite(shift)||std::abs(shift)>30||!std::isfinite(cn0)||cn0<10||cn0>60||
       !(blank||shortened||blocked||mode=="regular"))
        throw std::invalid_argument("USB trial needs RF C/N0, seed, regular|blocked|blank|short and audio Hz");
    const auto code=encode(record);
    Session session;
    Projection project;
    common::Windows windows{};
    common::Train first{};
    std::array<std::vector<float>,slots> audio;
    std::array<bool,slots> present{};
    std::mt19937_64 rng(seed);
    unsigned seen=0,exact=0,strict=0,strict_ok=0,eligible=0,pass=0,ranked_pass=0,line=0;
    const auto start=std::chrono::steady_clock::now();
    out<<"slot,visible,expected,decision,vote,ratio,delay,hz,rf_at_600ms_hz,strong,ranked,strict_page,ranked_page\n";
    for(unsigned i=0;i<slots;++i) {
        const bool drop=blank||(blocked&&(i<10||i>=86||i%6==2));
        const auto value=code[coordinate(i)];
        auto payload=field(i,value);
        if(shortened)payload.resize(17);
        const auto pad=std::uint8_t(15+rng()%7);
        const auto phi=(rng()%62800)*.0001;
        auto render=[&](double phase) {
            return tunnel::transmit("AB3PI","DP0SNX",payload,{true,pad,std::uint8_t(31-pad),phase});
        };
        auto source=render(phi);
        if(shift!=0) {
            const auto quadrature=render(std::fmod(phi+tau/4,tau));
            for(unsigned j=0;j<source.size();++j) {
                const double a=tau*shift*j/48000;
                source[j]=source[j]*std::cos(a)+quadrature[j]*std::sin(a);
            }
        }
        if(shortened) {
            const auto piece=source;
            while(source.size()<input_count)source.insert(source.end(),piece.begin(),piece.end());
        }
        // Match the modest regenerated audio roll-off in test_tunnel_sideband.
        const double alpha=1-std::exp(-tau*4000./48000.);
        double state=0;
        for(auto& x:source) {
            state+=alpha*(x-state);
            x=static_cast<float>(state);
        }
        tunnel::DownlinkConfig cfg;
        cfg.front_end=tunnel::FrontEnd::usb;cfg.spread=tunnel::Spread::none;cfg.add_noise=true;
        cfg.relay_power_dbm=27;cfg.noise_density_dbm_hz=-164;cfg.loss_db=191-cn0;
        cfg.deviation_hz=2000;cfg.rf_offset_hz=430.+235.*i/95.;
        cfg.rf_drift_hz_s=i%2?1.:-1.;cfg.reply_delay_seconds=0;
        cfg.seed=seed;cfg.scenario_time_seconds=i*4.;
        if(drop){cfg.reply_field={0,0,0};cfg.reply_field_seconds=2;}
        auto down=tunnel::simulate_downlink(source,cfg);
        if(down.telemetry.cancelled||down.samples.size()<input_count||
           std::abs(down.telemetry.budget.cn0_db_hz-cn0)>1.e-7||
           (drop&&down.telemetry.maximum_scenario_power!=0))throw std::runtime_error("USB trial geometry");
        const auto d=project(i,std::span{down.samples}.first(input_count));
        session.accept(d);
        // Fit only the residual modulation error across the train.
        // The estimated RF carrier can move separately in every slot.
        first[i]=d;first[i].hz-=project.carrier_hz;
        audio[i].assign(project.audio().begin(),project.audio().end());
        windows[i]={audio[i],0.};
        present[i]=!drop&&!shortened;
        const auto reference_hz=cfg.rf_offset_hz+.6*cfg.rf_drift_hz_s;
        const bool right=!drop&&!shortened&&d.value==value;
        seen+=!drop&&!shortened;exact+=right;strict+=d.strong();strict_ok+=right&&d.strong();eligible+=d.weak();
        line+=!drop&&std::abs(reference_hz+shift-d.hz)<1.;
        for(auto m:{&session.alone,&session.softAlone})if(*m) {
            if(blank||shortened||(*m)->bytes!=expected||(*m)->utc!=utc||(*m)->file||
               (*m)->authenticated||(*m)->save_allowed())
                throw std::runtime_error("USB trial content or trust mismatch");
        }
        if(session.alone&&!pass)pass=i+1;
        if(session.softAlone&&!ranked_pass)ranked_pass=i+1;
        out<<i<<','<<!drop<<','<<unsigned(value)<<','<<d.value<<','<<d.vote<<','<<d.ratio<<','
           <<d.delay<<','<<d.hz<<','<<reference_hz<<','<<d.strong()<<','<<d.weak()<<','
           <<bool(session.alone)<<','<<bool(session.softAlone)<<'\n';
    }
    const auto fit=common::estimate(first);
    auto replay=common::rescore(windows,first);
    Session second;
    unsigned exact_replay=0;
    for(auto& d:replay){
        d.vote*=2300./6000.;
        second.accept(d);
        exact_replay+=present[d.slot]&&d.vote>0&&code[coordinate(d.slot)]==d.value;
    }
    for(auto m:{&second.alone,&second.softAlone})if(*m)
        if(blank||shortened||(*m)->bytes!=expected||(*m)->utc!=utc||(*m)->file||
           (*m)->authenticated||(*m)->save_allowed())
            throw std::runtime_error("USB refinement content or trust mismatch");
    summary<<fit.hz<<','<<fit.delay<<','<<fit.support<<','<<exact_replay<<','<<bool(second.softAlone)<<',';
    summary<<mode<<','<<cn0<<','<<seed<<','<<shift<<','<<seen<<','<<line<<','<<exact<<','<<strict<<','
           <<strict_ok<<','<<eligible<<','<<pass<<','<<ranked_pass<<','
           <<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<'\n';
}
} // namespace scheduled96::usb
