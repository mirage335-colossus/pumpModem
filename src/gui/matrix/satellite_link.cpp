#include "satellite_link.hpp"
#include "datapump/matrix/fm.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/satellite/path_loss.hpp"
#include "datapump/satellite/station_loss.hpp"
#include "datapump/satellite/so50.hpp"
#include "datapump/satellite/so131.hpp"
#include "datapump/satellite/orbit_error.hpp"
#include "datapump/satellite/qo100_bandplan.hpp"
#include "datapump/satellite/courtesy.hpp"
#include "datapump/satellite/uplink.hpp"
#include "datapump/satellite/frequency_reference.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace datapump::gui::matrix_ui {
namespace {
matrix::LinkPlan cached_plan(const matrix::LinkInputs& in,std::optional<matrix::Waveform> waveform={},
                             bool sparse_utc=false,
                             std::optional<matrix::SatelliteChannel> satellite_channel={}) {
    // SO-131 direct FSK and the SO-50 sparse FM grid require the channel
    // during validation. Other profiles can share the geometry cache.
    if(satellite_channel!=matrix::SatelliteChannel::scheduled(101101)&&
       !(sparse_utc&&in.fm_compact))satellite_channel.reset();
    // A full Auto search costs roughly a millisecond on the desktop. Forecasts
    // and moving readouts revisit the same conservative bins many times. Only
    // these budget inputs, residual limits, minimum layout and requested
    // waveform vary.
    struct Quote {
        double dbm,loss,reserve,carrier;
        unsigned mfsk_min_depth;
        bool sparse_utc,fm_compact;
        std::optional<matrix::SatelliteChannel> satellite_channel;
        std::optional<double> residual,slew;
        std::optional<double> rf_reference;
        matrix::Interruption interruption;
        std::optional<matrix::Waveform> waveform;
        matrix::LinkPlan plan;
    };
    static thread_local std::deque<Quote> quotes;
    for(const auto& q:quotes)
        if(q.dbm==in.transmit_dbm&&q.loss==in.path_loss_db&&q.reserve==in.reserve_db&&
           q.carrier==*in.carrier_hz&&q.residual==in.receive_tuned_rf_error_hz&&
           q.slew==in.carrier_slew_hz_per_second&&q.rf_reference==in.rf_reference_hz&&
           q.interruption==in.interruption&&q.waveform==waveform&&
           q.mfsk_min_depth==in.mfsk_min_depth&&q.sparse_utc==sparse_utc&&q.fm_compact==in.fm_compact&&
           q.satellite_channel==satellite_channel)return q.plan;
    matrix::Profile base;
    base.address_mode=matrix::AddressMode::utc;
    base.mfsk_sparse_utc=sparse_utc;
    base.satellite_channel=satellite_channel;
    auto plan=sparse_utc&&!in.fm_compact?matrix::plan_link(in,base):satellite_profile_plan(in,base,waveform);
    // Full-range Auto visits many more distinct drive/loss combinations
    // across the relays. Keep enough exact quotes for a moving map and
    // its history view without discarding the last sweep on every tick.
    if(quotes.size()>=512)quotes.pop_front();
    quotes.push_back({in.transmit_dbm,in.path_loss_db,in.reserve_db,*in.carrier_hz,in.mfsk_min_depth,sparse_utc,
        in.fm_compact,satellite_channel,in.receive_tuned_rf_error_hz,in.carrier_slew_hz_per_second,
        in.rf_reference_hz,in.interruption,waveform,plan});
    return plan;
}
// Only a fixed public calendar establishes the narrower waveform before
// link admission. Do not credit its extra power to an uncommitted estimate
// or to the 1 kHz long-word calendar on the same radio channel.
double fm_projection_loss(const satellite::Mode& mode,const SatelliteSettings& settings) {
    if(!mode.matrix_fm_audio())return 3.;
    if(settings.minimum_word_seconds>0.) {
        auto gap=matrix_interruption(mode,settings.gap_seconds);
        gap.minimum_word_seconds=settings.minimum_word_seconds;
        const unsigned depth=settings.fill_pass?satellite_page_depth:1;
        const auto channel=matrix::SatelliteChannel::scheduled(mode.norad);
        const auto plan=settings.shared_cn0_db_hz?
            shared_satellite_plan(channel,mode.uplink_hz,*settings.shared_cn0_db_hz,settings.margin_db,gap,depth,true):
            pass_word_plan(channel,mode.uplink_hz,gap,depth,true);
        if(plan.fits&&plan.profile.fm_half_khz())return matrix::fm::half_khz_loss_db;
    }
    return matrix::fm::sideband_loss_db;
}
satellite::RelayBudget path_budget(const satellite::Mode& mode,const satellite::Position& up,
                                  const satellite::Position& down,SatelliteSettings settings,double watts,
                                  double rx_upper_elevation_deg=-90.) {
    if(!(watts>0&&std::isfinite(watts)))return {};
    const auto tx_loss=settings.automatic_tx_antenna&&!mode.geostationary()?
        satellite::installed_loss_db(up.elevation_deg):0.;
    const auto rx_loss=settings.automatic_rx_antenna&&!mode.geostationary()?
        satellite::installed_loss_db(std::max(down.elevation_deg,rx_upper_elevation_deg)):0.;
    if(mode.matrix_fm()) {
        // Published descriptions give the nominal pair and operating mode,
        // not measured relay output EIRP. These independent reference levels
        // are deliberately explicit engineering assumptions. Capture and
        // downlink are separately priced: excess uplink power cannot improve
        // received audio once the repeater has opened its limiter/squelch.
        // SO-50's flat reference assumes net 0 dBi. Only the physical
        // simulation knows the instantaneous projected antenna fields.
        const double eirp_watts=mode.norad==25544?5.:
            mode.norad==27607?satellite::so50_transmitter_watts:satellite::so131_reference_watts;
        const double fm_loss_db=fm_projection_loss(mode,settings);
        const auto invalid=[] { return satellite::RelayBudget{}; };
        if(!settings.health.relay||!(settings.health.available>0&&settings.health.available<=1&&
             std::isfinite(settings.health.fade_db))||
             !(std::isfinite(up.range_km)&&up.range_km>0&&up.elevation_deg>0&&
             std::isfinite(down.range_km)&&down.range_km>0&&down.elevation_deg>0&&
             std::isfinite(settings.gain_db)&&std::isfinite(settings.indoor_loss_db)&&
             settings.indoor_loss_db>=0&&settings.indoor_loss_db<=70))return invalid();
        const auto& profile=satellite::noise_budget(mode,down.elevation_deg,down.altitude_km,settings.noise);
        if(!(std::isfinite(profile.ground_system_kelvin)&&profile.ground_system_kelvin>0))return invalid();
        satellite::RelayBudget result;
        result.fm_repeater=true;
        result.fm_loss_db=fm_loss_db;
        result.fm_downlink_eirp_watts=eirp_watts;
        result.noise=profile;
        result.uplink_station_loss_db=tx_loss;
        result.downlink_station_loss_db=rx_loss;
        result.uplink_loss_db=satellite::path_loss_db(mode.uplink_hz,up.range_km,up.elevation_deg)+
            satellite::noise_detail::atmospheric_loss_db(mode.uplink_hz,up.elevation_deg)+tx_loss;
        result.downlink_loss_db=satellite::path_loss_db(mode.downlink_hz,down.range_km,down.elevation_deg)+
            satellite::noise_detail::atmospheric_loss_db(mode.downlink_hz,down.elevation_deg)+
            settings.indoor_loss_db-settings.health.fade_db+rx_loss;
        const double rx_gain=settings.peer_gain_db.value_or(settings.gain_db);
        const double eirp_dbw=10.*std::log10(watts)+settings.gain_db;
        const double spacecraft_dbm=eirp_dbw-result.uplink_loss_db+30.;
        const double spacecraft_kelvin=satellite::noise_detail::spacecraft_kelvin(mode,up.altitude_km);
        if(!(std::isfinite(spacecraft_kelvin)&&spacecraft_kelvin>0&&std::isfinite(rx_gain)))return invalid();
        result.spacecraft_input_dbm=spacecraft_dbm;
        result.uplink_cn0_db_hz=spacecraft_dbm-30.-10.*std::log10(spacecraft_kelvin)+
            satellite::noise_detail::inverse_boltzmann;
        result.fm_capture_margin_db=result.uplink_cn0_db_hz-matrix::fm::capture_cn0_db_hz;
        if(mode.norad==27607)
            result.fm_capture_margin_db=std::min(result.fm_capture_margin_db,
                                                  spacecraft_dbm-satellite::so50_sensitivity_dbm);
        result.available_eirp_watts=eirp_watts;
        result.carrier_eirp_dbw=10.*std::log10(eirp_watts);
        result.ground_input_dbm=result.carrier_eirp_dbw+30.-result.downlink_loss_db+rx_gain;
        result.downlink_cn0_db_hz=result.ground_input_dbm-30.-
            10.*std::log10(profile.ground_system_kelvin)+satellite::noise_detail::inverse_boltzmann;
        result.cn0_db_hz=result.fm_capture_margin_db>=0?
            result.downlink_cn0_db_hz-result.fm_loss_db:
            -std::numeric_limits<double>::infinity();
        result.noise_demand_eirp_watts=0.;
        return result;
    }
    // Keep the radio setting and PEP calibration at the original drive.
    // Only the reduced mean uplink reaches the spacecraft input. Recompute
    // both noise contributions and shared limiting at this operating point.
    watts*=matrix::average_fraction(settings.courtesy);
    const auto* chain=mode.norad==43700&&settings.qo100?&*settings.qo100:nullptr;
    const double tx=chain?chain->tx_gain_db:settings.gain_db;
    // A building at the destination affects received power only. Keep
    // both noise temperatures and the spacecraft operating point intact.
    const double indoor=mode.geostationary()?0.:settings.indoor_loss_db;
    if(!(indoor>=0&&indoor<=70))return {};
    const double rx=chain?chain->rx_gain_db:settings.peer_gain_db.value_or(settings.gain_db)-indoor;
    const satellite::RelaySignal signal{10*std::log10(watts)+tx,satellite::transponder(mode),
                                        0.,tx_loss,rx_loss};
    return satellite::relay_budget(mode,up,down,signal,rx,settings.noise,settings.health,settings.relay_model);
}
matrix::LinkInputs satellite_inputs(double carrier,double reserve,bool fm_compact) {
    matrix::LinkInputs in;
    in.reserve_db=reserve;
    in.carrier_hz=carrier;
    in.shift_hz=carrier-satellite_audio_hz(carrier);
    in.nominal_rf_shift_hz=in.shift_hz;
    in.shift_oscillator="ic-7100";
    in.spread="hf-best";
    in.allow_dense_mfsk=true;
    in.fm_compact=fm_compact;
    apply_satellite_rf_reference(in);
    return in;
}
void quote_plan(SatelliteLink& quote,bool awaiting_word_energy=false) {
    if(!quote.plan.profile.satellite_channel)throw std::invalid_argument("Missing Matrix satellite channel.");
    const auto channel=*quote.plan.profile.satellite_channel;
    const auto& in=quote.inputs;
    if(quote.shared_cn0_db_hz)
        quote.plan=shared_satellite_plan(channel,*in.carrier_hz,*quote.shared_cn0_db_hz,in.reserve_db,in.interruption,
                                      in.mfsk_min_depth,in.fm_compact);
    else if(in.interruption.minimum_word_seconds>0) {
        // The public reference selects a calendar only. The SO-50 and
        // SO-131 scheduled alphabets fix the geometry, so compare against
        // the physical budget just as for a shared reference. An integer
        // loss bin can reject a pass with reserve still available.
        auto& plan=quote.plan;
        plan=pass_word_plan(channel,*in.carrier_hz,in.interruption,in.mfsk_min_depth,in.fm_compact);
        if(plan.fits) {
            const bool fixed_relay=(channel==matrix::SatelliteChannel::scheduled(27607)&&
                in.fm_compact&&in.mfsk_min_depth==satellite_page_depth)||
                channel==matrix::SatelliteChannel::scheduled(101101);
            const double actual=fixed_relay?quote.cn0_db_hz:in.transmit_dbm-in.path_loss_db-in.noise_dbm_hz;
            plan.received_dbm=actual+in.noise_dbm_hz;
            const double correction=actual-plan.cn0_db_hz;
            plan.cn0_db_hz=actual;
            plan.block_en0_db+=correction;
            plan.margin_db+=correction;
            if(plan.uninterrupted_margin_db)*plan.uninterrupted_margin_db+=correction;
            plan.tx_joules_per_bit*=quote.effective_watts; // reference transmitter is 1 W
            if(!awaiting_word_energy&&!(plan.margin_db>=in.reserve_db)) {
                plan.fits=false;
                plan.margin_shortfall_db=in.reserve_db-plan.margin_db;
                plan.limit="Pass duration profile falls below the requested reserve.";
            }
        }
    } else {
        quote.plan=cached_plan(in,{},false,channel);
        quote.plan.profile.satellite_channel=channel;
    }
    quote.plan.search.quiet_slots=matrix::satellite_quiet_slots;
    quote.ten_seconds=0;
    if(!quote.plan.fits)return;
    const auto& candidate=quote.plan.profile;
    if(quote.relay.fm_repeater&&(candidate.fm_compact!=in.fm_compact||
        !candidate.coded_mfsk||candidate.hopping||candidate.fhss.enabled()||
        candidate.iq_rate_hz()!=8000||std::abs(candidate.transmit_audio_center_hz()-matrix::fm::audio_center_hz)>.5)) {
        quote.plan.fits=false;
        quote.plan.limit="FM requires fixed-channel Matrix FSK in the upper sideband.";
        return;
    }
    // A shared plan fixes the waveform, not the actual link. The receiver
    // can listen below this threshold but TX scheduling still needs the
    // independent physical budget on every sample of the train.
    if(quote.shared_cn0_db_hz&&quote.cn0_db_hz+1.e-8<*quote.shared_cn0_db_hz) {
        quote.plan.fits=false;
        quote.plan.limit="Path below shared C/N₀. Agree on a lower reference or wait for a better path.";
        return;
    }
    const auto& p=quote.plan.profile;
    const auto repeats=p.wide_eme_capture&&p.eme_rolling_waveform()?quote.plan.recommended_lead_in_repeats:0;
    quote.ten_seconds=satellite_airtime(p,1,repeats);
}
}
void detail::prepare_calendar(SatelliteLink& link) {
    // A point quote alone cannot exclude an entire fixed DATA window.
    // Defer only that comparison. All profile and passband checks remain.
    if(!link.plan.fits&&link.inputs.interruption.minimum_word_seconds>0.&&
       !link.shared_cn0_db_hz&&std::isfinite(link.cn0_db_hz)&&link.inputs.carrier_hz)
        quote_plan(link,true);
}
matrix::LinkPlan satellite_profile_plan(const matrix::LinkInputs& in,const matrix::Profile& base,
                                        std::optional<matrix::Waveform> waveform) {
    auto plan=matrix::plan_link(in,base,waveform);
    // The FM-D receive band and its public interleaving depth are hard
    // requirements. A wider fallback would be invisible to the peer.
    if(in.fm_compact) {
        if(!plan.fits)return plan;
        const auto& p=plan.profile;
        if(!p.fm_compact||!p.coded_mfsk||p.mfsk_interleave_depth()<in.mfsk_min_depth) {
            plan.fits=false;
            plan.limit="No compatible compact FM-D interleave plan.";
            return plan;
        }
        // Keep the entire declared carrier search, including the receiver
        // filter guard. Never trim the search to fit a narrower IF.
        const auto tones=satellite_tone_range(p);
        const double guard=std::max(p.tone_spacing_hz(),double(plan.search.wide_offset_guard_hz));
        const double edge=std::max(-tones.low_hz,tones.high_hz)+plan.search.carrier_radius_hz+guard;
        if(!(edge<=matrix::fm::ssb_half_width_hz)) {
            plan.fits=false;
            plan.limit="FM-D tones and carrier search exceed the 2.2 kHz SSB passband.";
        }
        return plan;
    }
    // SO-131 keeps a full page on the brief calendar. Only the long
    // calendar may fall back to a smaller, independently priced layout.
    const bool so131=base.satellite_channel==matrix::SatelliteChannel::scheduled(101101);
    if(so131&&in.interruption.minimum_word_seconds<20.)return plan;
    if(in.mfsk_min_depth<=1||(plan.fits&&plan.profile.coded_mfsk&&
       plan.profile.mfsk_interleave_depth()>=in.mfsk_min_depth))return plan;

    auto fallback=in;
    fallback.mfsk_min_depth=so131?2:1;
    auto priced=matrix::plan_link(fallback,base,waveform);
    if(!priced.fits)return plan;
    const auto minimum=std::to_string(in.mfsk_min_depth);
    if(!priced.preferred_rate_note.empty())priced.preferred_rate_note+=' ';
    if(priced.profile.coded_mfsk)
        priced.preferred_rate_note+="Satellite interleave minimum "+minimum+
            " words unavailable. Using a "+std::to_string(priced.profile.mfsk_interleave_depth())+"-word fallback.";
    else
        priced.preferred_rate_note+="No coded MFSK profile meets the "+minimum+
            "-word satellite preference. Using the best available waveform.";
    return priced;
}
MatrixChannel matrix_channel(const satellite::Mode& mode) {
    // Engineering choices for a roughly 2.2 kHz signal. See the frequency
    // pairs, operating reports and limits in matrix-channels.md under
    // _ref/satellite/Astra-6.3. The two AO-7 relays share one orbit.
    if(mode.matrix_fm())return {0,"FM repeater · one user · downlink SSB power estimate",0};
    if(mode.matrix_receive_only())return {};
    switch(mode.norad) {
    case 44909:return {4000,"Above 435.612 FT traffic. Check for SSB and FO-29 overlap.",8000};
    case 43803:return {-6000,"Upper passband, away from the 145.857 FT window and center.",5000};
    case 43700:return {-150000,"AMSAT-DL digital segment up to 2700 Hz. Monitor in full duplex."};
    case 7530:
        if(mode.inverting)return {-15000,"Above 145.940–960 activity. Shares spectrum with AO-73. Low drive."};
        return {-13000,"Below center, away from the low CW edge and FO-29 uplink. Low drive."};
    case 39444:return {2000,"Above the 145.952 FT window. Check AO-7 B and cold uplink shift.",5000};
    case 24278:return {-22000,"SSB/CW only under published rules. No digital operation."};
    case 44881:return {-5000,"Above the 145.917 FT window. Check for relay interruptions.",5000};
    default:return {};
    }
}
bool overlaps_ft_window(const satellite::Mode& m,const SatellitePlacement& span,double tx_trim_hz) {
    const double width=matrix_channel(m).ft_guard_hz;
    if(!width||span.kind==SatellitePlacementKind::invalid)return false;
    // Compare both the nominal pair (trim perfectly compensates the relay)
    // and the requested RF (no compensating shift), including intermediate
    // offsets. Doppler at the ground radio does not change this allocation.
    const double low=span.low_hz-m.uplink_hz-std::max(0.,tx_trim_hz);
    const double high=span.high_hz-m.uplink_hz-std::min(0.,tx_trim_hz);
    const double bottom=-m.bandwidth_hz/2;
    return (m.inverting?-high:low)<=bottom+width&&(m.inverting?-low:high)>=bottom;
}
double satellite_audio_hz(double up) {
    // Center the ordinary MFSK positions [-1000,+937.5] Hz and their
    // guarded search above 250 Hz. At 291/436 Hz carrier uncertainty,
    // the outer look plus filter allowance costs 393.75/518.75 Hz.
    // Use the public carrier only, including where uplinks overlap.
    for(const auto& mode:satellite::catalog()) {
        if(!mode.matrix_receive_only()&&!mode.geostationary()&&
           std::abs(up-mode.uplink_hz)<=mode.bandwidth_hz*.5)
            return up<300e6?matrix::fm::audio_center_hz:1775.;
    }
    return matrix::grid_center_hz;
}
void apply_satellite_rf_reference(matrix::LinkInputs& in) {
    if(!in.carrier_hz||!std::isfinite(*in.carrier_hz))return;
    const double up=*in.carrier_hz;
    double reference=std::max(std::abs(in.shift_hz),in.rf_reference_hz.value_or(0.));
    // The oscillator preset is already pairwise. Two independent radios at
    // +/-0.5 ppm therefore contribute 0.5 ppm times the sum of the uplink
    // and downlink RF. Keep the larger former uplink allowance on U/V and
    // HF-downlink paths. Where catalog uplinks overlap, cover every relay
    // compatible with this public channel so both endpoints agree.
    for(const auto& mode:satellite::catalog()) {
        if(mode.matrix_fm()) {
            if(std::abs(up-mode.uplink_hz)<1.)
                reference=std::max({reference,up-satellite_audio_hz(up),.5*(up+mode.downlink_hz)});
            continue;
        }
        if(mode.matrix_receive_only()||mode.geostationary()||
           std::abs(up-mode.uplink_hz)>mode.bandwidth_hz*.5)continue;
        const double offset=up-mode.uplink_hz;
        const double down=mode.downlink_hz+(mode.inverting?-offset:offset);
        reference=std::max({reference,up-matrix::grid_center_hz,.5*(up+down)});
    }
    if(reference>std::abs(in.shift_hz))in.rf_reference_hz=reference;
}
matrix::Interruption matrix_interruption(const satellite::Mode& mode,std::optional<double> gap) {
    if(gap&&!(*gap>=0.&&*gap<=86400.))throw std::invalid_argument("Invalid relay gap.");
    if(mode.matrix_receive_only()||mode.geostationary()||gap==0.)return {};
    // One brief squelch loss or telemetry interruption. Occupancy can
    // invalidate the entire transmission, and is simulated independently.
    if(mode.matrix_fm())return {gap.value_or(mode.matrix_fm_audio()?1.:matrix::fm::renewal_seconds),0,0};
    // Single-event engineering cases, not guaranteed fade durations.
    // Use the selected relay, never guess from overlapping uplinks.
    const auto cycle=satellite::relay_cycle(mode);
    const auto off=cycle.period_seconds-cycle.on_seconds;
    const double seconds=gap.value_or(mode.norad==44909?10.:mode.norad==39444?1.:off);
    // JO-97 has exhibited frequency jumps after a reset. An explicitly
    // requested gap includes that risk. Auto assumes no scheduled outage.
    return {std::max(seconds,off),cycle.period_seconds,cycle.on_seconds,0.,mode.norad==43803&&seconds>0.};
}
satellite::SpacecraftState planning_health(const satellite::Orbit& orbit,const satellite::Mode& mode,
                                          double utc,const SatelliteSettings& settings) {
    auto health=satellite::matrix_spacecraft_state(orbit,mode,utc,settings.scenario,satellite::RelayView::powered);
    if(matrix_interruption(mode,settings.gap_seconds).gap_seconds>0)health.fade_db=0.;
    return health;
}
matrix::LinkPlan shared_satellite_plan(matrix::SatelliteChannel channel,double carrier,double cn0,double reserve,
                                    matrix::Interruption interruption,unsigned minimum_depth,bool fm_compact) {
    if(!(cn0>=20&&cn0<=55&&cn0==std::floor(cn0)))
        throw std::invalid_argument("Invalid shared C/N₀.");
    auto in=satellite_inputs(carrier,reserve,fm_compact);
    // A fixed, public two-lane search gives the longer SO-131 word room
    // to integrate weak tones without adding all ordinary UTC addresses.
    const bool sensitive=channel==matrix::SatelliteChannel::scheduled(101101)&&!fm_compact&&
        interruption.period_seconds==0.&&interruption.minimum_word_seconds==so131_sensitive_floor;
    in.mfsk_min_depth=sensitive?2:minimum_depth;
    in.interruption=interruption;
    // A canonical pair avoids step rounding or local wattage selecting
    // different rates at the same declared reference. Never send this
    // calculation's reference level to the exciter or audio calibration.
    in.transmit_dbm=30;
    in.path_loss_db=in.transmit_dbm-in.noise_dbm_hz-cn0;
    // Bind the returned copy, never the cached geometry shared across relays.
    auto plan=cached_plan(in,{},sensitive,channel);
    plan.profile.satellite_channel=channel;
    if(sensitive&&plan.fits)
        plan.preferred_rate_note="Two-word SO-131 sensitivity calendar. Set 24 s/word at both stations.";
    return plan;
}
namespace {
// Eight public openings per word. This additional calendar only serves
// one- and two-word pages. Retain the full five-word calendar for longer DATA.
constexpr double short_page_seconds=8.*std::chrono::duration<double>(matrix::Profile::sparse_opening_period).count();
// Exact multiples of the 12.288 s address quantum. Convert after integer
// multiplication so a rounded-up floor cannot skip a whole legal opening.
constexpr double so50_brief=std::chrono::duration<double>(matrix::Profile::sparse_opening_period).count();
constexpr double so50_deep=std::chrono::duration<double>(12*matrix::Profile::sparse_opening_period).count();
}
matrix::LinkPlan pass_word_plan(matrix::SatelliteChannel channel,double carrier,matrix::Interruption interruption,unsigned minimum_depth,bool fm_compact) {
    if(!(interruption.minimum_word_seconds>0))throw std::invalid_argument("Missing pass word duration.");
    // Quote the calendar at a public reference. The sender checks its
    // actual reserve separately and the receiver needs no peer wattage.
    const bool intermittent=interruption.period_seconds>0.;
    if(channel==matrix::SatelliteChannel::scheduled(27607)&&fm_compact&&
       minimum_depth==satellite_page_depth&&!intermittent&&interruption.gap_seconds>0.&&
       (interruption.minimum_word_seconds==so50_auto_minimum_seconds||
        interruption.minimum_word_seconds==so50_deep||interruption.minimum_word_seconds==so50_brief)) {
        // One searchable width per additional calendar. The physical word
        // spans an integer number of openings, so subsequent words can use
        // the same grid without a message length or a private RX hint.
        auto in=satellite_inputs(carrier,13.,true);
        in.interruption=interruption;
        in.mfsk_min_depth=1;
        in.transmit_dbm=30;
        in.path_loss_db=in.transmit_dbm-in.noise_dbm_hz-55.;
        auto plan=cached_plan(in,{},true,channel);
        if(plan.fits)plan.preferred_rate_note+=" Satellite interleave minimum 5 words unavailable on this additional single-lane SO-50 calendar.";
        return plan;
    }
    if(intermittent&&minimum_depth==satellite_page_depth&&!fm_compact&&
       interruption.minimum_word_seconds==short_page_seconds) {
        auto in=satellite_inputs(carrier,13.,false);
        in.interruption=interruption;
        in.mfsk_min_depth=2;
        in.transmit_dbm=30;
        in.path_loss_db=in.transmit_dbm-in.noise_dbm_hz-39.;
        auto plan=cached_plan(in,{},true,channel);
        plan.profile.satellite_channel=channel;
        plan.preferred_rate_note+=" Satellite interleave minimum 5 words unavailable on this additional two-word calendar.";
        return plan;
    }
    // TO-108's recurring two-second openings require a lower reference
    // than the continuous relays, even near culmination.
    return shared_satellite_plan(channel,carrier,intermittent?42.:55.,13.,interruption,minimum_depth,fm_compact);
}
double pass_data_target(const satellite::Mode& mode) {
    if(mode.matrix_fm())return 25.; // Brief experimental FM fallback, selected per spacecraft.
    if(mode.matrix_receive_only()||mode.geostationary())return 0;
    // Half a representative pass above 5 degrees, rounded to public
    // durations. Never derive these constants from the local TLE or site.
    switch(mode.norad) {
    case 44909:return 480; // RS-44
    case 43803:return 225; // JO-97
    case 7530:return 540;  // AO-7 A/B
    case 39444:return 270; // AO-73
    case 24278:return 420; // FO-29
    case 44881:return 270; // TO-108
    default:return 0;
    }
}
double matrix_peer_guard_seconds(const satellite::Orbit& published,double altitude_km) {
    // A remote planner can be early while our estimate is late, or vice
    // versa. Use the publication's aging scenario independently of any
    // better solution at this receiver. This is a phase sensitivity estimate.
    if(!std::isfinite(altitude_km)||altitude_km<=0)return std::numeric_limits<double>::infinity();
    return std::ceil(satellite::phase_seconds(published,altitude_km,7.*86400.));
}
bool matrix_receive_window(const satellite::Pass& pass,const satellite::Mode& mode,
                           double utc,double uncertainty_seconds) {
    const auto target=pass_data_target(mode);
    const double length=pass.end_utc-pass.start_utc;
    if(pass.continuous||target<=0||!std::isfinite(utc)||!std::isfinite(uncertainty_seconds)||
       uncertainty_seconds<0||!std::isfinite(length)||length<=0||
       !(pass.peak_utc>=pass.start_utc&&pass.peak_utc<=pass.end_utc))return true;
    // The public DATA duration chooses waveform calendars, not the remote
    // sender's launch time. Its first word can still be integrating when
    // the local central interval ends, before any DATA receipt can hold RX.
    // Reserve the whole guarded pass for every scheduled relay. Eligibility,
    // active reception, paired-mode changes and TX ownership remain with
    // the caller. Background observation resumes outside this visibility.
    const double guard=15.+uncertainty_seconds;
    return utc>=pass.start_utc-guard&&utc<=pass.end_utc+guard;
}
namespace {
struct Calendar {
    double floor;
    matrix::LinkPlan plan;
};
std::vector<Calendar> pass_calendars(const satellite::Mode& mode,double carrier,const SatelliteSettings& settings) {
    const double target=pass_data_target(mode);
    if(!target||!settings.fill_pass||settings.minimum_word_seconds||settings.gap_seconds==0.)return {};
    auto interruption=matrix_interruption(mode,settings.gap_seconds);
    const auto channel=matrix::SatelliteChannel::scheduled(mode.norad);
    std::vector<Calendar> calendars;
    // One, two, four, ... word-size classes. All receivers consider the
    // same finite set, even on a shortened or only partly shared pass.
    // Include the long-message class on short passes. A small private
    // attachment can already use over 90 words. Discard duplicate profiles
    // before counting them against the simultaneous receiver limit.
    for(unsigned count:{1u,2u,3u,4u,8u,16u,32u,64u,128u}) {
        const double seconds=target/count;
        const bool extra=count==3&&interruption.period_seconds>0&&!settings.shared_cn0_db_hz;
        if(count==3&&!extra)continue;
        const double floor=extra?short_page_seconds:*std::ranges::min_element(pass_word_floors,{},[seconds](int value){
            // The SO-131 sensitivity option is added separately after
            // pricing the established automatic calendars.
            return value==so131_sensitive_floor?std::numeric_limits<double>::infinity():std::abs(value-seconds);
        });
        if(floor<2*interruption.gap_seconds)break;
        interruption.minimum_word_seconds=floor;
        auto plan=settings.shared_cn0_db_hz?
            shared_satellite_plan(channel,carrier,*settings.shared_cn0_db_hz,settings.margin_db,interruption,
                                  satellite_page_depth,mode.matrix_fm_audio()):
            pass_word_plan(channel,carrier,interruption,satellite_page_depth,mode.matrix_fm_audio());
        if(!plan.fits||!(plan.estimated_receiver_work<=1.))continue;
        if(std::ranges::any_of(calendars,[&](const auto& other) {
            const auto& a=other.plan.profile;
            const auto& b=plan.profile;
            return a.mfsk_sparse_utc==b.mfsk_sparse_utc&&a.fm_compact==b.fm_compact&&
                   a.so131_narrow==b.so131_narrow&&
                   a.waveform==b.waveform&&a.mfsk_looks==b.mfsk_looks&&a.copies==b.copies&&
                   a.mfsk_interleave_depth()==b.mfsk_interleave_depth();
        }))continue;
        plan.search.quiet_slots=matrix::satellite_quiet_slots;
        calendars.push_back({floor,std::move(plan)});
    }
    // Keep the long single-word plan AND reserve a fast calendar for
    // many-word messages before filling in intermediate lengths. Both
    // peers do this from public geometry without knowing the draft.
    if(mode.norad==27607&&!settings.shared_cn0_db_hz) {
        // Spend the old dense single-word allocation on two UTC openings
        // at half bandwidth. Keep the fast interleaved page, deep search
        // and one-opening words for short multiword trains. The whole
        // bank must fit even when the receiver knows nothing about TX.
        std::vector<Calendar> accepted;
        double remaining=1.;
        const auto admit=[&](Calendar entry) {
            if(!entry.plan.fits||!(entry.plan.estimated_receiver_work<=remaining)||
               accepted.size()>=matrix::satellite_calendar_limit)return;
            remaining-=entry.plan.estimated_receiver_work;
            entry.plan.search.quiet_slots=matrix::satellite_quiet_slots;
            accepted.push_back(std::move(entry));
        };
        if(so50_auto_minimum_seconds>=2.*interruption.gap_seconds) {
            interruption.minimum_word_seconds=so50_auto_minimum_seconds;
            admit({so50_auto_minimum_seconds,pass_word_plan(channel,carrier,interruption,satellite_page_depth,true)});
        }
        for(auto it=calendars.rbegin();it!=calendars.rend();++it) {
            const auto before=accepted.size();
            admit(std::move(*it));
            if(accepted.size()>before)break;
        }
        for(double floor:{so50_deep,so50_brief}) {
            if(floor<2.*interruption.gap_seconds)continue;
            interruption.minimum_word_seconds=floor;
            admit({floor,pass_word_plan(channel,carrier,interruption,satellite_page_depth,true)});
        }
        return accepted;
    }
    if(mode.norad==101101&&!settings.shared_cn0_db_hz) {
        // Keep the established calendars first. An additional sensitivity
        // search may use remaining work, with the same bank at both ends.
        double remaining=1.;
        for(const auto& entry:calendars)remaining-=entry.plan.estimated_receiver_work;
        auto gap=interruption;
        gap.minimum_word_seconds=so131_sensitive_floor;
        auto extra=pass_word_plan(channel,carrier,gap,satellite_page_depth,false);
        if(extra.fits&&extra.estimated_receiver_work<=remaining&&calendars.size()<matrix::satellite_calendar_limit) {
            extra.search.quiet_slots=matrix::satellite_quiet_slots;
            calendars.push_back({so131_sensitive_floor,std::move(extra)});
        }
    }
    if(calendars.empty())return {};
    double remaining=1.-calendars.front().plan.estimated_receiver_work;
    std::size_t last=calendars.size()-1;
    while(last&&!(calendars[last].plan.estimated_receiver_work<=remaining))--last;
    if(!last)return {std::move(calendars.front())};
    remaining-=calendars[last].plan.estimated_receiver_work;
    std::vector<Calendar> accepted;
    accepted.push_back(std::move(calendars.front()));
    for(std::size_t i=1;i<last&&accepted.size()+1<matrix::satellite_calendar_limit;++i) {
        const auto cost=calendars[i].plan.estimated_receiver_work;
        if(cost>remaining)continue;
        remaining-=cost;
        accepted.push_back(std::move(calendars[i]));
    }
    accepted.push_back(std::move(calendars[last]));
    return accepted;
}
}
std::vector<double> pass_word_options(const satellite::Mode& mode,double carrier,const SatelliteSettings& settings) {
    std::vector<double> options;
    for(const auto& item:pass_calendars(mode,carrier,settings))options.push_back(item.floor);
    return options;
}
std::vector<matrix::LinkPlan> pass_receive_plans(const satellite::Mode& mode,double carrier,const SatelliteSettings& settings) {
    std::vector<matrix::LinkPlan> plans;
    for(auto& item:pass_calendars(mode,carrier,settings))plans.push_back(std::move(item.plan));
    return plans;
}
bool satellite_in_bands(const satellite::Mode& mode,SatelliteBands bands) {
    const auto included=[bands](double hz) {
        if(!(std::isfinite(hz)&&hz>0))return false;
        if(bands==SatelliteBands::amateur)return satellite::amateur_rf_hz(hz);
        return bands==SatelliteBands::microwave||hz<1e9;
    };
    return included(mode.downlink_hz)&&(mode.matrix_receive_only()||included(mode.uplink_hz));
}
double matrix_rx_trim_hz(const satellite::Mode& mode,const SatelliteSettings& settings) {
    const auto rx=settings.trims.get(mode).rx_hz;
    return rx.value_or(mode.norad==44909?satellite::rs44_reference_rx_trim_hz:0.);
}
double matrix_tx_trim_hz(const satellite::Mode& mode,const SatelliteSettings& settings) {
    return mode.matrix_receive_only()?0.:settings.trims.get(mode).tx_hz;
}
bool satellite_channel_in_passband(const satellite::Mode& mode,double offset,const SatelliteSettings& settings) {
    if(mode.matrix_fm())return offset==0.&&matrix_tx_trim_hz(mode,settings)==0.;
    if(mode.matrix_receive_only())return false;
    // Check the selected channel and the actual requested carrier at the relay.
    // Doppler-adjusted ground dials can legitimately be outside these bounds.
    const double actual=offset+matrix_tx_trim_hz(mode,settings);
    const double half=mode.bandwidth_hz*.5;
    return std::abs(offset)<half&&actual > -half&&actual < half+satellite::cold_uplink_shift_hz(mode.norad);
}
SatelliteToneRange satellite_tone_range(const matrix::Profile& profile) {
    const double hop=profile.hopping?6*profile.bin_spacing_hz():0.;
    const auto first=profile.position_begin();
    return {profile.position_hz(first)-hop,profile.position_hz(first+profile.position_extent()-1)+hop};
}
SatellitePlacement satellite_placement(const satellite::Mode& mode,double offset,
        const SatelliteSettings& settings,const matrix::Profile& profile) {
    if(mode.matrix_fm()) {
        if(!satellite_channel_in_passband(mode,offset,settings)||profile.fhss.enabled()||profile.hopping||
           profile.fm_compact!=mode.matrix_fm_audio()||
           profile.so131_narrow!=(mode.norad==101101)||!profile.coded_mfsk||!profile.tone_samples())return {};
        const auto tones=satellite_tone_range(profile);
        // This is a one-sided receive projection, not an assertion about the
        // FM transmitter's occupied RF bandwidth. The SSB listener sees the
        // recovered Matrix audio above the FM downlink carrier. FM-D moves
        // the emitted tone below the ordinary Matrix audio center; keep that
        // RF-side translation explicit in the plotted range.
        const double center=mode.downlink_hz+(mode.matrix_fm_audio()?
            profile.transmit_audio_center_hz()+matrix::fm::translation_hz:0.);
        return {SatellitePlacementKind::inside,center+tones.low_hz,center+tones.high_hz};
    }
    if(mode.matrix_receive_only()||!(mode.uplink_hz>0&&mode.bandwidth_hz>0)||
       !std::isfinite(offset)||!std::isfinite(profile.transmit_audio_center_hz())||
       !std::isfinite(matrix_tx_trim_hz(mode,settings))||!profile.tone_samples())return {};

    // The keyed DATA can occupy any position in the profile. Include a
    // conservative half-slot or first-null skirt, and the full hopping
    // range. The true emission mask depends on the transmitter and envelope.
    const double skirt=std::max(profile.tone_spacing_hz()/2,profile.fsk_rate_hz());
    const auto tones=satellite_tone_range(profile);
    double low=tones.low_hz-skirt,high=tones.high_hz+skirt;
    // LSB reverses the audio spectrum at RF. The radio dial compensates
    // satellite_audio_hz(), so an explicitly shifted audio center matters.
    const double audio_center=profile.transmit_audio_center_hz()-satellite_audio_hz(mode.uplink_hz+offset);
    const double center=mode.uplink_hz+offset+matrix_tx_trim_hz(mode,settings);
    if(mode.inverting) {const double old_low=low;low=-high;high=-old_low;}
    low+=center+(mode.inverting?-audio_center:audio_center);
    high+=center+(mode.inverting?-audio_center:audio_center);
    if(profile.fhss.enabled()) {
        if(profile.fhss.shifts_hz.empty()||std::ranges::any_of(profile.fhss.shifts_hz,
            [](double hz){return !std::isfinite(hz);}))return {};
        const auto [first,last]=std::minmax_element(profile.fhss.shifts_hz.begin(),profile.fhss.shifts_hz.end());
        // FHSS entries are absolute RF dial frequencies. Translate them
        // relative to the untrimmed nominal dial, retaining the audio IF.
        const double nominal_dial=mode.uplink_hz+offset+
            (mode.inverting?1.:-1.)*satellite_audio_hz(mode.uplink_hz+offset);
        low+=*first-nominal_dial;high+=*last-nominal_dial;
    }
    if(!(std::isfinite(low)&&std::isfinite(high)&&low<=high))return {};
    using K=SatellitePlacementKind;
    if(mode.norad==43700) {
        const auto band=satellite::qo100_window(low,high,satellite::Qo100Emission::digital);
        if(band==satellite::Qo100Window::narrow)return {K::qo100_narrow,low,high};
        if(band==satellite::Qo100Window::wide)return {K::qo100_wide,low,high};
        return {K::qo100_outside,low,high};
    }
    const double bottom=mode.uplink_hz-mode.bandwidth_hz/2;
    const double top=mode.uplink_hz+mode.bandwidth_hz/2;
    if(low>=bottom&&high<=top)return {K::inside,low,high};
    // A cold FUNcube passband may move up by up to 15 kHz. Only report
    // possible admission where some single shift accommodates the whole
    // allocation. Its actual temperature and passband are unknown.
    const double shift=std::max(0.,high-top);
    if(shift<=satellite::cold_uplink_shift_hz(mode.norad)&&low>=bottom+shift)
        return {K::thermal_only,low,high};
    return {K::relay_edge,low,high};
}
SatelliteDials satellite_dials(const satellite::Mode& mode,double offset,const SatelliteSettings& settings,
                               double rate) {
    const auto* chain=mode.norad==43700&&settings.qo100?&*settings.qo100:nullptr;
    const double q=1-rate/299792.458;
    const double rx=(mode.downlink_hz+(mode.inverting?-offset:offset)+matrix_rx_trim_hz(mode,settings))*q-
                    (chain?chain->rx_lo_hz:0.);
    const double tx=(mode.uplink_hz+offset+matrix_tx_trim_hz(mode,settings))/q-(chain?chain->tx_lo_hz:0.);
    const auto center=satellite_audio_hz(mode.uplink_hz+offset);
    // Tune below the fixed FM downlink carrier by the same translation
    // used at the exciter. The returned upper sideband then falls on the
    // ordinary Matrix decoder grid without moving the uplink carrier.
    const double rx_frequency=rx+(mode.matrix_fm_audio()?matrix::fm::translation_hz:-center);
    const double rx_dial=std::round(rx_frequency);
    const double tx_dial=mode.matrix_receive_only()?0.:
        std::round(tx+(mode.matrix_fm_audio()?0.:(mode.inverting?1:-1)*center));
    return {rx_dial,tx_dial,q>0&&std::isfinite(q)&&satellite::civ_dial_hz(rx_dial)&&
            (mode.matrix_receive_only()||satellite::civ_dial_hz(tx_dial)),rx_frequency};
}
double satellite_drive_watts(const satellite::Mode& mode,const satellite::Position& up,
                             const SatelliteSettings& settings,double offset) {
    if(mode.matrix_receive_only()||!(mode.uplink_hz>0))return 0.;
    if(mode.norad==43700&&settings.automatic_power)return 0.;
    if(mode.matrix_fm()&&!satellite_channel_in_passband(mode,offset,settings))return 0.;
    if((settings.automatic_power||mode.matrix_fm())&&!satellite_in_bands(mode,settings.bands))return 0.;
    // Select the profile on the satellite RF band. A converter can place
    // the exciter on another band, with a different full-scale setting.
    const auto ramp=mode.matrix_fm()?satellite::PowerRamp::flat50:satellite::PowerRamp::matrix;
    satellite::TxPower power{settings.watts,settings.auto_scale};
    if(mode.geostationary()&&power.automatic())power.watts=satellite::geo_default_watts;
    const double watts=satellite::power_watts(power,mode.uplink_hz,up.elevation_deg,ramp);
    if(!settings.automatic_power)return watts;
    const auto dials=satellite_dials(mode,offset,settings,up.range_rate_km_s);
    return dials.supported?satellite::ic7100_planned_watts(dials.tx_hz,watts,power):0.;
}
namespace {
matrix::AveragePower target_courtesy(const satellite::Mode& mode,const SatelliteSettings& settings) {
    using matrix::AveragePower;
    if(mode.matrix_fm())return AveragePower::full;
    // AO-7 avoidance is a scheduling decision. Only a deliberate FO-29
    // target uses a reduced envelope in this mode, regardless of overlap.
    if(settings.avoid_fragile)return mode.norad==24278?AveragePower::voice:AveragePower::full;
    if(settings.automatic_courtesy&&satellite::power_sensitive(mode))return AveragePower::voice;
    return settings.courtesy;
}
}
satellite::RelayBudget satellite_budget(const satellite::Mode& mode,const satellite::Position& up,
                    const satellite::Position& down,SatelliteSettings settings,double offset,
                    double rx_upper_elevation_deg) {
    settings.courtesy=target_courtesy(mode,settings);
    return path_budget(mode,up,down,settings,satellite_drive_watts(mode,up,settings,offset),
                       rx_upper_elevation_deg);
}
double satellite_cn0(const satellite::Mode& mode,const satellite::Position& up,
                     const satellite::Position& down,SatelliteSettings settings,double rx_improvement_db) {
    return satellite_budget(mode,up,down,settings).with_rx_improvement(rx_improvement_db);
}
double satellite_airtime(const matrix::Profile& p,std::size_t payload_words,unsigned repeats,
                         unsigned quiet_slots,std::uint64_t first_ordinal) {
    if(!payload_words||payload_words>matrix::private_train_limit||repeats>matrix::max_acquisition_repeats||
       !matrix::valid_quiet_slots(quiet_slots))
        throw std::invalid_argument("Invalid Matrix satellite train length");
    const auto preamble=repeats?repeats*(matrix::acquisition_words().size()+quiet_slots):0;
    const auto samples=p.word_offset(first_ordinal,payload_words+preamble);
    return static_cast<double>(samples)/p.iq_rate_hz();
}
SatelliteLink satellite_link(const satellite::Mode& mode,const satellite::Position& up,
                             const satellite::Position& down,SatelliteSettings settings,double offset) {
    SatelliteLink result;
    // Retain the spacecraft even on a failed preview. The same quote can
    // later be evaluated with a different receiver sensitivity.
    result.plan.profile.satellite_channel=matrix::SatelliteChannel::scheduled(mode.norad);
    result.courtesy=settings.courtesy=target_courtesy(mode,settings);
    if(mode.matrix_receive_only()) {
        result.cn0_db_hz=result.relay.cn0_db_hz;
        result.plan.limit="Receive-only target has no Matrix relay.";
        return result;
    }
    result.effective_watts=satellite_drive_watts(mode,up,settings,offset);
    result.relay=path_budget(mode,up,down,settings,result.effective_watts);
    result.cn0_db_hz=result.relay.cn0_db_hz;
    if(!std::isfinite(result.cn0_db_hz)) {
        result.plan.limit=result.relay.fm_repeater?"Uplink below the modeled FM capture threshold.":
            result.effective_watts>0?"Both stations must have a visible satellite path.":"Transmit power is unavailable.";
        return result;
    }
    auto& in=result.inputs;
    in=satellite_inputs(mode.uplink_hz+offset,settings.margin_db,mode.matrix_fm_audio());
    if(settings.fill_pass||(mode.norad==43700&&settings.qo100))in.mfsk_min_depth=satellite_page_depth;
    in.interruption=matrix_interruption(mode,settings.gap_seconds);
    if(!mode.geostationary())in.interruption.minimum_word_seconds=settings.minimum_word_seconds;
    if(!mode.geostationary())result.shared_cn0_db_hz=settings.shared_cn0_db_hz;
    in.transmit_dbm=30+10*std::log10(result.effective_watts);
    // The system temperature has already been charged. Use the default Matrix
    // reference noise density only to express this C/N0 as an equivalent loss.
    // Reference the original watts so the Console cannot compensate by
    // raising calibrated drive, and the mean-power cost is included once.
    result.path_loss_db=in.path_loss_db=std::ceil(in.transmit_dbm-in.noise_dbm_hz-result.cn0_db_hz);
    if(mode.norad==43700&&settings.qo100) {
        const auto limits=qo100_limits(settings.qo100->reference);
        if(!limits) {
            result.plan.limit="QO-100 needs a verified whole-link frequency bound. See Pass and radio.";
            return result;
        }
        in.receive_tuned_rf_error_hz=limits->residual_hz;
        in.carrier_slew_hz_per_second=limits->slew_hz_s;
    }
    quote_plan(result);
    return result;
}
namespace {
// Map and broadcast use the same enclosing sphere for zero-height WGS-84
// sites. Do not infer a fixed listener's Doppler from this virtual path.
struct ReferenceFootprint {
    static constexpr double radius=6400.,rad=std::numbers::pi/180.;
    double altitude;
    double angle(double elevation_deg) const {
        const double e=elevation_deg*rad;
        return std::acos(radius*std::cos(e)/(radius+altitude))-e;
    }
    satellite::Position path(double theta) const {
        const double vertical=(radius+altitude)*std::cos(theta)-radius;
        const double horizontal=(radius+altitude)*std::sin(theta);
        satellite::Position p{};
        p.altitude_km=altitude;
        p.elevation_deg=std::atan2(vertical,horizontal)/rad;
        p.range_km=std::hypot(vertical,horizontal);
        return p;
    }
};
}
std::optional<satellite::Position> broadcast_downlink(double altitude_km,double fraction) {
    if(!(altitude_km>0&&altitude_km<=100000.&&fraction>0&&fraction<=1.))return {};
    const ReferenceFootprint footprint{altitude_km};
    // Cap area is 2πR²(1−cos θ). Halving the angular radius would cover
    // only about a quarter of the visible ground at LEO altitudes.
    return footprint.path(std::acos(1.-fraction*(1.-std::cos(footprint.angle(5.)))));
}
double satellite_coverage_rad(const satellite::Mode& mode,double altitude_km,
                              SatelliteSettings settings,double offset) {
    // Map rings compare equal stations. The separately chosen destination
    // antenna is independent of this reference footprint.
    settings.peer_gain_db.reset();
    settings.automatic_rx_antenna=settings.automatic_tx_antenna;
    settings.indoor_loss_db=0;
    if(mode.matrix_fm()) {
        if(offset!=0.||!satellite_in_bands(mode,settings.bands)||
           !(altitude_km>0&&altitude_km<=100000.)||!settings.health.relay)return 0;
    } else if(mode.matrix_receive_only()||!satellite_in_bands(mode,settings.bands)||
       !(std::abs(offset)<mode.bandwidth_hz*.5)||
       !(altitude_km>0&&altitude_km<=100000.)||!settings.health.relay)return 0;

    const ReferenceFootprint footprint{altitude_km};
    double outer=footprint.angle(5.);
    const auto watts=[&](double angle) {
        return satellite_drive_watts(mode,footprint.path(angle),settings,offset);
    };
    const bool vertical=settings.automatic_tx_antenna&&!mode.geostationary();
    const auto fits=[&](double angle,double drive,double upper,double outer_bound=-1.) {
        if(!(drive>0))return false;
        auto budget=settings;
        budget.automatic_power=false;
        budget.watts=drive;
        const auto p=footprint.path(angle);
        if(vertical&&outer_bound>=0.) {
            // Optimistic bound only. The inner end has the shortest range
            // but the OUTER end has the smallest vertical-pattern loss.
            budget.automatic_tx_antenna=budget.automatic_rx_antenna=false;
            budget.gain_db-=satellite::installed_loss_db(footprint.path(outer_bound).elevation_deg);
        }
        try {
            auto link=satellite_link(mode,p,p,budget,offset);
            if(upper>drive&&!link.plan.fits&&std::isfinite(link.cn0_db_hz)) {
                // Bound an interval, including any USB steps. Its best
                // equivalent loss uses the shortest path and least drive
                // (least compression). Price that loss at the largest PEP.
                // Only an actual point can establish a usable boundary.
                const double gain=10.*std::log10(upper/drive);
                link.inputs.transmit_dbm+=gain;
                link.cn0_db_hz+=gain;
                link.effective_watts=upper;
                quote_plan(link);
            }
            return link.plan.fits;
        } catch(const std::invalid_argument&) {
            // A quote outside the planner's range cannot stop radio tracking.
            return false;
        }
    };
    const double edge=watts(outer);
    if(fits(outer,edge,edge))return outer;
    // Within each elevation band the drive is monotone, but the overall
    // curve turns twice. Search from the outside, retaining possible fits
    // on both sides of a power step or a rounded link loss.
    const auto search=[&](auto&& self,double low,double high,int steps)->double {
        const auto a=watts(low),b=watts(high);
        if(!steps)return fits(low,a,a)?low:0.;
        if(!fits(low,std::min(a,b),std::max(a,b),high))return 0.;
        // A vertical can have a usable annulus with an unusable center.
        // Bisect monotonically only for the calibrated flat-gain case.
        if(a==b&&!vertical) {
            while(steps--) {
                const double mid=(low+high)*.5;
                if(fits(mid,a,a))low=mid;else high=mid;
            }
            return low;
        }
        const double mid=(low+high)*.5;
        if(const auto found=self(self,mid,high,steps-1);found>0)return found;
        return self(self,low,mid,steps-1);
    };
    if(settings.watts==0&&!mode.matrix_fm()&&!mode.geostationary()) {
        for(const auto boundary:satellite::power_boundaries_deg) {
            const double inner=footprint.angle(boundary);
            if(const auto found=search(search,inner,outer,16);found>0)return found;
            outer=inner;
        }
    }
    return search(search,0.,outer,16);
}
SatelliteLink detail::sensitivity_quote(SatelliteLink quote,double rx_improvement_db) {
    if(!(std::isfinite(quote.cn0_db_hz)&&std::isfinite(rx_improvement_db)&&rx_improvement_db>=0))
        throw std::invalid_argument("Invalid satellite sensitivity comparison");
    quote.cn0_db_hz=quote.relay.with_rx_improvement(rx_improvement_db);
    quote.path_loss_db=quote.inputs.path_loss_db=
        std::ceil(quote.inputs.transmit_dbm-quote.inputs.noise_dbm_hz-quote.cn0_db_hz);
    if(quote.path_loss_db<0||quote.path_loss_db>matrix::max_link_path_loss_db) {
        const auto channel=quote.plan.profile.satellite_channel;
        quote.plan={};
        quote.plan.profile.satellite_channel=channel;
        quote.plan.limit="Sensitivity comparison exceeds the supported link range.";
        quote.ten_seconds=0;
        return quote;
    }
    quote_plan(quote);
    return quote;
}
std::optional<double> satellite_15hz_seconds(const SatelliteLink& quote) {
    if(quote.relay.fm_repeater||quote.shared_cn0_db_hz||quote.inputs.interruption!=matrix::Interruption{}||!quote.plan.fits||
       quote.plan.profile.tone_spacing_hz()<=15.625||!quote.inputs.carrier_hz)return {};
    matrix::LinkPlan plan;
    try {
        auto inputs=quote.inputs;
        inputs.mfsk_min_depth=1;
        plan=cached_plan(inputs,matrix::Waveform::mid_15);
    } catch(const std::invalid_argument&) {
        // An unavailable comparison must never interrupt the active survey.
        return {};
    }
    const auto& p=plan.profile;
    if(!plan.fits||p.tone_spacing_hz()!=15.625||plan.margin_db<quote.inputs.reserve_db)return {};
    return satellite_airtime(p,1,p.wide_eme_capture&&p.eme_rolling_waveform()?plan.recommended_lead_in_repeats:0);
}
}
