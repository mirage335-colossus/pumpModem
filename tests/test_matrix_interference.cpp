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
    for (auto profile : {Profile{},p}) {
        const auto key = datapump::Crypto::amateur();
        profile.copies=4;
        profile.validate();
        auto sent = std::vector<Sample>(profile.block_samples());
        modulate_into(profile,make_schedule(profile,key,1),0x3ec,sent);
        auto observed = sent;
        detail::LineGuard clean(profile,s,profile.tone_samples());
        clean.condition(observed);
        require(sent==observed, "A clean keyed word was mistaken for interference");
    }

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
    std::cout<<"Line checks passed, moving residual dB="<<10*std::log10(left/raw)<<'\n';
}

} // namespace

int main(int argc, char** argv) try {
    check_interference_channel();
    satellite_routing();
    tracks();
    if(argc==2 && std::string_view(argv[1])=="--sweep") hf_trials::sweep();
    else hf_trials::run(argc==2 && std::string_view(argv[1])=="--extended");
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
