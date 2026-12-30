#include "matrix/interference.hpp"
#include "matrix_interference_channel.hpp"
#include "matrix_interference_hf.hpp"
#include "matrix_interference_center.hpp"
#include "matrix_interference_sections.hpp"
#include "matrix_hf_schedule.hpp"
#include "matrix_mfsk_phase.hpp"
#include "matrix_interference_composite.hpp"
#include "matrix_interference_long.hpp"
#include "matrix_interference_terrestrial.hpp"

#include <iostream>
#include <numbers>
#include <random>

namespace {
using namespace datapump::matrix;
void require(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}
void satellite_routing() {
    Profile p{.copies=1,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=20};
    Search s;
    s.satellite_carrier_tracking = true;
    s.spread = true;
    s.spread_bins = 14;
    s.mfsk_offset_windows = true;
    require(detail::uses_satellite_floor(p,s) && !detail::LineGuard::eligible(p,s) &&
            !detail::LineGuard::workspace(p,s), "Cascaded the satellite background estimators");
    s.mfsk_offset_windows = false;
    require(detail::LineGuard::eligible(p,s), "Disabled single-window interference protection");
    s.mfsk_offset_windows = true;
    p.mfsk_looks = 4;
    require(detail::LineGuard::eligible(p,s), "Disabled short multi-window interference protection");
}
void spectral_history() {
    for (const unsigned size : {256u,512u}) {
        detail::SpectralGuard guard;
        const unsigned edge=size/8;
        // Two separated peaks, one near each end of a wrapped spectrum.
        // Give both components a nonzero phase to check the gain below.
        std::vector<Sample> input(size,Sample{2.f,-3.f});
        for (unsigned i=0;i<size;++i) if (i&2u) input[i]=-input[i];
        input[10]=input[size-14]=Sample{60.f,30.f};
        for (unsigned i=0;i<24;++i) {
            auto view=input;
            guard.weight(view,edge,4,100.f,false);
        }
        require(!guard.count && !guard.occupancy && !guard.competition,
                "Overlapping views trained the spectral background");
        for (unsigned i=0;i<24;++i) {
            auto view=input;
            guard.weight(view,edge,4,100.f,true);
        }
        require(guard.competition>.5f && guard.count==24,"Separated peaks missed by guard");
        const auto saved=guard;
        auto view=input;
        guard.weight(view,edge,4,100.f,false);
        require(std::norm(view[10]) < std::norm(input[10]),"Crowded view retained excessive power");
        require(guard.mean==saved.mean && guard.levels==saved.levels &&
                guard.competition==saved.competition && guard.occupancy==saved.occupancy,
                "Preview changed a learned spectral estimate");
        for (unsigned i=0;i<size;++i) {
            const auto gain=view[i]/input[i];
            require(std::abs(gain.imag())<1.e-5f && gain.real()>=0 && gain.real()<=16.001f,
                    "Spectral rejection changed phase or exceeded the gain bound");
            if (i>edge && i<size-edge)
                require(view[i]==input[i],"Spectral rejection touched an unused frequency");
        }
        // Vary one new keyed peak on a fixed crowded background. The
        // taper sees opposite-phase neighbours. The learned lines and
        // background must not get the new peak's extra headroom.
        const auto probe = [&](float fraction) {
            auto bins = input;
            bins[22] *= (size/2) * std::sqrt(fraction / std::norm(input[22]));
            guard.weight(bins,edge,4,100.f,false);
            require(bins[10]==view[10] && bins[4]==view[4],
                    "A new peak changed suppression of unrelated bins");
            return std::norm(bins[22]);
        };
        const float weak=probe(.08f), rising=probe(.25f), dominant=probe(.5f);
        require(weak<rising && rising<dominant && dominant>2*weak && dominant<=2.25f*weak,
                "Crowded history erased or over-weighted a dominant keyed tone");
    }
}

void strong_short_tones() {
    // Normalized independent FFT bins. A partially overlapping window
    // has 60% in one lobe, with 36% in the centre. Scattered peaks with
    // the same aggregate power must still reach the interference guard.
    for (unsigned looks : {1u,2u}) {
        for (const bool isolated : {true,false}) {
            constexpr float length=128.f;
            std::array<Sample,256> view;
            view.fill({length*std::sqrt(.4f/125.f),0.f});
            view[10]={length*.6f,0.f};
            view[isolated?8:20]=view[isolated?12:30]={length*std::sqrt(.12f),0.f};
            const auto input=view;
            detail::SpectralGuard guard;
            guard.weight(view,32,looks,length,true);
            if (isolated) require(view==input && !guard.count,"Damaged a strong short tone");
            else require(guard.count && std::norm(view[10])<std::norm(input[10]),
                         "Scattered peaks bypassed short-tone weighting");
        }
    }
}
void long_tone_history() {
    // A synthetic FFT sequence with a flat group spectrum except
    // for two persistent lines. Inject a new quarter-bin tone only after
    // training. Neither the extreme step nor a reset may invent contrast.
    for (unsigned looks : {20u,160u,320u,640u}) {
        const Profile p{.copies=1,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=looks};
        Search s{.spread=true,.spread_bins=1};
        require(detail::LongToneGuard::workspace(p,s)>sizeof(detail::LongToneGuard),
                "Missing long-tone workspace");
        for (unsigned route=0; route<5; ++route) {
            auto excluded=s;
            if (route==0) excluded.spread_bins=2;
            if (route==1) excluded.suppress_interference=false;
            if (route==2) excluded.helper_assistance=true;
            if (route==3) excluded.satellite_carrier_tracking=true;
            if (route==4) excluded.mfsk_coherent_symbol=true;
            require(!detail::LongToneGuard::workspace(p,excluded),
                    "Long-tone guard changed an independent estimator");
        }
        detail::LongToneGuard guard(p);
        std::array<float,32> power{};
        const auto feed=[&](unsigned start, unsigned count, float level, bool wanted) {
            constexpr std::array<Sample,4> cycle{{{1,0},{0,1},{-1,0},{0,-1}}};
            for (unsigned i=start; i<start+count; ++i) {
                std::array<Sample,256> bins{};
                if (i%(looks>160 ? 8 : 4)==0) {
                    bins.fill({level,0});
                    bins[4]*=5.f;
                    bins[240]*=5.f;
                }
                if (wanted) bins[254]+=cycle[i%4];
                guard.observe(bins,32,2,i,looks);
            }
        };
        feed(0,3*looks,1,false);
        require(!guard.refine(power,true),"Trained on omitted or incomplete history");
        feed(3*looks,looks,1,false);
        feed(4*looks,looks,1,true);
        require(guard.refine(power,false) && std::ranges::max_element(power)==power.begin()+15,
                "Long history lost the quarter-bin tone across DC");
        feed(5*looks,looks,100,false);
        const auto before=power;
        require(!guard.refine(power,true) && before==power,"Saturation flattened the ordinary row");
        guard.reset();
        require(!guard.refine(power,false),"A retune kept the previous spectral history");
    }
}
void sub9_phase_confirmation() {
    const Profile p{.copies=1,.cells_per_tone=2,.waveform=Waveform::sub9,.audio_carrier_hz=8125.};
    const Search search{};
    require(detail::LineGuard::eligible(p,search),"Sub9 line suppression is disabled");
    for (const bool keyed : {false,true}) {
        // Same magnitude and frequency in each 1024-sample detector frame.
        // Only the second capture has quarter-cycle phase jumps.
        std::vector<Sample> input(16*1024);
        std::mt19937 rng(924);
        std::normal_distribution<float> noise(0.f,.1f);
        for (std::size_t i=0; i<input.size(); ++i) {
            const double cycles=.00789*i/p.iq_rate_hz() + (keyed ? (i/1024)%4 * .25 : 0.);
            input[i]=Sample(std::polar(1.,2*std::numbers::pi*cycles))+Sample{noise(rng),noise(rng)};
        }
        auto observed=input;
        detail::LineGuard guard(p,search,p.tone_samples());
        guard.condition(observed);
        require(keyed ? observed==input && !guard.report().max_lines :
                        observed!=input && guard.report().max_lines==1,
                "Sub9 guard confused a phase discontinuity with a continuous carrier");
    }
}
void tracks() {
    const Profile p{.copies=4,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=4};
    Search s;
    constexpr unsigned rate = 8000;
    std::vector<Sample> in(8 * rate);
    std::mt19937 engine(238);
    std::normal_distribution<float> normal(0.f,.1f);
    for (auto& z : in) z = {normal(engine),normal(engine)};
    detail::LineGuard guard(p, s, p.tone_samples());
    auto quiet = in;
    guard.condition(quiet);
    require(quiet == in && !guard.report().conditioned_samples, "Changed clean IQ");
    for (unsigned i = 0; i < in.size(); ++i)
        in[i] += std::polar(5.f, float(2 * std::numbers::pi * (i * 411.7 / rate)));
    auto full = in;
    guard.reset();
    guard.condition(full);
    auto chopped = in;
    detail::LineGuard pieces(p,s,p.tone_samples());
    for (std::size_t i = 0; i < chopped.size(); i += 173)
        pieces.condition(std::span(chopped).subspan(i,std::min<std::size_t>(173,chopped.size()-i)));
    require(full == chopped && guard.report().conditioned_samples == pieces.report().conditioned_samples,
            "Line cancellation depends on audio read boundaries or stale history");
    double raw = 0, left = 0;
    for (unsigned i=rate;i<in.size();++i) {
        raw += std::norm(in[i]);
        left += std::norm(full[i]);
    }
    require(left < .005 * raw && left > .0001 * raw, "Off-grid line or retained background power");
    detail::LineGuard slow(p, s, 10 * rate);
    std::vector<Sample> held(30 * rate, Sample{1.f, 0.f});
    slow.condition(held);
    require(std::ranges::all_of(held, [](Sample z){ return z == Sample{1.f,0.f}; }),
            "Short memory filtered three consecutive ten-second holds");
    auto silent = std::vector<Sample>(rate);
    auto tone = std::vector<Sample>(rate, Sample{1.f, 0.f});
    guard.reset();
    guard.condition(tone);
    require(std::norm(tone.back()) < .001f, "Zero-median line lost its peak");
    guard.reset();
    guard.condition(silent);
    require(std::ranges::all_of(silent, [](Sample z){return z==Sample{};}),
            "A previous tuning's filter state leaked into a silent capture");

    // A clean, strong keyed word on both a slow and an ordinary grid
    // must retain its transitions, including single-position collisions.
    const auto check_word=[&](Profile profile) {
        const auto key = datapump::Crypto::amateur();
        profile.copies=4;
        profile.validate();
        auto sent = std::vector<Sample>(profile.block_samples());
        modulate_into(profile,make_schedule(profile,key,1),0x3ec,sent);
        auto observed = sent;
        detail::LineGuard clean(profile,s,profile.tone_samples());
        clean.condition(observed);
        if (sent!=observed) throw std::runtime_error("Changed clean " + std::string(waveform_id(profile.waveform))+
            " word: swept="+std::to_string(clean.report().swept_samples)+
            " transient="+std::to_string(clean.report().transient_samples)+
            " lines="+std::to_string(clean.report().max_lines));
    };
    check_word(p);
    for (const auto wave:supported_waveforms)
        if (wave!=Waveform::sub9) check_word(Profile{.waveform=wave});

    detail::LineGuard muted(p,s,10*rate);
    std::vector<Sample> resumed(rate,Sample{1.f,0.f});
    std::fill(resumed.begin()+rate/4,resumed.begin()+3*rate/4,Sample{});
    const auto expected=resumed;
    muted.condition(resumed);
    require(resumed==expected && !muted.report().transient_samples,
            "An exact mute made the next steady tone look impulsive");

    // An abrupt increase in wanted power must not look like a whole
    // missing interval. Exercise the budget at many sample boundaries.
    detail::LineGuard rise(p,s,10*rate);
    std::vector<Sample> step(rate,Sample{.001f,0.f});
    std::fill(step.begin()+rate/2,step.end(),Sample{1.f,0.f});
    rise.condition(step);
    require(rise.report().transient_samples < rate/100 &&
            std::ranges::all_of(step,[](Sample z){ return z.real()>0; }) &&
            step.back()==Sample{1,0},"Level step blanked a wanted tone");

    // A terrestrial line crosses many keyed positions under satellite
    // compensation. A single bright tone is insufficient to classify it.
    s.satellite_carrier_tracking = true;
    detail::LineGuard moving(p,s,p.tone_samples());
    for (unsigned i=0;i<in.size();++i) {
        const double t = double(i)/rate;
        in[i] = quiet[i] + Sample(std::polar(5., 2*std::numbers::pi*(-322.*t+12.*t*t)));
    }
    moving.condition(in);
    left=0;
    for (unsigned i=rate;i<in.size();++i) left+=std::norm(in[i]);
    require(left < .02 * raw, "Lost the moving interferer");
    // Strong motion confined to the configured uncertainty interval
    // must not displace the slow tracking bank. A larger traversal can.
    s.carrier_radius_hz=175;
    for (const bool satellite : {false,true}) for (const double span : {140.,750.}) {
        s.satellite_carrier_tracking = satellite;
        detail::LineGuard orbit(p,s,p.tone_samples());
        for (unsigned i=0;i<in.size();++i) {
            const double t=double(i)/rate;
            in[i]=quiet[i]+Sample(std::polar(6.,-span*std::cos(2*std::numbers::pi*t)));
        }
        orbit.condition(in);
        require((span>175)==(orbit.report().swept_samples>0),
                "Sweep trigger ignored the configured carrier envelope");
    }
    std::cout<<"Line checks passed, moving residual dB="<<10*std::log10(left/raw)<<'\n';
}

void simultaneous() {
    // The weaker teeth here cannot pass a gate tied to the strongest
    // line. Require actual overlap rather than independent peak counts.
    const Profile p{.copies=4,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=4};
    constexpr unsigned rate=8000;
    std::vector<Sample> input(6*rate);
    constexpr double tau=2.*std::numbers::pi;
    for (unsigned i=0; i<input.size(); ++i) {
        const double t=double(i)/rate;
        std::complex<double> z=std::polar(12.,tau*887.25*t);
        for (int k=0;k<12;++k) z+=std::polar(.8,tau*((-870.+k*61.)*t+.17*k*k));
        // Give the stationary detector a chance to settle first.
        if (t>1.5) z+=std::polar(6.,-375.*std::cos(tau*2*t));
        if (i%977==0) z+=120.;
        input[i]=Sample(z);
    }
    detail::LineGuard guard(p,Search{},p.tone_samples());
    auto whole=input;
    guard.condition(whole);
    const auto report=guard.report();
    require(report.max_lines>=12 && report.swept_samples>rate &&
            report.transient_samples && report.transient_samples<input.size()/6 &&
            report.conditioned_samples<=input.size(),
            "Failed simultaneous comb, carrier, motion and pulse rejection");
    guard.reset();
    for (std::size_t at=0;at<input.size();at+=113)
        guard.condition(std::span(input).subspan(at,std::min<std::size_t>(113,input.size()-at)));
    require(input==whole,"Joint rejection depends on read boundaries or stale state");
}

void regression_words() {
    using namespace hf_trials;
    for (const auto [kind,db] : {std::pair{InterferenceKind::whistle,10},
                                std::pair{InterferenceKind::ignition,20},
                                std::pair{InterferenceKind::mixed,20},
                                std::pair{InterferenceKind::mixed,30},
                                std::pair{InterferenceKind::carriers,0}}) {
        // The moderate whistle, ignition and both mixtures failed on the
        // previous receiver. A very bright clean word must survive too.
        const auto iq=fixture(true,db,kind,true,0x7d1804,Pattern::randomized,false,db?21.:44.);
        const auto result=receive(iq,true);
        require(result.exact_data && result.complete,"Interference regression lost DATA or quiet");
    }
}

void families() {
    using namespace hf_trials;
    const Profile p{.copies=4,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=4};
    for (const auto& [kind,name]:disturbances) {
        if (kind==InterferenceKind::mixed) continue;
        const auto raw=fixture(true,40,kind,true,0x45c022);
        const auto result=receive(raw,true);
        if (!result.exact_data || !result.complete)
            throw std::runtime_error(std::string("Failed interrupted word under ")+name);
        if (kind==InterferenceKind::whistle) require(result.swept>raw.size()/2,"Missed moving ridge");
        else if (kind==InterferenceKind::comb || kind==InterferenceKind::am_harmonics)
            require(result.max_lines>8 && result.max_lines<=32,"Failed to resolve dense lines");
        else require(result.pulses && result.pulses<raw.size()/6,"Pulse suppression lost its duty bound");

        auto single=raw, chopped=raw;
        detail::LineGuard guard(p,Search{},p.tone_samples());
        guard.condition(single);
        const auto first=guard.report();
        guard.reset();
        for (std::size_t i=0;i<chopped.size();i+=113)
            guard.condition(std::span(chopped).subspan(i,std::min<std::size_t>(113,chopped.size()-i)));
        require(single==chopped && first.conditioned_samples<=single.size() &&
                guard.report().conditioned_samples==2*first.conditioned_samples &&
                guard.report().swept_samples==2*first.swept_samples &&
                guard.report().transient_samples==2*first.transient_samples,
                "Guard reset, accounting or input segmentation changed a family");
    }
}

} // namespace

int main(int argc, char** argv) try {
    const auto option=argc==2 ? std::string_view(argv[1]) : std::string_view{};
    if(option=="--composite") { hf_trials::composite(); return 0; }
    if(option=="--repeat-composite") { hf_trials::composite(hf_trials::CompositeSet::replication); return 0; }
    if(option=="--front-end") { hf_trials::composite(hf_trials::CompositeSet::front_end); return 0; }
    if(option=="--section-sensitivity") {
        hf_trials::section_sensitivity();
        hf_trials::section_schedule();
        return 0;
    }
    if(option=="--long-uncertain") { hf_trials::long_uncertain_mixed(); return 0; }
    if(option=="--long-continuous") { hf_trials::long_continuous(); return 0; }
    if(option=="--long-continuous-hours") {
        using namespace hf_trials;
        check(long_interference(9.,true,true,LongScene{.looks=2560,.seed=52,.interference_db=30.,
                                                       .continuous=true}),
              "Lost the hours-scale HF page under continuous interference");
        return 0;
    }
    if(option=="--long-mixed") {
        using namespace hf_trials;
        for(unsigned seed:{0u,1u,2u,21u,22u})
            check(long_interference(12.,true,true,LongScene{.seed=seed,.interference_db=30.}),
                  "Lost a weak long page under strong mixed interference");
        check(long_interference(12.,true,true,LongScene{.interference_db=40.}),
              "Lost a long page under extreme mixed interference");
        for(auto input:{PageInput::absent,PageInput::other_key})
            check(!long_interference(12.,true,true,LongScene{.seed=3,.interference_db=30.,.input=input}),
                  "Long interference produced a false page");
        return 0;
    }
    if(option=="--long-auto") {
        using namespace hf_trials;
        for(unsigned seed:{0u,1u,2u})
            check(long_interference(12.,true,true,LongScene{.seed=seed,.interference_db=30.,
                  .auto_search=true}),"Lost a long page with the IC-7100 HF search");
        return 0;
    }
    if(option=="--long-changing") {
        using namespace hf_trials;
        for(unsigned seed:{14u,15u}) {
            const bool complete=long_interference(12.,true,true,LongScene{.seed=seed,.interference_db=30.,
                .offset_hz=seed%2 ? -11.75 : 9.5,.changing=true});
            check(complete,"Lost a changing-source page");
        }
        return 0;
    }
    if(option=="--long-endurance") {
        using namespace hf_trials;
        check(long_interference(9.,true,true,LongScene{.looks=2560,.seed=16,.interference_db=30.,
                                                       .changing=true}),"Lost the hours-scale HF page");
        return 0;
    }
    if(option=="--long-clean") {
        using namespace hf_trials;
        for(unsigned looks:{20u,40u,160u,320u}) for(double offset:{0.,-14.})
            check(long_interference(40.,true,true,LongScene{.looks=looks,.interference_db=0.,
                  .offset_hz=offset}),"Lost a strong clean long page");
        for(double offset:{0.,-14.})
            check(long_interference(12.,true,true,LongScene{.interference_db=0.,
                  .offset_hz=offset,.auto_search=true}),"Lost a weak clean long page with HF Auto");
        return 0;
    }
    if(option=="--terrestrial-long") { hf_trials::terrestrial_long(); return 0; }
    if(option=="--long-hf") { hf_trials::long_interference(); return 0; }
    if(option=="--long-response") {
        for(double cn0:{6.,9.,12.}) hf_trials::long_interference(cn0,true);
        return 0;
    }
    if(option=="--terrestrial") { hf_trials::terrestrial(); return 0; }
    if(option=="--replication") { hf_trials::families(hf_trials::Series::replication); return 0; }
    if(option=="--families" || option=="--validate-families" || option=="--holdout") {
        hf_trials::families(option=="--holdout" ? hf_trials::Series::holdout :
            option=="--validate-families" ? hf_trials::Series::validation : hf_trials::Series::quick);
        return 0;
    }
    if(option=="--no-page") {
        hf_trials::blind_page(hf_trials::Background::no_page);
        return 0;
    }
    if(option=="--compound") {
        for (const auto background:{hf_trials::Background::comb_and_ignition,
             hf_trials::Background::sweep_and_crashes,hf_trials::Background::no_page})
            hf_trials::blind_page(background);
        return 0;
    }
    check_interference_channel();
    satellite_routing();
    spectral_history();
    hf_trials::center_hold_checks();
    hf_trials::section_history();
    hf_trials::section_limits();
    hf_trials::mfsk_phase_contract();
    hf_trials::mfsk_phase_reception();
    hf_trials::section_reception();
    strong_short_tones();
    long_tone_history();
    sub9_phase_confirmation();
    tracks();
    simultaneous();
    regression_words();
    hf_trials::composite(hf_trials::CompositeSet::smoke);
    families();
    hf_trials::occupied_slots();
    if(option=="--sweep") hf_trials::sweep();
    else hf_trials::run(option=="--extended");
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
