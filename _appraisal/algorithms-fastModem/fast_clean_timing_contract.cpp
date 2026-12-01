// Bounded clean-channel component qualification, not an acquisition or
// complete-receiver success/capacity certificate. All waveform, resampling,
// frontend, public refinement and scoring work uses the compiled application.
// No diffuse delay, Doppler, selective AM, codec feedback or DATA fit is used.
//
// Predeclared strata and expectations (one deterministic draw per stratum):
//  * +/-300 ppm: true first marker/pilot word phases halfway between the
//    endpoint-inclusive family nodes must veto quiet, using a frozen -70 ppm
//    model and an explicit evaluator anchor, without acquisition re-estimation.
//  * The historical +100 ppm stretched-source map with frozen -70 ppm at
//    ordinal 15 must expose at least one baseline nonpresence; the same PCM
//    with the complete timing family and the exact-clock control must be present.
//  * Four active intervals must produce public-only anchors containing the
//    evaluator's true coordinate; missing input/cancellation cannot update them.
//  * A genuinely ended one-interval source with stationary -3 dB / 17.5 kHz
//    reference-band receiver noise must leave its last positive anchor intact
//    and admit absent marker/body units after the complete physical pulse tail.
//  * Oversized, invalid, cancelled and incomplete families never permit quiet.
// The phase mesh and pulse interpolation are being tested at selected points;
// passing these cases does not prove their continuum error bound or CFAR.
#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/resampler.hpp"
#include "fast/single_carrier_waveform.hpp"
#include "fast/ssb_frontend.hpp"
#include "fast/ssb_local_fir.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace datapump::fast;
using namespace datapump::fast::detail;
using Complex=std::complex<double>;
constexpr double admitted_clock=.0003,frozen_clock=-70e-6;
constexpr double historical_clock=1./1.0001-1.;
constexpr std::uint64_t startup_samples=997;
constexpr double source_fraction=.375;
std::size_t assertions=0;
std::string_view active_case;
void require(bool condition,const std::string& message) {
    if(!condition)throw std::runtime_error(message);
    ++assertions;
}
bool same_anchor(const std::optional<SsbPublicTimingAnchor>& a,
    const std::optional<SsbPublicTimingAnchor>& b) {
    return bool(a)==bool(b)&&(!a||(a->input_tick==b->input_tick&&
        a->source_coordinate==b->source_coordinate&&a->half_width_symbols==b->half_width_symbols));
}
const char* presence(const std::optional<SsbPublicPresence>& value) {
    if(!value)return "incomplete";
    switch(*value) {
    case SsbPublicPresence::present:return "present";
    case SsbPublicPresence::absent:return "absent";
    case SsbPublicPresence::no_detection:return "no_detection";
    case SsbPublicPresence::unscored:return "unscored";
    }
    return "invalid";
}

struct Fixture {
    Profile profile=resolve_snr_preset(Channel::acoustic_short,-3.,{}).profile;
    SingleCarrierSchedule schedule{profile};
    SsbFrontendGeometry frontend=make_ssb_frontend_geometry(profile.sample_rate,profile.carrier_hz,
        occupied_bandwidth_hz(profile)*.5+ssb_research_doppler_bound_hz,
        static_cast<std::size_t>(profile.sample_rate/(5.5*profile.symbol_rate)));
    double clock=0.,noise_power=0.;
    std::uint64_t signal_past_last=0;
    std::vector<Complex> samples;

    Fixture(std::size_t interval_count,double true_clock,bool noisy=false,double tail_seconds=1.) :clock(true_clock) {
        validate_waveform_assumptions(profile,{});
        require(profile.modulation==ModulationFamily::qam&&!profile.acoustic_ofdm&&
            profile.sample_rate==48000&&profile.symbol_rate==1000.&&profile.constellation==4&&
            profile.carrier_hz==1800.&&profile.rolloff==.20&&profile.ldpc_frame_bits==1944&&
            schedule.pilot_count==16&&schedule.pilot_stride==32&&schedule.marker_span==192&&
            frontend.decimation==8&&frontend.cutoff_hz==880.,
            "Clean -3 dB short profile changed; revise the fixture geometry explicitly");
        require(std::isfinite(clock)&&std::abs(clock)<=admitted_clock,"Fixture exceeds its admitted clock range");
        std::mt19937 payload(0x6174696d);
        std::size_t sent=0;
        Transmitter tx(profile,[&](std::span<std::uint8_t> bits) {
            if(sent==interval_count)return false;
            for(auto& bit:bits)bit=static_cast<std::uint8_t>(payload()&1);
            ++sent;return true;
        },{},WaveformSettings{std::nullopt,0});
        std::vector<float> source(startup_samples);
        std::array<float,4093> block{};
        while(const auto count=tx.read(block))source.insert(source.end(),block.begin(),block.begin()+count);
        require(sent==interval_count&&source.size()==startup_samples+transmission_samples(profile,interval_count),
            "Native transmitter did not emit the declared complete interval count");
        datapump::audio::Resampler resampler(profile.sample_rate,profile.sample_rate,true);
        // This API consumes source at fraction+(1+c)*output_tick, so c is
        // directly the scorer's source-clock ratio (not a stretched-file ppm).
        resampler.initialize_timing(source_fraction,clock);
        source.resize(source.size()+static_cast<std::size_t>(std::ceil(
            resampler.source_lookahead_seconds()*profile.sample_rate))+2);
        std::vector<float> pcm;
        std::size_t consumed=0;
        while(!resampler.finished()) {
            const auto progress=resampler.process(std::span(source).subspan(consumed),block,true);
            consumed+=progress.consumed;
            pcm.insert(pcm.end(),block.begin(),block.begin()+progress.produced);
            if(!progress.consumed&&!progress.produced&&!resampler.finished())
                throw std::runtime_error("Native fixture resampler stopped progressing");
        }
        require(consumed==source.size(),"Native resampler skipped source samples");
        signal_past_last=pcm.size();
        pcm.resize(pcm.size()+static_cast<std::size_t>(std::ceil(tail_seconds*profile.sample_rate)));
        if(noisy) {
            const auto sigma=std::sqrt((profile.amplitude*profile.amplitude/2)*profile.sample_rate/
                (2*17500.*std::pow(10.,-3./10.)));
            double tap_power=0.;for(const auto tap:frontend.taps)tap_power+=tap*tap;
            noise_power=2*sigma*sigma*tap_power;
            std::mt19937 random(0x736e7233);std::normal_distribution<double> normal(0.,sigma);
            // One stationary receiver-noise process spans startup, signal and
            // the actual post-source tail; no continuing transmission is cut.
            for(auto& sample:pcm)sample+=static_cast<float>(normal(random));
        }
        SsbFrontend receive(frontend,[&](const SsbFrontendOutput& output) {
            if(output.first_center_input_sample!=frontend.radius()+samples.size()*frontend.decimation)
                throw std::runtime_error("Native frontend lost its public center calendar");
            samples.insert(samples.end(),output.samples.begin(),output.samples.end());
        });
        require(receive.push(pcm)==pcm.size(),"Native frontend did not consume the complete fixture");
        std::cout<<"fixture case="<<active_case<<" intervals="<<sent<<" clock_ppm="<<clock*1e6
            <<" noise_power="<<noise_power<<" signal_past_last="<<signal_past_last
            <<" observed_centers="<<samples.size()<<" delay_ms=0 doppler_hz=0 selective_am=0\n";
    }
    double beta() const {return profile.symbol_rate/profile.sample_rate;}
    double radius() const {return single_carrier_pulse_radius(profile);}
    double extra_training() const {return double(preamble_symbols(profile)-schedule.training_count);}
    double true_coordinate(double tick) const {
        return (source_fraction+(1.+clock)*tick-startup_samples)*beta()-radius()-extra_training();
    }
    double true_tick(double coordinate) const {
        return (startup_samples-source_fraction+(coordinate+radius()+extra_training())/beta())/(1.+clock);
    }
    SsbAcquisitionView view() const {return {frontend.radius(),frontend.decimation,samples};}
    SsbAcquisitionLock lock(double model_clock) const {
        const auto reference=frontend.radius();
        const auto marker_tick=true_tick(schedule.training_count)-reference;
        // Freeze the slope while preserving the same first-marker anchor.
        const auto epoch=(1.+model_clock)*marker_tick-(schedule.training_count+radius())/beta();
        const auto frequency=profile.carrier_hz*clock;
        const auto phase=2*std::numbers::pi*profile.carrier_hz*
            (source_fraction-startup_samples+clock*reference)/profile.sample_rate;
        SsbAcquisitionLock result{reference,epoch,model_clock,{{0.,frequency,std::polar(1.,phase)}},{}};
        result.diagnostics.public_holdout_nmse=.001; // Declared fixture prior, not a receiver measurement.
        return result;
    }
    SsbPublicTimingAnchor exact_anchor(double symbol,double half_width=.30) const {
        const auto tick=static_cast<std::uint64_t>(std::llround(true_tick(symbol)));
        return {tick,true_coordinate(tick),half_width};
    }
};

// Evaluator-only timing algebra. It measures where the true physical midpoint
// lies in the actual endpoint-inclusive mesh; no sample, symbol or receiver
// output is manufactured. A root solve positions the anchor interval itself.
double mesh_position(const Fixture& f,const SsbPublicTimingAnchor& anchor,double symbol,double model_clock) {
    double low=std::numeric_limits<double>::infinity(),high=-low;
    for(const auto side:{-1.,1.})for(const auto clock_side:{-1.,1.}) {
        const auto tick=double(anchor.input_tick)+(symbol-anchor.source_coordinate-side*anchor.half_width_symbols)/
            (f.beta()*(1.+clock_side*admitted_clock));
        low=std::min(low,tick);high=std::max(high,tick);
    }
    const auto intervals=std::ceil((high-low)*f.beta()*(1.+model_clock)/.125);
    require(intervals==5.,"Midpoint fixture no longer occupies five phase cells");
    return (f.true_tick(symbol)-low)/(high-low)*intervals;
}
SsbPublicTimingAnchor midpoint_anchor(const Fixture& f,double symbol) {
    auto anchor=f.exact_anchor(symbol);
    const auto center=anchor.source_coordinate;
    double low=center-.02,high=center+.02;
    anchor.source_coordinate=low;
    require(mesh_position(f,anchor,symbol,frozen_clock)<2.5,"Midpoint solve lacks its lower bracket");
    anchor.source_coordinate=high;
    require(mesh_position(f,anchor,symbol,frozen_clock)>2.5,"Midpoint solve lacks its upper bracket");
    for(unsigned iteration=0;iteration<48;++iteration) {
        anchor.source_coordinate=.5*(low+high);
        if(mesh_position(f,anchor,symbol,frozen_clock)<2.5)low=anchor.source_coordinate;
        else high=anchor.source_coordinate;
    }
    anchor.source_coordinate=.5*(low+high);
    require(std::abs(mesh_position(f,anchor,symbol,frozen_clock)-2.5)<1e-7,
        "True phase did not reach the interior midpoint of a family mesh cell");
    require(std::abs(f.true_coordinate(anchor.input_tick)-anchor.source_coordinate)<anchor.half_width_symbols,
        "Midpoint anchor excluded the true source coordinate");
    return anchor;
}

void midpoint(double clock) {
    const Fixture f(1,clock);
    SsbLocalFir model(f.profile,f.frontend,f.lock(frozen_clock));
    for(const auto group:{0U,1U}) {
        const auto first=f.schedule.training_count+(group?f.schedule.marker_span+f.schedule.pilot_stride:0U);
        const auto anchor=midpoint_anchor(f,first+8.);
        SsbQuietUnitDiagnostics diagnostic;
        const auto value=model.timing_family_veto(f.view(),0,group,anchor,admitted_clock,{},f.noise_power,&diagnostic);
        std::cout<<"midpoint group="<<group<<" phase_cell_position="<<mesh_position(f,anchor,first+8.,frozen_clock)
            <<" result="<<presence(value)<<" workspace="<<diagnostic.workspace_bytes<<'\n';
        require(value==SsbPublicPresence::present,"A true phase-cell midpoint failed to veto quiet");
    }
}

void frozen_control() {
    constexpr std::size_t ordinal=15;
    const Fixture f(ordinal+1,historical_clock);
    SsbLocalFir frozen(f.profile,f.frontend,f.lock(frozen_clock));
    SsbLocalFir exact(f.profile,f.frontend,f.lock(f.clock));
    // Hold the model's original acquisition slope/epoch fixed, but supply a
    // more recent evaluator anchor. Propagating the first marker all the way
    // here would correctly exceed the bounded family, a separate stratum.
    const auto anchor=f.exact_anchor(f.schedule.training_count+
        f.schedule.total_interval_symbols(ordinal-4));
    bool baseline_nonpresence=false;
    for(const auto group:{0U,1U}) {
        const auto baseline=frozen.score_group(f.view(),ordinal,group,{},f.noise_power);
        const auto oracle=exact.score_group(f.view(),ordinal,group,{},f.noise_power);
        const auto family=frozen.timing_family_veto(f.view(),ordinal,group,anchor,admitted_clock,{},f.noise_power);
        std::cout<<"frozen_control ordinal="<<ordinal<<" group="<<group<<" baseline="<<presence(baseline)
            <<" exact_clock="<<presence(oracle)<<" family="<<presence(family)<<'\n';
        baseline_nonpresence|=baseline&&*baseline!=SsbPublicPresence::present;
        require(oracle==SsbPublicPresence::present,"Exact-clock matched-PCM control lost continuing public signal");
        require(family==SsbPublicPresence::present,"Full family missed continuing signal under frozen -70 ppm timing");
    }
    require(baseline_nonpresence,"Frozen-clock fixture did not discriminate the original timing failure");
}

void public_refiner() {
    const Fixture f(4,historical_clock);
    SsbLocalFir model(f.profile,f.frontend,f.lock(frozen_clock));
    require(!model.public_timing_anchor(),"Unverified acquisition manufactured a positive timing anchor");
    for(std::uint64_t ordinal=0;ordinal<4;++ordinal) {
        const auto before_groups=model.quiet_groups(ordinal);
        const auto result=model.refine_public_timing(f.view(),ordinal,admitted_clock);
        const auto anchor=model.public_timing_anchor();
        const auto groups=model.quiet_groups(ordinal);
        const auto probe_tick=groups.front().first;
        const auto initial_lock=f.lock(frozen_clock);
        const auto relative=double(probe_tick)-double(initial_lock.reference_input_tick);
        const auto initial_coordinate=((1.+initial_lock.clock_ratio_error)*relative-
            initial_lock.epoch_from_reference_ticks)*f.beta()-f.radius();
        const auto marker_coordinate=f.schedule.training_count+f.schedule.total_interval_symbols(ordinal);
        // No mutable-grid getter is needed: a current marker boundary locates
        // the model's source coordinate to one native-center stride. Keep that
        // interval separate from the exact initial lock and evaluator truth.
        std::cout<<"public_refiner_attempt ordinal="<<ordinal<<" available="<<bool(result)
            <<" present="<<(result?result->present:false)<<" exhausted="<<(result?result->exhausted:false)
            <<" geometry_changed="<<(result?result->geometry_changed:false)
            <<" rate_changed="<<(result?result->rate_changed:false)
            <<" returned_clock_ppm="<<(result?result->clock_ratio*1e6:std::numeric_limits<double>::quiet_NaN())
            <<" workspace="<<(result?result->workspace_bytes:0)
            <<" first_marker_before="<<before_groups.front().first<<" first_marker_after="<<probe_tick
            <<" initial_model_coordinate="<<initial_coordinate
            <<" current_model_coordinate_lower="<<marker_coordinate
            <<" current_model_coordinate_upper="<<marker_coordinate+
                f.beta()*(1.+(result?result->clock_ratio:admitted_clock))*f.frontend.decimation
            <<" true_coordinate_at_model_marker="<<f.true_coordinate(probe_tick)
            <<" frontend_radius="<<f.frontend.radius()<<" carrier_hz="<<initial_lock.atoms.front().frequency_hz
            <<" anchor_available="<<bool(anchor);
        if(anchor)std::cout<<" anchor_tick="<<anchor->input_tick<<" anchor_coordinate="<<anchor->source_coordinate
            <<" anchor_half_width="<<anchor->half_width_symbols
            <<" anchor_true_coordinate="<<f.true_coordinate(anchor->input_tick);
        if(result&&result->verified_public_range)std::cout<<" verified_first="<<result->verified_public_range->first
            <<" verified_past_last="<<result->verified_public_range->past_last;
        std::cout<<'\n'<<std::flush;
        require(result&&result->present&&!result->exhausted&&anchor&&result->verified_public_range,
            "Active public-only refinement failed before any DATA commit");
        const auto error=std::abs(anchor->source_coordinate-f.true_coordinate(anchor->input_tick));
        std::cout<<"public_refiner ordinal="<<ordinal<<" phase_error="<<error
            <<" anchor_half_width="<<anchor->half_width_symbols<<" clock_ppm="<<result->clock_ratio*1e6
            <<" rate_changed="<<result->rate_changed<<'\n';
        require(error<=anchor->half_width_symbols+1e-6,"Public anchor hull excluded the actual source timing");
        require(std::abs(result->clock_ratio)<=admitted_clock,"Public refinement escaped the admitted clock envelope");
    }
    const auto before=model.public_timing_anchor();
    std::stop_source stop;stop.request_stop();
    require(!model.refine_public_timing(f.view(),4,admitted_clock,stop.get_token()),
        "Cancelled public refinement returned evidence");
    auto missing=f.view();missing.samples={};
    require(!model.refine_public_timing(missing,4,admitted_clock),"Missing public observations returned evidence");
    require(same_anchor(before,model.public_timing_anchor()),"Unobserved refinement replaced its positive anchor");
}

void noise_tail() {
    const Fixture f(1,historical_clock,true,10.);
    SsbLocalFir model(f.profile,f.frontend,f.lock(frozen_clock));
    const auto positive=model.refine_public_timing(f.view(),0,admitted_clock);
    const auto anchor=model.public_timing_anchor();
    require(positive&&positive->present&&anchor,"Single noisy interval did not establish a public timing anchor");
    constexpr std::uint64_t ordinal=2;
    const auto quiet=model.refine_public_timing(f.view(),ordinal,admitted_clock);
    require(quiet&&!quiet->present,"Stationary post-source noise refreshed the public timing anchor");
    require(same_anchor(anchor,model.public_timing_anchor()),"Noise tail replaced the last positive anchor");
    const auto groups=model.quiet_groups(ordinal);
    require(groups.front().first>f.signal_past_last+f.frontend.radius(),
        "Noise-tail observation overlaps physical source or frontend support");
    for(const auto group:{0U,1U}) {
        const auto baseline=model.score_group(f.view(),ordinal,group,{},f.noise_power);
        const auto family=model.timing_family_veto(f.view(),ordinal,group,*anchor,admitted_clock,{},f.noise_power);
        std::cout<<"noise_tail ordinal="<<ordinal<<" group="<<group<<" baseline="<<presence(baseline)
            <<" family="<<presence(family)<<'\n';
        require(baseline==SsbPublicPresence::absent,"Genuine stationary-noise tail lost baseline absence");
        require(family==SsbPublicPresence::absent,"Complete timing family blocked genuine stationary-noise absence");
    }
}

void exhaustion() {
    const Fixture f(1,0.);
    SsbLocalFir model(f.profile,f.frontend,f.lock(frozen_clock));
    auto anchor=f.exact_anchor(f.schedule.training_count,100.);
    require(model.timing_family_veto(f.view(),0,0,anchor,admitted_clock)==SsbPublicPresence::unscored,
        "Exhausted phase family licensed quiet");
    anchor.half_width_symbols=std::numeric_limits<double>::quiet_NaN();
    require(model.timing_family_veto(f.view(),0,0,anchor,admitted_clock)==SsbPublicPresence::unscored,
        "Invalid anchor licensed quiet");
    anchor=f.exact_anchor(f.schedule.training_count);
    std::stop_source stop;stop.request_stop();
    require(!model.timing_family_veto(f.view(),0,0,anchor,admitted_clock,stop.get_token()),
        "Cancelled family returned quiet evidence");
    auto missing=f.view();missing.samples={};
    require(!model.timing_family_veto(missing,0,0,anchor,admitted_clock),
        "Incomplete family returned quiet evidence");
    require(!model.public_timing_anchor(),"Const timing-family checks manufactured a public anchor");
}
}

int main(int argc,char** argv) try {
    std::cout<<std::setprecision(16)
        <<"clean_timing_contract model=None component_only=1 continuum_certificate=0 draws_per_stratum=1\n";
    constexpr std::array<std::string_view,6> names{
        "midpoint-positive","midpoint-negative","frozen-clock","public-refiner","noise-tail","exhaustion"};
    if(argc>2)throw std::runtime_error("Use no argument or one declared timing stratum name");
    const auto selected=argc==2?std::string_view(argv[1]):std::string_view{};
    if(!selected.empty()&&std::ranges::find(names,selected)==names.end())
        throw std::runtime_error("Unknown clean timing stratum");
    for(const auto name:names)if(selected.empty()||selected==name) {
        active_case=name;
        if(name=="midpoint-positive")midpoint(admitted_clock);
        else if(name=="midpoint-negative")midpoint(-admitted_clock);
        else if(name=="frozen-clock")frozen_control();
        else if(name=="public-refiner")public_refiner();
        else if(name=="noise-tail")noise_tail();
        else exhaustion();
        std::cout<<"passed case="<<name<<" cumulative_assertions="<<assertions<<'\n';
    }
    std::cout<<"Clean timing component contract passed assertions="<<assertions<<'\n';
} catch(const std::exception& error) {
    std::cerr<<"failed case="<<active_case<<" completed_assertions="<<assertions<<" reason="<<error.what()<<'\n';
    return 1;
}
