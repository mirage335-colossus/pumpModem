#include "../src/gui/matrix/satellite_transfer.hpp"
#include "../src/matrix/tone_observation.hpp"
#include "datapump/matrix/fm.hpp"
#include "datapump/satellite/uplink.hpp"
#include "datapump/satellite/traffic.hpp"
#include "datapump/satellite/region.hpp"
#include "datapump/satellite/simulation.hpp"
#include "datapump/satellite/illumination.hpp"
#include "datapump/satellite/ao73.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>
using namespace datapump;
using namespace datapump::satellite;
using namespace datapump::gui::matrix_ui;
namespace {
void require(bool ok,const char* msg) {if(!ok)throw std::runtime_error(msg);}
// Keep fixed RF, threshold and calendar comparisons on the original
// continuous reference. Separate fixtures exercise automatic relay gaps.
SatelliteSettings continuous(SatelliteSettings s) {s.gap_seconds=0.;return s;}
// Independent geographic samples on the mean-Earth map circle.
Site circle_site(Site center,double miles,double bearing) {
    constexpr double rad=std::numbers::pi/180.;
    const double lat=center.latitude_deg*rad,lon=center.longitude_deg*rad;
    const double distance=miles*1.609344/6371.0088;
    const double lat2=std::asin(std::sin(lat)*std::cos(distance)+
        std::cos(lat)*std::sin(distance)*std::cos(bearing));
    const double lon2=lon+std::atan2(std::sin(bearing)*std::sin(distance)*std::cos(lat),
        std::cos(distance)-std::sin(lat)*std::sin(lat2));
    return {lat2/rad,std::remainder(lon2/rad,360.),center.altitude_m};
}
void reception_area() {
    const auto elements=builtin_elements().at(44909);
    const Orbit orbit(elements.line1,elements.line2);
    const Site station{30.5129,-97.8187,0};
    constexpr double now=1797778980.-1200;
    const auto passes=predict_common_passes(orbit,station,station,now,2400.);
    const auto high=next_excellent_pass(passes,now,45);
    require(high.has_value(),"missing reception-area pass");
    SatelliteOpportunity point{0,*high,0,{}};
    const SatelliteSettings settings{40,12,8};
    for(const auto kind:{SatelliteSchedule::simulated,SatelliteSchedule::conditional}) {
        const auto original=plan_transfer(orbit,point,station,station,settings,now,1,1,{},kind);
        auto zero=point;zero.reception_radius_miles=0;
        const auto same=plan_transfer(orbit,zero,station,station,settings,now,1,1,{},kind);
        require(original&&same&&same->opening==original->opening&&
                same->link.cn0_db_hz==original->link.cn0_db_hz,
                "zero reception radius changed the point forecast");
        auto region=point;
        region.reception_radius_miles=25;
        region.launch_slack_seconds=15;
        const auto plan=plan_transfer(orbit,region,station,station,settings,now,1,1,{},kind);
        const auto assessment=assess_transfer(orbit,region,station,station,settings,now,1,1,{},kind);
        require(plan&&assessment.transfer&&assessment.transfer->opening==plan->opening&&
                !assessment.sensitivity_deficit_db,"small reception area failed or assessment disagreed");
        require(plan->latest_end_utc==plan->end_utc+
                (kind==SatelliteSchedule::conditional?15.:0.),"area lost launch slack");
        // Check the conservative quote against actual WGS-84 positions on
        // the circle throughout the emitted train and conditional launch slack.
        auto fixed=settings;
        fixed.automatic_power=false;
        fixed.watts=plan->link.effective_watts;
        for(int ti=0;ti<=32;++ti) {
            const double t=plan->start_utc+(plan->latest_end_utc-plan->start_utc)*ti/32.;
            const auto up=orbit.at(t,station);
            require(up&&up->elevation_deg>=5.,"scheduled train lost transmitter visibility");
            for(int ai=0;ai<16;++ai) {
                const auto site=circle_site(station,25,2*std::numbers::pi*ai/16.);
                const auto down=orbit.at(t,site);
                require(down&&down->elevation_deg>=5.,"scheduled train lost a reception-area edge");
                const double cn0=satellite_cn0(catalog()[0],*up,*down,fixed);
                require(cn0+.05>=plan->link.cn0_db_hz,"regional quote exceeded an edge link");
            }
        }
        // Near the end of this pass a point is still usable, but a
        // 500-mile disk cannot keep its far edge above the horizon.
        auto edge=point;
        const double late=high->end_utc-90;
        edge.window={late,high->end_utc,late,10,false};
        edge.prefer_current=true;
        const auto center=plan_transfer(orbit,edge,station,station,settings,late,1,1,{},kind);
        edge.reception_radius_miles=500;
        require(center&&!plan_transfer(orbit,edge,station,station,settings,late,1,1,{},kind),
                "reachable center admitted an invisible reception-area edge");
    }
}
void test() {
    const auto elements=builtin_elements().at(44909);
    Orbit orbit(elements.line1,elements.line2);
    const double t=orbit.epoch_utc();
    const Site station{30.2672,-97.7431},peer{33,-97.7};
    const auto passes=predict_common_passes(orbit,station,peer,t);
    const auto high=next_excellent_pass(passes,t,45);
    require(high&&high->peak_utc>t,"missing Texas forecast");
    const SatelliteOpportunity window{0,*high,0,{}};
    const SatelliteSettings settings{40,12,8};
    auto attempt=plan_transfer(orbit,window,station,peer,settings,t,6,2);
    require(attempt&&attempt->start_utc>t&&attempt->end_utc<=high->end_utc,"missing scheduled train");
    require(attempt->end_utc-attempt->start_utc>=attempt->link.ten_seconds,"missing payload duration");
    auto shifted=settings;
    shifted.orbit_scenario=OrbitScenario::early;
    const auto stressed_orbit=plan_transfer(orbit,window,station,peer,shifted,t,6,2);
    require(stressed_orbit&&stressed_orbit->start_utc==attempt->start_utc&&stressed_orbit->end_utc==attempt->end_utc&&
            stressed_orbit->link.cn0_db_hz==attempt->link.cn0_db_hz&&stressed_orbit->frequencies.size()>=2&&
            stressed_orbit->frequencies.front().hz!=stressed_orbit->frequencies.back().hz,
            "simulated orbit leaked into planning or omitted the changing physical residual");
    auto regional=window;
    regional.radius_miles=25;
    auto displaced=plan_transfer(orbit,regional,station,peer,settings,t,6,2);
    require(displaced&&displaced->start_utc==attempt->start_utc&&displaced->end_utc==attempt->end_utc&&
            std::abs(displaced->residual_hz-attempt->residual_hz)>1,
            "regional displacement did not affect physical tuning or leaked into planning");
    for(const auto* train:{&*attempt,&*displaced}) {
        const auto& knots=train->frequencies;
        require(knots.size()>=2&&std::abs(knots.front().hz-knots.back().hz)>1.e-5,
                "aging elements or site uncertainty frozen at midpoint");
        const auto actual=simulated_station(station,train==&*attempt?0:25);
        for(const auto& knot:knots) {
            const double at=train->start_utc+knot.seconds;
            const auto error=simulated_orbit_error(orbit,at,OrbitScenario::standard);
            const auto du=adjusted_position(orbit,at,actual,error)->range_rate_km_s-orbit.at(at,station)->range_rate_km_s;
            const auto dd=adjusted_position(orbit,at,peer,error)->range_rate_km_s-orbit.at(at,peer)->range_rate_km_s;
            const auto& relay=catalog()[0];
            const auto expect=(du*relay.uplink_hz-dd*(relay.downlink_hz-2600))/299792.458;
            require(std::abs(knot.hz+train->residual_hz-expect)<1.e-6,
                    "two-leg simulated drift counted twice or inverted incorrectly");
        }
    }
    require(attempt->opening==matrix::utc_data_start_at_or_after(attempt->opening,attempt->link.plan.profile),
        "start not on waveform calendar");
    // Live launch slack is reserved around culmination and must remain inside
    // the same predicted pass. Simulation keeps its original timing.
    auto delayed_window=window;
    delayed_window.launch_slack_seconds=20;
    const auto live=plan_transfer(orbit,delayed_window,station,peer,settings,t,6,2,{},SatelliteSchedule::conditional);
    require(live&&live->latest_end_utc==live->end_utc+20&&live->start_utc>=high->start_utc&&
            live->latest_end_utc<=high->end_utc,"live launch slack not reserved");
    const auto sim_slack=plan_transfer(orbit,delayed_window,station,peer,settings,t,6,2);
    require(sim_slack&&sim_slack->opening==attempt->opening&&sim_slack->end_utc==attempt->end_utc,
            "live launch slack changed simulation");
    // A visible pass can begin immediately when the full train fits.
    // The default continues to aim around culmination.
    const double during=high->peak_utc-120.;
    require(during>high->start_utc,"fixture needs a sufficiently long rising pass");
    auto current_window=window;
    current_window.prefer_current=true;
    current_window.launch_slack_seconds=15;
    auto centered_window=current_window;
    centered_window.prefer_current=false;
    for(const auto kind:{SatelliteSchedule::simulated,SatelliteSchedule::conditional}) {
        const auto centered=plan_transfer(orbit,centered_window,station,peer,settings,during,6,2,{},kind);
        const auto current=plan_transfer(orbit,current_window,station,peer,settings,during,6,2,{},kind);
        require(centered&&current&&current->start_utc>=during&&
                current->start_utc-during<=std::chrono::duration<double>(
                    current->link.plan.profile.utc_opening_period()).count()+.001&&
                current->start_utc<centered->start_utc,"visible pass did not use earliest opening");
        const auto before=plan_transfer(orbit,current_window,station,peer,settings,t,6,2,{},kind);
        const auto future=plan_transfer(orbit,centered_window,station,peer,settings,t,6,2,{},kind);
        require(before&&future&&before->opening==future->opening,"future pass changed with current preference");
    }
    require(!plan_transfer(orbit,current_window,station,peer,settings,high->end_utc-.01,6,2),
            "current preference ignored loss of signal");
    current_window.launch_slack_seconds=high->end_utc-during+1;
    require(!plan_transfer(orbit,current_window,station,peer,settings,during,6,2,{},SatelliteSchedule::conditional),
            "current preference ignored launch slack");
    current_window.launch_slack_seconds=0;
    require(!plan_transfer(orbit,current_window,station,{-30,82},settings,during,6,2),
            "current preference ignored remote horizon");
    delayed_window.launch_slack_seconds=high->end_utc-high->start_utc+1;
    require(!plan_transfer(orbit,delayed_window,station,peer,settings,t,6,2,{},SatelliteSchedule::conditional),
            "launch slack exceeded the pass");
    delayed_window.launch_slack_seconds=std::numeric_limits<double>::quiet_NaN();
    require(!plan_transfer(orbit,delayed_window,station,peer,settings,t,6,2,{},SatelliteSchedule::conditional),
            "invalid launch slack accepted");
    require(!plan_transfer(orbit,window,station,peer,settings,high->end_utc-.01,6,2),"crossed loss of signal");
    require(!plan_transfer(orbit,window,station,peer,settings,t,10000,2),"very long payload fitted");
    require(!plan_transfer(orbit,window,station,{-30,82},settings,t,6,2),"ignored remote horizon");
    require(!plan_transfer(orbit,window,station,peer,{.000001,-12,30},t,6,2),"ignored weak link");
    auto off_band=window;
    off_band.offset=50000;
    require(!plan_transfer(orbit,off_band,station,peer,settings,t,6,2),"outside relay passband");
    matrix::Simulation sim;
    apply_transfer(sim,*attempt);
    require(sim.scheduled_data_utc==attempt->opening&&sim.path_gains_from_data&&!sim.path_gains.empty()&&
        sim.path_gains.size()<=64&&std::isfinite(sim.block_en0_db),"missing physical settings");
    double end=0;
    for(const auto& g:sim.path_gains) {
        require(std::abs(g.interval.start_seconds-end)<1e-8&&g.gain_db&&std::isfinite(*g.gain_db),"bad path levels");
        end+=g.interval.duration_seconds;
    }
    require(std::abs(end-(attempt->end_utc-attempt->start_utc))<1e-5,"missing path history");
    // Move the predicted pass two thousand seconds early. The forecast
    // still places both stations in view, but the independent scene cannot.
    auto wrong=window;
    constexpr double shift=2000;
    wrong.correction={shift,0,t};
    wrong.window.start_utc-=shift;wrong.window.peak_utc-=shift;wrong.window.end_utc-=shift;
    auto stale=plan_transfer(orbit,wrong,station,peer,settings,t-shift,6,2);
    require(bool(stale),"incorrect forecast could not be tested");
    for(const auto& g:stale->gains)require(!g.gain_db,"prediction supplied its own physical truth");

    // Exercise an actual common window, not just the instantaneous peak.
    const Site cedar{30.5129,-97.8187,0},nearby{27.5129,-97.8187,0};
    constexpr double now=1797778980.-1200;
    const auto windows=predict_common_passes(orbit,cedar,nearby,now,2400.);
    require(windows.size()==1,"missing Cedar Park common window");
    const SatelliteOpportunity rs{0,windows.front(),0,{},5};
    // Both ends can see the relay. The far downlink, not the horizon,
    // is what prevents a 15 dB reserve throughout this larger region.
    // A 4 W station can still cover the disk with a 13 dB reserve.
    const auto regional_windows=predict_common_passes(orbit,cedar,nearby,now,2400.,{},5.,1000);
    require(regional_windows.size()==1&&regional_windows.front().peak_elevation_deg>20,
            "lost the common reception window");
    auto point=rs;point.launch_slack_seconds=15;
    auto area=point;area.window=regional_windows.front();area.reception_radius_miles=1000;
    constexpr auto conditional=SatelliteSchedule::conditional;
    const auto center=plan_transfer(orbit,point,cedar,nearby,continuous({2.5,0,15}),now,1,1,{},conditional);
    const auto shortfall=assess_transfer(orbit,area,cedar,nearby,continuous({2.5,0,15}),now,1,1,{},conditional);
    const auto stronger=assess_transfer(orbit,area,cedar,nearby,continuous({4,0,15}),now,1,1,{},conditional);
    const auto lower=plan_transfer(orbit,area,cedar,nearby,continuous({4,0,13}),now,1,matrix::satellite_quiet_slots,{},conditional);
    require(center&&!shortfall.transfer&&shortfall.sensitivity_deficit_db==4.&&
            !stronger.transfer&&stronger.sensitivity_deficit_db==2.&&
            lower&&lower->link.plan.margin_db>=13&&lower->latest_end_utc<area.window.end_utc,
            "reception-area reserve ignored or attributed to the horizon");
    require(!live_path_fits(orbit,*center,{},cedar,nearby,1000,continuous({2.5,0,15}),center->start_utc)&&
            live_path_fits(orbit,*lower,{},cedar,nearby,1000,continuous({4,0,13}),lower->start_utc),
            "live launch admitted a center-only profile or rejected the regional profile");
    // This long high-reserve profile uses the full aperture. The
    // declared-channel replay below requires the six-window search
    // on the shorter waveforms.
    const auto bank=plan_transfer(orbit,rs,cedar,nearby,continuous({1,6,24}),now,1,1);
    require(bank&&bank->payload_words==1&&bank->link.plan.profile.coded_mfsk&&
            bank->link.plan.profile.position_count()==32&&
            bank->link.plan.search.mfsk_windows()==1&&bank->link.plan.profile.copies==11&&
            bank->link.plan.profile.mfsk_interleave_depth()==7&&
            bank->link.plan.profile.fsk_rate_hz()==6.25&&bank->link.plan.profile.mfsk_looks==10&&
            bank->link.plan.margin_db>=24&&std::abs(bank->end_utc-bank->start_utc-56.32)<1.e-5&&
            std::abs(bank->end_utc-bank->start_utc-bank->link.plan.word_seconds)<1.e-6,
            "guarded one-word calendar missing from satellite transfer");
    matrix::Simulation signal;
    apply_transfer(signal,*bank);
    require(signal.scheduled_data_utc==bank->opening&&signal.path_gains.size()==12&&
            std::abs(signal.common_doppler_hz-7.55563)<.01,
            "guarded calendar lost path levels or independent Doppler residual");

    const auto available=assess_transfer(orbit,rs,cedar,nearby,continuous({1,6,24}),now,1,1);
    require(available.transfer&&!available.sensitivity_deficit_db&&
            available.failure==SatellitePassAssessment::none&&
            available.transfer->opening==bank->opening&&
            available.transfer->end_utc==bank->end_utc,
            "pass assessment disagreed with the real transfer planner");
    const auto weak=assess_transfer(orbit,rs,cedar,nearby,continuous({2.5,0,22}),now,1,1);
    require(!weak.transfer&&weak.sensitivity_deficit_db&&
            *weak.sensitivity_deficit_db>0&&*weak.sensitivity_deficit_db<13,
            "weak whole-pass margin did not produce a bounded sensitivity deficit");
    require(!assess_transfer(orbit,rs,cedar,nearby,{40,3,13},now,10000,2).sensitivity_deficit_db,
            "unaccommodated message duration was mislabeled sensitivity");
    const auto absent=assess_transfer(orbit,rs,cedar,{-30,82},{40,0,13},now,1,1);
    require(!absent.transfer&&!absent.sensitivity_deficit_db&&
            absent.failure==SatellitePassAssessment::no_path,
            "missing remote visibility was mislabeled sensitivity");
    auto outside=rs;
    outside.offset=catalog()[0].bandwidth_hz;
    const auto unsupported=assess_transfer(orbit,outside,cedar,nearby,{40,0,13},now,1,1);
    require(!unsupported.transfer&&!unsupported.sensitivity_deficit_db&&
            unsupported.failure==SatellitePassAssessment::off_band,
            "off-band carrier was mislabeled sensitivity");
    outside.offset=catalog()[0].bandwidth_hz*.5-100.;
    SatelliteSettings trimmed_edge{40,3,13};
    trimmed_edge.trims.set(catalog()[0],{{},125.});
    require(assess_transfer(orbit,outside,cedar,nearby,trimmed_edge,now,1,1).failure==
            SatellitePassAssessment::off_band&&
            !plan_transfer(orbit,outside,cedar,nearby,trimmed_edge,now,1,1),
            "a physical TX correction moved a scheduled carrier outside the relay");
    const auto expired=assess_transfer(orbit,rs,cedar,nearby,{40,0,13},rs.window.end_utc,1,1);
    require(!expired.transfer&&!expired.sensitivity_deficit_db&&
            expired.failure==SatellitePassAssessment::no_path,
            "completed pass was mislabeled sensitivity");

    SatelliteSettings controlled{40,3,13,NoiseEnvironment::typical,true};
    const double fixed=satellite_pass_watts(orbit,rs,cedar,controlled,now);
    // Independently reconstruct the nominal RS-44 demand from the reference
    // 122.99 dB slope, 5 W shared RF and 3 dB polarization allowance.
    require(fixed==29,"RS-44 Auto retained an obsolete input target or EIRP ceiling");
    double peak_demand=0;
    for(int k=0;k<=128;++k) {
        const double at=rs.window.start_utc+.25+
            (rs.window.end_utc-rs.window.start_utc-.5)*k/128.;
        const auto up=orbit.at(at,cedar);
        require(up&&fixed<=uplink_watts(catalog()[0],*up,40,3),
                "frozen pass power exceeds a later illumination target");
        const double loss=free_space_loss_db(catalog()[0].uplink_hz,up->range_km);
        peak_demand=std::max(peak_demand,fixed*std::pow(10.,(3.-loss-3.+122.98970004336)/10.)/5.);
    }
    require(peak_demand<=.2&&peak_demand*(fixed+.5)/fixed>.2,
            "frozen drive missed the highest VHF step within 20% nominal demand");
    // Artificial close range isolates the minimum RF steps. No catalog
    // trajectory or shared amplifier rating is inferred from this case.
    const Position close{0,0,100,0,90,100,0};
    const auto omni=continuous({40,0,13,NoiseEnvironment::typical,true});
    require(satellite_drive_watts(catalog()[0],close,omni)==2&&
            satellite_drive_watts(catalog()[1],close,omni)==1.75&&
            satellite_drive_watts(catalog()[4],close,omni)==.35,
            "Matrix Auto lost the VHF, UHF or AO-7 B floor");
    // Keep the original 2.5 W sensitivity experiment at the same drive.
    const auto limited=continuous({2.5,0,13,NoiseEnvironment::typical,true});
    const auto nominal=assess_transfer(orbit,rs,cedar,nearby,limited,now,1,1);
    require(nominal.transfer&&!nominal.sensitivity_deficit_db&&
            nominal.transfer->link.effective_watts==2.5&&
            nominal.transfer->link.plan.profile.mfsk_interleave_depth()>1&&
            std::abs(nominal.transfer->end_utc-nominal.transfer->start_utc-16.384)<1.e-5&&
            nominal.transfer->end_utc<=nominal.transfer->latest_end_utc,
            "automatic common pass lost modeled linear amplification");
    // Same geometry, 13 dB reserve and an explicit station limit.
    // The unresolved gain can change eligibility and the whole train.
    struct GainCase {double gain,duration,deficit;};
    for(const auto [gain,duration,deficit]:{GainCase{-10.,0.,4.5},GainCase{-6.,0.,.5},
            GainCase{-5.,112.64,0.},GainCase{7.,2.048,0.},GainCase{10.,2.048,0.}}) {
        auto choice=limited;
        choice.relay_model.gain_delta_db=gain;
        auto unrestricted=controlled;
        unrestricted.relay_model=choice.relay_model;
        require(satellite_pass_watts(orbit,rs,cedar,unrestricted,now)==fixed,
                "a simulated gain hypothesis changed Auto drive");
        const auto forecast=assess_transfer(orbit,rs,cedar,nearby,choice,now,1,1);
        const auto& train=forecast.transfer;
        require(satellite_pass_watts(orbit,rs,cedar,choice,now)==2.5&&
                (duration?(train&&train->link.effective_watts==2.5&&
                  train->link.plan.profile.mfsk_interleave_depth()>1&&
                  std::abs(train->end_utc-train->start_utc-duration)<1.e-5&&
                  train->end_utc<=train->latest_end_utc&&
                  !train->gains.empty()&&std::abs(train->link.relay.linear_gain_db-
                      transponder(catalog()[0]).gain_db()-gain)<1.e-6):
                  (!train&&forecast.sensitivity_deficit_db&&
                   std::abs(*forecast.sensitivity_deficit_db-deficit)<.01)),
                "relay hypothesis did not reach the whole pass at fixed drive");
        const auto live=plan_transfer(orbit,rs,cedar,nearby,choice,now,1,1,{},SatelliteSchedule::conditional);
        require(live&&live->link.effective_watts==2.5&&
                live->link.cn0_db_hz==nominal.transfer->link.cn0_db_hz,
                "simulation hypothesis escaped into the conditional live forecast");
    }
    // Preserve the study's independent 3 W reference at this instant.
    // Lower payload gain cannot change the uplink.
    const auto up=orbit.at(now+1200,cedar),down=orbit.at(now+1200,nearby);
    require(up&&down,"missing reference geometry");
    const auto moment=satellite_link(catalog()[0],*up,*down,{3,0,13});
    require(moment.effective_watts==3&&std::abs(moment.relay.spacecraft_input_dbm+106.022)<.01&&
            std::abs(moment.relay.ground_input_dbm+133.263)<.01&&
            std::abs(moment.cn0_db_hz-35.835)<.01,"Cedar Park nominal reference planes");
    const auto stress=[&](double backoff,double expected) {
        auto relay=transponder(catalog()[0]);
        relay.conversion_gain_db-=backoff;
        auto result=relay_budget(catalog()[0],*up,*down,{10*std::log10(moment.effective_watts),relay});
        require(std::abs(result.cn0_db_hz-expected)<.01&&
                result.uplink_cn0_db_hz==moment.relay.uplink_cn0_db_hz,
                "Cedar Park small-signal gain sensitivity");
    };
    stress(3,32.839);stress(10,25.842);stress(20,15.842);
    const auto low_reserve=plan_transfer(orbit,rs,cedar,nearby,
        {40,0,0,NoiseEnvironment::typical,true},now,1,1);
    require(low_reserve&&low_reserve->link.effective_watts==50&&
            std::abs(low_reserve->link.inputs.transmit_dbm-
                (30+10*std::log10(low_reserve->link.effective_watts)))<1.e-9&&
            !low_reserve->gains.empty(),
            "automatic transfer lost the actual frozen power in its link or physical path");
    for(auto kind:{SatelliteSchedule::simulated,SatelliteSchedule::conditional}) {
        const auto pass=plan_transfer(orbit,rs,cedar,nearby,omni,now,1,1,{},kind);
        require(pass&&pass->link.effective_watts==50&&
                pass->link.plan.profile.mfsk_interleave_depth()>1&&
                std::abs(pass->end_utc-pass->start_utc-1.536)<1.e-5&&
                pass->latest_end_utc<rs.window.end_utc,
                "full-range Auto lost the 0 dBi common-pass drive or calendar");
    }
    auto full=controlled;
    full.gain_db=-6;full.margin_db=0;full.watts=5;
    const double expanded=satellite_pass_watts(orbit,rs,cedar,full,now);
    full.watts=40;
    require(expanded==50&&expanded==satellite_pass_watts(orbit,rs,cedar,full,now),
            "a full-range selection capped the pass at the menu value");
    full.watts=4;
    require(satellite_pass_watts(orbit,rs,cedar,full,now)==4,"4 W limit was ignored");
    full.watts=5;
    for(auto kind:{SatelliteSchedule::simulated,SatelliteSchedule::conditional}) {
        const auto plan=plan_transfer(orbit,rs,cedar,nearby,full,now,1,1,{},kind);
        require(plan&&plan->link.effective_watts==expanded&&
                std::abs(plan->link.inputs.transmit_dbm-30-10*std::log10(expanded))<1.e-9,
                "scheduled transfer lost its literal full-range drive");
    }
    controlled.watts=1;
    require(satellite_pass_watts(orbit,rs,cedar,controlled,now)==1,
            "automatic pass ignored a smaller user power limit");
    // The same effective station power is used for timing, link and
    // propagation. A stronger antenna makes this small drive test usable.
    controlled.watts=.002;controlled.gain_db=30;
    require(satellite_pass_watts(orbit,rs,cedar,controlled,now)==.002,
            "pass discarded the operator's low output at 1%");
    for(auto kind:{SatelliteSchedule::simulated,SatelliteSchedule::conditional}) {
        const auto tiny=plan_transfer(orbit,rs,cedar,nearby,controlled,now,1,1,{},kind);
        require(tiny&&tiny->link.effective_watts==.002&&
                std::abs(tiny->link.inputs.transmit_dbm-10*std::log10(2.))<1.e-9,
                "2 mW pass was lost or inflated by the minimum setting");
    }
    controlled.watts=40;controlled.gain_db=36;
    const auto no_control=assess_transfer(orbit,rs,cedar,nearby,controlled,now,1,1);
    require(satellite_pass_watts(orbit,rs,cedar,controlled,now)==0&&
            !no_control.transfer&&!no_control.sensitivity_deficit_db,
            "unachievable sub-percent power was mislabeled receiver sensitivity");
    const auto ge=builtin_elements().at(43700);
    const Orbit geo(ge.line1,ge.line2);
    const SatelliteOpportunity continuous{2,{now,now+7*86400,now,45,true},0,{}};
    const auto geo_power=satellite_pass_watts(geo,continuous,{0,26,0},
        {40,21,13,NoiseEnvironment::typical,true},now);
    require(geo_power==0,"bare IC-7100 supplied direct microwave power");
}
void shifted_reception(const matrix::Profile& send,matrix::LinkPlan receive,matrix::UtcTime opening,
                       std::initializer_list<double> offsets) {
    const auto& listen=receive.profile;
    const auto key=Crypto::amateur();
    const std::array<std::uint16_t,2> words{173,841};
    const auto address=matrix::utc_transmit_word_address(send,opening,0);
    matrix::detail::TransmissionWordContext tx(send,key,address,matrix::utc_opening_address(opening,send),words);
    std::vector<matrix::Sample> iq;
    for(unsigned i=0;i<words.size();++i) {
        const auto word=tx.prepare(i);
        const auto data=matrix::modulate(send,word.schedule,word.payload,1.f,word.adjacent);
        iq.insert(iq.end(),data.begin(),data.end());
    }
    // Include physical quiet and a control with only receiver noise.
    iq.resize(iq.size()+(send.receive_tail_slots(words.size(),2)+1)*send.block_samples()+2*matrix::cell_samples);
    receive.search.compute=matrix::Compute::cpu;
    receive.search.workers=2;
    receive.search.quiet_slots=2;
    require(receive.search.mfsk_windows()==6,"expected whole and local carrier windows");
    std::mt19937 random(44909);
    const auto rate=listen.iq_rate_hz();
    const auto density=std::pow(10.,-receive.cn0_db_hz/10.);
    std::normal_distribution<float> noise(0.f,float(std::sqrt(rate*density*.5)));
    const auto trial=[&](double offset,bool signal) {
        auto samples=iq;
        double phase=0.;
        for(std::size_t n=0;n<samples.size();++n) {
            // Constant displacement plus small, phase-continuous tuning steps.
            const double step=(n/(std::size_t(rate)/4))%2?3.:-3.;
            phase+=2*std::numbers::pi*(offset+step)/rate;
            samples[n]=matrix::Sample{noise(random),noise(random)}+
                (signal?iq[n]*std::polar(1.f,float(std::remainder(phase,2*std::numbers::pi))):matrix::Sample{});
        }
        matrix::Receiver receiver(listen,key,receive.search);
        receiver.set_capture_utc(opening);
        const auto receipts=receiver.push(samples);
        std::vector<std::uint16_t> decoded;
        for(const auto& r:receipts)if(r.decision==matrix::Decision::data) {
            require(r.mfsk_depth==send.mfsk_group(words.size(),decoded.size()).depth,
                    "shared-profile receiver admitted a different wire layout");
            decoded.push_back(r.payload.value());
        }
        if(!signal)require(decoded.empty(),"noise-only relay search produced DATA");
        else require(std::ranges::equal(decoded,words)&&receipts.back().decision==matrix::Decision::complete,
                     "shared-profile receiver missed displaced DATA or physical closure");
    };
    trial(0.,false);
    for(const double offset:offsets)trial(offset,true);
}
void shared_profile() {
    const auto elements=builtin_elements().at(44909);
    const Orbit orbit(elements.line1,elements.line2);
    const Site tx{30.5129,-97.8187},rx{27.5129,-97.8187};
    constexpr double now=1797778980.-1200;
    const auto passes=predict_common_passes(orbit,tx,rx,now,2400.);
    require(!passes.empty(),"missing shared profile pass");
    SatelliteOpportunity op{0,passes.front(),500,{}};
    op.launch_slack_seconds=15;
    auto station=continuous({40,0,13,NoiseEnvironment::typical,true});
    station.shared_cn0_db_hz=40;
    const auto offer=plan_transfer(orbit,op,tx,rx,station,now,2,2,{},SatelliteSchedule::conditional);
    require(offer&&offer->link.plan.cn0_db_hz==40&&offer->link.cn0_db_hz>40&&
            live_path_fits(orbit,*offer,{},tx,rx,0,station,offer->start_utc),
            "missing physically qualified shared plan");
    const auto up=*orbit.at(offer->start_utc,tx),down=*orbit.at(offer->start_utc,rx);
    const auto& mode=catalog()[0];
    const auto reference=satellite_link(mode,up,down,station,op.offset);
    auto automatic=station;
    automatic.shared_cn0_db_hz.reset();
    const auto original=satellite_link(mode,up,down,automatic,op.offset);
    require(reference.cn0_db_hz==original.cn0_db_hz&&reference.effective_watts==original.effective_watts&&
            reference.inputs.transmit_dbm==original.inputs.transmit_dbm&&
            reference.path_loss_db==original.path_loss_db,"shared reference changed RF or physical estimate");
    auto peer=station;
    peer.watts=.1;peer.gain_db=-6;
    const auto reverse=satellite_link(mode,down,up,peer,op.offset);
    require(!reverse.plan.fits&&reverse.cn0_db_hz<40&&
            !plan_transfer(orbit,op,rx,tx,peer,now,2,2,{},SatelliteSchedule::conditional),
            "agreed reference supplied fictitious link gain");
    // A weak reverse path does not prevent adopting the receive waveform.
    // The receiver has no access to the sender's radio level or path loss.
    auto receive=shared_satellite_plan(mode.uplink_hz+op.offset,*peer.shared_cn0_db_hz,peer.margin_db,
                                       matrix_interruption(mode,peer.gap_seconds));
    const auto& send=offer->link.plan.profile;
    const auto& listen=receive.profile;
    require(receive.fits&&send.waveform==listen.waveform&&send.position_pool==listen.position_pool&&
            send.copies==listen.copies&&send.cells_per_tone==listen.cells_per_tone&&
            send.coded_mfsk==listen.coded_mfsk&&send.mfsk_looks==listen.mfsk_looks&&
            send.nominal_carrier_hz()==listen.nominal_carrier_hz()&&send.utc_uniform_calendar()&&
            send.utc_opening_period()==listen.utc_opening_period(),"endpoints chose different profiles");
    require(receive.search.carrier_radius_hz>=290&&
            offer->link.plan.search.carrier_radius_hz==receive.search.carrier_radius_hz,
            "shared endpoints did not retain the complete relay RF envelope");
    shifted_reception(send,receive,offer->opening,{-290.,-250.,-62.5,0.,62.5,250.,290.});
    const auto uhf=shared_satellite_plan(catalog()[1].uplink_hz,40,13,{});
    require(uhf.fits&&uhf.search.carrier_radius_hz>=435,"missing U/V relay search");
    shifted_reception(uhf.profile,uhf,matrix::utc_data_start_at_or_after(offer->opening,uhf.profile),
                      {-435.,-375.,-93.75,93.75,375.,435.});
}
// Challenge the selected search at the agreed receiver level, then on
// the moving two-leg path. Channel and oscillator seeds are fixed. The
// simulator supplies fresh background noise independently on each run.
void declared_relay_reception() {
    const std::array<std::uint16_t,2> words{173,841};
    const Site tx{30.5129,-97.8187},rx{27.5129,-97.8187};
    constexpr double now=1797777780.;
    struct Path {std::size_t index;double reference,indoor_loss;};
    for(const auto [i,reference,loss]:{Path{0,40,0},Path{1,40,0},Path{0,37,10}}) {
        const auto& relay=catalog()[i];
        const auto el=builtin_elements().at(relay.norad);
        const Orbit orbit(el.line1,el.line2);
        const auto passes=predict_common_passes(orbit,tx,rx,now,86400.);
        require(!passes.empty(),"missing modeled receive path");
        auto station=continuous({40,0,13,NoiseEnvironment::typical,true});
        station.shared_cn0_db_hz=reference;
        station.indoor_loss_db=loss;
        const SatelliteOpportunity op{i,passes.front(),0,{}};
        const auto transfer=plan_transfer(orbit,op,tx,rx,station,now,words.size(),2,{},SatelliteSchedule::simulated);
        require(transfer&&transfer->link.plan.fits,"no modeled two-word satellite train");
        const auto& tx_plan=transfer->link.plan;
        // The independent receiver knows the shared waveform and reserve,
        // with no information about the sender's power or building loss.
        const auto peer=shared_satellite_plan(relay.uplink_hz,reference,13,{});
        if(loss>0)require(transfer->min_margin_db>=13&&transfer->link.effective_watts==50&&
                          transfer->link.cn0_db_hz<40&&transfer->link.cn0_db_hz>=reference,
                          "indoor path bypassed wall loss or the agreed level");
        auto search=peer.search;
        search.compute=matrix::Compute::cpu;
        search.workers=2;
        search.quiet_slots=2;
        search.keep_detector=false;
        for(bool physical:{false,true}) {
            matrix::Simulation sim;
            sim.seed=relay.norad+unsigned(physical);
            sim.scheduled_data_utc=transfer->opening;
            sim.block_en0_db=tx_plan.block_en0_db;
            matrix::apply_declared_simulation(sim,tx_plan);
            if(physical)apply_transfer(sim,*transfer);
            require(sim.oscillators&&sim.oscillators->wander&&sim.oscillators->clock_bound_ppm==100&&
                    sim.oscillators->rf_bound_ppm>=1&&sim.spread_hz==.1&&sim.delay_ms==.5&&
                    search.mfsk_windows()==6&&search.mfsk_offset_windows,
                    "missing declared spread, clock motion or local relay windows");
            std::vector<std::uint16_t> decoded;
            unsigned complete=0;
            matrix::simulate(tx_plan.profile,Crypto::amateur(),search,words,sim,[&](matrix::SessionUpdate update) {
                for(const auto& r:update.receipts) {
                    if(r.decision==matrix::Decision::data) {
                        require(r.mfsk_depth==2&&r.mfsk_lane&&*r.mfsk_lane==decoded.size(),
                                "DATA receipt lost its two-lane interleaver identity or order");
                        decoded.push_back(r.payload.value());
                    } else if(r.decision==matrix::Decision::complete)++complete;
                }
            });
            require(complete==1&&std::ranges::equal(decoded,words),
                    "relay with declared channel lost DATA or physical completion");
        }
    }
}
void marginal_power() {
    // A one-way schedule. Identical inputs except for the agreed minimum
    // level. No previous transmission, reply, receiver or spot exists.
    const auto el=builtin_elements().at(44909);
    const Orbit orbit(el.line1,el.line2);
    const Site site{30.5129,-97.8187},peer{27.5129,-97.8187};
    constexpr double now=1797777780.;
    const auto passes=predict_common_passes(orbit,site,peer,now,2400);
    require(passes.size()==1,"missing marginal pass");
    SatelliteOpportunity op{0,passes.front(),0,{}};
    op.launch_slack_seconds=15;
    // Five dB exercises all four automatic RF steps with the interleaved
    // waveform. The original 13 dB reserve remains covered separately below.
    auto station=continuous({40,6,5,NoiseEnvironment::typical,true});
    station.peer_gain_db=0;
    const auto live=SatelliteSchedule::conditional;
    const auto plan=[&]{return plan_transfer(orbit,op,site,peer,station,now,6,2,{},live);};
    struct Case {double cn0,watts; UplinkTarget target;};
    for(const auto [cn0,watts,target]:{Case{48,14.5,UplinkTarget::normal},
            Case{49,18.5,UplinkTarget::marginal25},Case{50,22.,UplinkTarget::marginal30},
            Case{51,29.5,UplinkTarget::rescue40}}) {
        station.shared_cn0_db_hz=cn0;
        const auto fit=plan();
        require(fit&&fit->target==target&&fit->link.effective_watts==watts&&
                fit->link.cn0_db_hz>=cn0&&fit->min_margin_db>=station.margin_db&&
                fit->min_carrier_eirp_watts>0&&fit->min_demand_fraction>0&&
                fit->min_demand_fraction<=demand_target(target)&&
                live_path_fits(orbit,*fit,{},site,peer,0,station,fit->start_utc)&&
                live_path_fits(orbit,*fit,{},site,peer,0,station,fit->start_utc+15),
                "wrong preflight target, margin, RF step or launch recheck");
        auto fixed=station;fixed.automatic_power=false;fixed.watts=watts;
        double weak=1.e9,carrier=1.e9,remaining=1.e9,at_required=1.e9,at_lower_drive=1.e9;
        for(int j=0;j<=128;++j) {
            const auto t=fit->start_utc+(fit->latest_end_utc-fit->start_utc)*j/128.;
            const auto up=*orbit.at(t,site),down=*orbit.at(t,peer);
            require(nominal_demand_fraction(catalog()[0],up.range_km,station.gain_db,watts)
                    <=demand_target(target),"boost exceeded its full-window relay demand");
            const auto b=satellite_budget(catalog()[0],up,down,fixed);
            weak=std::min(weak,b.cn0_db_hz);
            carrier=std::min(carrier,std::pow(10.,b.carrier_eirp_dbw/10.));
            remaining=std::min(remaining,b.with_rx_improvement(-fit->downlink_headroom_db));
            const double change=10*std::log10(fit->required_carrier_eirp_watts)-b.carrier_eirp_dbw;
            at_required=std::min(at_required,b.with_rx_improvement(change));
            auto quieter=fixed;
            quieter.watts*=std::pow(10.,-fit->drive_headroom_db/10.);
            at_lower_drive=std::min(at_lower_drive,satellite_budget(catalog()[0],up,down,quieter).cn0_db_hz);
        }
        const auto agreed=shared_satellite_plan(catalog()[0].uplink_hz,cn0,station.margin_db,{});
        require(weak>=cn0&&std::abs(weak-cn0+fit->link.plan.margin_db-fit->min_margin_db)<.01&&
                std::abs(carrier-fit->min_carrier_eirp_watts)<.001&&
                fit->downlink_headroom_db>0&&std::abs(remaining-cn0)<.01&&
                fit->required_carrier_eirp_watts>0&&std::abs(at_required-cn0)<.01&&
                fit->drive_headroom_db>0&&std::abs(at_lower_drive-cn0)<.01&&
                agreed.fits&&fit->link.plan.cn0_db_hz==agreed.cn0_db_hz&&
                fit->link.plan.profile.waveform==agreed.profile.waveform&&
                fit->link.plan.profile.copies==agreed.profile.copies&&
                fit->link.plan.profile.mfsk_looks==agreed.profile.mfsk_looks,
                "train status overstated delivered power or reserve");
        if(target==UplinkTarget::normal)continue;
        auto tampered=*fit;tampered.target=UplinkTarget::normal;
        require(!live_path_fits(orbit,tampered,{},site,peer,0,station,fit->start_utc),
                "elevated setting launched on an ordinary reservation");
        auto limited=station;limited.watts=4;
        require(!live_path_fits(orbit,*fit,{},site,peer,0,limited,fit->start_utc),
                "in-flight change to explicit limit ignored");
    }
    station.margin_db=13;
    station.shared_cn0_db_hz=48;
    const auto high_reserve=plan();
    const auto agreed_high=shared_satellite_plan(catalog()[0].uplink_hz,48,13,{});
    require(high_reserve&&high_reserve->target==UplinkTarget::marginal30&&
            high_reserve->link.effective_watts==22&&high_reserve->min_margin_db>=13&&
            agreed_high.fits&&high_reserve->link.plan.cn0_db_hz==agreed_high.cn0_db_hz&&
            high_reserve->link.plan.profile.waveform==agreed_high.profile.waveform&&
            high_reserve->link.plan.profile.copies==agreed_high.profile.copies&&
            high_reserve->link.plan.profile.mfsk_looks==agreed_high.profile.mfsk_looks,
            "13 dB reserve changed the normal-to-marginal30 decision or its shared waveform");
    // A fixed common waveform cannot become faster, but Auto can spend
    // spare RF on receive margin. Compare against the ordinary physical
    // setting with identical geometry and the same agreed reference.
    {
        auto thin=station;
        thin.margin_db=16;
        thin.shared_cn0_db_hz=48;
        auto ordinary=thin;
        ordinary.automatic_power=false;
        ordinary.watts=14.5;
        const auto base=plan_transfer(orbit,op,site,peer,ordinary,now,6,2,{},live);
        const auto improved=plan_transfer(orbit,op,site,peer,thin,now,6,2,{},live);
        require(base&&improved&&base->min_margin_db>thin.margin_db+1&&
                base->min_margin_db<thin.margin_db+3&&
                improved->target==UplinkTarget::marginal25&&improved->link.effective_watts==18&&
                improved->min_margin_db>=base->min_margin_db+.5&&
                improved->downlink_headroom_db>=base->downlink_headroom_db+.5&&
                std::abs((improved->end_utc-improved->start_utc)-(base->end_utc-base->start_utc))<.001&&
                live_path_fits(orbit,*improved,{},site,peer,0,thin,improved->start_utc),
                "Auto omitted useful reserve on a fixed shared waveform");
        // A more generous reserve already satisfies the preference.
        thin.shared_cn0_db_hz=46;
        thin.margin_db=17;
        const auto ample=plan_transfer(orbit,op,site,peer,thin,now,6,2,{},live);
        require(ample&&ample->target==UplinkTarget::normal&&
                ample->link.effective_watts==14.5&&ample->min_margin_db>=thin.margin_db+3,
                "Auto raised drive despite ample modeled reserve");
    }
    station.shared_cn0_db_hz=52;
    require(!plan(),"marginal target invented headroom beyond the preflight targets");
    station.shared_cn0_db_hz=51;
    station.relay_model.background=.95;
    require(!plan_transfer(orbit,op,site,peer,station,now,6,2,{},SatelliteSchedule::simulated),
            "shared compression prompted an elevated demand in simulation");
    station.relay_model={};
    station.shared_cn0_db_hz=48;
    const auto no_gain_simulated=plan_transfer(orbit,op,site,peer,station,now,6,2,{},SatelliteSchedule::simulated);
    station.relay_model.gain_delta_db=-2;
    const auto gain_only=plan_transfer(orbit,op,site,peer,station,now,6,2,{},SatelliteSchedule::simulated);
    require(no_gain_simulated&&gain_only&&gain_only->target==no_gain_simulated->target&&
            gain_only->link.effective_watts==no_gain_simulated->link.effective_watts,
            "a simulated gain change alone prompted a higher target");
    station.relay_model={};
    station.shared_cn0_db_hz=49;
    const std::map<int,Orbit> missing;
    op.headroom_orbits=&missing;
    require(!plan(),"missing elements for overlapping sensitive relay allowed a boost");
    op.headroom_orbits=nullptr;
    station.watts=4;
    require(!plan(),"numeric limit overridden by extra power");
    station.watts=40;
    station.courtesy=matrix::AveragePower::half;
    require(!plan(),"headroom overrode reduced courtesy");
    station.courtesy=matrix::AveragePower::full;
    station.shared_cn0_db_hz=40;
    station.indoor_loss_db=10;
    const auto indoor=plan();
    require(indoor&&indoor->target==UplinkTarget::marginal30&&indoor->min_margin_db>=13&&
            indoor->link.cn0_db_hz>=40,"indoor path did not recover at the agreed reserve");
    station.indoor_loss_db=20;
    require(!plan(),"added demand hid an inadequate indoor path");

    // A viable ordinary train used to end the comparison. With an 11 dB
    // building loss and spare VHF steps, a faster profile can still meet
    // the same reserve throughout the entire window.
    station.shared_cn0_db_hz.reset();
    station.indoor_loss_db=11;
    auto ordinary=station;
    ordinary.automatic_power=false;
    ordinary.watts=satellite_pass_watts(orbit,op,site,station,now);
    const auto slower=plan_transfer(orbit,op,site,peer,ordinary,now,6,2,{},live);
    const auto faster=plan();
    require(slower&&faster&&ordinary.watts==14.5&&faster->target==UplinkTarget::marginal30&&
            faster->link.effective_watts==22&&faster->end_utc<slower->end_utc&&
            std::abs(slower->end_utc-slower->start_utc-18.432)<.001&&
            std::abs(faster->end_utc-faster->start_utc-12.288)<.001&&
            faster->min_margin_db>=13&&faster->downlink_headroom_db>.6&&
            live_path_fits(orbit,*faster,{},site,peer,0,station,faster->start_utc),
            "Auto missed a faster complete train with reserve at the indoor receiver");
    op.headroom_orbits=&missing;
    const auto protected_path=plan();
    require(protected_path&&protected_path->target==UplinkTarget::normal&&
            protected_path->link.effective_watts==ordinary.watts,
            "uncertain overlap failed to retain the ordinary fit");
    op.headroom_orbits=nullptr;
    station.shared_cn0_db_hz=40;

    // Two 0 dBi stations. The VHF exciter already reaches its last
    // step. A higher target cannot produce more RF or cure a weak path.
    station.gain_db=0;
    station.indoor_loss_db=10;
    require(!plan(),"full radio drive invented an indoor 40 dB-Hz link");
    station.shared_cn0_db_hz=37;
    const auto omni=plan();
    require(omni&&omni->target==UplinkTarget::normal&&omni->link.effective_watts==50&&
            omni->min_demand_fraction<nominal_output_target&&omni->min_margin_db>=13&&
            std::abs(omni->end_utc-omni->start_utc-18.432)<.001,
            "a more robust agreed waveform did not fit at full RF drive");
    station.shared_cn0_db_hz.reset();
    station.indoor_loss_db=13;
    const auto sheltered=plan();
    require(sheltered&&sheltered->target==UplinkTarget::normal&&sheltered->min_margin_db>=13&&
            sheltered->link.plan.profile.mfsk_interleave_depth()>1&&
            std::abs(sheltered->end_utc-sheltered->start_utc-172.032)<.001&&
            sheltered->end_utc<=sheltered->latest_end_utc,
            "omnidirectional indoor forecast lost its exact full-pass interleaved fit");
    station.indoor_loss_db=15;
    require(!plan(),"a pass too short for the 15 dB indoor word was admitted");
    station.indoor_loss_db=20;
    require(!plan(),"full radio drive concealed the severe indoor shortfall");

    // With high net gain the first RF step can exceed both 20% and
    // 25% at this range. Recheck the actual step across a short receding
    // window. Neither rounding up at 20% nor rejecting every tier works.
    const auto local=predict_common_passes(orbit,site,site,now,2400);
    require(!local.empty(),"missing high-gain fixture pass");
    double left=local.front().peak_utc,right=local.front().end_utc;
    for(int i=0;i<40;++i) {
        const double mid=(left+right)*.5;
        if(orbit.at(mid,site)->range_km<1580)left=mid;
        else right=mid;
    }
    SatelliteOpportunity brief{0,{left,left+7,left,orbit.at(left,site)->elevation_deg,false},0,{}};
    brief.prefer_current=true;
    station.gain_db=24;
    station.indoor_loss_db=0;
    const auto step=[&]{return plan_transfer(orbit,brief,site,site,station,left,1,2,{},live);};
    const auto first=step();
    require(satellite_pass_watts(orbit,brief,site,station,left)==0&&first&&
            first->target==UplinkTarget::marginal30&&first->link.effective_watts==.5&&
            first->min_margin_db>=13&&first->min_demand_fraction<=.30&&
            live_path_fits(orbit,*first,{},site,site,0,station,first->start_utc),
            "a valid first RF step was lost or exceeded nominal demand");
    brief.headroom_orbits=&missing;
    require(!step(),"a sub-step ordinary target bypassed overlap protection");
}
void interval_power() {
    // The first workable interval takes four copies. The next grid
    // point needs only two, finishing before either the first offer
    // or the plan centered on the strongest instantaneous signal.
    {
        const auto elements=builtin_elements().at(44909);
        const Orbit orbit(elements.line1,elements.line2);
        constexpr double now=1797778980.-1200;
        const Site tx{30.5129,-97.8187},rx{41.7,-74.};
        const auto passes=predict_common_passes(orbit,tx,rx,now,2400.);
        require(!passes.empty(),"missing remote RS-44 fixture");
        SatelliteOpportunity op{0,passes.front(),0,{}};
        op.launch_slack_seconds=15;
        const auto omni=continuous({40,0,13,NoiseEnvironment::typical,true});
        const auto plan=plan_transfer(orbit,op,tx,rx,omni,now,60,2,{},SatelliteSchedule::conditional);
        auto fixed=omni;
        fixed.automatic_power=false;
        fixed.watts=50;
        const auto old=plan_transfer(orbit,op,tx,rx,fixed,now,60,2,{},SatelliteSchedule::conditional);
        require(old&&std::abs(old->end_utc-old->start_utc-245.76)<.001&&
                plan&&plan->start_utc>=op.window.start_utc&&plan->latest_end_utc<op.window.peak_utc&&
                std::abs(plan->end_utc-plan->start_utc-122.88)<.001&&plan->end_utc<old->end_utc&&
                plan->start_utc>old->start_utc&&plan->min_margin_db>old->min_margin_db&&
                plan->link.effective_watts==50&&plan->target==UplinkTarget::normal&&plan->min_margin_db>=13&&
                live_path_fits(orbit,*plan,{},tx,rx,0,omni,plan->start_utc)&&
                live_path_fits(orbit,*plan,{},tx,rx,0,omni,plan->start_utc+15),
                "missed early common opening for distant omnidirectional receiver");
        auto indoor=omni;
        indoor.indoor_loss_db=12;
        const auto sheltered=plan_transfer(orbit,op,tx,rx,indoor,now,1,2,{},SatelliteSchedule::conditional);
        require(sheltered&&sheltered->min_margin_db>=13&&sheltered->link.effective_watts==50&&
                live_path_fits(orbit,*sheltered,{},tx,rx,0,indoor,sheltered->start_utc),
                "full-scale remote opening missed with a modeled 12 dB building loss");
        // A faster profile is unavailable. At the original duration a
        // real step can improve the weakest margin past 14 dB.
        auto thin=omni;
        thin.gain_db=6;
        thin.peer_gain_db=0;
        thin.indoor_loss_db=3;
        const auto cushion=plan_transfer(orbit,op,tx,rx,thin,now,1,2,{},SatelliteSchedule::conditional);
        require(cushion&&cushion->target==UplinkTarget::marginal25&&
                cushion->link.effective_watts==49.5&&cushion->min_margin_db>14&&
                std::abs(cushion->end_utc-cushion->start_utc-2.048)<.001,
                "Auto missed an available reserve or spent an unnecessary additional step");
    }
    const auto el=builtin_elements().at(44909);
    const Orbit orbit(el.line1,el.line2);
    const Site site{30.5129,-97.8187},peer{27.5129,-97.8187};
    const auto passes=predict_common_passes(orbit,site,peer,1797777780.,2400);
    require(passes.size()==1,"missing interval power pass");
    SatelliteOpportunity op{0,passes.front(),0,{}};
    op.prefer_current=true;
    op.launch_slack_seconds=15;
    const auto peak=op.window.peak_utc;
    auto station=continuous({40,6,13,NoiseEnvironment::typical,true});
    station.peer_gain_db=0;
    const auto& mode=catalog()[0];
    const auto live=SatelliteSchedule::conditional;
    const auto trial=[&](double t,SatelliteSettings settings,SatelliteSchedule schedule,
                         UplinkTarget expected=UplinkTarget::normal) {
        const auto plan=plan_transfer(orbit,op,site,peer,settings,t,6,2,{},schedule);
        require(plan&&plan->start_utc>=t,"no interval power plan");
        require(plan->target==expected,"unexpected interval power target");
        const auto& link=plan->link;
        require(link.plan.margin_db>=settings.margin_db,"power change lost reserve");
        for(int n=0;n<=128;++n) {
            const double when=plan->start_utc+(plan->latest_end_utc-plan->start_utc)*n/128.;
            const auto up=*orbit.at(when,site),down=*orbit.at(when,peer);
            require(link.effective_watts<=satellite_drive_watts(mode,up,settings,op.offset,expected)&&
                    nominal_demand_fraction(mode,up.range_km,settings.gain_db,link.mean_watts())<=demand_target(expected),
                    "drive exceeded a later limit during a possible launch");
            auto fixed=settings;
            fixed.automatic_power=false;
            fixed.watts=link.effective_watts;
            require(satellite_cn0(mode,up,down,fixed)+1e-7>=link.plan.cn0_db_hz,
                    "fixed drive did not provide the planned C/N0");
        }
        if(schedule==live)require(live_path_fits(orbit,*plan,{},site,peer,0,settings,plan->start_utc),
                                  "consistent interval power failed launch check");
        return *plan;
    };
    auto old=station;
    const auto early=peak-330;
    old.watts=satellite_pass_watts(orbit,op,site,station,early);
    old.automatic_power=false;
    const auto prior=plan_transfer(orbit,op,site,peer,old,early,6,2,{},live);
    const auto rising=trial(early,station,live);
    require(prior&&old.watts==14.5&&rising.link.effective_watts==50&&
            rising.latest_end_utc<peak&&rising.link.cn0_db_hz>prior->link.cn0_db_hz+5&&
            rising.end_utc-rising.start_utc<.5*(prior->end_utc-prior->start_utc),
            "future closest approach needlessly limited an earlier short message");
    auto excessive=trial(peak-120,station,live,UplinkTarget::marginal30);
    const auto simulation=trial(peak-120,station,SatelliteSchedule::simulated,UplinkTarget::marginal30);
    require(excessive.link.effective_watts<simulation.link.effective_watts,
            "launch allowance omitted from the rising power calculation");
    excessive.link.effective_watts+=.5;
    require(!live_path_fits(orbit,excessive,{},site,peer,0,station,excessive.start_utc),
            "live opening admitted an extra VHF power step");
    const auto centered=trial(peak-12,station,live,UplinkTarget::marginal30);
    require(centered.latest_end_utc>peak&&centered.link.effective_watts>=old.watts,
            "near-peak contact lost a feasible power step");
    trial(peak+120,station,live,UplinkTarget::marginal25);
    station.watts=4;
    require(trial(peak-120,station,live).link.effective_watts<=4,
            "short train bypassed explicit operator limit");
    // Residual RF is independent of the receiver's dial declaration.
    // An incorrect trim can fail reception without changing the TX plan.
    station.orbit_scenario=OrbitScenario::exact;
    const auto aligned=trial(peak,station,SatelliteSchedule::simulated);
    station.trims.set(mode,{0.,0.});
    const auto nominal=trial(peak,station,SatelliteSchedule::simulated);
    matrix::Simulation missed;
    apply_transfer(missed,nominal);
    require(std::abs(aligned.residual_hz)<.01&&std::abs(nominal.residual_hz+2600)<.1&&
            aligned.opening==nominal.opening&&aligned.link.effective_watts==nominal.link.effective_watts&&
            aligned.link.inputs.carrier_hz==nominal.link.inputs.carrier_hz&&
            !missed.path_frequencies.empty()&&std::abs(missed.path_frequencies.front().hz+2600)<.1,
            "changing RX trim moved the physical relay or its TX frequency");
    station.trims.set(mode,{{-2350.},250.});
    const auto independent=trial(peak,station,SatelliteSchedule::simulated);
    // Inverting: a positive TX correction lowers the physical return.
    // The +250 Hz RX correction relative to the field estimate lowers
    // the residual by a further 250 Hz.
    require(std::abs(independent.residual_hz+500)<.1&&
            independent.link.inputs.carrier_hz==aligned.link.inputs.carrier_hz&&
            independent.opening==aligned.opening,
            "independent TX/RX corrections had the wrong physical sign or changed channel identity");
}
void physical_scenarios() {
    constexpr double midnight=1797724800.;
    const auto elements=builtin_elements();
    std::map<int,Orbit> all;
    for(const auto& [id,e]:elements)all.emplace(id,Orbit(e.line1,e.line2));
    {
        // Relative Doppler moves the uplink out of the AO-7 A input
        // near the peak of this RS-44 pass at Cedar Park.
        const Site site{30.5129,-97.8187};
        const auto& o=all.at(44909);
        const double t=1798035170.;
        const auto passes=predict_common_passes(o,site,site,t,1100);
        require(!passes.empty(),"missing overlap transition geometry");
        const SatelliteOpportunity op{0,passes.front(),-15000,{},5,&all};
        // The RF setting is frozen even as the waveform returns to full
        // amplitude. Compensating this transient overlap would overdrive
        // RS-44 after AO-7 clears. Fixed manual voice can compensate.
        auto clear_op=op;
        clear_op.courtesy_orbits=nullptr;
        auto automatic=continuous({40,16,8,NoiseEnvironment::typical,true});
        auto voice=automatic;
        voice.courtesy=matrix::AveragePower::voice;
        require(satellite_pass_watts(o,clear_op,site,automatic,t)==2&&
                satellite_pass_watts(o,clear_op,site,voice,t)==10.5&&
                satellite_pass_watts(o,op,site,voice,t)==2,
                "temporary overlap raised frozen drive for the clear interval");
        const auto mixed=plan_transfer(o,op,site,site,automatic,t,6,2);
        require(mixed&&mixed->link.effective_watts==2&&mixed->affected&&
                mixed->link.courtesy==matrix::AveragePower::voice&&
                mixed->full_drive_intervals.size()==1&&mixed->full_drive_intervals[0].start_seconds>0,
                "Auto did not restore full drive after the uplink cleared the other relay");
        matrix::Simulation sim;
        apply_transfer(sim,*mixed);
        const auto clear=sim.full_drive_intervals.at(0);
        require(std::abs(clear.start_seconds+clear.duration_seconds-(mixed->end_utc-mixed->start_utc))<1e-6,
                "missing clear interval at end of mixed-power transfer");
    }
    const auto modes=catalog();
    for(std::size_t i=0;i<modes.size();++i) {
        const auto& m=modes[i];
        const auto& tle=elements.at(m.norad);
        Orbit o(tle.line1,tle.line2);
        const double t=midnight+(i==3?86400:0)+(i==6?18240:i==5?1800:5700);
        const auto p=o.at(t,{});
        require(p.has_value(),"missing subpoint");
        const Site site{p->latitude_deg,p->longitude_deg,0};
        const auto windows=predict_common_passes(o,site,site,t-330,660);
        require(!windows.empty(),"missing overhead path");
        const SatelliteOpportunity op{i,windows.front(),0,{},0};
        if(m.matrix_receive_only()) {
            for(const auto schedule:{SatelliteSchedule::simulated,SatelliteSchedule::conditional})
                for(const double offset:{0.,145900000.,-290000000.}) {
                    auto beacon=op;
                    beacon.offset=offset;
                    for(const bool automatic:{false,true}) {
                        const SatelliteSettings settings{40,20,0,NoiseEnvironment::quiet,automatic};
                        const auto result=assess_transfer(o,beacon,site,site,settings,t-330,1,1,0,schedule);
                        require(!result.transfer&&!result.sensitivity_deficit_db&&
                                !plan_transfer(o,beacon,site,site,settings,t-330,1,1,0,schedule)&&
                                satellite_pass_watts(o,beacon,site,settings,t-330)==0,
                                "beacon-only mode entered transmission planning");
                    }
                }
            continue;
        }
        if(m.matrix_fm())continue; // Dedicated capture/remodulation cases follow.
        SatelliteSettings settings{i==2?.01:.1,i==2?36.:16.,8};
        // Isolate hardware motion from the independent orbit-aging test.
        settings.orbit_scenario=OrbitScenario::exact;
        const auto live=plan_transfer(o,op,site,site,settings,t-330,1,1,0,SatelliteSchedule::conditional);
        if(i==3||i==4) {
            // The target itself is sensitive for the whole train, so
            // compensate voice-average operation before freezing RF.
            auto exposed=op;
            exposed.courtesy_orbits=&all;
            SatelliteSettings automatic{40,0,8,NoiseEnvironment::typical,true};
            auto manual=automatic;
            manual.courtesy=matrix::AveragePower::voice;
            const double drive=i==3?24.:5.25;
            require(satellite_pass_watts(o,op,site,automatic,t-330)==(i==3?4.5:1.05)&&
                    satellite_pass_watts(o,op,site,manual,t-330)==drive,
                    "AO-7 reference drive did not account for the emitted mean");
            const auto closest=o.at(t,site);
            require(closest.has_value(),"missing overhead AO-7 geometry");
            for(auto kind:{SatelliteSchedule::simulated,SatelliteSchedule::conditional}) {
                const auto plan=plan_transfer(o,exposed,site,site,automatic,t-330,1,1,0,kind);
                require(plan&&plan->affected&&plan->link.courtesy==matrix::AveragePower::voice&&
                        plan->link.effective_watts==drive&&plan->full_drive_intervals.empty(),
                        "AO-7 Auto failed to compensate a persistent exposure");
                const double demand=nominal_demand_fraction(m,closest->range_km,0,plan->link.mean_watts());
                require(demand>.19&&demand<=.2,"AO-7 Auto targeted peak instead of mean demand");
            }
        }
        if(i==3) {
            auto automatic=op;
            automatic.courtesy_orbits=&all;
            auto reduced=plan_transfer(o,automatic,site,site,settings,t-330,1,1,0);
            require(reduced&&reduced->affected&&reduced->link.courtesy==matrix::AveragePower::voice&&
                    std::abs(reduced->link.mean_watts()-.02)<1e-9,"AO-7 Auto missing in scheduled transfer");
            auto manual=settings;
            manual.courtesy=matrix::AveragePower::voice;
            const auto control=plan_transfer(o,op,site,site,manual,t-330,1,1,0);
            require(control&&control->start_utc==reduced->start_utc&&control->link.cn0_db_hz==reduced->link.cn0_db_hz&&
                    control->gains.size()==reduced->gains.size(),"Auto changed fixed-voice link");
            for(std::size_t k=0;k<control->gains.size();++k)
                require(control->gains[k].gain_db==reduced->gains[k].gain_db,
                        "physical path restored the unreduced drive");
            matrix::Simulation sim;
            apply_transfer(sim,*reduced);
            require(sim.courtesy==matrix::AveragePower::voice,"scheduled waveform lost emitted envelope");
            const double retained=ao7_edge_ramp_energy_fraction(reduced->end_utc-reduced->start_utc);
            // The planner rounds the equivalent path loss up to the
            // next dB. Playback models the actual, unrounded carrier.
            const auto& input=reduced->link.inputs;
            const double quoted=input.transmit_dbm-input.noise_dbm_hz-
                std::ceil(input.transmit_dbm-input.noise_dbm_hz-reduced->link.cn0_db_hz);
            const double rounding=reduced->link.cn0_db_hz-quoted;
            require(reduced->edge_ramp_loss_db>0&&reduced->link.plan.fits&&
                    rounding>=0.&&rounding<1.&&
                    std::abs(reduced->link.plan.cn0_db_hz-quoted)<1e-9&&
                    retained>0&&std::abs(retained-(1.-(.125+1./48000.)/
                        (reduced->end_utc-reduced->start_utc)))<1e-12&&
                    std::abs(ao7_edge_ramp_energy_fraction(.2)-(1.-(.125+1./48000.)/.2))<1e-12&&
                    ao7_edge_ramp_energy_fraction(.199)==0,
                    "AO-7 train edge energy was not conservatively priced");
            require(std::abs(sim.block_en0_db-reduced->link.cn0_db_hz-
                        10*std::log10(reduced->link.plan.profile.data_energy_samples()/
                                      reduced->link.plan.profile.iq_rate_hz()))<1e-9&&
                    std::abs(reduced->link.plan.block_en0_db-sim.block_en0_db+
                             rounding+reduced->edge_ramp_loss_db)<1e-9,
                    "AO-7 simulation did not apply the edge loss exactly once");
            require(sim.path_gains.size()>reduced->gains.size()+30&&sim.path_gains.front().gain_db&&
                    sim.path_gains[1].gain_db&&sim.path_gains.back().gain_db&&
                    sim.path_gains[sim.path_gains.size()-2].gain_db&&
                    *sim.path_gains.front().gain_db<*sim.path_gains[1].gain_db&&
                    *sim.path_gains.back().gain_db<*sim.path_gains[sim.path_gains.size()-2].gain_db,
                    "AO-7 simulated RF did not ramp at both keyed train edges");
        }
        for(auto scenario:{SpacecraftScenario::reference,SpacecraftScenario::typical,SpacecraftScenario::stressed}) {
            settings.scenario=scenario;
            const auto transfer=plan_transfer(o,op,site,site,settings,t-330,1,1,0);
            const auto same=plan_transfer(o,op,site,site,settings,t-330,1,1,0,SatelliteSchedule::conditional);
            require(bool(same)==bool(live)&&(!same||(same->frequencies.empty()&&
                    same->start_utc==live->start_utc&&same->link.cn0_db_hz==live->link.cn0_db_hz)),
                    "synthetic state changed the live forecast");
            if(i==7&&scenario==SpacecraftScenario::reference)
                require(transfer&&live&&transfer->link.plan.word_seconds>=14&&
                        transfer->link.plan.word_seconds==live->link.plan.word_seconds&&
                        !spacecraft_covers(o,m,transfer->start_utc,transfer->end_utc-transfer->start_utc,scenario),
                        "TO-108 should interleave across the repeating interruptions");
            if(i!=2&&i!=7&&scenario!=SpacecraftScenario::stressed)
                require(bool(transfer),"reference or variable overhead case failed");
            if(!transfer)continue;
            require(spacecraft_covers(o,m,transfer->start_utc,transfer->end_utc-transfer->start_utc,scenario,
                                      RelayView::powered),
                    "scheduled train crossed an outage");
            matrix::Simulation sim;
            apply_transfer(sim,*transfer);
            require(sim.relay_cycle.has_value()==(i==7),"wrong relay received simulation gate");
            if(i==7) {
                require(sim.relay_cycle->period_seconds==7&&sim.relay_cycle->on_seconds==2&&
                        sim.relay_cycle->phase_seconds==std::fmod(transfer->start_utc,7.)&&
                        std::ranges::all_of(sim.path_gains,[](const auto& g){return g.gain_db.has_value();}),
                        "TO-108 dropped its UTC cycle or baked it into the coarse gain envelope");
                auto brief=op;
                brief.window.start_utc=t-6;
                brief.window.peak_utc=t;
                brief.window.end_utc=t+6;
                require(!plan_transfer(o,brief,site,site,settings,t-6,1,matrix::satellite_quiet_slots,0,
                                       SatelliteSchedule::conditional),
                        "TO-108 accepted a pass too short for DATA");
                // Leave room for the actual one-word waveform, UTC
                // alignment and edge guards, without five more words.
                require(live.has_value(),"missing conditional TO-108 reference");
                const auto& link=live->link.plan;
                const double half=link.word_seconds/2+
                    std::chrono::duration<double>(link.profile.utc_opening_period()).count()+.5;
                brief.window.start_utc=t-half;
                brief.window.end_utc=t+half;
                const auto just_data=plan_transfer(o,brief,site,site,settings,t-half,1,matrix::satellite_quiet_slots,0,
                                                   SatelliteSchedule::conditional);
                require(just_data&&just_data->link.plan.search.quiet_slots==5&&just_data->quiet==5&&
                        just_data->end_utc<=brief.window.end_utc&&
                        just_data->end_utc+5*just_data->link.plan.word_seconds>brief.window.end_utc,
                        "TO-108 did not allow closing silence to extend beyond the pass");
            }
            if(scenario==SpacecraftScenario::reference) {
                require(sim.path_frequencies.empty(),"reference injected a hardware trajectory");
                continue;
            }
            require(sim.path_frequencies.size()>=2&&sim.path_frequencies.front().seconds==0&&
                    std::abs(sim.path_frequencies.back().seconds-(transfer->end_utc-transfer->start_utc))<1e-6,
                    "hardware trajectory missing from emitted train");
            if(i==5)require(sim.path_frequencies.front().hz>500,"AO-73 cold shift omitted from transfer");
        }
        if(i==6) {
            // The relay is uncommanded through 01:00. Its first usable
            // interval begins after the geometry peak at this station.
            const auto sub=o.at(midnight+3470,{});
            const Site ground{sub->latitude_deg,sub->longitude_deg,0};
            const auto pass=predict_common_passes(o,ground,ground,midnight+3200,600);
            settings.scenario=SpacecraftScenario::typical;
            require(!pass.empty()&&pass[0].peak_utc<midnight+3600,"command transition fixture");
            const auto delayed=plan_transfer(o,{i,pass[0],0,{},0},ground,ground,settings,midnight+3200,1,1,0);
            require(delayed&&delayed->start_utc>=midnight+3600,"lost powered portion after uncommanded peak");
        }
        if(i==0) {
            settings.margin_db=1;
            settings.scenario=SpacecraftScenario::typical;
            auto sweep=plan_transfer(o,op,site,site,settings,t-330,5,matrix::satellite_quiet_slots,0);
            require(sweep&&sweep->end_utc-sweep->start_utc>=83&&sweep->gains.size()==64,
                    "missing full RS-44 spin interval");
            double low=100,high=-100;
            for(const auto& g:sweep->gains)if(g.gain_db) {
                low=std::min(low,*g.gain_db);high=std::max(high,*g.gain_db);
            }
            require(high-low>11.5,"long train averaged away RS-44's short null");
        }
    }
}
void fm_transfer() {
    constexpr double epoch=1797724800.;
    const auto elements=builtin_elements();
    for(const int id:{25544,27607,101101}) {
        const auto found=std::ranges::find_if(catalog(),[&](const Mode& m){return m.norad==id;});
        require(found!=catalog().end()&&found->matrix_fm()&&found->receive_only()&&
                !found->matrix_receive_only(),"FM target did not expose a Matrix-only uplink mode");
        const auto index=static_cast<std::size_t>(found-catalog().begin());
        const auto& tle=elements.at(id);
        const Orbit orbit(tle.line1,tle.line2);
        const double now=epoch+18000.;
        const auto subpoint=orbit.at(now,{});
        require(subpoint.has_value(),"missing FM spacecraft geometry");
        const Site station{subpoint->latitude_deg,subpoint->longitude_deg,0};
        const auto passes=predict_common_passes(orbit,station,station,now-420.,1500.);
        const auto pass=next_excellent_pass(passes,now-420.,25);
        require(pass.has_value(),"missing FM reference pass");
        SatelliteOpportunity op{index,*pass,0.,{}};
        op.prefer_current=true;
        SatelliteSettings settings;
        settings.watts=40.;
        settings.fm_max_watts=25.;
        settings.gain_db=12.;
        settings.margin_db=6.;
        settings.automatic_power=true;
        settings.noise=NoiseEnvironment::quiet;
        settings.orbit_scenario=OrbitScenario::exact;
        settings.fill_pass=true;
        auto choice=settings;
        choice.courtesy=matrix::AveragePower::voice;
        std::map<int,Orbit> neighbors;
        neighbors.emplace(id,orbit);
        op.courtesy_orbits=&neighbors;
        const double planned=satellite_pass_watts(orbit,op,station,settings,now);
        require(planned<=25.000001&&planned>0.,"FM Auto exceeded its explicit radio ceiling");
        const auto transfer=plan_transfer(orbit,op,station,station,choice,now,1,
            matrix::satellite_quiet_slots,{},SatelliteSchedule::simulated);
        require(transfer&&transfer->link.plan.fits&&transfer->link.effective_watts<=25.000001&&
                transfer->link.courtesy==matrix::AveragePower::full&&!transfer->affected&&
                transfer->full_drive_intervals.empty(),
                "FM plan used linear demand escalation, courtesy reduction or overlap protection");
        require(transfer->quiet==matrix::satellite_quiet_slots&&
                transfer->pass_target_seconds==pass_data_target(*found)&&
                transfer->pass_target_seconds>=20.&&transfer->pass_target_seconds<=30.,
                "FM plan did not reserve its brief, published Matrix exposure window");
        const auto live=plan_transfer(orbit,op,station,station,choice,now,1,
            matrix::satellite_quiet_slots,{},SatelliteSchedule::conditional);
        require(live&&live->pass_target_seconds==transfer->pass_target_seconds&&
                live_path_fits(orbit,*live,{},station,station,0,choice,live->start_utc),
                "FM live launch recheck lost the same public window or captured path");
        auto wrong_grid=*live;
        wrong_grid.link.plan.profile.fm_compact=!found->matrix_fm_audio();
        require(!live_path_fits(orbit,wrong_grid,{},station,station,0,choice,live->start_utc),
                "FM live launch accepted an alphabet that the receiver will not search");
        if(found->matrix_fm_audio()) {
            const auto page=plan_transfer(orbit,op,station,station,choice,now,5,
                matrix::satellite_quiet_slots,{},SatelliteSchedule::conditional);
            require(page&&page->link.plan.profile.fm_half_khz()&&
                    page->link.relay.fm_loss_db==matrix::fm::half_khz_loss_db&&
                    live_path_fits(orbit,*page,{},station,station,0,choice,page->start_utc),
                    "FM live launch did not recheck the 500 Hz page and its own projection loss");
        }
        const auto bank=pass_receive_plans(*found,found->uplink_hz,choice);
        const auto& tx=live->link.plan.profile;
        require(tx.fm_compact==found->matrix_fm_audio()&&
                std::ranges::any_of(bank,[&](const auto& plan) {
                    const auto& rx=plan.profile;
                    return rx.fm_compact==tx.fm_compact&&rx.waveform==tx.waveform&&
                           rx.position_count()==tx.position_count()&&rx.copies==tx.copies&&
                           rx.mfsk_looks==tx.mfsk_looks&&rx.mfsk_interleave_depth()==tx.mfsk_interleave_depth();
                }),"FM live reservation was absent from the peer's blind calendar bank");
        const auto path=matrix_uplink(orbit,station,{},*live,0.);
        if(found->matrix_fm_audio())
            require(!path.fixed_dial_hz&&path.dial_adjustment_hz==0&&path.audio_offsets_hz==
                    std::vector<double>{0.,0.},
                    "FM audio Doppler was translated into baseband playback");
        else {
            const auto pos=orbit.at(live->start_utc,station);
            require(pos&&!path.audio_offsets_hz.empty(),"Missing SO-131 SSB tuning trajectory");
            const auto dial=satellite_dials(*found,0.,choice,pos->range_rate_km_s);
            const auto actual=path.fixed_dial_hz.value_or(dial.tx_hz+path.dial_adjustment_hz)+
                live->link.plan.profile.transmit_audio_center_hz()+path.audio_offsets_hz.front();
            require(std::abs(actual-found->uplink_hz/(1.-pos->range_rate_km_s/299792.458))<.51,
                    "SO-131 did not retain the direct USB/USB RF path");
        }
        auto hooked=*transfer;
        hooked.uplink_error_hz=123.25;
        matrix::Simulation sim;
        apply_transfer(sim,hooked);
        require(sim.fm_relay&&sim.fm_relay->path==(found->matrix_fm_audio()?
                    matrix::FmPath::audio:matrix::FmPath::limiter)&&
                sim.fm_relay->ssb_half_width_hz==(found->matrix_fm_audio()?1100.:1600.)&&
                sim.fm_relay->uplink_error_hz==123.25&&
                sim.fm_relay->uplink_cn0_db_hz==transfer->link.relay.uplink_cn0_db_hz&&
                sim.fm_relay->loss_db==transfer->link.relay.fm_loss_db,
                "FM sampled relay hook lost its capture, remodulation or first-hop residual");
        require(found->matrix_fm_audio()?!sim.relay_cycle:
                sim.relay_cycle&&sim.relay_cycle->period_seconds==60.&&sim.relay_cycle->on_seconds==58.,
                "SO-131 renewal interruption missing or applied to another repeater");
        require(sim.fm_relay->samples.empty()&&live->fm_path.samples.empty(),
                "A synthetic antenna realization leaked into a reference or live plan");
        if(id==27607||id==101101) {
            for(auto scenario:{SpacecraftScenario::typical,SpacecraftScenario::stressed}) {
                auto variable=choice;
                variable.scenario=scenario;
                const auto dynamic=plan_transfer(orbit,op,station,station,variable,now,5,
                    matrix::satellite_quiet_slots,{},SatelliteSchedule::simulated);
                require(dynamic&&dynamic->gains.empty()&&dynamic->fm_path.samples.size()>100,
                        "FM simulation missed the physical channel or duplicated its fades");
                matrix::Simulation path;
                apply_transfer(path,*dynamic);
                require(path.fm_relay&&path.fm_relay->samples.size()==dynamic->fm_path.samples.size()&&
                        path.fm_relay->sample_seconds>0.&&path.fm_relay->sample_seconds<=.125&&
                        path.path_gains.empty(),"Physical path did not reach the FM relay");
                const auto [low,high]=std::ranges::minmax_element(path.fm_relay->samples,{},
                    &matrix::FmSample::uplink_cn0_db_hz);
                require(high->uplink_cn0_db_hz-low->uplink_cn0_db_hz>3.,"Missing zenith fade on the uplink");
            }
        }
        matrix::Simulation ordinary;
        auto non_fm=*transfer;
        non_fm.index=static_cast<std::size_t>(std::ranges::find_if(catalog(),[](const Mode& m){
            return m.norad==44909;
        })-catalog().begin());
        non_fm.link.relay.fm_repeater=false;
        apply_transfer(ordinary,non_fm);
        require(!ordinary.fm_relay,"FM transform leaked to a linear-transponder message");
    }
}
void severe_residuals() {
    // Reuse a real planned transfer and vary only its physical frequency
    // trajectory. The receiver search and the planned budget remain fixed.
    constexpr Site site{30.5129,-97.8187,0};
    const auto el=builtin_elements().at(44909);
    const Orbit orbit(el.line1,el.line2);
    constexpr double now=1797778980.-1200;
    constexpr Site peer{27.5129,-97.8187,0};
    const auto passes=predict_common_passes(orbit,site,peer,now,2400);
    require(!passes.empty(),"missing residual test pass");
    const auto planned=plan_transfer(orbit,{0,passes.front(),0,{},5},site,peer,continuous({1,6,24}),now,1,1);
    require(bool(planned),"missing residual test transfer");
    for(double shift:{-15000.,-31.2501,-31.25,0.,31.25,31.2501,15000.}) {
        for(bool varying:{false,true}) {
            auto transfer=*planned;
            transfer.residual_hz=shift;
            transfer.frequencies=varying?std::vector<matrix::SimulationFrequency>{{0,-5},{10,7}}:
                                          std::vector<matrix::SimulationFrequency>{};
            matrix::Simulation sim;
            apply_transfer(sim,transfer);
            require(sim.path_gains.size()==transfer.gains.size()&&
                    sim.block_en0_db==transfer.link.cn0_db_hz+
                        10*std::log10(transfer.link.plan.profile.data_energy_samples()/
                                      transfer.link.plan.profile.iq_rate_hz()),
                    "residual changed the planned budget");
            if(std::abs(shift)<=31.25) {
                require(sim.common_doppler_hz==shift&&sim.path_frequencies.size()==transfer.frequencies.size(),
                        "nominal scalar path changed");
                for(std::size_t i=0;i<transfer.frequencies.size();++i)
                    require(sim.path_frequencies[i].hz==transfer.frequencies[i].hz,"nominal knot changed");
            } else {
                require(sim.common_doppler_hz==0&&sim.path_frequencies.size()==(varying?2u:1u),
                        "severe residual was not moved into emitted path");
                for(std::size_t i=0;i<sim.path_frequencies.size();++i) {
                    const auto knot=sim.path_frequencies[i];
                    require(knot.seconds==(varying?transfer.frequencies[i].seconds:0)&&
                            knot.hz==shift+(varying?transfer.frequencies[i].hz:0),
                            "severe path lost its constant or varying component");
                }
            }
        }
    }
    for(double bad:{std::numeric_limits<double>::infinity(),
                    std::numeric_limits<double>::quiet_NaN(),1000001.}) {
        auto transfer=*planned;
        transfer.residual_hz=bad;
        matrix::Simulation sim;
        bool rejected=false;
        try {apply_transfer(sim,transfer);}
        catch(const std::invalid_argument&) {rejected=true;}
        require(rejected,"invalid residual accepted");
    }
    auto transfer=*planned;
    transfer.residual_hz=999999.;
    transfer.frequencies={{0,2.}};
    matrix::Simulation sim;
    bool rejected=false;
    try {apply_transfer(sim,transfer);}
    catch(const std::invalid_argument&) {rejected=true;}
    require(rejected,"out-of-range combined frequency accepted");
}
void comparative_passes() {
    // Frozen Cedar Park geometry, default reserve, one word. The first
    // common window changes viability for several unrelated spacecraft.
    const Site cedar{30.5129,-97.8187,0},nearby{27.5129,-97.8187,0};
    constexpr double now=1797778980.-1200;
    // Repeat the earlier gain comparison at the original station watts
    // and separately exercise the updated 20% Auto policy.
    struct Comparison {unsigned index; double fixed,automatic,deficit;};
    for(const auto [i,fixed,automatic,deficit]:{
            Comparison{1,2.1,35,0},Comparison{5,2.8,24.85,0},
            Comparison{6,10,50,16},Comparison{7,9.8,35,30.75}}) {
        const auto elements=builtin_elements().at(catalog()[i].norad);
        const Orbit orbit(elements.line1,elements.line2);
        const auto passes=predict_common_passes(orbit,cedar,nearby,now,86400.);
        require(!passes.empty(),"comparison has no common pass");
        const SatelliteOpportunity op{i,passes.front(),0,{},5};
        // At 1550 Hz IF the 6% and 7% steps missed reserve and 8–11%
        // took 196.608 s. Check every step against the wider capture.
        if(i==1)for(int percent=6;percent<=11;++percent) {
            const double watts=35.*percent/100.;
            const SatelliteSettings station{watts,0,13,NoiseEnvironment::typical,true};
            const auto result=assess_transfer(orbit,op,cedar,nearby,station,now,1,1);
            const auto& t=result.transfer;
            require(t&&!result.sensitivity_deficit_db&&t->link.effective_watts==watts&&
                    t->link.plan.margin_db>=station.margin_db&&t->link.plan.search.carrier_radius_hz>435&&
                    std::abs(t->end_utc-t->start_utc-(percent==6?2.048:1.536))<1.e-5&&
                    t->end_utc<=op.window.end_utc,
                    "more usable uplink power lost the shorter JO-97 train");
        }
        for(bool auto_power:{false,true}) {
            SatelliteSettings s{auto_power?40.:fixed,0,13,NoiseEnvironment::typical,auto_power};
            const double power=auto_power?automatic:fixed;
            const auto reference=assess_transfer(orbit,op,cedar,nearby,s,now,1,1);
            const bool fits=i==1||i==5;
            const double shortfall=auto_power?(i==6?9.:i==7?25.:0.):deficit;
            require(satellite_pass_watts(orbit,op,cedar,s,now)==power&&
                    bool(reference.transfer)==fits&&
                    (shortfall?reference.sensitivity_deficit_db==shortfall:!reference.sensitivity_deficit_db),
                    "profile comparison changed or timing penalty became sensitivity");
            s.relay_model.gain_basis=RelayGainBasis::idle_minus12;
            auto alternate=plan_transfer(orbit,op,cedar,nearby,s,now,1,1);
            if(i==7&&auto_power) {
                require(!alternate,"TO-108 omnidirectional receive unexpectedly fit the selected window");
                // A modest directional receive antenna recovers this fixed
                // pass at 35 W. Keep the entire interleaved word inside the
                // predicted window, with margin after the edge reserve.
                s.peer_gain_db=6;
                alternate=plan_transfer(orbit,op,cedar,nearby,s,now,1,1);
                require(alternate&&alternate->target==UplinkTarget::normal&&
                        alternate->link.effective_watts==power&&alternate->min_margin_db>=13&&
                        alternate->link.plan.profile.copies==110&&
                        alternate->link.plan.profile.mfsk_interleave_depth()==2&&
                        alternate->link.plan.profile.fsk_rate_hz()==62.5&&
                        alternate->link.plan.profile.mfsk_looks==1&&
                        std::abs(alternate->end_utc-alternate->start_utc-56.32)<1e-5&&
                        alternate->end_utc<=alternate->latest_end_utc&&
                        alternate->latest_end_utc<=op.window.end_utc,
                        "TO-108 directional receive did not recover a bounded full-pass train");
            }
            require(satellite_pass_watts(orbit,op,cedar,s,now)==power&&
                    bool(alternate)==(i!=7||auto_power),"gain changed station power or bypassed TO-108 gaps");
            if(alternate)require(alternate->link.effective_watts==power&&!alternate->gains.empty()&&
                    alternate->end_utc<=op.window.end_utc&&
                    alternate->link.cn0_db_hz<=alternate->link.relay.solo_ceiling_cn0_db_hz+1e-8,
                    "modeled pass exceeded frozen drive, duration or noise bound");
            const auto live=plan_transfer(orbit,op,cedar,nearby,s,now,1,1,{},SatelliteSchedule::conditional);
            require(bool(live)==fits&&(!live||(live->link.effective_watts==power&&
                    live->link.cn0_db_hz==reference.transfer->link.cn0_db_hz&&
                    live->opening==reference.transfer->opening)),
                    "simulation comparison changed the conditional live train");
        }
    }
}
void conditional_schedule() {
    // Put the station under a genuine AO-7 position while the illustrative
    // alternating schedule has mode A off. The live forecast cannot infer
    // an actual mode decision from that artificial simulation calendar.
    constexpr double at=1797784380.;
    const auto elements=builtin_elements().at(7530);
    const Orbit orbit(elements.line1,elements.line2);
    const auto p=orbit.at(at,{});
    require(bool(p),"missing AO-7 geometry for conditional forecast");
    const Site station{p->latitude_deg,p->longitude_deg,0};
    const auto passes=predict_common_passes(orbit,station,station,at-600,1200.);
    require(passes.size()==1,"missing overhead AO-7 conditional window");
    const SatelliteOpportunity op{3,passes.front(),0,{}};
    const SatelliteSettings settings{4,24,0};
    const auto live=assess_transfer(orbit,op,station,station,settings,at-600,1,1,{},
        SatelliteSchedule::conditional);
    require(live.transfer&&!live.sensitivity_deficit_db&&
            live.transfer->schedule==SatelliteSchedule::conditional&&
            live.transfer->gains.empty()&&live.transfer->residual_hz==0,
            "conditional AO-7 forecast inherited a simulated duty or physical path");
    require(!spacecraft_covers(orbit,catalog()[3],live.transfer->start_utc,
                live.transfer->end_utc-live.transfer->start_utc,settings.scenario),
            "AO-7 regression did not exercise the suppressed simulation mode");
    const auto simulated=assess_transfer(orbit,op,station,station,settings,at-600,1,1,{},
        SatelliteSchedule::simulated);
    require(!simulated.transfer&&!simulated.sensitivity_deficit_db,
            "simulated AO-7 ignored its selected duty schedule");
    matrix::Simulation signal;
    bool rejected=false;
    try {apply_transfer(signal,*live.transfer);}
    catch(const std::invalid_argument&) {rejected=true;}
    require(rejected,"conditional forecast supplied a simulated physical path");
}
void ao73_thermal_windows() {
    // Precise OMM and CP.tsv in the archived Dec 28 AO-73 field test.
    // At both recovered openings the satellite was already in shadow.
    GeneralPerturbations gp{39444,1798364483.536031961,97.8521,337.4995,.0032649,
                            265.59,94.1598,15.1184127,.00020694576,.0000351};
    const Orbit orbit(gp);
    constexpr double entry=1798451956.,exit=1798453290.;
    for(double t:{1798452495.360,1798452609.024}) {
        const auto p=orbit.at(t,{});
        require(p&&sunlight_fraction(*p,t)==0.&&ao73_thermal_eligible(orbit,t)&&
                ao73_acquisition_prior_hz(orbit,t)==1000.,
                "lost a verified early-eclipse AO-73 return or reversed the acquisition prior");
    }
    require(ao73_thermal_eligible(orbit,entry+895)&&!ao73_thermal_eligible(orbit,entry+905)&&
            !ao73_thermal_eligible(orbit,exit+295)&&ao73_thermal_eligible(orbit,exit+305)&&
            ao73_acquisition_prior_hz(orbit,exit+305)==0.,
            "AO-73 deep shadow or thermal recovery interval missing");
    require(!ao73_thermal_eligible(orbit,NAN)&&!ao73_thermal_eligible(orbit,entry,{NAN})&&
            !ao73_thermal_eligible(orbit,entry+895,{20.}),
            "AO-73 accepted missing ephemeris data or ignored the orbital adjustment");

    // Synthetic changes in orbit plane create a grazing 13.5 min eclipse
    // followed by sunrise and a full orbit with no shadow, respectively.
    gp.node_deg=344.9995;
    const Orbit graze(gp);
    require(sunlight_fraction(*graze.at(entry+930,{}),entry+930)==0.&&
            sunlight_fraction(*graze.at(entry+1100,{}),entry+1100)==1.&&
            ao73_thermal_eligible(graze,entry+1100),
            "a short eclipse became colder after reillumination");
    gp.node_deg=349.4995;
    const Orbit summer(gp);
    for(double t=entry;t<entry+5800;t+=60)
        require(ao73_thermal_eligible(summer,t)&&ao73_acquisition_prior_hz(summer,t)==0.,
                "AO-73 excluded a sustained sunlit arc");

    const auto sub=orbit.at(entry+960,{});
    const Site site{sub->latitude_deg,sub->longitude_deg,0};
    const SatelliteSettings settings{4,16,0};
    const auto offset=matrix_channel(catalog()[5]).offset_hz;
    SatelliteOpportunity partial{5,{entry+650,entry+1100,entry+960,90},offset,{}};
    partial.launch_slack_seconds=15;
    auto cold=partial;
    cold.window.start_utc=entry+915;
    for(auto kind:{SatelliteSchedule::conditional,SatelliteSchedule::simulated}) {
        require(!plan_transfer(orbit,cold,site,site,settings,entry,1,1,0,kind),
                "scheduled an AO-73 train entirely in deep eclipse");
        const auto fit=plan_transfer(orbit,partial,site,site,settings,entry,1,1,0,kind);
        require(fit&&fit->latest_end_utc<entry+900&&*fit->link.inputs.carrier_hz==435142000.,
                "AO-73 lost the warm part of a pass or changed its fixed uplink");
        if(kind==SatelliteSchedule::conditional) {
            require(live_path_fits(orbit,*fit,{},site,site,0,settings,fit->start_utc),
                    "valid early AO-73 opening failed the live guard");
            auto delayed=*fit;
            delayed.latest_end_utc=entry+915;
            require(!live_path_fits(orbit,delayed,{},site,site,0,settings,delayed.start_utc),
                    "AO-73 launch allowance extended into the cold interval");
        }
    }
}
void ao7_illumination() {
    // This fixture deliberately uses the propagated geometry as a geometric
    // test, not a claim about AO-7's present operating mode or orbit accuracy.
    const auto elements=builtin_elements().at(7530);
    const Orbit orbit(elements.line1,elements.line2);
    constexpr double dark=1811172820.,sun=1811172650.,later=1811173100.;
    const auto p=orbit.at(dark,{});
    const auto s=orbit.at(sun,{});
    require(p&&s&&sunlight_fraction(*p,dark)==0&&sunlight_fraction(*s,sun)>0,
            "AO-7 fixture must include full shadow and sunlight");
    const Site station{p->latitude_deg,p->longitude_deg,0};
    const SatelliteSettings settings{4,24,0};
    for(std::size_t mode:{3u,4u}) {
        const SatelliteOpportunity dark_pass{mode,{dark-5,dark+5,dark,90},0,{}};
        require(!plan_transfer(orbit,dark_pass,station,station,settings,dark-5,1,1,{},
                               SatelliteSchedule::conditional),
                "conditional AO-7 scheduled in full shadow");
        // The common-window peak is dark but usable sunlight exists on
        // both sides. A complete train must fit one illuminated fragment.
        const SatelliteOpportunity partial{mode,{sun,later,dark,90},0,{}};
        const auto fit=plan_transfer(orbit,partial,station,station,settings,sun,1,1,{},
                                     SatelliteSchedule::conditional);
        require(fit.has_value(),"AO-7 lost an illuminated part of a mixed pass");
        for(double t:{fit->start_utc,fit->latest_end_utc}) {
            const auto sample=orbit.at(t,{});
            require(sample&&sunlight_fraction(*sample,t)>0,
                    "AO-7 train crossed full shadow");
        }
        require(live_path_fits(orbit,*fit,{},station,station,0,settings,fit->start_utc),
                "illuminated AO-7 launch rejected");
        auto extended=*fit;
        extended.latest_end_utc=dark;
        if(extended.start_utc<dark&&extended.latest_end_utc>=extended.start_utc)
            require(!live_path_fits(orbit,extended,{},station,station,0,settings,extended.start_utc),
                    "AO-7 launch revalidation ignored shadow");
        else {
            extended=*fit;
            extended.start_utc=dark;
            extended.latest_end_utc=dark+1;
            require(!live_path_fits(orbit,extended,{},station,station,0,settings,dark),
                    "AO-7 launch revalidation accepted shadow");
        }
    }
}
void geo_transfer() {
    const auto elements=builtin_elements().at(43700);
    const Orbit orbit(elements.line1,elements.line2);
    const double now=orbit.epoch_utc();
    const Site london{51.51,-.13,0},amsterdam{52.37,4.89,0},cedar{30.503322,-97.801092,0};
    const SatelliteOpportunity op{2,{now,now+86400,now,26,true},-150000,{}};
    SatelliteSettings settings;
    settings.automatic_power=true;
    settings.qo100=Qo100Station{};
    settings.qo100->reference=Qo100Reference::stable;
    require(!plan_transfer(orbit,op,london,amsterdam,settings,now,1,2),
            "automatic schedule accepted direct microwave dials");
    settings.bands=SatelliteBands::microwave;
    settings.qo100->tx_lo_hz=2256e6;
    require(!plan_transfer(orbit,op,london,amsterdam,settings,now,1,2)&&
            !assess_transfer(orbit,op,london,amsterdam,settings,now,1,2).sensitivity_deficit_db,
            "unencodable direct downlink treated as a viable or sensitivity-limited pass");
    settings.qo100->rx_lo_hz=9750e6;
    require(plan_transfer(orbit,op,london,amsterdam,settings,now,1,2).has_value(),
            "representable 739.6 MHz IF rejected by stock tuning table");
    for(double edge:{144e6,430e6}) {
        auto converted=settings;
        converted.qo100->tx_lo_hz=2400100000.-edge-1550;
        bool below=false,above=false;
        const double fixed=satellite_pass_watts(orbit,op,london,converted,now);
        require(fixed>0&&fixed<4,"converted pass lost the automatic illumination limit");
        for(int k=0;k<96;++k) {
            const auto p=orbit.at(now+900*k,london);
            require(bool(p),"missing converter test geometry");
            const auto dial=satellite_dials(catalog()[2],op.offset,converted,p->range_rate_km_s);
            below|=dial.tx_hz<edge;above|=dial.tx_hz>edge;
            require(dial.supported&&fixed<=satellite_drive_watts(catalog()[2],*p,converted,op.offset),
                    "edge crossing escaped drive limit");
        }
        require(below&&above,"Doppler did not cross the test edge");
        for(auto kind:{SatelliteSchedule::simulated,SatelliteSchedule::conditional}) {
            auto plan=plan_transfer(orbit,op,london,amsterdam,converted,now,1,2,{},kind);
            require(plan&&plan->link.effective_watts==fixed,"edge crossing changed power policy or lost the pass");
        }
    }
    settings.qo100->rx_lo_hz=10345e6;
    auto limited=settings;
    limited.automatic_power=false;
    for(const auto bands:{SatelliteBands::amateur,SatelliteBands::extended}) {
        limited.bands=bands;
        require(!plan_transfer(orbit,op,london,amsterdam,limited,now,1,2)&&
                !plan_transfer(orbit,op,london,london,limited,now,1,2,{},SatelliteSchedule::conditional),
                "manual control bypassed the selected satellite frequency range");
    }
    const auto simulated=plan_transfer(orbit,op,london,amsterdam,settings,now,1,2);
    require(simulated&&simulated->link.plan.fits&&simulated->end_utc>simulated->start_utc,
            "verified QO-100 failed to schedule a complete train");
    const auto& geo=simulated->link;
    require(geo.inputs.mfsk_min_depth==5&&
            ((geo.plan.profile.coded_mfsk&&geo.plan.profile.mfsk_interleave_depth()>=5)||
             geo.plan.preferred_rate_note.find("5 words unavailable")!=std::string::npos||
             geo.plan.preferred_rate_note.find("5-word satellite preference")!=std::string::npos),
            "QO-100 lost its five-word preference or fallback explanation");
    const double watts=simulated->link.effective_watts;
    require(watts>0&&watts<=4&&std::abs(watts*2-std::round(watts*2))<1e-8,
            "QO-100 exciter power is outside IC-7100 steps or cap");
    const double middle=(simulated->start_utc+simulated->end_utc)*.5;
    const auto up=orbit.at(middle,london),down=orbit.at(middle,amsterdam);
    require(up&&down&&up->elevation_deg>5&&down->elevation_deg>5,"invalid QO-100 fixture geometry");
    const double expected=(up->range_km+down->range_km)/299792.458;
    matrix::Simulation sim;
    apply_transfer(sim,*simulated);
    require(sim.scheduled_data_utc==simulated->opening&&
            std::abs(sim.arrival_seconds-expected)<1e-8&&expected>.23&&expected<.3,
            "QO-100 physical light time or waveform opening was lost");
    require(!plan_transfer(orbit,op,cedar,amsterdam,settings,now,1,2),
            "QO-100 accepted a station below the horizon");
    const auto live=plan_transfer(orbit,op,london,amsterdam,settings,now,1,2,{},
                                  SatelliteSchedule::conditional);
    require(live&&live->link.plan.fits&&live->gains.empty(),
            "verified QO-100 conditional forecast failed");
    // GEO contacts start at the next waveform opening, even if the supplied
    // visibility window has a later peak and is not marked continuous.
    auto current=op;
    current.window.start_utc=now-60;
    current.window.peak_utc=now+3600;
    current.window.continuous=false;
    auto future=current;
    future.window.start_utc=now+60;
    future.prefer_current=true;
    for(const auto kind:{SatelliteSchedule::simulated,SatelliteSchedule::conditional}) {
        const auto immediate=plan_transfer(orbit,current,london,amsterdam,settings,now,1,2,{},kind);
        const auto assessed=assess_transfer(orbit,current,london,amsterdam,settings,now,1,2,{},kind);
        require(immediate&&assessed.transfer,"current GEO contact failed");
        const auto period=std::chrono::duration<double>(immediate->link.plan.profile.utc_opening_period()).count();
        require(immediate->start_utc>=now&&immediate->start_utc-now<=period+.001,
                "GEO contact waited for a later peak");
        require(!plan_transfer(orbit,future,london,amsterdam,settings,now,1,2,{},kind),
                "GEO contact reserved a future window");
        const auto absent=assess_transfer(orbit,future,london,amsterdam,settings,now,1,2,{},kind);
        require(!absent.transfer&&!absent.sensitivity_deficit_db&&
                absent.failure==SatellitePassAssessment::no_path,"future GEO window appeared usable");
    }
    require(satellite_pass_watts(orbit,future,london,settings,now)==0,
            "future GEO window supplied a current drive limit");
    bool rejected=false;
    try {apply_transfer(sim,*live);} catch(const std::invalid_argument&) {rejected=true;}
    require(rejected,"conditional QO-100 forecast supplied a simulated path");
    settings.qo100->reference=Qo100Reference::unverified;
    require(!plan_transfer(orbit,op,london,amsterdam,settings,now,1,2)&&
            !plan_transfer(orbit,op,london,amsterdam,settings,now,1,2,{},SatelliteSchedule::conditional),
            "unverified QO-100 reference was treated as stable");
}
}
#include "matrix_pass_bank.hpp"
#include "matrix_so50_coverage.hpp"
#include "matrix_so131_passes.hpp"
#include "matrix_so131_coverage.hpp"
#include "matrix_ao7_diversity.hpp"
int main(int argc, char** argv) try {
    if(argc==2&&std::string_view(argv[1])=="--so131-passes"){so131_passes(false);return 0;}
    if(argc==2&&std::string_view(argv[1])=="--so131-replay"){so131_passes(true);return 0;}
    if(argc==6&&std::string_view(argv[1])=="--so131-coverage"){
        so131_coverage(argv[2],coverage_argument(argv[3]),coverage_argument(argv[4]),coverage_argument(argv[5]));
        return 0;
    }
    if(argc==6&&std::string_view(argv[1])=="--so50-coverage"){
        so50_coverage(argv[2],coverage_argument(argv[3]),coverage_argument(argv[4]),coverage_argument(argv[5]));
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--pass-replay"){replay_pass(44881);replay_pass(44909);return 0;}
    if(argc==2&&std::string_view(argv[1])=="--replay-fm-pass"){
        for(bool weak:{false,true})for(int id:{25544,27607})replay_fm_pass(id,weak);
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--timing-pass"){measure_pass_bank();return 0;}
    if(argc==2&&std::string_view(argv[1])=="--timing-fm-pass"){measure_pass_bank(25544);measure_pass_bank(27607);return 0;}
    check_matrix_pass_bank();
    check_so50_path();
    check_so131_path();
    check_ao7_diversity();
    ao73_thermal_windows();
    check_pass_durations();
    test();reception_area();marginal_power();interval_power();shared_profile();declared_relay_reception();comparative_passes();conditional_schedule();ao7_illumination();physical_scenarios();fm_transfer();severe_residuals();geo_transfer();std::cout<<"Satellite transfer checks passed\n";}
catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
