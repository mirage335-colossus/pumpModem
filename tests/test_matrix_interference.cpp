#include "matrix/interference.hpp"
#include "matrix/long_power.hpp"
#include "matrix_interference_channel.hpp"
#include "matrix_interference_hf.hpp"
#include "matrix_interference_center.hpp"
#include "matrix_interference_sections.hpp"
#include "matrix_hf_schedule.hpp"
#include "matrix_mfsk_phase.hpp"
#include "matrix_interference_composite.hpp"
#include "matrix_interference_long.hpp"
#include "matrix_interference_passband.hpp"
#include "matrix_interference_terrestrial.hpp"

#include <iostream>
#include <limits>
#include <numbers>
#include <random>

namespace {
using namespace datapump::matrix;
void require(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}
void satellite_routing() {
    // JO-97's 80-look, 15-bin half-width uses the existing position
    // background even when only the lower skirt crosses the trigger.
    using detail::mfsk_colored_background;
    require(mfsk_colored_background(.86f,1.f,1.14f,80,15) &&
            mfsk_colored_background(.79f,1.f,1.05f,80,15) &&
            mfsk_colored_background(.98f,1.f,1.14f,80,15) &&
            mfsk_colored_background(.98f,1.f,1.50f,80,1) &&
            !mfsk_colored_background(.96f,1.f,1.03f,80,15) &&
            !mfsk_colored_background(.79f,1.f,1.14f,80,1) &&
            !mfsk_colored_background(0.f,0.f,1.f,80,15) &&
            !mfsk_colored_background(0.f,1.e-6f,1.f,80,15),
            "Long-hold filter correction lost a skirt or amplified an empty background");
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
void passband_history() {
    using detail::MfskPassband;
    using Update=MfskPassband::Update;
    MfskPassband response;
    std::array<Sample,512> bins;
    bins.fill({16,0});
    // The left half of 64 positions is removed. Check independent
    // shifted apertures and the 64-bit boundary in both directions.
    for(int k=-72;k<0;++k) bins[unsigned(k)&511]={.1f,0};
    for(unsigned i=0;i<MfskPassband::block;++i)
        require(response.observe(bins,72)==(i+1==MfskPassband::block?Update::ready:Update::pending),
                "Overlapping or incomplete measurements established band support");
    require(response.missing(64,2,-64,0)==0xffffffffULL &&
            response.missing(64,2,-60,0)==0x3fffffffULL &&
            response.missing(64,2,-64,2)==0x7fffffffULL,
            "Lost the surviving side of a shifted or partly overlapping aperture");
    std::array<float,4> row{2,4,6,0};
    require(MfskPassband::neutralize(row,8)&&row==std::array<float,4>{2,4,6,4},
            "A deep hole counted against a candidate after centering");
    row.back()=12;
    require(!MfskPassband::neutralize(row,8)&&row.back()==12,
            "Stale history erased a reopened frequency");
    MfskPassband::Edge edge{.lost={0,0,1,0},.width=3,.partial=1};
    row={1,3,4,0};
    require(MfskPassband::neutralize(row,8,&edge)&&row==std::array<float,4>{1,3,5,3},
            "A partial aperture removed measured signal or changed the surviving mean");
    edge.broad=true;
    row={0,0,6,0};
    require(MfskPassband::neutralize(row,8,&edge)&&row==std::array<float,4>{0,0,6,2},
            "A bright tone was extrapolated into a broad overlapping aperture");
    bins.fill({16,0});
    for(unsigned i=0;i<MfskPassband::block;++i) response.observe(bins,72);
    require(!response.missing(64,2,-64,0),"Flat spectrum kept an old hole");
    bins[62]={0,0};
    for(unsigned i=0;i<MfskPassband::block;++i) response.observe(bins,72);
    require(!response.missing(64,2,-64,0),"Isolated dip created a false filter cutoff");
    for(int k=56;k<62;++k) bins[k]={0,0};
    for(unsigned i=0;i<MfskPassband::block;++i) response.observe(bins,72);
    require(response.missing(64,2,-64,0)==(15ULL<<60),"Highest MFSK position lost its mask bit");
    bins[146]={256,0};
    for(unsigned i=1;i<MfskPassband::lifetime;++i)
        require(response.observe(bins,72)==Update::pending && !response.count,
                "Out-of-window carrier trained the passband or revoked a recent observation");
    require(response.observe(bins,72)==Update::reset && response.age==0,
            "Unsupported passband observation did not expire");
    bins.fill({});
    bins[0]={256,0};
    for(unsigned i=0;i<MfskPassband::block;++i)
        require(response.observe(bins,72)==Update::pending,"Clean tone established a false noise floor");
    bins.fill({});
    require(response.observe(bins,72)==Update::reset,"Empty input retained a filter estimate");
    detail::SpectralGuard guard;
    guard.count=guard.cursor=30;
    guard.competition=guard.occupancy=.5f;
    guard.set_missing(0xffff);
    require(!guard.count && !guard.cursor && guard.competition==.5f && guard.occupancy==.5f,
            "A new noise reference discarded independent interference history");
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

// Exercise the delayed emission contract directly. The same raw IQ is also
// passed through the existing causal path, which acts as the matched control.
struct StreamResult {
    std::vector<Sample> cleaned;
    std::uint64_t conditioned{}, retrospective{};
    std::size_t peak_pending{};
};

StreamResult stream_guard(const Profile& p, const Search& s,
                          std::span<const Sample> input, std::size_t chunk) {
    detail::LineGuard guard(p,s,p.tone_samples(),true);
    StreamResult result;
    std::size_t original_at=0;
    const auto emit=[&](std::span<const Sample> cleaned, std::span<const Sample> original) {
        require(cleaned.size()==original.size(),"Lookahead emitted mismatched raw and conditioned spans");
        require(std::ranges::equal(original,input.subspan(original_at,original.size())),
                "Lookahead changed the retained original IQ");
        original_at+=original.size();
        result.cleaned.insert(result.cleaned.end(),cleaned.begin(),cleaned.end());
    };
    for (std::size_t at=0;at<input.size();at+=chunk) {
        guard.stream(input.subspan(at,std::min(chunk,input.size()-at)),false,{},emit);
        result.peak_pending=std::max(result.peak_pending,guard.pending());
        require(guard.pending()<=guard.report().lookahead_samples,
                "Lookahead exceeded its reported bound");
    }
    const auto pending_before_drain=guard.pending();
    guard.stream({},true,{},emit);
    result.peak_pending=std::max(result.peak_pending,pending_before_drain);
    require(original_at==input.size() && result.cleaned.size()==input.size(),
            "Lookahead EOF failed to release exactly the held physical IQ");
    require(!guard.pending(),"Lookahead retained IQ after a real EOF drain");
    result.conditioned=guard.report().conditioned_samples;
    result.retrospective=guard.report().retrospective_samples;
    require(result.retrospective<=result.conditioned && result.conditioned<=input.size(),
            "Retrospective conditioning counted a sample twice");
    return result;
}

double energy(std::span<const Sample> samples) {
    double result=0;
    for (auto z:samples) result+=std::norm(z);
    return result;
}

void lookahead_smoke() {
    const Profile p{.copies=1,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=4};
    const Search s{};
    require(detail::LineGuard::eligible(p,s),"Lookahead smoke profile is not eligible");
    constexpr unsigned rate=8000;
    std::vector<Sample> input(3*rate);
    std::mt19937 rng(0x8ca1);
    std::normal_distribution<float> noise(0.f,.08f);
    for (unsigned i=0;i<input.size();++i)
        input[i]=Sample(std::polar(5.f,float(2*std::numbers::pi*411.7*i/rate)))+
                 Sample{noise(rng),noise(rng)};

    auto causal=input;
    detail::LineGuard reference(p,s,p.tone_samples());
    reference.condition(causal);
    const auto delayed=stream_guard(p,s,input,173);
    const auto delayed_whole=stream_guard(p,s,input,input.size());
    require(delayed.cleaned==delayed_whole.cleaned &&
            delayed.conditioned==delayed_whole.conditioned,
            "Lookahead filtering depends on audio read boundaries");

    // Include both detector confirmation and the short opening region. The
    // initial observations are intentionally held until the stationary line
    // is confirmed, so that region can receive the same filter as later IQ.
    const auto opening=std::min<std::size_t>(rate/4,input.size());
    const auto raw_open=energy(std::span(input).first(opening));
    const auto causal_open=energy(std::span(causal).first(opening));
    const auto delayed_open=energy(std::span(delayed.cleaned).first(opening));
    require(delayed.retrospective>=opening && delayed_open < .35*raw_open &&
            delayed_open < .65*causal_open,
            "Confirmed line lookahead did not improve suppression at capture opening");
    require(delayed.peak_pending>0 && delayed.peak_pending<input.size(),
            "Lookahead did not use a bounded confirmation hold");
    // Starting delayed acquisition after a partially scored synchronous
    // frame must align its first aperture to the new buffer.
    detail::LineGuard switching(p,s,p.tone_samples());
    std::array<Sample,173> prefix{};
    switching.condition(prefix);
    std::vector<Sample> switched;
    switching.stream(input,true,{},[&](auto iq,auto){ switched.insert(switched.end(),iq.begin(),iq.end()); });
    require(switched==delayed.cleaned,"Synchronous prefix shifted delayed aperture positions");
    // A legal near-limit carrier can cause an IIR overshoot on inversion.
    // The next acquisition must not see a synthetic discontinuity.
    std::vector<Sample> loud(33000,Sample{999999.f,0});
    std::fill(loud.begin()+16121,loud.end(),Sample{-999999.f,0});
    const auto reversed=stream_guard(p,s,loud,801);
    require(std::ranges::all_of(reversed.cleaned,detail::valid_matrix_iq),
            "Filter overshoot became an invalid input sample");
    // A gently moving line starts after several ring wraps. The earlier
    // background and the last clear second must stay unmodified.
    std::vector<Sample> moving(10*rate);
    for(auto& z:moving) z={noise(rng),noise(rng)};
    constexpr unsigned onset=6*rate+128;
    for (unsigned i=0;i<2*rate;++i) {
        const double t=double(i)/rate;
        moving[onset+i]+=Sample(std::polar(5.,2*std::numbers::pi*(411.7*t+10.*t*t)));
    }
    auto old=moving;
    detail::LineGuard baseline(p,s,p.tone_samples());
    baseline.condition(old);
    const auto later=stream_guard(p,s,moving,331);
    const auto early=std::span(later.cleaned).subspan(onset,opening);
    require(energy(early)<.35*energy(std::span(old).subspan(onset,opening)) &&
            std::equal(later.cleaned.begin(),later.cleaned.begin()+onset,old.begin()) &&
            std::equal(later.cleaned.end()-rate,later.cleaned.end(),old.end()-rate),
            "Moving line correction missed onset or changed unrelated frames");
    // Stagger harmonic entry and remove a tooth for a full fine aperture.
    // A coasting track must never write a notch into a missing frame.
    std::vector<Sample> comb(2*rate);
    for (unsigned i=0; i<comb.size(); ++i) {
        for (unsigned j=0; j<(i<4096 ? 7u : 12u); ++j) {
            if (j==0 && i>=4096 && i<6144) continue;
            comb[i]+=Sample(std::polar(1.,2*std::numbers::pi*(130.+j*43.)*i/rate));
        }
    }
    const auto dense=stream_guard(p,s,comb,389);
    require(dense.retrospective && dense.cleaned==stream_guard(p,s,comb,comb.size()).cleaned &&
            energy(std::span(dense.cleaned).first(opening))<energy(std::span(comb).first(opening)),
            "Delayed harmonic handling depended on packet boundaries or lost its opening");
    // Delaying admission must not scale memory with a whole slow word.
    require(detail::LineGuard::workspace(p,s,16*1024*1024)==
            detail::LineGuard::workspace(p,s,32*1024*1024) &&
            detail::LineGuard::workspace(p,s,16*1024*1024)<40*1024*1024,
            "Line history grew beyond its bounded FP32 window");

    // A real keyed word with repeated short tones is the wanted-signal control.
    // Confirmation still has to span more than three complete tone holds.
    const auto key=datapump::Crypto::amateur();
    const auto word_profile=Profile{.copies=4,.waveform=Waveform::mid_15_62,
                                    .coded_mfsk=true,.mfsk_looks=4};
    auto word=std::vector<Sample>(word_profile.block_samples());
    modulate_into(word_profile,make_schedule(word_profile,key,1),0x3ec,word);
    const auto protected_word=stream_guard(word_profile,s,word,127);
    require(protected_word.cleaned==word,
            "Delayed line search changed a clean keyed Matrix word");

    // A recording ending before confirmation has insufficient future evidence
    // and must still release its genuine IQ when the source ends.
    std::vector<Sample> short_hold(rate/8);
    for (unsigned i=0;i<short_hold.size();++i)
        short_hold[i]=Sample(std::polar(5.f,float(2*std::numbers::pi*411.7*i/rate)));
    const auto short_result=stream_guard(p,s,short_hold,113);
    require(short_result.cleaned==short_hold && short_result.peak_pending>0,
            "EOF treated an unconfirmed short line as established interference");

    std::cout<<"Lookahead conditioner dB opening, causal="
             <<10*std::log10(causal_open/raw_open)<<" delayed="
             <<10*std::log10(delayed_open/raw_open)<<" held="
             <<delayed.peak_pending<<" samples\n";

    // A gap terminates a detector history. The post-gap short hold must not
    // inherit the first segment's confirmed notch or bridge the missing IQ.
    auto separated=input;
    const auto gap_at=std::size_t(rate);
    separated.insert(separated.begin()+gap_at,Sample{
        std::numeric_limits<float>::quiet_NaN(),0.f});
    const auto tail_at=gap_at+1;
    separated.resize(tail_at+rate/8);
    for (std::size_t i=tail_at;i<separated.size();++i)
        separated[i]=Sample(std::polar(5.f,float(2*std::numbers::pi*411.7*(i-tail_at)/rate)));
    detail::LineGuard gap_guard(p,s,p.tone_samples(),true);
    std::vector<Sample> gap_cleaned;
    std::size_t gap_original_at=0;
    const auto gap_emit=[&](std::span<const Sample> cleaned,std::span<const Sample> original) {
        require(cleaned.size()==original.size(),"Gap drain split raw and conditioned IQ differently");
        for (std::size_t i=0;i<original.size();++i) {
            const auto source=separated[gap_original_at+i];
            require((std::isnan(source.real()) && std::isnan(original[i].real())) || source==original[i],
                    "Gap handling changed retained original IQ");
        }
        gap_original_at+=original.size();
        gap_cleaned.insert(gap_cleaned.end(),cleaned.begin(),cleaned.end());
    };
    for (std::size_t at=0;at<separated.size();at+=211)
        gap_guard.stream(std::span<const Sample>(separated).subspan(at,std::min<std::size_t>(211,separated.size()-at)),
                         false,{},gap_emit);
    gap_guard.stream({},true,{},gap_emit);
    require(gap_original_at==separated.size() && gap_cleaned.size()==separated.size(),
            "Gap handling lost or duplicated real IQ");
    require(std::ranges::equal(std::span(gap_cleaned).subspan(tail_at),
                               std::span(separated).subspan(tail_at)),
            "A gap retained stale interference evidence into a new short hold");
}

void lookahead_batches() {
    // Use a single backlogged push. Four rolling checkpoints are required
    // for direct parallel CPU work, and up to sixteen fit in one dispatch.
    const auto key=datapump::Crypto::amateur();
    const Search s{.ordinal_count=1,.quiet_slots=2,.carrier_radius_hz=0,.workers=2,
                   .compute=Compute::cpu,.keep_detector=false,.configured_start=true};
    for (const auto cells:{2u,400u}) {
        const Profile p{.copies=1,.cells_per_tone=cells};
        const auto block=p.block_samples();
        const auto batch=p.long_tone_energy() ? detail::LongPower::maximum_batch_samples : 2*block;
        std::vector<Sample> iq(3*block);
        modulate_into(p,make_schedule(p,key,0),713,std::span(iq).first(block));
        std::mt19937 rng(1937);
        std::normal_distribution<float> noise(0,.01f);
        for(auto& z:iq) z+=Sample{noise(rng),noise(rng)};
        // Check the individual intervals, including wraps after several
        // whole batches. A smaller cap can hide behind equal FFT totals.
        detail::LineGuard guard(p,s,p.tone_samples());
        std::size_t emitted=0;
        guard.stream(iq,true,{},[&](auto cleaned,auto){
            require(cleaned.size()==std::min(batch,iq.size()-emitted),
                    "Lookahead split a backlogged projection batch");
            emitted+=cleaned.size();
        });
        require(emitted==iq.size(),"Large lookahead drain lost samples");
        const auto score=[&](bool delayed) {
            Receiver rx(p,key,s);
            const auto receipts=delayed ? rx.push_stream(iq,true) : rx.push(iq);
            require(receipts.size()==3 && receipts[0].decision==Decision::data &&
                    receipts[0].payload==713 && receipts[1].decision==Decision::quiet &&
                    receipts[2].decision==Decision::complete &&
                    receipts[2].word_end_sample==iq.size(),
                    "Backlogged reception changed DATA or physical completion");
            return rx.processing();
        };
        const auto a=score(false), b=score(true);
        require(a.projection.assignments==b.projection.assignments &&
                a.projection.units==b.projection.units &&
                (!p.long_tone_energy() || b.host_projection_assignments==iq.size()/batch),
                "Delayed backlogged receiver changed projection dispatch geometry");
        std::cout<<"Batch IQ="<<batch<<" total="<<iq.size()<<" projections="<<b.projection.units
                 <<" assignments="<<b.projection.assignments<<std::endl;
    }
}

void compare_lookahead() {
    using namespace hf_trials;
    for(const auto [kind,pattern]: {
            std::pair{InterferenceKind::carriers,Pattern::on_grid},
            std::pair{InterferenceKind::carriers,Pattern::drifting_off_grid},
            std::pair{InterferenceKind::carriers,Pattern::randomized},
            std::pair{InterferenceKind::mixed,Pattern::randomized}}) {
        unsigned causal=0,delayed=0,lost=0,gained=0;
        std::uint64_t common_projections=0;
        double before=0,after=0;
        for(unsigned i=0;i<16;++i) {
            const auto iq=fixture(true,30,kind,i%2,0x79085+i,pattern,false,i<8?19.:23.);
            const auto a=receive(iq,true,false,false,true), b=receive(iq,true);
            const bool first=a.complete && a.exact_data, second=b.complete && b.exact_data;
            // Failed acquisition can stop early. Compare work only when
            // both receivers scored this same full calendar to completion.
            if (first && second) {
                require(a.projection_units && a.projection_units==b.projection_units,
                        "Delayed interference filtering changed the number of projected looks");
                common_projections+=a.projection_units;
            }
            causal+=first;
            delayed+=second;
            gained+=!first && second;
            lost+=first && !second;
            before+=a.seconds;
            after+=b.seconds;
        }
        for (bool wrong:{false,true}) {
            const auto iq=fixture(wrong,30,kind,true,0x715ff,pattern,true);
            const auto result=receive(iq,true,true,wrong);
            require(!result.any_data && !result.complete,"False receipt in delayed blind search");
        }
        std::cout<<"kind="<<int(kind)<<" pattern="<<int(pattern)<<" pairs=16 causal="<<causal
                 <<" delayed="<<delayed<<" gained="<<gained<<" lost="<<lost
                 <<" matched_projections="<<common_projections
                 <<" causal_s="<<before<<" delayed_s="<<after<<std::endl;
    }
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
    if(option=="--lookahead") { lookahead_smoke(); return 0; }
    if(option=="--lookahead-batches") { lookahead_batches(); return 0; }
    if(option=="--compare-lookahead") { compare_lookahead(); return 0; }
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
    if(option=="--passband"||option=="--passband-study"||option=="--passband-offsets") {
        passband_history();
        hf_trials::passband_checks(option!="--passband",option=="--passband-offsets");
        if (option=="--passband") hf_trials::passband_checks(false,true);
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
    lookahead_smoke();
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
