#pragma once

#include "matrix_interference_hf.hpp"

namespace hf_trials {

// Opt-in CPU regression, one paired realization. Long HF spectral history
// with an aligned capture clock and centered carrier. The receiver searches
// UTC openings, clock slopes and interleave widths without the word count.
// This is a correctness and cost sample, not a sensitivity or capacity sweep.
inline void long_interference(double cn0=19., bool compare=false, bool uncertain=false) {
    using namespace std::chrono_literals;
    constexpr std::array<std::uint16_t,5> payload{713,82,1001,419,267};
    constexpr double uncertain_clock_error_ppm=80.;
    constexpr double uncertain_carrier_error_hz=9.5;
    constexpr double uncertain_arrival_seconds=.375;
    constexpr unsigned quiet_slots=2;
    const Profile p{.copies=1,.address_mode=AddressMode::utc,
                    .waveform=Waveform::mid_15_62,.audio_carrier_hz=1650.,
                    .rf_shift_hz=14'074'000.,.absolute_carrier_hz=14'075'650.,
                    .coded_mfsk=true,.mfsk_looks=320,.mfsk_blind_limit=5,.mfsk_page_search=true};
    const Search s{.quiet_slots=quiet_slots,.carrier_radius_hz=uncertain ? 14.1f : 0.f,
                   .workers=2,.compute=Compute::cpu,
                   .keep_detector=false,.spread=true,.spread_bins=1,.clock_trial_ppm=100.f};
    check(p.mfsk_spectral_history() && p.mfsk_group(payload.size(),0).depth==payload.size() &&
          p.mfsk_slopes(s.clock_trial_ppm)>1 && s.suppress_interference &&
          (!uncertain || (s.clock_trial_ppm>=uncertain_clock_error_ppm &&
                          s.carrier_radius_hz>=uncertain_carrier_error_hz)),
          "Long HF test requires five interleaved words, clock/carrier search and interference rejection");
    const auto key=datapump::Crypto::amateur();
    const auto start=utc_data_start_at_or_after(UtcTime{1798078283776ms},p);
    detail::TransmissionWordContext tx(p,key,utc_transmit_word_address(p,start,0),
                                       utc_opening_address(start,p),payload);
    const auto block=p.block_samples();
    // Keep only the 50 MiB wanted waveform. Stream the noise, mixed source
    // and the entire physical tail into one receiver at a time.
    std::vector<Sample> data(payload.size()*block);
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
    const detail::SimulationInterferenceSource mixed({InterferenceKind::mixed,10.},0x37822,
                                                     rate,p.tone_spacing_hz());
    for(const bool interfered:{false,true}) for(const bool enabled:{false,true}) {
        if(!uncertain && !enabled && !compare)continue;
        std::mt19937 rng(616173);
        std::normal_distribution<float> noise(0.f,float(std::sqrt(.5*rate*power*std::pow(10.,-cn0/10.))));
        auto search=s;
        search.suppress_interference=enabled;
        if(uncertain) {
            search.configured_start=false;
            search.acquisition_window_samples=unsigned(1250*rate/1000);
        }
        Receiver rx(p,key,search);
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
                    if(n>=arrival) {
                        const double source=double(n-arrival)*(1.+uncertain_clock_error_ppm*1.e-6);
                        const auto left=std::size_t(source);
                        if(left<data.size() && left>=block/12) {
                            const auto right=std::min(left+1,data.size()-1);
                            const float fraction=float(source-double(left));
                            const Sample interpolated=data[left]*(1.f-fraction)+data[right]*fraction;
                            constexpr double tau=6.2831853071795864769;
                            const double phase=tau*uncertain_carrier_error_hz*double(n-arrival)/rate+
                                               .17320508075688773;
                            slice[j]+=interpolated*Sample{float(std::cos(phase)),float(std::sin(phase))};
                        }
                    }
                } else if(n<data.size())slice[j]+=data[n];
                if(interfered)slice[j]+=rms*static_cast<Sample>(mixed.sample(n));
            }
            const auto before=std::chrono::steady_clock::now();
            const auto receipts=rx.push(slice);
            push_seconds+=std::chrono::duration<double>(std::chrono::steady_clock::now()-before).count();
            for(const auto& r:receipts) {
                if(r.decision==Decision::data) {
                    check(!quiet && !closed && decoded<payload.size() && r.payload==payload[decoded] &&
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
                 <<" background="<<(interfered?"mixed+10dB":"noise")
                 <<" cn0_db_hz="<<cn0;
        if(uncertain)std::cout<<" clock_ppm="<<uncertain_clock_error_ppm
                 <<" carrier_hz="<<uncertain_carrier_error_hz
                 <<" arrival_ms="<<uncertain_arrival_seconds*1000.
                 <<" erased_opening_fraction=0.0833333";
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
        if(uncertain && enabled)check(decoded==payload.size() && closed==1,
              "Long uncertain HF interference treatment missed DATA or physical quiet completion");
        else if(!compare)check(decoded==payload.size() && closed==1,
              "Long HF interference replay missed DATA or physical quiet closure");
    }
}

// Opt-in variant shares waveform geometry and paired arms with the existing
// long diagnostic; it changes only the bounded blind acquisition/channel case.
inline void long_uncertain_mixed(double cn0=12.) {
    long_interference(cn0,true,true);
}

} // namespace hf_trials
