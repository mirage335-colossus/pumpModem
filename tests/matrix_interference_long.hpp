#pragma once

#include "matrix_interference_hf.hpp"
#include "datapump/matrix/link_plan.hpp"

namespace hf_trials {

enum class PageInput { wanted, absent, other_key };
struct LongScene {
    unsigned looks=320, seed=0;
    double interference_db=10., offset_hz=9.5;
    bool changing=false, auto_search=false, continuous=false;
    PageInput input=PageInput::wanted;
};

// Opt-in CPU regression, one paired realization. Long HF spectral history
// with an aligned capture clock and centered carrier. The receiver searches
// UTC openings, clock slopes and interleave widths without the word count.
// This is a correctness and cost sample, not a sensitivity or capacity sweep.
inline bool long_interference(double cn0=19., bool compare=false, bool uncertain=false,
                              std::optional<LongScene> trial={}) {
    using namespace std::chrono_literals;
    constexpr std::array<std::uint16_t,5> payload{713,82,1001,419,267};
    constexpr double uncertain_clock_error_ppm=80.;
    const auto scene=trial.value_or(LongScene{});
    const auto uncertain_carrier_error_hz=scene.offset_hz;
    const bool changing=scene.changing || scene.continuous;
    const bool clean_break=changing && !scene.continuous;
    const double clock_swing_ppm=scene.continuous ? 15. : 0.;
    const double carrier_swing_hz=scene.continuous ? 1.5 : 0.;
    constexpr double uncertain_arrival_seconds=.375;
    constexpr unsigned quiet_slots=2;
    const Profile p{.copies=1,.address_mode=AddressMode::utc,
                    .waveform=Waveform::mid_15_62,.audio_carrier_hz=1650.,
                    .rf_shift_hz=14'074'000.,.absolute_carrier_hz=14'075'650.,
                    .coded_mfsk=true,.mfsk_looks=scene.looks,.mfsk_blind_limit=5,.mfsk_page_search=true};
    Search s{.quiet_slots=quiet_slots,.carrier_radius_hz=uncertain ? 14.1f : 0.f,
                   .workers=2,.compute=Compute::cpu,
                   .keep_detector=false,.spread=true,.spread_bins=1,.clock_trial_ppm=100.f};
    if(scene.auto_search) {
        const LinkInputs link{.transmit_dbm=40.,.path_loss_db=202.,.shift_hz=14'074'000.,
            .baseband_oscillator="crystal",.shift_oscillator="ic-7100",.spread="hf-best"};
        s=plan_search_for_profile(link,p);
        s.workers=2;
        s.compute=Compute::cpu;
        s.keep_detector=false;
        s.quiet_slots=quiet_slots;
        check(!s.spread && !s.mfsk_coherent_symbol,
              "HF automatic search no longer exercises the centre-only energy detector");
    }
    check((p.mfsk_spectral_history() || (trial && scene.looks<=160)) &&
          p.mfsk_group(payload.size(),0).depth==payload.size() &&
          (scene.looks<=160 || p.mfsk_slopes(s.clock_trial_ppm)>1) && s.suppress_interference &&
          (!uncertain || (s.clock_trial_ppm>=uncertain_clock_error_ppm+clock_swing_ppm &&
                         s.carrier_radius_hz>=std::abs(uncertain_carrier_error_hz)+carrier_swing_hz)),
          "Long HF test requires five interleaved words, clock/carrier search and interference rejection");
    const auto key=datapump::Crypto::amateur();
    const auto start=utc_data_start_at_or_after(UtcTime{1798078283776ms},p);
    detail::TransmissionWordContext tx(p,key,utc_transmit_word_address(p,start,0),
                                       utc_opening_address(start,p),payload);
    const auto block=p.block_samples();
    // Keep only the wanted waveform. Stream the noise, mixed source
    // and the entire physical tail into one receiver at a time.
    std::vector<Sample> data(payload.size()*block);
    // In the continuous case erase ten complete stripes from the start.
    // Each lane loses 10 of 32 tones without any gap in the captured IQ.
    const auto erased=scene.continuous ? 10*payload.size()*p.tone_samples() : block/12;
    if(scene.continuous)check(uncertain && 32*erased==10*data.size(),
          "Continuous long HF test must erase 31.25% of the page");
    for(std::size_t i=0;i<payload.size();++i) {
        const auto word=tx.prepare(i);
        modulate_into(p,word.schedule,word.payload,std::span(data).subspan(i*block,block),
                      1.f,word.adjacent);
    }
    double power=0.;
    for(const auto z:data)power+=std::norm(z);
    power/=data.size();
    check(std::isfinite(power) && power>0.,"Long HF test has no transmitted energy");
    const auto rate=p.iq_rate_hz();
    const auto arrival=std::size_t(std::llround((uncertain?uncertain_arrival_seconds:0.)*rate));
    const auto fit=p.tone_samples()+s.tracking_radius_steps(p)*p.acquisition_step_samples();
    const std::size_t end=arrival+data.size()+p.receive_tail_slots(payload.size(),s.quiet_slots)*block+
                          2*fit+p.iq_rate();
    const float rms=float(std::sqrt(power));
    const auto level=scene.interference_db;
    const SimulationInterference settings{InterferenceKind::mixed,level ? level : 10.};
    const detail::SimulationInterferenceSource mixed(settings,0x37822+scene.seed,rate,p.tone_spacing_hz());
    const detail::SimulationInterferenceSource later(settings,0x999f021+scene.seed,rate,p.tone_spacing_hz());
    bool complete=false;
    for(const bool interfered:{false,true}) for(const bool enabled:{false,true}) {
        if(trial && (!enabled || interfered!=(level>0.)))continue;
        if(!uncertain && !enabled && !compare)continue;
        std::mt19937 rng(616173+scene.seed);
        std::normal_distribution<float> noise(0.f,float(std::sqrt(.5*rate*power*std::pow(10.,-cn0/10.))));
        auto search=s;
        search.suppress_interference=enabled;
        if(uncertain) {
            search.configured_start=false;
            search.acquisition_window_samples=unsigned(1250*rate/1000);
        }
        std::array<std::uint8_t,64> a{},b{};
        a.fill(0x5a);
        b.fill(0xa5);
        const auto receiver_key=scene.input==PageInput::other_key ?
            datapump::Crypto::from_independent_roots(a,b) : key;
        Receiver rx(p,receiver_key,search);
        rx.set_capture_utc(uncertain?start-375ms:start);
        std::array<Sample,4096> samples{};
        unsigned decoded=0,quiet=0,closed=0;
        double push_seconds=0.;
        for(std::size_t pos=0;pos<end;pos+=samples.size()) {
            auto slice=std::span(samples).first(std::min(samples.size(),end-pos));
            for(std::size_t j=0;j<slice.size();++j) {
                const auto n=pos+j;
                slice[j]=Sample{noise(rng),noise(rng)};
                if(uncertain) {
                    if(n>=arrival && scene.input!=PageInput::absent) {
                        constexpr double tau=6.2831853071795864769;
                        const double t=double(n-arrival)/rate;
                        // Integrate oscillator variation in time and phase.
                        // No phase resets, gap indications or clock hints.
                        double source=double(n-arrival)*(1.+uncertain_clock_error_ppm*1.e-6);
                        if(scene.continuous)
                            source+=rate*clock_swing_ppm*1.e-6*(240./tau)*(1.-std::cos(tau*t/240.));
                        const auto left=std::size_t(source);
                        if(left<data.size() && left>=erased) {
                            const auto right=std::min(left+1,data.size()-1);
                            const float fraction=float(source-double(left));
                            const Sample interpolated=data[left]*(1.f-fraction)+data[right]*fraction;
                            double phase=tau*uncertain_carrier_error_hz*double(n-arrival)/rate+
                                               .17320508075688773;
                            if(scene.continuous)
                                phase+=carrier_swing_hz*271.*(1.-std::cos(tau*t/271.));
                            Sample path{1,0};
                            if(changing) {
                                const double capture_time=double(n)/rate;
                                const double angle=tau*.37*capture_time+.5*std::sin(.077*capture_time);
                                path={.8f+.6f*float(std::cos(angle)),.6f*float(std::sin(angle))};
                            }
                            slice[j]+=interpolated*Sample{float(std::cos(phase)),float(std::sin(phase))}*path;
                        }
                    }
                } else if(n<data.size())slice[j]+=data[n];
                // The continuous case switches sources with no clean interval.
                // Both changing cases retain the second source through quiet.
                if(interfered && (!clean_break || n<data.size()*2/5 || n>=data.size()/2)) {
                    const auto& source=changing && n>=data.size()/2 ? later : mixed;
                    slice[j]+=rms*static_cast<Sample>(source.sample(n));
                }
            }
            const auto before=std::chrono::steady_clock::now();
            const auto receipts=rx.push_stream(slice,pos+slice.size()==end);
            push_seconds+=std::chrono::duration<double>(std::chrono::steady_clock::now()-before).count();
            for(const auto& r:receipts) {
                if(r.decision==Decision::data) {
                    check(scene.input==PageInput::wanted && !quiet && !closed &&
                          decoded<payload.size() && r.payload==payload[decoded] &&
                          r.ordinal==utc_transmit_word_address(p,start,decoded) &&
                          r.mfsk_depth==payload.size() && r.mfsk_lane==decoded,
                          "Long HF interference replay delivered wrong DATA, address or layout");
                    ++decoded;
                } else if(r.decision==Decision::quiet) {
                    check(decoded==payload.size() && !quiet && !closed &&
                          pos+slice.size()>=arrival+data.size()+block,
                          "Long HF interference replay admitted premature or duplicate quiet");
                    if(uncertain)check(r.scored_through>=arrival+data.size()+block,
                          "Long uncertain HF quiet receipt preceded scored physical quiet");
                    ++quiet;
                } else {
                    check(r.decision==Decision::complete && quiet==1 && !closed &&
                          pos+slice.size()>=arrival+data.size()+s.quiet_slots*block,
                          "Long HF interference replay lost a slot or closed before physical quiet");
                    if(uncertain)check(r.scored_through>=arrival+data.size()+quiet_slots*block,
                          "Long uncertain HF closure preceded scored physical quiet");
                    ++closed;
                }
            }
        }
        const auto stats=rx.processing();
        std::cout<<(uncertain?"long_hf_uncertain":"long_hf")<<" filtered="<<enabled
                 <<" mixed_db="<<(interfered?level:0.)<<" seed="<<scene.seed
                 <<" changing="<<changing<<" continuous="<<scene.continuous<<" input="<<int(scene.input)
                 <<" spread="<<search.spread<<" radius_hz="<<search.carrier_radius_hz
                 <<" cn0_db_hz="<<cn0;
        if(uncertain)std::cout<<" clock_ppm="<<uncertain_clock_error_ppm
                 <<" carrier_hz="<<uncertain_carrier_error_hz
                 <<" arrival_ms="<<uncertain_arrival_seconds*1000.
                 <<" erased_page_fraction="<<double(erased)/data.size()
                 <<" clock_swing_ppm="<<clock_swing_ppm<<" carrier_swing_hz="<<carrier_swing_hz;
        std::cout<<" looks="<<p.mfsk_looks<<" data_s="<<data.size()/rate
                 <<" input_s="<<end/rate<<" decoded="<<decoded<<" quiet_slots="<<quiet+closed
                 <<" closures="<<closed<<" workers="<<stats.workers<<" push_s="<<push_seconds
                 <<" projection_units="<<stats.projection.units<<" projection_s="<<stats.projection.total_seconds
                 <<" cpu_units="<<stats.cpu.units<<" cpu_s="<<stats.cpu.total_seconds
                 <<" gpu_units="<<stats.gpu.units<<" peak_backlog_samples="<<stats.peak_backlog_samples
                 <<" backlog_samples="<<stats.backlog_samples<<" gaps="<<stats.input_gaps
                 <<" max_lines="<<stats.interference.max_lines
                 <<" conditioned_samples="<<stats.interference.conditioned_samples<<std::endl;
        check(stats.received==end && !stats.input_gaps,"Long HF replay lost input");
        complete=decoded==payload.size() && closed==1;
        if(trial) {
            check((decoded==0 && !quiet && !closed) || complete,"Incomplete long page");
        } else if(uncertain && enabled)check(complete,
              "Long uncertain HF interference treatment missed DATA or physical quiet completion");
        else if(!compare)check(decoded==payload.size() && closed==1,
              "Long HF interference replay missed DATA or physical quiet closure");
    }
    return complete;
}

// Opt-in variant shares waveform geometry and paired arms with the existing
// long diagnostic; it changes only the bounded blind acquisition/channel case.
inline void long_uncertain_mixed(double cn0=12.) {
    long_interference(cn0,true,true);
}

// The same capture under a different key and without wanted energy must
// produce no receipts. The mixed source changes even during a blind search.
inline void long_continuous() {
    for(unsigned seed:{50u,51u})
        check(long_interference(12.,true,true,LongScene{.seed=seed,.interference_db=30.,
              .offset_hz=seed%2 ? -11.75 : 9.5,.continuous=true}),
              "Lost a long HF page with a missing beginning and continuous interference");
    for(auto input:{PageInput::absent,PageInput::other_key})
        check(!long_interference(15.,true,true,LongScene{.seed=50,.interference_db=30.,
              .continuous=true,.input=input}),
              "False long HF page with continuous interference");
}

} // namespace hf_trials
