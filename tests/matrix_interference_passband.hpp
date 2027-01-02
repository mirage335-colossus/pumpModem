#pragma once

#include "datapump/matrix/link_plan.hpp"
#include "matrix/receive_if.hpp"
#include "matrix_interference_hf.hpp"

#include <numbers>

namespace hf_trials {

namespace passband {
enum class Loss { flat, lower, upper, middle, signal_only };
constexpr std::array names{"flat", "low-removed", "high-removed", "center-notch", "signal-only-notch"};

// Translate the existing sharp SSB simulation to retain just one side of
// DATA, or combine two disjoint sidebands around a gap. No transmitter
// placement, payload or measured receiver energy selects a filter edge.
inline std::vector<Sample> select(std::span<const Sample> input,const Profile& p, Loss loss) {
    const auto delay=detail::ReceiveIf::tail_samples(p.iq_rate())/2;
    std::vector<Sample> result(input.size());
    if (loss==Loss::flat) {
        std::copy_n(input.begin(),input.size()-delay,result.begin()+delay);
        return result;
    }
    const double width=p.position_count()*p.tone_spacing_hz();
    const double center=p.position_hz(p.position_begin())+(width-p.tone_spacing_hz())*.5;
    const auto side=[&](double shift) {
        std::vector<Sample> x(input.size());
        const double step=2.*std::numbers::pi*shift/p.iq_rate_hz();
        for(std::size_t i=0;i<input.size();++i)x[i]=input[i]*Sample(std::polar(1.,-step*i));
        detail::ReceiveIf filter(p.iq_rate(),SsbFilter::sharp_2400);
        filter.process(x,{});
        for(std::size_t i=0;i<x.size();++i)
            result[i]+=x[i]*Sample(std::polar(1.,step*(double(i)-delay)));
    };
    if (loss==Loss::lower) side(center+1250.-width/8);
    else if (loss==Loss::upper) side(center-1250.+width/8);
    else {
        side(center+1250.+width/6);
        side(center-1250.-width/6);
    }
    return result;
}

inline double energy(std::span<const Sample> x) {
    double total=0.;
    for (auto z:x) total+=std::norm(z);
    return total;
}
}
// The short gate compares completed reception at the same *remaining*
// DATA energy for each geometry. The study additionally records nearby
// miss/hit pairs. Scores need not vary monotonically with one noise draw.
inline void passband_checks(bool study=false, bool shifted=false) {
    using passband::Loss;
    const auto key=datapump::Crypto::amateur();
    std::array<std::uint8_t,64> a{}, b{};
    a.fill(0x53);
    b.fill(0x7c);
    const auto other=datapump::Crypto::from_independent_roots(a,b);
    struct Case {
        const char* name;
        Waveform wave;
        unsigned looks, side;
        bool coherent, compact;
        double retained_cn0;
        unsigned hop_mhz=0;
        bool local_windows=false;
    };
    constexpr Case cases[]{
        {"spread",   Waveform::mid_15_62,10,1,false,false,17.},
        {"coherent", Waveform::mid_15_31, 4,0,true, false,14.},
        {"compact",  Waveform::mid_15_62, 4,1,false,true, 17.},
        {"offset",   Waveform::mid_15_62, 4,7,false,false,21.},
        {"VHF",      Waveform::mid_15_62, 4,6,false,false,23.,145},
        {"UHF",      Waveform::mid_15_62, 4,16,false,false,26.,450},
        {"UHF-6",    Waveform::mid_15_62, 4,16,false,false,26.,450,true}};
    struct Trial { unsigned ordinal,payload,offset,seed; };
    constexpr Trial trials[]{{17,379,79,781244},{61,617,127,319082},
                             {43,813,145,475711},{199,119,64,846097}};
    constexpr Trial displaced[]{{101,893,133,519403},{211,55,95,904271}};
    const unsigned count=shifted?std::size(displaced):study?std::size(trials):2u;
    for (unsigned trial=0; trial<count; ++trial) for (const auto& c:cases) {
        if (c.hop_mhz && (shifted || trial>=2 || (!study && (trial || c.hop_mhz==450)))) continue;
        if (!study && (shifted ? !c.compact : trial && c.side<=4)) continue;
        auto [ordinal,payload,offset,seed]=shifted?displaced[trial]:trials[trial];
        Profile p{.copies=4,.waveform=c.wave,.coded_mfsk=true,.mfsk_looks=c.looks,
                  .fm_compact=c.compact};
        if (!c.hop_mhz) p.mfsk_blind_limit=1;
        Search s{.first_ordinal=ordinal,.ordinal_count=1,.quiet_slots=1,
                 .carrier_radius_hz=c.coherent?.1f:14.f,.workers=1,.compute=Compute::cpu,
                 .keep_detector=false,.spread=!c.coherent,.spread_bins=std::max(1u,c.side),
                 .acquisition_window_samples=unsigned(5*p.tone_samples()),
                 .mfsk_coherent_symbol=c.coherent,.mfsk_offset_windows=c.side>4};
        if (c.hop_mhz) {
            LinkInputs link{.shift_hz=c.hop_mhz*1.e6,.shift_oscillator="ic-7100",.spread="hf-best",
                            .fhss={.mode=FhssMode::fcc,.dwell_ms=400}};
            link.apply_channel(p);
            p.nominal_shift_hz=300;
            configure_fhss(p,link.fhss);
            s=plan_search_for_profile(link,p);
            s.mfsk_offset_windows=c.local_windows;
            s.acquisition_window_samples=2560;
            s.workers=s.ordinal_count=s.quiet_slots=1;
            s.compute=Compute::cpu;
            s.keep_detector=s.keep_tone_scope=false;
            ordinal=trial*p.address_step();
            s.first_ordinal=ordinal;
            check(!s.mfsk_coherent_symbol && s.spread_bins==c.side &&
                  s.mfsk_windows()==(c.local_windows?6u:1u),"Unexpected FHSS passband search");
        } else if (c.side>4) {
            s.carrier_slew_hz_per_second=.05f;
            s.wide_offset_guard_hz=150.f;
            s.carrier_radius_hz=150.f;
        }
        auto tx=modulate(p,make_schedule(p,key,ordinal),payload);
        if (shifted) {
            // Keep the receiver's original radius and the filter fixed.
            const double hz=(trial?-1.:1.)*(c.coherent?.05:(c.side>4?117.:10.));
            for (std::size_t i=0;i<tx.size();++i)
                tx[i]*=Sample(std::polar(1.,2.*std::numbers::pi*hz*i/p.iq_rate_hz()));
        }
        if (c.hop_mhz) {
            // Fixed receive IF on dehopped IQ. Carrier phase is not shared
            // between consecutive tuning dwells.
            for (std::size_t i=0;i<tx.size();++i)
                tx[i]*=std::polar(1.f,float(i/p.dwell_samples())*1.37f);
        }
        const auto onset=c.hop_mhz ? (trial?1469u:1372u) : 3*p.tone_samples()+offset;
        // Pass real noise through the complete FIR tail and a full quiet
        // opportunity. The acquisition window does not specify the onset.
        const auto tail=c.hop_mhz ? p.word_samples(ordinal+p.address_step())+4096 :
                                     tx.size()+2*p.tone_samples()+2048;
        std::vector<Sample> source(tx.size()+onset+tail);
        std::copy(tx.begin(),tx.end(),source.begin()+onset);
        std::vector<Sample> noise(source.size()), downstream(source.size());
        std::mt19937 generator(seed);
        std::normal_distribution<float> normal(0.f,std::sqrt(.5f));
        for (std::size_t i=0;i<source.size();++i) {
            noise[i]={normal(generator),normal(generator)};
            downstream[i]={normal(generator),normal(generator)};
        }
        const double reference=passband::energy(tx);
        const double gain=std::sqrt(tx.size()/reference/p.iq_rate_hz());
        double flat=0.;
        for (const auto loss:{Loss::flat, Loss::lower, Loss::upper, Loss::middle, Loss::signal_only}) {
            // The FIR is linear. Filtering the two terms separately permits
            // direct measurement of the keyed word including the impulse tail.
            const auto signal=passband::select(source,p,loss);
            auto mix=passband::select(noise,p,loss==Loss::signal_only?Loss::flat:loss);
            // Independent receiver noise 30 dB below the broadband input.
            for (std::size_t i=0;i<mix.size();++i) mix[i]+=.031622777f*downstream[i];
            const double lost=10.*std::log10(reference/passband::energy(signal));
            check(loss==Loss::flat ? std::abs(lost)<1.e-5 : lost>1. && lost<6.,
                  "Unexpected signal-only loss in the passband fixture");
            const auto receive=[&](double cn0,bool wrong_key=false) {
                const float amplitude=cn0<0.?0.f:float(gain*std::pow(10.,cn0/20.));
                auto input=mix;
                for (std::size_t i=0;i<input.size();++i) input[i]+=amplitude*signal[i];
                Receiver rx(p,wrong_key?other:key,s);
                unsigned accepted=0,completed=0;
                for (const auto& r:rx.push_stream(input,true)) {
                    if (r.decision==Decision::data) {
                        check(cn0>=0. && !wrong_key && r.payload==payload && r.ordinal==ordinal,
                              "Incorrect or spurious passband DATA");
                        ++accepted;
                    }
                    if (r.decision==Decision::complete) {
                        check(accepted==1 && !r.satellite_pass_end,"Passband closure lacked scored quiet");
                        ++completed;
                    }
                }
                check(accepted<=1 && completed<=1,"Duplicate passband DATA or completion");
                return completed==1;
            };
            receive(-1.);
            if (loss==Loss::middle) receive(c.hop_mhz?34.:28.,true);
            const bool hit=receive(c.retained_cn0+lost);
            std::cout<<"Passband "<<c.name<<" trial="<<trial<<" windows="<<s.mfsk_windows()
                     <<" positions="<<p.position_count()<<" filter="<<passband::names[unsigned(loss)]
                     <<" lost_db="<<lost<<" retained_cn0="<<c.retained_cn0<<" completed="<<hit;
            if (study && c.hop_mhz) {
                std::cout<<" at34="<<receive(34.)<<" at44="<<receive(44.);
            } else if (study) {
                double low=2., high=34.;
                const bool weak=receive(low), strong=receive(high);
                bool recovered=strong;
                for (unsigned n=0;n<6;++n) {
                    const double mid=(low+high)*.5;
                    if (receive(mid)) {high=mid; recovered=true;}
                    else low=mid;
                }
                if (loss==Loss::flat) flat=high;
                std::cout<<" at2="<<weak<<" at34="<<strong;
                if (recovered && !weak)
                    std::cout<<" miss_db_hz="<<low<<" hit_db_hz="<<high
                             <<" excess_db="<<(high-flat-lost);
                else std::cout<<" unbracketed";
            }
            std::cout<<std::endl;
            if (!study) check(hit,"Lost passband DATA or scored quiet at matched remaining energy");
        }
    }
}
} // namespace hf_trials
