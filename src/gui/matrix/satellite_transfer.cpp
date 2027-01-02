#include "satellite_transfer.hpp"
#include "satellite_energy.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/matrix/fm.hpp"
#include "datapump/satellite/simulation.hpp"
#include "datapump/satellite/health.hpp"
#include "datapump/satellite/ao73.hpp"
#include "datapump/satellite/illumination.hpp"
#include "datapump/satellite/frequency_reference.hpp"
#include "datapump/satellite/region.hpp"
#include "datapump/satellite/station_loss.hpp"
#include "datapump/satellite/uplink.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace datapump::gui::matrix_ui {
MatrixUplink matrix_uplink(const satellite::Orbit& orbit,satellite::Site site,satellite::Adjustment fit,
                           const SatelliteTransfer& t,double trim) {
    using namespace satellite;
    const auto& p=t.link.plan.profile;
    if(t.index>=catalog().size()||t.schedule!=SatelliteSchedule::conditional||!t.link.plan.fits||
       !p.coded_mfsk||p.hopping||p.fhss.enabled()||p.address_mode!=matrix::AddressMode::utc||
       !t.link.inputs.carrier_hz||!std::isfinite(trim))return {};
    const auto& mode=catalog()[t.index];
    if(p.so131_narrow!=(mode.norad==101101))return {};
    const double carrier=*t.link.inputs.carrier_hz;
    const double audio=p.transmit_audio_center_hz();
    const double span=t.latest_end_utc-t.start_utc;
    if(mode.matrix_fm_audio()) {
        // FM audio repeaters need RF Doppler tracking by CI-V. Keep the
        // waveform's baseband tone fixed; no uplink shift is applied to the
        // generated audio. Keep the FM-D split on the RF carrier.
        if(mode.norad!=orbit.norad()||!(span>0&&span<=7200&&std::isfinite(t.start_utc))||
           std::abs(carrier-mode.uplink_hz)>1.e-6||audio!=satellite_audio_hz(carrier))return {};
        return {std::nullopt,0.,{0.,0.}};
    }
    if(mode.matrix_receive_only()||mode.geostationary()||mode.norad!=orbit.norad()||
       !(span>0&&span<=7200&&std::isfinite(t.start_utc))||
       !(std::abs(carrier-mode.uplink_hz)<=mode.bandwidth_hz/2)||
       audio!=satellite_audio_hz(carrier))return {};
    const double sign=mode.inverting?-1.:1.;
    const auto tones=satellite_tone_range(p);
    // Keep the entire keyed allocation and the same first-null allowance
    // as the placement check within the conservative FT audio interval.
    const double guard=std::max(.5*p.tone_spacing_hz(),p.fsk_rate_hz());
    // Include the full command range and filter guard for the inverse.
    const double low=400.-(p.so131_narrow?satellite::so131_low_hz:tones.low_hz)+guard;
    const double high=2600.-(p.so131_narrow?satellite::so131_high_hz:tones.high_hz)-guard;
    const double center=.5*(low+high);
    const double offset=std::round(center-audio);
    if(!(audio+offset>=low&&audio+offset<=high&&std::abs(offset)<=1500.))return {};
    const MatrixUplink stepped{std::nullopt,-sign*offset,{offset,offset}};
    // Bound orbit work. Stop as soon as a single split cannot span the
    // train and every permissible late launch. No overlap with CI-V steps.
    if(span>600.)return stepped;
    const int n=std::max(1,int(std::ceil(span/.1)));
    std::vector<double> rf;
    rf.reserve(n+1);
    double minimum=std::numeric_limits<double>::infinity(),maximum=-minimum;
    for(int j=0;j<=n;++j) {
        const auto pos=adjusted_position(orbit,t.start_utc+span*j/n,site,fit);
        if(!pos||!(std::abs(pos->range_rate_km_s)<15))return stepped;
        const double f=(carrier+trim)/(1.-pos->range_rate_km_s/299792.458);
        if(!civ_dial_hz(f)||ic7100_power_group(f)!=ic7100_power_group(mode.uplink_hz))return stepped;
        minimum=std::min(minimum,f);
        maximum=std::max(maximum,f);
        if(maximum-minimum>high-low)return stepped;
        rf.push_back(f);
    }
    const double dial=std::round(.5*(minimum+maximum)-sign*center);
    if(!civ_dial_hz(dial)||ic7100_power_group(dial)!=ic7100_power_group(mode.uplink_hz))return stepped;
    for(auto& f:rf) {
        const double tone=sign*(f-dial);
        if(!(tone>=low&&tone<=high&&std::abs(tone-audio)<=1500.))return stepped;
        f=tone-audio;
    }
    return {dial,0,std::move(rf)};
}

double stepped_tx_dial(const MatrixUplink& path,const satellite::Orbit& orbit,satellite::Site site,
        satellite::Adjustment fit,const satellite::Mode& mode,double offset,
        const SatelliteSettings& settings,double utc,double current) {
    // The command is held for a tracking interval. Center its residual
    // about zero instead of leaving a full tick of one-sided error. No
    // assumption about additional radio latency or USB buffering.
    if(const auto p=satellite::adjusted_position(orbit,utc+.5*satellite_tracking_seconds,site,fit)) {
        const auto mid=satellite_dials(mode,offset,settings,p->range_rate_km_s);
        if(mid.supported&&std::abs(mid.tx_hz-current)<=100.)current=mid.tx_hz;
    }
    return current+path.dial_adjustment_hz;
}

satellite::CourtesySpectrum matrix_courtesy_spectrum(const satellite::Mode& mode,double offset,
        const SatelliteSettings& settings,const matrix::Profile& profile) {
    const auto placement=satellite_placement(mode,offset,settings,profile);
    if(placement.kind==SatellitePlacementKind::invalid) {
        const double invalid=std::numeric_limits<double>::quiet_NaN();
        return {invalid,invalid};
    }
    if(mode.matrix_fm()) {
        // The placement is the listener's one-sided projection. Compare the
        // emitted direct FSK tones or both FM-D sidebands instead.
        const auto tones=satellite_tone_range(profile);
        const double skirt=std::max(.5*profile.tone_spacing_hz(),profile.fsk_rate_hz());
        if(!mode.matrix_fm_audio()) {
            if(profile.so131_narrow)
                return {satellite::so131_low_hz-skirt,satellite::so131_high_hz+skirt};
            return {tones.low_hz-skirt,tones.high_hz+skirt};
        }
        const double half=matrix::fm::deviation_hz+profile.transmit_audio_center_hz()+
            matrix::fm::translation_hz+tones.high_hz+skirt;
        return {-half,half};
    }
    const double carrier=mode.uplink_hz+offset+matrix_tx_trim_hz(mode,settings);
    return {placement.low_hz-carrier,placement.high_hz-carrier};
}
namespace {
using namespace satellite;
double seconds(matrix::UtcTime t) {return std::chrono::duration<double>(t.time_since_epoch()).count();}
matrix::UtcTime opening(double t,const matrix::Profile& profile) {
    return matrix::utc_data_start_at_or_after(matrix::UtcTime{
        std::chrono::ceil<std::chrono::nanoseconds>(std::chrono::duration<double>(t))},profile);
}
struct Legs {
    Position up,down;
    double rx_upper_elevation_deg=-90.;
};
// AO-7 has no working battery. Its selected transponder may operate in
// sunlight, including the penumbra. Its timer phase is unknown to the
// live planner. AO-73 can still operate early in eclipse, but a deep
// eclipse can move its input filter off the fixed Matrix channel.
bool live_illumination(const Orbit& orbit,const Mode& mode,double t,Adjustment adjustment) {
    if(mode.norad==39444)return ao73_thermal_eligible(orbit,t,adjustment);
    if(mode.norad!=7530)return true;
    const auto p=adjusted_position(orbit,t,{},adjustment);
    return p&&sunlight_fraction(*p,t)>0.;
}
bool live_illumination_covers(const Orbit& orbit,const Mode& mode,double first,double last,
                              Adjustment adjustment) {
    if(mode.norad!=7530&&mode.norad!=39444)return true;
    if(!(std::isfinite(first)&&std::isfinite(last)&&last>=first&&last-first<=7200))return false;
    // An eclipse is much longer than this grid spacing in AO-7's orbit.
    // Also check the exact endpoints, including the launch allowance.
    const int n=std::max(1,int(std::ceil((last-first)/spacecraft_step_seconds)));
    for(int i=0;i<=n;++i)
        if(!live_illumination(orbit,mode,first+(last-first)*i/n,adjustment))return false;
    return true;
}
int area_steps(double duration) {
    return int(std::clamp(std::ceil(duration/5.),16.,2048.));
}
bool uses_word_energy(const Mode& mode,const SatelliteLink& link,unsigned lead) {
    const auto& p=link.plan.profile;
    return !mode.geostationary()&&!link.shared_cn0_db_hz&&p.coded_mfsk&&
           !p.hopping&&!p.fhss.enabled()&&!lead&&p.tone_count()&&p.tone_samples()&&
           p.block_samples()==p.tone_count()*p.tone_samples();
}
bool valid_reservation(const Mode& mode,const SatelliteTransfer& t) {
    const bool integrated=uses_word_energy(mode,t.link,t.repeats);
    if(integrated!=t.weakest_sample_margin_db.has_value())return false;
    if(!integrated)return true;
    const auto& p=t.link.plan.profile;
    const double duration=double(t.payload_words)*p.block_samples()/p.iq_rate_hz();
    return t.payload_words&&t.payload_words<=matrix::private_train_limit&&
        std::abs(t.end_utc-t.start_utc-duration)<1.e-5&&
        t.latest_end_utc>=t.end_utc&&t.latest_end_utc-t.start_utc<=7200.;
}
std::optional<Legs> legs(const Orbit& orbit,Site station,Site peer,double t,Adjustment a,
                         unsigned reception_radius_miles=0) {
    const auto up=adjusted_position(orbit,t,station,a),down=adjusted_position(orbit,t,peer,a);
    if(!up||!down)return {};
    const auto bound=reception_bound(*down,peer,reception_radius_miles);
    if(!bound)return {};
    return Legs{*up,*bound,upper_elevation_deg(*down,reception_radius_miles)};
}

// Apply the area goals in order across all eligible calendars. A weak
// relay may only support a local return. No destination can cause a retry.
constexpr std::array coverage_goals{.5,.25,.125,.0625,0.};
struct ForecastWindow : SatelliteOpportunity {
    double fraction;
};
// LEO planning always prices the actual uplink against a common reference.
// Keep the attended GEO path and the receiver's simulated path physical.
std::optional<Legs> planning_legs(const Orbit& orbit,const Mode& mode,Site station,
        Site peer,double t,Adjustment a,unsigned miles,double fraction) {
    if(mode.geostationary())return legs(orbit,station,peer,t,a,miles);
    const auto up=adjusted_position(orbit,t,station,a);
    if(!up)return {};
    if(fraction==0)return Legs{*up,*up};
    const auto down=broadcast_downlink(up->altitude_km,fraction);
    if(!down)return {};
    return Legs{*up,*down};
}
}

So50Conditions So50Conditions::rotating(double utc,bool stressed,std::uint64_t seed) {
    // Contrasting engineering assumptions. Anchor phase in UTC so
    // restarting a train never resets the spacecraft's orientation.
    const double period=stressed?120.:24.;
    return {seed,period,satellite::so50_transmitter_watts*(stressed?.5:1.),
            600.,std::remainder(utc,period)/period,stressed?20.:5.};
}

So131Conditions So131Conditions::rotating(double utc,bool stressed,std::uint64_t seed) {
    // Engineering cases, not telemetry. Stress slow persistent nulls,
    // a weaker PA and lossier, parallel elements as a separate corner.
    const double period=stressed?120.:24.;
    return {seed,period,stressed?.025:.1,stressed?0.:90.,stressed?5.:3.,
            std::remainder(utc,period)/period,stressed?20.:5.};
}

namespace {
FmPathSamples vertical_path(const Orbit& orbit,const Mode& mode,Site station,Site peer,
        SatelliteSettings settings,double start,double duration,double reference_cn0,
        const VerticalAttitude& body,double turn_seconds,double initial_turns,double vertical_tecu,
        double power_ratio,double timer_remaining,double capture_db_hz) {
    // The signed vector fields below already project each ground vertical.
    // Keep the installation allowance once, without a second zenith null.
    const bool tx_vertical=uses_vertical_antenna(settings.gain_db);
    const bool rx_vertical=uses_vertical_antenna(settings.peer_gain_db.value_or(settings.gain_db));
    if(settings.automatic_rx_antenna)
        settings.peer_gain_db=settings.peer_gain_db.value_or(settings.gain_db)-installation_allowance_db;
    else if(!settings.peer_gain_db)settings.peer_gain_db=settings.gain_db;
    if(settings.automatic_tx_antenna)settings.gain_db-=installation_allowance_db;
    settings.automatic_tx_antenna=settings.automatic_rx_antenna=false;
    if(!(std::isfinite(start)&&duration>0.&&duration<=7200.&&std::isfinite(reference_cn0)&&
         std::isfinite(turn_seconds)&&(turn_seconds==0.||turn_seconds>=1.)&&
         std::abs(initial_turns)<=1.&&vertical_tecu>=0.&&vertical_tecu<=200.))
        throw std::invalid_argument("Invalid vertical antenna channel");
    // Sample the *total* RF budget. The waveform and its USB projection
    // are rendered later, so there is no per-sample calendar search.
    settings.minimum_word_seconds=0.;
    settings.health={};
    // No RF can survive the access timeout. End with a held mute
    // instead of coarsening brief fades on an unusually long train.
    const double span=mode.norad==27607?std::min(duration,600.):duration;
    const int steps=std::min(int(matrix::fm_sample_limit)-1,int(std::ceil(span/.125)));
    FmPathSamples result{span/steps};
    result.samples.reserve(steps+1);
    for(int i=0;i<=steps;++i) {
        const double dt=i==steps?span:i*result.interval,t=start+dt;
        auto& sample=result.samples.emplace_back(matrix::FmSample{-100.,0.});
        const auto actual=legs(orbit,station,peer,t,simulated_orbit_error(orbit,t,settings.orbit_scenario));
        if(!actual||actual->up.elevation_deg<=0||actual->down.elevation_deg<=0)continue;
        const auto budget=satellite_budget(mode,actual->up,actual->down,settings);
        if(!budget.fm_repeater)continue;
        const auto fields=body.fields(station,actual->up,peer,actual->down,initial_turns+
            (turn_seconds>0.?dt/turn_seconds:0.),vertical_tecu,tx_vertical,rx_vertical);
        // Replace each lumped polarization allowance once. A weak uplink
        // degrades the discriminator or closes squelch. It cannot change
        // the repeater's transmitted watts once captured.
        const double gain=polarization_allowance_db+20.*std::log10(std::max(1.e-12,std::abs(fields.uplink)));
        sample.uplink_cn0_db_hz=std::clamp(budget.uplink_cn0_db_hz+gain,-100.,160.);
        if((mode.norad==27607&&budget.spacecraft_input_dbm+gain<so50_sensitivity_dbm)||
           sample.uplink_cn0_db_hz<capture_db_hz||dt>=timer_remaining||
           !matrix_spacecraft_state(orbit,mode,t,settings.scenario).relay)continue;
        const double level=budget.downlink_cn0_db_hz+polarization_allowance_db-reference_cn0;
        // The direct limiter removes the uplink magnitude, but its phase
        // still reverses across a pattern null. A discriminator/audio
        // repeater such as SO-50 does not pass that RF sign through.
        const double polarity=mode.matrix_fm_audio()?1.:std::copysign(1.,fields.uplink);
        sample.downlink_amplitude=polarity*fields.downlink*std::sqrt(power_ratio)*
            std::pow(10.,level/20.);
    }
    return result;
}

} // namespace

FmPathSamples so50_path(const satellite::Orbit& orbit,const satellite::Mode& mode,
        satellite::Site station,satellite::Site peer,SatelliteSettings settings,
        double start,double duration,double reference_cn0,So50Conditions c) {
    using namespace satellite;
    if(orbit.norad()!=27607||mode.norad!=27607||!mode.matrix_fm_audio()||
       !(c.output_watts>=0.&&c.output_watts<=so50_transmitter_watts&&
         c.timer_remaining>=0.&&c.timer_remaining<=600.))
        throw std::invalid_argument("Invalid SO-50 channel");
    return vertical_path(orbit,mode,station,peer,settings,start,duration,reference_cn0,
        So50Attitude(c.seed),c.turn_seconds,c.initial_turns,c.vertical_tecu,
        c.output_watts/so50_transmitter_watts,c.timer_remaining,-100.);
}

FmPathSamples so131_path(const satellite::Orbit& orbit,const satellite::Mode& mode,
        satellite::Site station,satellite::Site peer,SatelliteSettings settings,
        double start,double duration,double reference_cn0,So131Conditions c) {
    using namespace satellite;
    if(orbit.norad()!=101101||mode.norad!=101101||!mode.matrix_fm()||mode.matrix_fm_audio()||
       !(c.output_watts>=0.&&c.output_watts<=1.&&c.separation_deg>=0.&&c.separation_deg<=180.&&
         c.loss_db>=0.&&c.loss_db<=40.&&c.capture_db_hz>=matrix::fm::capture_cn0_db_hz&&c.capture_db_hz<=100.))
        throw std::invalid_argument("Invalid SO-131 channel");
    const VerticalAttitude body(c.seed,mode.uplink_hz,mode.downlink_hz,c.separation_deg,c.loss_db);
    return vertical_path(orbit,mode,station,peer,settings,start,duration,reference_cn0,
        body,c.turn_seconds,c.initial_turns,c.vertical_tecu,c.output_watts/so131_reference_watts,
        std::numeric_limits<double>::infinity(),c.capture_db_hz);
}

namespace {
// The physical receiver keeps its own location, Doppler, level and delay
// even when the broadcast reference is substantially stronger or weaker.
void physical_path(SatelliteTransfer& transfer,const Orbit& orbit,SatelliteOpportunity op,
                   Site station,Site peer,SatelliteSettings settings) {
    settings.minimum_word_seconds=transfer.link.inputs.interruption.minimum_word_seconds;
    const auto& mode=catalog()[op.index];
    if(mode.matrix_fm()) {
        // FM limiters set the downlink output after capture; there is no
        // linear shared-power courtesy behavior to apply to this waveform.
        settings.courtesy=matrix::AveragePower::full;
        settings.automatic_courtesy=false;
    } else settings.courtesy=transfer.link.courtesy;
    // Control follows the station's prediction, never the simulated orbit
    // error, displaced physical site or observed relay response. Evaluate
    // the physical path with that instant's command at the actual geometry.
    const auto physical_budget=[&](double utc,const Legs& path) {
        const auto predicted=adjusted_position(orbit,utc,station,op.correction);
        if(!predicted)return RelayBudget{};
        auto fixed=settings;
        fixed.watts=satellite_drive_watts(mode,*predicted,settings,op.offset);
        if(!(fixed.watts>0))return RelayBudget{};
        fixed.automatic_power=false;
        return satellite_budget(mode,path.up,path.down,fixed,op.offset);
    };
    const auto physical=simulated_station(station,op.radius_miles);
    const auto duration=transfer.end_utc-transfer.start_utc;
    const bool fades=(mode.matrix_fm()||mode.norad==44909)&&
        settings.scenario!=SpacecraftScenario::reference;
    const bool crossing=transfer.affected&&!power_sensitive(mode);
    const auto spectrum=matrix_courtesy_spectrum(mode,op.offset,settings,transfer.link.plan.profile);
    const bool whips=(mode.norad==27607||mode.norad==101101)&&fades;
    if(whips) {
        const bool stress=settings.scenario==SpacecraftScenario::stressed;
        const auto reference=transfer.link.cn0_db_hz+transfer.link.relay.fm_loss_db;
        transfer.fm_path=mode.norad==27607?
            so50_path(orbit,mode,physical,peer,settings,transfer.start_utc,duration,reference,
                      So50Conditions::rotating(transfer.start_utc,stress)):
            so131_path(orbit,mode,physical,peer,settings,transfer.start_utc,duration,reference,
                       So131Conditions::rotating(transfer.start_utc,stress));
    }
    const int n=whips?0:static_cast<int>(std::clamp(std::ceil(duration/((fades||crossing)?.5:5.)),1.,64.));
    // Apply relative signal levels as amplitude changes in the
    // existing native channel. A missing line of sight is a hard dropout.
    for(int i=0;i<n;++i) {
        const auto a=duration*i/n,b=duration*(i+1)/n;
        // The planner reserves margin for the lowest drive anywhere in
        // the train. Restore full drive in each clear physical interval.
        if(crossing&&op.courtesy_orbits) {
            const bool exposed=courtesy_overlap(op.index,op.offset+matrix_tx_trim_hz(mode,settings),*op.courtesy_orbits,station,
                    op.radius_miles,transfer.start_utc+a,transfer.start_utc+b,op.correction,op.courtesy_adjustments,
                    spectrum).has_value();
            if(!exposed) {
                auto& clear=transfer.full_drive_intervals;
                if(settings.courtesy!=matrix::AveragePower::full)clear.push_back({a,b-a});
                else clear.back().duration_seconds=b-clear.back().start_seconds;
            }
            settings.courtesy=exposed?matrix::AveragePower::voice:matrix::AveragePower::full;
        }
        // The waveform already carries the drive change. Leave only the
        // residual path response, including any transponder compression.
        const double drive_db=10*std::log10(matrix::average_fraction(settings.courtesy)/
                                             matrix::average_fraction(transfer.link.courtesy));
        // Keep the native 64-interval bound. Preserve brief pattern nulls
        // conservatively in a long interval, rather than sampling over them.
        const int probes=fades?std::clamp(int(std::ceil((b-a)/.5)),1,64):1;
        std::optional<double> db;
        for(int j=0;j<probes;++j) {
            const auto t=transfer.start_utc+a+(b-a)*(j+.5)/probes;
            const auto actual=legs(orbit,physical,peer,t,simulated_orbit_error(orbit,t,settings.orbit_scenario));
            // The periodic RF gate is rendered at IQ resolution. Sampling
            // its off phase here would erase an entire geometry interval.
            settings.health=matrix_spacecraft_state(orbit,mode,t,settings.scenario,
                mode.matrix_fm()?RelayView::instantaneous:RelayView::powered);
            if(!actual||!settings.health.relay) {db.reset();break;}
            const double level=physical_budget(t,*actual).cn0_db_hz;
            if(!std::isfinite(level)) {db.reset();break;}
            db=std::min(db.value_or(100.),std::clamp(level-transfer.link.cn0_db_hz-drive_db,-100.,100.));
        }
        transfer.gains.push_back({{a,b-a},db});
    }
    const auto residual=[&](double utc,const std::optional<Legs>& actual) {
        const auto predicted=legs(orbit,station,peer,utc,op.correction);
        if(!actual||!predicted)return 0.;
        const double tx_trim=matrix_tx_trim_hz(mode,settings);
        const double sign=mode.inverting?-1.:1.;
        const double up=(mode.uplink_hz+op.offset+tx_trim)*(actual->up.range_rate_km_s-predicted->up.range_rate_km_s);
        // The simulated transmitter and receiver must not agree merely
        // because the operator moved the RX dial. Use the rounded field
        // case for Reference, and the inferred return in the variable
        // scenarios. Neither is an orbital adjustment or a universal LO.
        const double field=mode.norad!=44909?0.:settings.scenario==SpacecraftScenario::reference?
            rs44_reference_rx_trim_hz:-2642.;
        const double down=(mode.downlink_hz+(mode.matrix_fm_audio()?0.:sign*(op.offset+tx_trim))+field)*
            (actual->down.range_rate_km_s-predicted->down.range_rate_km_s);
        const double trim_error=(field+(mode.matrix_fm_audio()?0.:sign*tx_trim)-matrix_rx_trim_hz(mode,settings))*
            (1-predicted->down.range_rate_km_s/299792.458);
        if(mode.matrix_fm_audio())return trim_error-down/299792.458;
        return trim_error-(down+(mode.inverting?-up:up))/299792.458;
    };
    const auto t=(transfer.start_utc+transfer.end_utc)*.5;
    const auto actual=legs(orbit,physical,peer,t,simulated_orbit_error(orbit,t,settings.orbit_scenario));
    if(mode.norad==43700&&actual) {
        const double seconds=(actual->up.range_km+actual->down.range_km)/299792.458;
        if(std::isfinite(seconds)&&seconds>0)transfer.propagation_seconds=seconds;
    }
    transfer.residual_hz=residual(t,actual);
    if(mode.matrix_fm()&&actual) {
        const auto predicted=legs(orbit,station,peer,t,op.correction);
        if(predicted)
            transfer.uplink_error_hz=(mode.uplink_hz+op.offset+matrix_tx_trim_hz(mode,settings))*
                (actual->up.range_rate_km_s-predicted->up.range_rate_km_s)/299792.458;
    }
    // The midpoint supplies the common offset. A displaced station, a
    // fitted prediction or ordinary element aging can also change the
    // residual during DATA. Integrate the deviation only once.
    const bool variable=op.radius_miles||op.correction!=Adjustment{}||
        (orbit.period_seconds()<=7200&&settings.orbit_scenario!=OrbitScenario::exact)||
        matrix_rx_trim_hz(mode,settings)!=(mode.norad==44909?rs44_reference_rx_trim_hz:0.)||
        matrix_tx_trim_hz(mode,settings)!=0.;
    if(variable||settings.scenario!=SpacecraftScenario::reference) {
        const int count=static_cast<int>(std::clamp(std::ceil(duration/.25),1.,1024.));
        for(int i=0;i<=count;++i) {
            const double dt=duration*i/count;
            const double utc=transfer.start_utc+dt;
            settings.health=matrix_spacecraft_state(orbit,mode,utc,settings.scenario,
                mode.matrix_fm()?RelayView::instantaneous:RelayView::powered);
            double hz=settings.health.frequency_hz;
            if(variable||settings.health.load_response_hz!=0) {
                const auto path=legs(orbit,physical,peer,utc,simulated_orbit_error(orbit,utc,settings.orbit_scenario));
                if(path&&settings.health.load_response_hz!=0)
                    hz+=physical_budget(utc,*path).pulling_hz;
                if(variable)hz+=residual(utc,path)-transfer.residual_hz;
            }
            transfer.frequencies.push_back({dt,hz});
        }
    }
}

std::optional<SatelliteTransfer> forecast_window(const Orbit& orbit,ForecastWindow op,
    Site station,Site peer,SatelliteSettings settings,double utc,std::size_t words,
    unsigned quiet,std::optional<unsigned> repeats,double credit,SatelliteSchedule schedule,
    bool immediate=false,bool preceding_grid=false,std::optional<matrix::UtcTime> fixed_opening={}) {
    if(!words||words>matrix::private_train_limit||op.index>=catalog().size()||!std::isfinite(utc)||
       !std::isfinite(op.window.start_utc)||!std::isfinite(op.window.end_utc)||
       !std::isfinite(op.window.peak_utc)||
       !matrix::valid_quiet_slots(quiet)||(repeats&&*repeats>matrix::max_acquisition_repeats))return {};
    const double slack=schedule==SatelliteSchedule::conditional?op.launch_slack_seconds:0.;
    if(!std::isfinite(slack)||slack<0)return {};
    const auto& mode=catalog()[op.index];
    if(mode.matrix_receive_only()||orbit.norad()!=mode.norad||!satellite_in_bands(mode,settings.bands))return {};
    // A simulated carrier outside this relay cannot produce a contact.
    // Live transmission decisions remain entirely with the operator.
    if(!satellite_channel_in_passband(mode,op.offset,settings))return {};
    const auto& pass=op.window;
    const double first=std::max(utc,pass.start_utc+.25),last=pass.end_utc-.25;
    if(last<=first)return {};
    const double peak=std::clamp(pass.peak_utc,first,last);
    // Aim around culmination. Re-evaluate every DATA word of the train
    // after each rate change, including any shorter retry.
    // The short fixed search deliberately makes no global optimum claim.
    const auto reference=fixed_opening?seconds(*fixed_opening):immediate?first:peak;
    auto p=planning_legs(orbit,mode,station,peer,reference,op.correction,op.reception_radius_miles,op.fraction);
    if(!p)return {};
    if(op.courtesy_orbits&&!mode.matrix_fm()&&!settings.avoid_fragile)settings.automatic_courtesy=true;
    const auto condition=[&](double at) {
        auto budget=settings;
        if(schedule!=SatelliteSchedule::simulated)budget.relay_model={};
        budget.health=schedule==SatelliteSchedule::simulated?planning_health(orbit,mode,at,settings):SpacecraftState{};
        return budget;
    };
    auto budget=condition(reference);
    double evaluated=reference,previous_fit=reference;
    bool retried=false;
    std::optional<CourtesyOverlap> affected;
    for(int iteration=0;iteration<12;++iteration) {
        auto link=satellite_link(mode,p->up,p->down,budget,op.offset);
        if(credit&&std::isfinite(link.cn0_db_hz))link=detail::sensitivity_quote(std::move(link),credit);
        const bool point_fit=link.plan.fits;
        if(!mode.geostationary())detail::prepare_calendar(link);
        link.plan.search.quiet_slots=quiet;
        if(!link.plan.fits) {
            // A stronger instantaneous link can select a longer UTC train.
            // Its weak edge may rule out every profile there, yet a shorter
            // train can still fit around the peak. Try one intermediate
            // geometry, then recheck the entire new interval as usual.
            if(retried||evaluated==previous_fit)return {};
            retried=true;
            evaluated=(evaluated+previous_fit)*.5;
            p=planning_legs(orbit,mode,station,peer,evaluated,op.correction,op.reception_radius_miles,op.fraction);
            if(!p)return {};
            budget=condition(evaluated);
            continue;
        }
        previous_fit=evaluated;
        const auto& profile=link.plan.profile;
        const unsigned lead=profile.wide_eme_capture&&profile.eme_rolling_waveform()?
            repeats.value_or(link.plan.recommended_lead_in_repeats):0u;
        // The explicit Shared C/N₀ field is a separately promised physical
        // floor. Only ordinary contiguous FSK calendars use this estimator.
        const bool integrate=uses_word_energy(mode,link,lead);
        if(!point_fit&&!integrate)return {};
        double duration=satellite_airtime(profile,words,lead,quiet);
        double desired=immediate||pass.continuous?first:peak-(duration+slack)*.5;
        if(settings.minimum_word_seconds>0.) {
            // A partial local pass can be asymmetric. Keep a grid opening
            // before the trailing edge even for a late peak.
            const double cadence=std::chrono::duration<double>(profile.utc_opening_period()).count();
            desired=std::min(desired,last-duration-slack-cadence);
        }
        auto start=fixed_opening?*fixed_opening:opening(std::max(first,desired),profile);
        if(preceding_grid) {
            start-=profile.utc_opening_period();
            if(seconds(start)<first)return {};
        }
        const double begin=seconds(start);
        if(fixed_opening&&begin<first)return {};
        duration=satellite_airtime(profile,words,lead,quiet,matrix::utc_transmit_word_address(profile,start,0));
        // A fresh timer carrier precedes every controlled SO-50 train.
        // No length field or peer observation can extend its ten minutes.
        if(schedule==SatelliteSchedule::conditional&&mode.norad==27607&&
           duration+slack>so50_timer_seconds)return {};
        // A recoverable cyclic gate is distinct from a bus trip, mode
        // change or command outage. The latter still invalidate a train.
        if(begin+duration+slack>last||(schedule==SatelliteSchedule::simulated&&
            !(mode.matrix_fm()?matrix_spacecraft_covers(orbit,mode,begin,duration+slack,
                    settings.scenario,RelayView::powered):
                spacecraft_covers(orbit,mode,begin,duration,settings.scenario,RelayView::powered))))return {};
        if((schedule==SatelliteSchedule::conditional||mode.norad==39444)&&
           !live_illumination_covers(orbit,mode,begin,begin+duration+slack,op.correction))return {};
        // Check the entire candidate, including a possible late launch.
        // A new profile can change both the interval and occupied spectrum.
        const auto offset=op.offset+matrix_tx_trim_hz(mode,settings);
        if(settings.avoid_fragile) {
            static const std::map<int,Orbit> missing;
            if(fragile_overlap(op.index,offset,op.courtesy_orbits?*op.courtesy_orbits:missing,
                station,op.radius_miles,begin,begin+duration+slack,op.correction,op.courtesy_adjustments,
                matrix_courtesy_spectrum(mode,op.offset,settings,profile)))return {};
        } else if(op.courtesy_orbits&&!mode.matrix_fm()&&!affected) {
            affected=courtesy_overlap(op.index,offset,*op.courtesy_orbits,station,op.radius_miles,
                begin,begin+duration+slack,op.correction,op.courtesy_adjustments,
                matrix_courtesy_spectrum(mode,op.offset,settings,profile));
            if(affected) {
                settings.courtesy=budget.courtesy=matrix::AveragePower::voice;
                continue;
            }
        }
        double opening_watts=0.;
        double lowest=link.cn0_db_hz;
        double min_cn0=std::numeric_limits<double>::infinity(),min_carrier=min_cn0,min_demand=min_cn0;
        double downlink_headroom=min_cn0,required_carrier=-min_cn0;
        // A shared reference is an additional hard condition. Charge the
        // ramp before inverting the two-leg C/N0 budget.
        const double edge_retained=mode.norad==7530 ? ao7_edge_ramp_energy_fraction(duration) : 1.;
        if(!(edge_retained>0.))return {};
        const double edge_loss_db=-10.*std::log10(edge_retained);
        const double required=edge_loss_db+link.shared_cn0_db_hz.value_or(
            link.plan.cn0_db_hz-link.plan.margin_db+settings.margin_db);
        const int steps=area_steps(duration+slack);
        detail::PassEnergy energy;
        for(int i=0;i<=steps;++i) {
            const auto when=begin+(duration+slack)*i/steps;
            const auto sample=planning_legs(orbit,mode,station,peer,when,op.correction,op.reception_radius_miles,op.fraction);
            if(!sample||std::min(sample->up.elevation_deg,sample->down.elevation_deg)<5.)return {};
            const auto current=condition(when);
            if(i==0)opening_watts=satellite_drive_watts(mode,sample->up,current,op.offset);
            const auto legs_budget=satellite_budget(mode,sample->up,sample->down,current,op.offset);
            const auto power=legs_budget.with_rx_improvement(credit);
            if(!std::isfinite(power))return {};
            if(integrate) {
                energy.add(power);
                if(power<min_cn0)link.relay=legs_budget;
            }
            min_cn0=std::min(min_cn0,power);
            const double room=legs_budget.downlink_headroom_db(required)+credit;
            downlink_headroom=std::min(downlink_headroom,room);
            required_carrier=std::max(required_carrier,legs_budget.carrier_eirp_dbw-room);
            min_carrier=std::min(min_carrier,legs_budget.carrier_eirp_dbw);
            min_demand=std::min(min_demand,legs_budget.demand_eirp_dbw);
            if(power<lowest) {p=sample;lowest=power;budget=current;evaluated=when;}
        }
        double available=min_cn0;
        const auto instant_margin=min_cn0-(link.plan.cn0_db_hz-link.plan.margin_db)-edge_loss_db;
        if(integrate) {
            available=energy.level(link.plan,words,slack);
            if(!(std::isfinite(available)&&available+1.e-8>=required)) {
                // A dynamically selected waveform may have a slower fit.
                // A fixed public calendar cannot change in this loop.
                if(!settings.minimum_word_seconds&&lowest+1.e-8<link.cn0_db_hz)continue;
                return {};
            }
            // The no-gap comparison in Pass and radio needs the same
            // launches, with all placements credited on the same path.
            if(link.plan.uninterrupted_margin_db) {
                auto clear=link.plan;
                clear.modeled_outage_fraction=0.;
                *link.plan.uninterrupted_margin_db+=energy.level(clear,words,slack)-link.plan.cn0_db_hz;
            }
            const auto correction=available-link.plan.cn0_db_hz;
            link.plan.cn0_db_hz=link.cn0_db_hz=available;
            link.plan.received_dbm+=correction;
            link.plan.block_en0_db+=correction;
            link.plan.margin_db+=correction;
            link.path_loss_db=link.inputs.transmit_dbm-link.inputs.noise_dbm_hz-available;
        } else if(lowest+1e-8<link.cn0_db_hz)continue;
        // Express the same link at opening PEP for display and playback.
        if(!(opening_watts>0))return {};
        const double change=10.*std::log10(opening_watts/link.effective_watts);
        if(integrate)link.plan.tx_joules_per_bit*=opening_watts/link.effective_watts;
        link.effective_watts=opening_watts;
        link.inputs.transmit_dbm+=change;
        link.path_loss_db+=change;
        link.inputs.path_loss_db=link.path_loss_db;
        SatelliteTransfer result{op.index,std::move(link),start,begin,begin+duration,lead,quiet,{}};
        result.power={settings.watts,settings.auto_scale};
        result.usb_power=settings.automatic_power;
        result.broadcast=!mode.geostationary();
        result.coverage_fraction=op.fraction;
        result.payload_words=words;
        result.schedule=schedule;
        result.min_margin_db=result.link.plan.margin_db+available-result.link.plan.cn0_db_hz;
        if(integrate)result.weakest_sample_margin_db=instant_margin;
        result.downlink_headroom_db=downlink_headroom;
        if(edge_loss_db>0.) {
            result.link.plan.block_en0_db-=edge_loss_db;
            result.link.plan.margin_db-=edge_loss_db;
            if(result.link.plan.uninterrupted_margin_db)
                *result.link.plan.uninterrupted_margin_db-=edge_loss_db;
            result.link.plan.margin_shortfall_db=std::max(0.,result.link.inputs.reserve_db-
                                                               result.link.plan.margin_db);
            result.link.plan.fits=result.link.plan.margin_db+1e-8>=result.link.inputs.reserve_db;
            if(!result.link.plan.fits)return {};
            result.min_margin_db-=edge_loss_db;
        }
        result.edge_ramp_loss_db=edge_loss_db;
        result.required_carrier_eirp_watts=std::pow(10.,required_carrier/10.);
        result.drive_headroom_db=available-required;
        result.min_carrier_eirp_watts=std::pow(10.,min_carrier/10.);
        if(!mode.geostationary()&&!mode.matrix_fm())
            result.min_demand_fraction=std::pow(10.,min_demand/10.)/transponder(mode).shared_eirp_watts();
        result.affected=affected;
        result.latest_end_utc=begin+duration+slack;
        return result;
    }
    return {};
}

// A fixed relay calendar can fit on only one or two UTC openings. Local
// culmination and the best complete reservation need not agree. Enumerate
// the public openings for SO-50 and SO-131 after the usual fast search.
std::optional<SatelliteTransfer> fixed_relay_openings(const Orbit& orbit,ForecastWindow op,
    Site station,Site peer,SatelliteSettings settings,double utc,std::size_t words,
    unsigned quiet,std::optional<unsigned> repeats,double credit,SatelliteSchedule schedule,
    const matrix::LinkPlan& plan) {
    const auto& mode=catalog()[op.index];
    const auto& profile=plan.profile;
    const double first=std::max(utc,op.window.start_utc+.25),last=op.window.end_utc-.25;
    const double slack=schedule==SatelliteSchedule::conditional?op.launch_slack_seconds:0.;
    const bool compatible=(mode.norad==27607&&profile.fm_compact&&!profile.so131_narrow)||
        (mode.norad==101101&&profile.so131_narrow&&!profile.fm_compact);
    if(!plan.fits||!compatible||profile.packed()||!matrix::valid_quiet_slots(quiet)||
       !(first>=0.&&last>first&&last-first<7200.&&last<1.e10&&slack>=0.)||
       !std::isfinite(utc)||!std::isfinite(op.window.peak_utc)||orbit.norad()!=mode.norad||
       !satellite_in_bands(mode,settings.bands)||!satellite_channel_in_passband(mode,op.offset,settings))
        return {};
    const double span=satellite_airtime(profile,words,0,quiet)+slack;
    if(span>last-first||(mode.norad==27607&&schedule==SatelliteSchedule::conditional&&
                       span>so50_timer_seconds))return {};
    auto start=opening(first,profile);
    const auto step=profile.utc_opening_period();
    // An exactly aligned time converted from double may round upward by
    // a fraction of a microsecond when converted back to nanoseconds.
    if(seconds(start-step)>=first)start-=step;
    settings.health={};

    const auto level=[&](double t) {
        const auto p=planning_legs(orbit,mode,station,peer,t,op.correction,op.reception_radius_miles,op.fraction);
        if(!p||std::min(p->up.elevation_deg,p->down.elevation_deg)<5.)
            return -std::numeric_limits<double>::infinity();
        return satellite_budget(mode,p->up,p->down,settings,op.offset).with_rx_improvement(credit);
    };
    struct Choice {matrix::UtcTime at;double level;};
    std::vector<Choice> choices;
    // Endpoints rank candidates, but a low endpoint cannot rule out a
    // usable interleaved word. An explicit shared floor still applies.
    for(auto at=start;seconds(at)+span<=last;at+=step) {
        const double begin=seconds(at);
        const double left=level(begin);
        if(!std::isfinite(left))continue;
        const double worst=std::min(left,level(begin+span));
        if(std::isfinite(worst)&&(!settings.shared_cn0_db_hz||worst+1.e-8>=*settings.shared_cn0_db_hz))
            choices.push_back({at,worst});
    }
    std::ranges::sort(choices,[](const auto& a,const auto& b) {
        return a.level==b.level?a.at<b.at:a.level>b.level;
    });
    for(const auto& candidate:choices) {
        if(auto fit=forecast_window(orbit,op,station,peer,settings,utc,words,quiet,repeats,credit,
                                    schedule,false,false,candidate.at))return fit;
    }
    return {};
}

std::optional<SatelliteTransfer> forecast_transfer(const Orbit& orbit,ForecastWindow op,
    Site station,Site peer,SatelliteSettings settings,double utc,std::size_t words,
    unsigned quiet,std::optional<unsigned> repeats,double credit,SatelliteSchedule schedule,
    const matrix::LinkPlan* calendar=nullptr) {
    if(op.index>=catalog().size())return {};
    const auto& mode=catalog()[op.index];
    const auto try_window=[&](ForecastWindow window,bool immediate=false) {
        auto candidate=forecast_window(orbit,window,station,peer,settings,utc,words,quiet,repeats,credit,schedule,immediate);
        // Rounding up can move the weaker edge below reserve. Give the
        // adjacent earlier UTC opening its own complete two-leg forecast.
        if(!candidate&&!immediate&&settings.minimum_word_seconds>0.&&!window.window.continuous)
            candidate=forecast_window(orbit,window,station,peer,settings,utc,words,quiet,repeats,credit,schedule,false,true);
        return candidate;
    };
    // GEO has a single attended opportunity, with no later peak or pass fallback.
    if(mode.geostationary()) {
        if(utc<op.window.start_utc||utc>=op.window.end_utc)return {};
        return try_window(op,true);
    }
    if(op.prefer_current&&utc>=op.window.start_utc&&utc<op.window.end_utc) {
        if(auto current=try_window(op,true))
            return current;
    }
    auto result=try_window(op);
    // A vertical can lose more in its zenith null than the shorter slant
    // range buys. Look for a stronger local opening on each side before
    // reducing coverage. These proposals see only the broadcast geometry,
    // never Other. The ordinary planner must still admit the entire train.
    if(!result&&!mode.matrix_fm()&&op.window.peak_elevation_deg>30.&&
       (settings.automatic_tx_antenna||(!op.fraction&&settings.automatic_rx_antenna))) {
        const double first=std::max(op.window.start_utc+.25,utc),last=op.window.end_utc-.25;
        if(!(last>first&&last-first<7200.&&std::isfinite(op.window.peak_utc)))return {};
        const double peak=std::clamp(op.window.peak_utc,first,last);
        auto reference=settings;
        reference.health={};
        if(schedule==SatelliteSchedule::conditional)reference.relay_model={};
        for(const auto [from,to]:{std::pair{first,peak},std::pair{peak,last}}) {
            if(to<=from)continue;
            auto proposal=op;
            double strongest=-std::numeric_limits<double>::infinity();
            for(int n=1;n<12;++n) {
                const auto at=from+(to-from)*n/12.;
                const auto sample=planning_legs(orbit,mode,station,peer,at,op.correction,0,op.fraction);
                if(!sample||sample->up.elevation_deg<5.)continue;
                const auto level=satellite_budget(mode,sample->up,sample->down,reference,op.offset)
                                     .with_rx_improvement(credit);
                if(level>strongest){strongest=level;proposal.window.peak_utc=at;}
            }
            if(std::isfinite(strongest))if(auto fit=try_window(proposal))return fit;
        }
    }
    if(!result&&(mode.norad==27607||mode.norad==101101)&&
       (calendar||settings.minimum_word_seconds>0.||settings.shared_cn0_db_hz)) {
        const auto search=[&](const matrix::LinkPlan& plan) {
            return fixed_relay_openings(orbit,op,station,peer,settings,utc,words,quiet,repeats,credit,schedule,plan);
        };
        if(calendar)return search(*calendar);
        auto gap=matrix_interruption(mode,settings.gap_seconds);
        gap.minimum_word_seconds=settings.minimum_word_seconds;
        const auto channel=matrix::SatelliteChannel::scheduled(mode.norad);
        const double carrier=mode.uplink_hz+op.offset;
        // Match satellite_link() even for an explicitly selected calendar.
        // A different depth can change the UTC grid for the retry.
        const unsigned depth=settings.fill_pass?satellite_page_depth:1;
        return search(settings.shared_cn0_db_hz?
            shared_satellite_plan(channel,carrier,*settings.shared_cn0_db_hz,settings.margin_db,gap,
                                  depth,mode.matrix_fm_audio()):
            pass_word_plan(channel,carrier,gap,depth,mode.matrix_fm_audio()));
    }
    if(!result&&((schedule==SatelliteSchedule::conditional&&mode.norad==7530)||mode.norad==39444)) {
        // A pass may enter or leave shadow. Search the eligible fragments
        // so a valid train need not straddle a thermal or solar boundary. No
        // assumption is made about which AO-7 mode its timer selected.
        const double first=std::max(op.window.start_utc,utc),last=op.window.end_utc;
        if(!(std::isfinite(first)&&std::isfinite(last)&&last>first&&last-first<7200))return {};
        const auto fit_fragment=[&](double a,double b)->std::optional<SatelliteTransfer> {
            if(a==first&&b==last)return {};
            auto sub=op;
            sub.window.start_utc=a;
            sub.window.end_utc=b;
            sub.window.peak_utc=(a+b)*.5;
            return try_window(sub);
        };
        bool lit=live_illumination(orbit,mode,first,op.correction);
        double start=first,previous=first;
        while(previous<last) {
            const double next=std::min(last,previous+spacecraft_step_seconds);
            const bool next_lit=live_illumination(orbit,mode,next,op.correction);
            if(lit!=next_lit) {
                // Keep the illuminated side of the boundary. The full
                // forecast checks the resulting train and launch slack.
                double lo=previous,hi=next;
                for(int j=0;j<16;++j) {
                    const double mid=(lo+hi)*.5;
                    if(live_illumination(orbit,mode,mid,op.correction)==lit)lo=mid;
                    else hi=mid;
                }
                if(lit) {
                    if(auto fit=fit_fragment(start,lo))return fit;
                } else start=hi;
                lit=next_lit;
            }
            previous=next;
        }
        if(lit)if(auto fit=fit_fragment(start,last))return fit;
    }
    if(result||schedule!=SatelliteSchedule::simulated)return result;
    const double first=std::max(op.window.start_utc,utc),last=op.window.end_utc;
    // When the best geometry crossed an outage, try the separate powered
    // portions of this LEO pass. A complete train stays inside one portion.
    if(!(last>first&&last-first<7200)||
       !std::isfinite(first)||std::abs(first)>1.e10)return {};
    std::optional<double> start;
    constexpr auto step=satellite::spacecraft_step_seconds;
    for(double t=first;;t=std::min(last,(std::floor(t/step)+1)*step)) {
        const bool active=t<last&&spacecraft_state(orbit,mode,t,settings.scenario,RelayView::powered).relay&&
            (mode.norad!=39444||ao73_thermal_eligible(orbit,t,op.correction));
        if(active&&!start)start=t;
        if(!active&&start) {
            if(*start==first&&t==last)return {}; // already tried
            auto sub=op;
            sub.window.start_utc=*start;
            sub.window.end_utc=t;
            // A peak at the end would put half the train across cutoff.
            // Use the midpoint to allow a full train in a short fragment.
            sub.window.peak_utc=(*start+t)*.5;
            if(auto fit=try_window(sub))return fit;
            start.reset();
        }
        if(t>=last)break;
    }
    return {};
}

}

double satellite_pass_watts(const Orbit& orbit,SatelliteOpportunity op,Site station,
                            SatelliteSettings settings,double utc) {
    if(op.index>=catalog().size()||!std::isfinite(utc)||
       !std::isfinite(op.window.start_utc)||!std::isfinite(op.window.end_utc)||
       op.window.end_utc<=op.window.start_utc||utc>=op.window.end_utc)return 0;
    const auto& mode=catalog()[op.index];
    if(mode.matrix_receive_only()||orbit.norad()!=mode.norad||!satellite_in_bands(mode,settings.bands)||
       (mode.geostationary()&&utc<op.window.start_utc))return 0;
    const auto p=adjusted_position(orbit,std::max(utc,op.window.start_utc),station,op.correction);
    return p?satellite_drive_watts(mode,*p,settings,op.offset):0.;
}
namespace {
bool sufficient_auto_data(const Mode& mode,const SatelliteSettings& settings,
                          const matrix::LinkPlan& plan,std::size_t words) {
    return mode.norad!=27607||settings.shared_cn0_db_hz||
           plan.word_seconds*words>=so50_auto_minimum_seconds;
}
std::optional<SatelliteTransfer> forecast_area(const Orbit& orbit,ForecastWindow op,
    Site station,Site peer,SatelliteSettings settings,double utc,std::size_t words,
    unsigned quiet,std::optional<unsigned> repeats,double credit,SatelliteSchedule schedule) {
    if(!words||words>matrix::private_train_limit||op.index>=catalog().size())return {};
    const auto& mode=catalog()[op.index];
    // A directed AO-7 train always illuminates the receiver we are
    // avoiding. No waveform or sensitivity search can clear that conflict.
    if(settings.avoid_fragile&&mode.norad==7530)return {};
    const auto target=pass_data_target(mode);
    std::optional<SatelliteTransfer> result;
    if(settings.fill_pass&&!settings.minimum_word_seconds&&target>0&&settings.gap_seconds!=0.) {
        if(quiet!=matrix::satellite_quiet_slots||mode.norad!=orbit.norad()||
           !satellite_channel_in_passband(mode,op.offset,settings))return {};
        // The schedule and payload choose only among public calendars.
        // Neither is receiver side information. Never fall through to a
        // locally optimized, unsearched waveform on a short pass.
        const double carrier=mode.uplink_hz+op.offset;
        const auto options=pass_word_options(mode,carrier,settings);
        const auto plans=pass_receive_plans(mode,carrier,settings);
        const auto available=op.window.end_utc-.25-std::max(utc,op.window.start_utc+.25)-
            (schedule==SatelliteSchedule::conditional?op.launch_slack_seconds:0.);
        std::vector<std::size_t> order;
        for(std::size_t i=0;i<plans.size();++i) {
            if(!sufficient_auto_data(mode,settings,plans[i],words))continue;
            const auto& profile=plans[i].profile;
            if(profile.mfsk_sparse_utc) {
                if(!profile.fm_compact&&!profile.so131_narrow&&words>profile.mfsk_interleave_depth())continue;
                if(schedule==SatelliteSchedule::conditional&&
                   op.launch_slack_seconds<std::chrono::duration<double>(profile.utc_opening_period()).count())continue;
            }
            if(plans[i].word_seconds*words<=available)order.push_back(i);
        }
        // Favor the closest useful exposure. On a shortened local
        // window, try the longest remaining fit first. Longer messages
        // can also need more than the target even at the fastest rate.
        std::ranges::sort(order,{},[&](std::size_t i) {
            const double duration=plans[i].word_seconds*words;
            return std::pair{std::abs(duration-target),-duration};
        });
        for(const auto i:order) {
            settings.minimum_word_seconds=options[i];
            result=forecast_transfer(orbit,op,station,peer,settings,utc,words,quiet,repeats,credit,schedule,&plans[i]);
            if(!result)continue;
            result->pass_target_seconds=target;
            break;
        }
    } else result=forecast_transfer(orbit,op,station,peer,settings,utc,words,quiet,repeats,credit,schedule);
    return result;
}

std::optional<SatelliteTransfer> forecast_configured(const Orbit& orbit,SatelliteOpportunity op,
    Site station,Site peer,SatelliteSettings settings,double utc,std::size_t words,
    unsigned quiet,std::optional<unsigned> repeats,double credit,SatelliteSchedule schedule) {
    if(op.index>=catalog().size())return {};
    if(catalog()[op.index].geostationary())
        return forecast_area(orbit,{op,0.},station,peer,settings,utc,words,quiet,repeats,credit,schedule);
    // Keep Other out of every attempt, including the final local reference.
    op.reception_radius_miles=0;
    for(double fraction:coverage_goals)
        if(auto offer=forecast_area(orbit,{op,fraction},station,station,settings,utc,words,quiet,
                                    repeats,credit,schedule))return offer;
    return {};
}

// Evaluate the exact frozen train, including launch slack and relay state.
// No planner, calendar selection or opening search is reachable from here.
std::optional<double> receiver_margin(const Orbit& orbit,const SatelliteTransfer& transfer,
    Site station,Site peer,Adjustment correction,unsigned miles,SatelliteSettings settings,double begin) {
    if(transfer.index>=catalog().size()||!transfer.broadcast||
       !(std::isfinite(begin)&&begin>=transfer.start_utc&&begin<=transfer.latest_end_utc&&
         std::isfinite(transfer.latest_end_utc)&&std::isfinite(settings.margin_db)))return {};
    const auto& mode=catalog()[transfer.index];
    if(orbit.norad()!=mode.norad||mode.geostationary()||!transfer.link.inputs.carrier_hz||
       !valid_reservation(mode,transfer))return {};
    const auto& plan=transfer.link.plan;
    const auto threshold=plan.cn0_db_hz-plan.margin_db; // Includes any keyed edge loss.
    const auto offset=*transfer.link.inputs.carrier_hz-mode.uplink_hz;
    settings.courtesy=transfer.link.courtesy;
    settings.minimum_word_seconds=transfer.link.inputs.interruption.minimum_word_seconds;
    if(transfer.schedule==SatelliteSchedule::conditional)settings.relay_model={};
    // Reuse the original sample grid. A late preflight can discard no
    // part of a DATA word and cannot acquire energy from setup time.
    const bool integrate=transfer.weakest_sample_margin_db.has_value();
    if(integrate)begin=transfer.start_utc;
    const double duration=transfer.latest_end_utc-begin;
    const int steps=area_steps(duration);
    detail::PassEnergy energy;
    double margin=std::numeric_limits<double>::infinity();
    for(int i=0;i<=steps;++i) {
        const auto t=begin+duration*i/steps;
        const auto sample=legs(orbit,station,peer,t,correction,miles);
        if(!sample||!(sample->up.elevation_deg>=5.&&sample->down.elevation_deg>=5.))return {};
        settings.health=transfer.schedule==SatelliteSchedule::simulated?
            planning_health(orbit,mode,t,settings):SpacecraftState{};
        const double level=satellite_budget(mode,sample->up,sample->down,settings,offset,
                                            sample->rx_upper_elevation_deg).cn0_db_hz;
        if(!std::isfinite(level)||
           (settings.shared_cn0_db_hz&&
            !(level+1.e-8>=*settings.shared_cn0_db_hz+transfer.edge_ramp_loss_db)))return {};
        if(integrate)energy.add(level);
        margin=std::min(margin,level-threshold);
    }
    if(integrate)margin=energy.level(plan,transfer.payload_words,transfer.latest_end_utc-transfer.end_utc)-threshold;
    if(!(margin+1.e-8>=settings.margin_db))return {};
    return margin;
}
}
bool check_broadcast_receiver(const Orbit& orbit,SatelliteOpportunity op,Site station,Site peer,
                              SatelliteSettings settings,SatelliteTransfer& transfer) {
    if(!op.check_receiver)return true;
    if(op.index!=transfer.index)return false;
    const auto margin=receiver_margin(orbit,transfer,station,peer,op.correction,
                                      op.reception_radius_miles,settings,transfer.start_utc);
    if(!margin)return false;
    transfer.receiver_margin_db=margin;
    return true;
}
std::optional<SatelliteTransfer> plan_transfer(const Orbit& orbit,SatelliteOpportunity op,
    Site station,Site peer,SatelliteSettings settings,double utc,std::size_t words,
    unsigned quiet,std::optional<unsigned> repeats,SatelliteSchedule schedule,bool* receiver_rejected) {
    if(receiver_rejected)*receiver_rejected=false;
    auto result=forecast_configured(orbit,op,station,peer,settings,utc,words,quiet,repeats,0,schedule);
    if(result&&result->broadcast&&!check_broadcast_receiver(orbit,op,station,peer,settings,*result)) {
        if(receiver_rejected)*receiver_rejected=true;
        return {};
    }
    if(result&&schedule==SatelliteSchedule::simulated)physical_path(*result,orbit,op,station,peer,settings);
    return result;
}
SatellitePassAssessment assess_transfer(const Orbit& orbit,SatelliteOpportunity op,
    Site station,Site peer,SatelliteSettings settings,double utc,std::size_t words,
    unsigned quiet,std::optional<unsigned> repeats,SatelliteSchedule schedule) {
    SatellitePassAssessment result;
    if(op.index>=catalog().size()||!std::isfinite(utc)||
       !std::isfinite(op.window.start_utc)||!std::isfinite(op.window.end_utc)||
       !std::isfinite(op.window.peak_utc)||catalog()[op.index].matrix_receive_only()||
       (settings.avoid_fragile&&catalog()[op.index].norad==7530)||
       orbit.norad()!=catalog()[op.index].norad) {
        result.failure=SatellitePassAssessment::unsupported_or_timing;
        return result;
    }
    const auto& mode=catalog()[op.index];
    if(mode.geostationary()&&(utc<op.window.start_utc||utc>=op.window.end_utc)) {
        result.failure=SatellitePassAssessment::no_path;
        return result;
    }
    if(!satellite_in_bands(mode,settings.bands)||!satellite_channel_in_passband(mode,op.offset,settings)) {
        result.failure=SatellitePassAssessment::off_band;
        return result;
    }
    const auto first=std::max(utc,op.window.start_utc+.25),last=op.window.end_utc-.25;
    if(last<=first) {
        result.failure=SatellitePassAssessment::no_path;
        return result;
    }
    bool rejected=false;
    result.transfer=plan_transfer(orbit,op,station,peer,settings,utc,words,quiet,repeats,schedule,&rejected);
    if(result.transfer)return result;
    if(rejected) {
        result.failure=SatellitePassAssessment::receiver_unreachable;
        return result;
    }
    const auto p=planning_legs(orbit,mode,station,peer,mode.geostationary()?first:
        std::clamp(op.window.peak_utc,first,last),op.correction,op.reception_radius_miles,0.);
    if(!p||std::min(p->up.elevation_deg,p->down.elevation_deg)<5) {
        result.failure=SatellitePassAssessment::no_path;
        return result;
    }
    result.failure=SatellitePassAssessment::unsupported_or_timing;
    // The same window, reserve, UTC calendar, oscillator search, relay
    // schedule and physical closing slots must fit after an improvement.
    // No hypothetical plan is exposed to a transmit path.
    double low=0,high=1;
    while(high<=64&&!forecast_configured(orbit,op,station,peer,settings,utc,words,quiet,repeats,high,schedule)) {
        low=high;
        high*=2;
    }
    if(high>64)return result;
    while(high-low>.25) {
        const double mid=(low+high)*.5;
        if(forecast_configured(orbit,op,station,peer,settings,utc,words,quiet,repeats,mid,schedule))high=mid;
        else low=mid;
    }
    result.sensitivity_deficit_db=high;
    return result;
}
bool live_path_fits(const Orbit& orbit,const SatelliteTransfer& transfer,Adjustment adjustment,
                    Site station,Site peer,unsigned miles,SatelliteSettings budget,double utc) {
    if(transfer.schedule!=SatelliteSchedule::conditional||transfer.index>=catalog().size()||
       !transfer.link.plan.fits||!std::isfinite(transfer.link.plan.cn0_db_hz)||
       !std::isfinite(utc)||!std::isfinite(transfer.start_utc)||!std::isfinite(transfer.latest_end_utc)||
       utc<transfer.start_utc||utc>transfer.latest_end_utc)return false;
    const auto& mode=catalog()[transfer.index];
    if(!valid_reservation(mode,transfer)||transfer.broadcast==mode.geostationary()||
       std::ranges::find(coverage_goals,transfer.coverage_fraction)==coverage_goals.end()||
       (mode.norad==27607&&transfer.latest_end_utc-transfer.start_utc>so50_timer_seconds)||
       transfer.link.inputs.reserve_db!=budget.margin_db||
       !(transfer.min_margin_db+1.e-8>=budget.margin_db)||
       transfer.link.shared_cn0_db_hz!=budget.shared_cn0_db_hz)return false;
    const auto channel=matrix::SatelliteChannel::scheduled(mode.norad);
    if(transfer.power!=TxPower{budget.watts,budget.auto_scale}||transfer.usb_power!=budget.automatic_power||
       orbit.norad()!=mode.norad||!transfer.link.inputs.carrier_hz||
       transfer.link.plan.profile.satellite_channel!=channel||
       transfer.link.inputs.fm_compact!=mode.matrix_fm_audio()||
       transfer.link.plan.profile.fm_compact!=mode.matrix_fm_audio()||
       transfer.link.plan.profile.so131_narrow!=(mode.norad==101101))return false;
    auto expected=matrix_interruption(mode,budget.gap_seconds);
    if(!mode.geostationary())expected.minimum_word_seconds=budget.minimum_word_seconds;
    if(budget.fill_pass&&!budget.minimum_word_seconds&&pass_data_target(mode)>0&&budget.gap_seconds!=0.) {
        if(transfer.pass_target_seconds!=pass_data_target(mode)||transfer.quiet!=matrix::satellite_quiet_slots)
            return false;
        const auto options=pass_word_options(mode,*transfer.link.inputs.carrier_hz,budget);
        expected.minimum_word_seconds=transfer.link.inputs.interruption.minimum_word_seconds;
        if(std::ranges::find(options,expected.minimum_word_seconds)==options.end())return false;
        // A matching airtime floor alone does not identify a layout.
        // Re-check the public peer geometry before touching the radio.
        const double carrier=*transfer.link.inputs.carrier_hz;
        const auto peer=budget.shared_cn0_db_hz?
            shared_satellite_plan(channel,carrier,*budget.shared_cn0_db_hz,budget.margin_db,expected,
                                  satellite_page_depth,mode.matrix_fm_audio()):
            pass_word_plan(channel,carrier,expected,satellite_page_depth,mode.matrix_fm_audio());
        const auto& tx=transfer.link.plan.profile;
        const auto& rx=peer.profile;
        if(!peer.fits||!sufficient_auto_data(mode,budget,peer,transfer.payload_words)||
           tx.satellite_channel!=rx.satellite_channel||!tx.coded_mfsk||tx.mfsk_message_words||tx.fm_compact!=rx.fm_compact||tx.so131_narrow!=rx.so131_narrow||tx.waveform!=rx.waveform||
           tx.mfsk_sparse_utc!=rx.mfsk_sparse_utc||
           (tx.mfsk_sparse_utc&&!tx.fm_compact&&!tx.so131_narrow&&
            transfer.payload_words>rx.mfsk_interleave_depth())||
           tx.copies!=rx.copies||tx.mfsk_looks!=rx.mfsk_looks||
           tx.mfsk_interleave_depth()!=rx.mfsk_interleave_depth())return false;
    } else if(transfer.pass_target_seconds)return false;
    if(transfer.link.inputs.interruption!=expected)return false;
    if(!live_illumination_covers(orbit,mode,utc,transfer.latest_end_utc,adjustment))return false;
    const double offset=*transfer.link.inputs.carrier_hz-mode.uplink_hz;
    const auto opening=adjusted_position(orbit,transfer.start_utc,station,adjustment);
    if(!opening||!(transfer.link.effective_watts>0)||
       transfer.link.effective_watts!=satellite_drive_watts(mode,*opening,budget,offset))return false;
    budget.minimum_word_seconds=expected.minimum_word_seconds;
    budget.courtesy=transfer.link.courtesy;
    budget.health={};
    budget.relay_model={};
    const bool integrate=transfer.weakest_sample_margin_db.has_value();
    const auto slack=transfer.latest_end_utc-transfer.end_utc;
    if(integrate&&!(utc<=transfer.start_utc+slack+1.e-6))return false;
    const auto first=integrate?transfer.start_utc:utc;
    const double remaining=transfer.latest_end_utc-first;
    const int steps=area_steps(remaining);
    detail::PassEnergy energy;
    for(int n=0;n<=steps;++n) {
        const double at=first+remaining*n/steps;
        const auto sample=planning_legs(orbit,mode,station,peer,at,adjustment,miles,transfer.coverage_fraction);
        if(!sample||std::min(sample->up.elevation_deg,sample->down.elevation_deg)<5.)return false;
        if(mode.matrix_fm())
            budget.health=matrix_spacecraft_state(orbit,mode,at,budget.scenario,RelayView::powered);
        const double cn0=satellite_budget(mode,sample->up,sample->down,budget,offset).cn0_db_hz;
        if(!std::isfinite(cn0))return false;
        if(integrate)energy.add(cn0);
        else if(cn0+1e-8<transfer.link.plan.cn0_db_hz)return false;
    }
    if(integrate) {
        const auto& plan=transfer.link.plan;
        const auto level=energy.level(plan,transfer.payload_words,slack);
        if(!(level+1.e-8>=plan.cn0_db_hz-plan.margin_db+budget.margin_db))return false;
    }
    return !transfer.receiver_margin_db||
        receiver_margin(orbit,transfer,station,peer,adjustment,miles,budget,utc).has_value();
}
double ao7_edge_ramp_energy_fraction(double duration_seconds) {
    constexpr double ramp=.1;
    constexpr double discrete_edge_adjustment_seconds=1./48000.;
    if(!(std::isfinite(duration_seconds)&&duration_seconds>=2*ramp))return 0;
    // A half-cosine amplitude edge integrates to 3/8 of full-power energy.
    // The discrete PCM table starts at exactly zero, costing one extra sample
    // across both edges compared with the continuous integral.
    return 1.-(1.25*ramp+discrete_edge_adjustment_seconds)/duration_seconds;
}

namespace {
double ao7_ramp_amplitude(double elapsed,double duration) {
    constexpr double ramp=.1;
    const auto edge=[](double x) { return .5-.5*std::cos(std::numbers::pi*std::clamp(x/.1,0.,1.)); };
    if(elapsed<ramp)return edge(elapsed);
    if(duration-elapsed<ramp)return edge(duration-elapsed);
    return 1.;
}

void add_ao7_ramps(std::vector<matrix::SimulationPathGain>& gains,double duration) {
    if(!(duration>=.2))return;
    constexpr double step=.005;
    std::vector<matrix::SimulationPathGain> shaped;
    shaped.reserve(gains.size()+40);
    for(const auto& gain:gains) {
        const double first=gain.interval.start_seconds,after=first+gain.interval.duration_seconds;
        std::vector<double> cuts{first,after};
        for(int i=0;i<=20;++i) {
            const double t=step*i;
            if(t>first&&t<after)cuts.push_back(t);
            const double end=duration-t;
            if(end>first&&end<after)cuts.push_back(end);
        }
        std::ranges::sort(cuts);
        cuts.erase(std::unique(cuts.begin(),cuts.end()),cuts.end());
        for(std::size_t i=1;i<cuts.size();++i) {
            const double a=cuts[i-1],b=cuts[i],mid=(a+b)*.5;
            auto level=gain.gain_db;
            if(level) {
                const double amplitude=ao7_ramp_amplitude(mid,duration);
                if(amplitude<=0)level.reset();
                else *level+=20.*std::log10(amplitude);
            }
            shaped.push_back({{a,b-a},level});
        }
    }
    gains=std::move(shaped);
}
}

void apply_transfer(matrix::Simulation& sim,const SatelliteTransfer& transfer) {
    if(transfer.schedule!=SatelliteSchedule::simulated)
        throw std::invalid_argument("Conditional satellite forecast has no simulated physical path.");
    if(!std::isfinite(transfer.residual_hz))
        throw std::invalid_argument("Invalid satellite Doppler residual.");
    if(transfer.index>=catalog().size()||!std::isfinite(transfer.start_utc))
        throw std::invalid_argument("Invalid satellite relay or opening.");
    const auto& mode=catalog()[transfer.index];
    if(mode.matrix_fm()) {
        if(!transfer.link.relay.fm_repeater||transfer.link.inputs.fm_compact!=mode.matrix_fm_audio()||
           transfer.link.plan.profile.fm_compact!=mode.matrix_fm_audio()||
           transfer.link.plan.profile.so131_narrow!=(mode.norad==101101)||
           !std::isfinite(transfer.link.relay.uplink_cn0_db_hz)||
           !std::isfinite(transfer.link.relay.fm_loss_db)||
           !std::isfinite(transfer.uplink_error_hz))
            throw std::invalid_argument("FM relay transfer is missing its capture or remodulation budget.");
        sim.fm_relay=matrix::FmRelay{
            .path=mode.matrix_fm_audio()?matrix::FmPath::audio:matrix::FmPath::limiter,
            .uplink_cn0_db_hz=transfer.link.relay.uplink_cn0_db_hz,
            .loss_db=transfer.link.relay.fm_loss_db,
            .uplink_error_hz=transfer.uplink_error_hz,
            .deviation_scale=mode.norad==101101?satellite::so131_fitted_gain:1.,
            // FM-D reception must work in a 2.2 kHz SSB passband. SO-131
            // uses direct USB-D with a bounded physical TX inverse.
            .ssb_half_width_hz=mode.matrix_fm_audio()?matrix::fm::ssb_half_width_hz:1600.,
            .sample_seconds=transfer.fm_path.interval,.samples=transfer.fm_path.samples,
            .discriminator_highpass_hz=mode.norad==101101?satellite::so131_fitted_highpass_hz:0.,
            .so131_compensation=mode.norad==101101};
    } else sim.fm_relay.reset();
    sim.relay_cycle.reset();
    const auto cycle=relay_cycle(mode);
    if(mode.matrix_fm()&&!mode.matrix_fm_audio()) {
        // SO-131 must renew squelch at the minute boundary. The exact
        // reacquisition delay is unknown. Model a two-second erasure at
        // the start of each minute without imposing an eight-minute word.
        constexpr double period=60.,on=period-matrix::fm::renewal_seconds;
        const double start=transfer.start_utc-matrix::fm::renewal_seconds;
        sim.relay_cycle=matrix::SimulationRelayCycle{period,on,start-period*std::floor(start/period)};
    } else if(cycle.period_seconds) {
        const auto period=cycle.period_seconds;
        const auto phase=transfer.start_utc-period*std::floor(transfer.start_utc/period);
        sim.relay_cycle=matrix::SimulationRelayCycle{period,cycle.on_seconds,phase};
    }
    auto frequencies=transfer.frequencies;
    double common=transfer.residual_hz;
    if(std::abs(common)>31.25) {
        // The scalar channel field is bounded to 31.25 Hz. A stale orbit can
        // physically shift the entire signal much farther. The emitted
        // frequency path admits such shifts and the renderer rejects signal
        // outside the capture bandwidth before sampling. Keep receiver
        // search limits unchanged. Source-clock scaling can differ from
        // received Hz by the modeled clock error.
        if(frequencies.empty())frequencies.push_back({0,common});
        else for(auto& knot:frequencies) {
            knot.hz+=common;
            if(!std::isfinite(knot.hz)||std::abs(knot.hz)>1.e6)
                throw std::invalid_argument("Satellite Doppler path exceeds the Matrix frequency path range.");
        }
        if(std::abs(common)>1.e6)
            throw std::invalid_argument("Satellite Doppler residual exceeds the Matrix frequency path range.");
        common=0;
    }
    const auto& profile=transfer.link.plan.profile;
    sim.scheduled_data_utc=transfer.opening;
    if(transfer.propagation_seconds)sim.arrival_seconds=*transfer.propagation_seconds;
    sim.courtesy=transfer.link.courtesy;
    sim.full_drive_intervals=transfer.full_drive_intervals;
    sim.block_en0_db=transfer.link.cn0_db_hz+
        10*std::log10(profile.data_energy_samples()/profile.iq_rate_hz());
    sim.path_gains_from_data=true;
    sim.path_gains=transfer.gains;
    if(catalog()[transfer.index].norad==7530)
        add_ao7_ramps(sim.path_gains,transfer.end_utc-transfer.start_utc);
    sim.path_frequencies=std::move(frequencies);
    sim.common_doppler_hz=common;
}
}
