#pragma once

#include "matrix/coded_mfsk.hpp"
#include "matrix_interference_hf.hpp"

namespace hf_trials {

// Blind reception on different alphabets and holds from the field replay.
// Only the public geometry, address and search window enter the receiver.
inline void center_hold_checks(bool check_vulkan = false) {
    const auto key = datapump::Crypto::amateur();
    std::array<std::uint8_t,64> a{}, b{};
    a.fill(0x53);
    b.fill(0x7c);
    const auto other = datapump::Crypto::from_independent_roots(a,b);
    constexpr unsigned ordinal = 17, payload = 379;
    struct Case { Waveform wave; unsigned looks; float amplitude; };
    constexpr Case cases[]{{Waveform::mid_15_62,4,.030f}, {Waveform::mid_15_31,5,.017f},
                           {Waveform::wide_125,4,.026f},
                           // A score floor of five on the broad proposal
                           // loses this correctly ranked coherent signal.
                           {Waveform::mid_15_62,10,.018f}};
    for (const auto [wave,looks,amplitude] : cases) {
        const Profile p{.copies=2, .waveform=wave, .coded_mfsk=true, .mfsk_looks=looks,
                        .fm_compact=wave != Waveform::wide_125, .mfsk_blind_limit=1};
        const Search s{.first_ordinal=ordinal, .ordinal_count=1, .quiet_slots=1, .carrier_radius_hz=14.f,
                       .workers=1, .compute=Compute::cpu, .keep_detector=true,
                       .acquisition_window_samples=unsigned(5*p.tone_samples())};
        {
            using detail::MfskBank;
            auto configured = s;
            configured.configured_start = true;
            const MfskBank bank(p,s), control(p,configured);
            check(bank.center_hold() && !control.center_hold() &&
                  bank.batch().history.size() == control.batch().history.size() &&
                  MfskBank::workspace(p,s) == MfskBank::workspace(p,configured),
                  "Center verification expanded the spectral ring or changed fixed timing");
            auto wide = s;
            wide.spread_bins = 7;
            wide.mfsk_offset_windows = true;
            check(wide.mfsk_windows() > 1 && !MfskBank(p,wide).center_hold(),
                  "Multi-window history must not use single-row center verification");
            if (p.fm_compact) {
                auto full = p;
                full.fm_compact = false;
                check(!MfskBank(full,s).center_hold(), "Center hold displaced an active position");
            }
        }

        const auto signal = modulate(p,make_schedule(p,key,ordinal),payload);
        const auto onset = 3*p.tone_samples()+79;
        std::vector<Sample> noise(2*signal.size()+onset+2*p.tone_samples()+2048);
        std::mt19937 gen(10279);
        const auto draw = [&] { return float(double(gen()) / 4294967296. - .5); };
        for (auto& z : noise) z = {draw(),draw()};
        const auto mix = [&](float gain) {
            auto iq = noise;
            for (std::size_t i=0; i<signal.size(); ++i) iq[onset+i] += gain*signal[i];
            return iq;
        };
        const auto weak = mix(amplitude);
        std::optional<Receipt> reference;
        for (bool detector : {false,true}) {
            auto search = s;
            search.keep_detector = detector;
            Receiver receiver(p,key,search);
            // Whole-group comparison and the fit guard each need up to
            // one tone beyond DATA. Still far short of a quiet word.
            const auto split = onset + signal.size() + 2*p.tone_samples();
            auto prefix = std::span(weak).first(split);
            std::vector<Receipt> first;
            while (!prefix.empty()) {
                const auto n = detector ? std::min<std::size_t>(631,prefix.size()) : prefix.size();
                auto part = receiver.push(prefix.first(n));
                first.insert(first.end(),part.begin(),part.end());
                prefix = prefix.subspan(n);
            }
            check(first.size()==1 && first.front().decision==Decision::data &&
                  first.front().payload==payload && !first.front().spread &&
                  first.front().cutoff>s.energy_cutoff_for(p,true) &&
                  first.front().detector.size()==(detector ? p.tone_count() : 0),
                  "Weak centered hold did not survive blind acquisition with charged cutoff");
            if (reference)
                check(first.front().score==reference->score && first.front().first_sample==reference->first_sample &&
                      first.front().scored_through==reference->scored_through,
                      "Ingress boundaries changed center verification");
            else reference = first.front();
            const auto work = receiver.processing().cpu.units;
            // Every public start costs the full alphabet. At most two
            // existing words are rechecked per group of starts.
            const auto starts = p.tone_samples()/p.acquisition_step_samples();
            check(work/words >= 3*starts && work%words > 0 && work%words <= 2*(work/words/starts),
                  "Center verification displaced or multiplied the ordinary search");
            const auto last = receiver.push(std::span(weak).subspan(split));
            check(last.size()==1 && last.front().decision==Decision::complete,
                  "Center verification bypassed physical quiet completion");
        }
        if (check_vulkan) {
            auto accelerated = s;
            accelerated.compute = Compute::automatic;
            accelerated.projection_compute = StageCompute::accelerator;
            Receiver receiver(p,key,accelerated);
            const auto results = receiver.push(weak);
            const auto work = receiver.processing();
            check(work.projection_vulkan.assignments && work.projection_vulkan.units == work.projection.units &&
                  !work.input_gaps && work.received == weak.size(),
                  "Center verification did not exercise the Vulkan projection");
            check(results.size()==2 && results[0].decision==Decision::data && results[0].payload==payload &&
                  !results[0].spread && results[0].first_sample==reference->first_sample &&
                  results[0].scored_through==reference->scored_through &&
                  std::abs(results[0].score-reference->score)<.001f &&
                  results[1].decision==Decision::complete,
                  "Vulkan projection changed blind center verification or physical closure");
            std::cout<<"MFSK center positions="<<p.position_count()<<" looks="<<p.mfsk_looks
                     <<" units="<<work.projection_vulkan.units<<" device="<<work.projection_device<<'\n';
        }
        const auto strong = Receiver(p,key,s).push(mix(.2f));
        check(strong.size()==2 && strong[0].payload==payload && strong[0].spread &&
              strong[1].decision==Decision::complete, "Ordinary spread admission was displaced");
        // A dropout in a different, much brighter word must clear both
        // the partial phasors and the saved centre rows before reacquisition.
        Receiver interrupted(p,key,s);
        const auto prefix = signal.size()/2 + 13;
        const auto preceding = modulate(p,make_schedule(p,key,ordinal),payload+1);
        check(interrupted.push(std::span(preceding).first(prefix)).empty(),
              "A partial word produced a decision before a dropout");
        interrupted.discontinuity();
        const auto fresh = interrupted.push(weak);
        check(fresh.size()==2 && fresh[0].payload==payload && !fresh[0].spread &&
              fresh[0].score==reference->score && fresh[0].first_sample==prefix+reference->first_sample &&
              fresh[1].decision==Decision::complete && interrupted.processing().input_gaps==1,
              "Stale centre evidence crossed an input discontinuity");
        check(Receiver(p,other,s).push(weak).empty() && Receiver(p,key,s).push(noise).empty(),
              "Center retry admitted a wrong key or noise");
    }
}

} // namespace hf_trials
