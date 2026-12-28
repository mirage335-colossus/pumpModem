#include "matrix/interference.hpp"
#include "matrix_interference_channel.hpp"
#include "matrix_interference_hf.hpp"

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
    tracks();
    families();
    hf_trials::occupied_slots();
    if(option=="--sweep") hf_trials::sweep();
    else hf_trials::run(option=="--extended");
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
