#include "../src/gui/matrix/satellite_transfer.hpp"
#include "../src/matrix/tone_observation.hpp"
#include "datapump/matrix/fm.hpp"
#include "datapump/satellite/uplink.hpp"
#include "datapump/satellite/traffic.hpp"
#include "datapump/satellite/region.hpp"
#include "datapump/satellite/station_loss.hpp"
#include "datapump/satellite/simulation.hpp"
#include "datapump/satellite/illumination.hpp"
#include "datapump/satellite/ao73.hpp"
#include "datapump/satellite/so131.hpp"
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
    // A spherical cap's area is proportional to the excess of squared
    // slant range over squared altitude at fixed spacecraft height.
    for(double height:{340.,500.,1425.}) {
        const auto edge=broadcast_downlink(height,1.);
        require(edge&&std::abs(edge->elevation_deg-5.)<1.e-9,"invalid visible footprint");
        for(double fraction:{.5,.25,.125,.0625}) {
            const auto p=broadcast_downlink(height,fraction);
            require(p&&p->elevation_deg>5.&&p->elevation_deg<90.&&
                    std::abs((p->range_km*p->range_km-height*height)/
                        (edge->range_km*edge->range_km-height*height)-fraction)<1.e-9,
                    "broadcast radius was confused with surface area");
        }
    }
    require(!broadcast_downlink(0.)&&!broadcast_downlink(500.,0.)&&
            !broadcast_downlink(500.,1.1)&&!broadcast_downlink(std::numeric_limits<double>::quiet_NaN()),
            "accepted an invalid broadcast footprint");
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
void installed_coverage() {
    const Orbit orbit(builtin_elements().at(44909));
    const Site tx{30.5129,-97.8187},rx{27.5129,-97.8187};
    constexpr double now=1797777780.;
    const auto passes=predict_passes(orbit,tx,now,7.*86400.);
    require(passes.size()>25,"missing installed-antenna fixtures");
    SatelliteSettings settings{0,0,13,NoiseEnvironment::typical,true};
    settings.fill_pass=true;
    auto offer=[&](std::size_t i,bool filter,unsigned miles=0,bool* rejected=nullptr) {
        SatelliteOpportunity op{0,passes[i],0.,{},5};
        op.launch_slack_seconds=15.;
        op.check_receiver=filter;
        op.reception_radius_miles=miles;
        return plan_transfer(orbit,op,tx,rx,settings,now,1,matrix::satellite_quiet_slots,
                             {},SatelliteSchedule::conditional,rejected);
    };
    const auto flat=offer(0,true);
    require(flat&&flat->coverage_fraction==.5&&passes[0].peak_elevation_deg>74.&&
            live_path_fits(orbit,*flat,{},tx,rx,0,settings,flat->start_utc),
            "missing flat-gain broadcast over the high pass");
    settings.automatic_tx_antenna=settings.automatic_rx_antenna=true;
    const auto local=offer(0,false),point=offer(0,true),disk=offer(0,true,25);
    require(local&&local->coverage_fraction==.25&&local->weakest_sample_margin_db&&
            *local->weakest_sample_margin_db<settings.margin_db&&local->min_margin_db>15.&&
            !live_path_fits(orbit,*flat,{},tx,rx,0,settings,flat->start_utc)&&
            live_path_fits(orbit,*local,{},tx,rx,0,settings,local->start_utc),
            "installed antenna failed to narrow the footprint or a brief fade vetoed a strong word");
    bool rejected=false;
    require(point&&disk&&point->opening==local->opening&&disk->opening==local->opening&&
            point->latest_end_utc==local->latest_end_utc&&disk->latest_end_utc==local->latest_end_utc&&
            point->coverage_fraction==local->coverage_fraction&&disk->coverage_fraction==local->coverage_fraction&&
            point->min_margin_db==local->min_margin_db&&disk->min_margin_db==local->min_margin_db&&
            point->link.effective_watts==local->link.effective_watts&&disk->link.effective_watts==local->link.effective_watts&&
            !local->receiver_margin_db&&point->receiver_margin_db&&*point->receiver_margin_db>=settings.margin_db&&
            disk->receiver_margin_db&&*disk->receiver_margin_db>=settings.margin_db&&
            *disk->receiver_margin_db<*point->receiver_margin_db&&
            live_path_fits(orbit,*point,{},tx,rx,0,settings,point->start_utc)&&
            live_path_fits(orbit,*disk,{},tx,rx,25,settings,disk->start_utc)&&
            live_path_fits(orbit,*disk,{},tx,rx,25,settings,disk->start_utc+15.)&&
            !live_path_fits(orbit,*disk,{},tx,rx,25,settings,disk->start_utc+16.)&&
            !offer(0,true,50,&rejected)&&rejected&&
            !live_path_fits(orbit,*disk,{},tx,rx,50,settings,disk->start_utc),
            "installed receiver disk changed the broadcast or lost its independent launch checks");

    // Independent midpoint integration of the physical path, with two
    // samples per placement instead of the planner's orbit interpolation.
    // For one word each tone belongs to the same lane. Rewrite the
    // saturation correction in terms of the mean and variance of power.
    const auto margin=[&](const SatelliteTransfer& t,std::optional<Site> receiver,bool clear=false) {
        auto budget=settings;
        budget.minimum_word_seconds=t.link.inputs.interruption.minimum_word_seconds;
        budget.courtesy=t.link.courtesy;
        const auto& plan=t.link.plan;
        const auto& p=plan.profile;
        const double threshold=plan.cn0_db_hz-plan.margin_db;
        const double cadence=t.grid_seconds(),tone=double(p.tone_samples())/p.iq_rate_hz();
        const auto n=p.tone_count();
        const double cutoff=plan.mfsk_minimum_tones;
        const auto retained=clear?n:std::size_t(std::lround(n*(1.-plan.modeled_outage_fraction)));
        require(t.payload_words==1&&std::abs(t.end_utc-t.start_utc-n*tone)<.001&&
                cadence>0.&&cutoff>0.&&cutoff<retained&&(clear||retained<n),"expected one interrupted RS-44 word");
        double worst=std::numeric_limits<double>::infinity();
        for(double delay=0.;delay<=t.latest_end_utc-t.end_utc;delay+=cadence) {
            std::vector<double> powers(n);
            for(std::size_t k=0;k<n;++k) {
                double power=0.;
                for(double offset:{.25,.75}) {
                    const double utc=t.start_utc+delay+(k+offset)*tone;
                    const auto up=orbit.at(utc,tx);
                    require(up&&up->elevation_deg>=5.,"RS-44 lost local visibility during DATA");
                    const auto down=receiver?orbit.at(utc,*receiver):
                        broadcast_downlink(up->altitude_km,t.coverage_fraction);
                    require(down&&down->elevation_deg>=5.,"RS-44 lost receiver visibility during DATA");
                    power+=.5*std::pow(10.,satellite_cn0(catalog()[0],*up,*down,budget)/10.);
                }
                powers[k]=power;
            }
            // Let the modeled outage remove the brightest placements.
            // Solve for the clipping ceiling by bisection, independently
            // of the planner's sorted-prefix formula.
            std::ranges::sort(powers);
            powers.resize(retained);
            double lo=0.,hi=powers.back();
            for(int i=0;i<24;++i) {
                const double ceiling=.5*(lo+hi);
                double total=0.;
                for(double power:powers)total+=std::min(power,ceiling);
                if(total>ceiling*cutoff)lo=ceiling;else hi=ceiling;
            }
            double sum=0.,squares=0.;
            for(double power:powers) {
                const double capped=std::min(power,hi);
                sum+=capped;
                squares+=capped*capped;
            }
            const double mean=sum/retained,variance=squares/retained-mean*mean;
            const double usable=mean*mean-variance*cutoff/(retained-cutoff);
            require(usable>0.,"insufficient effective placements on installed path");
            worst=std::min(worst,5.*std::log10(usable)-threshold);
        }
        return worst;
    };
    require(std::abs(margin(*local,{})-local->min_margin_db)<.05&&
            std::abs(margin(*point,rx)-*point->receiver_margin_db)<.05,
            "integrated word margin disagreed with the sampled broadcast or physical point");
    const auto& booked=local->link.plan;
    const auto reference=pass_word_plan(*booked.profile.satellite_channel,*local->link.inputs.carrier_hz,
                                        local->link.inputs.interruption,satellite_page_depth);
    require(reference.uninterrupted_margin_db&&booked.uninterrupted_margin_db&&
            std::abs(margin(*local,{},true)+*reference.uninterrupted_margin_db-reference.margin_db-
                     *booked.uninterrupted_margin_db)<.05,
            "clear margin did not restore the actual brightest placements on the same path");
    auto corrupt=*local;
    ++corrupt.payload_words;
    require(!live_path_fits(orbit,corrupt,{},tx,rx,0,settings,corrupt.start_utc),
            "preflight credited a word that was absent from the booking");
    corrupt=*local;
    corrupt.weakest_sample_margin_db.reset();
    require(!live_path_fits(orbit,corrupt,{},tx,rx,0,settings,corrupt.start_utc),
            "an incomplete word-energy booking bypassed preflight");
    // The near edge can be closer to the vertical's zenith null. Check
    // each physical station over every possible grid-aligned DATA word.
    for(int k=0;k<12;++k) {
        const auto site=circle_site(rx,25,2*std::numbers::pi*k/12.);
        require(margin(*disk,site)>=*disk->receiver_margin_db,
                "regional Auto vertical margin exceeded the physical edge");
    }
    const auto weak=offer(15,false);
    rejected=false;
    require(weak&&weak->min_margin_db>=settings.margin_db&&margin(*weak,rx)<settings.margin_db&&
            !offer(15,true,0,&rejected)&&rejected,
            "an adequate broadcast reference hid a visible but weak actual receiver");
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

    // Keep the entire uplink pass when checking a distant reception area.
    const Site cedar{30.5129,-97.8187,0},nearby{27.5129,-97.8187,0};
    constexpr double now=1797778980.-1200;
    const auto windows=predict_passes(orbit,cedar,now,2400.);
    require(windows.size()==1,"missing Cedar Park uplink window");
    const SatelliteOpportunity rs{0,windows.front(),0,{},5};
    // Even a long common window cannot substitute for the frozen train.
    // The far edge can fail its reserve despite good mutual visibility.
    const auto regional_windows=predict_common_passes(orbit,cedar,nearby,now,2400.,{},5.,1000);
    require(regional_windows.size()==1&&regional_windows.front().peak_elevation_deg>20,
            "lost the common reception window");
    auto point=rs;point.launch_slack_seconds=15;
    auto area=point;area.reception_radius_miles=1000;
    constexpr auto conditional=SatelliteSchedule::conditional;
    const auto center=plan_transfer(orbit,point,cedar,nearby,continuous({2.5,0,15}),now,1,1,{},conditional);
    const auto shortfall=assess_transfer(orbit,area,cedar,nearby,continuous({2.5,0,15}),now,1,1,{},conditional);
    const auto stronger=assess_transfer(orbit,area,cedar,nearby,continuous({4,0,15}),now,1,1,{},conditional);
    const auto lower=plan_transfer(orbit,area,cedar,nearby,continuous({6,0,13}),now,1,matrix::satellite_quiet_slots,{},conditional);
    auto untargeted=area;untargeted.check_receiver=false;
    const auto general=plan_transfer(orbit,untargeted,cedar,nearby,continuous({6,0,13}),now,1,
                                     matrix::satellite_quiet_slots,{},conditional);
    require(center&&!shortfall.transfer&&!shortfall.sensitivity_deficit_db&&
            shortfall.failure==SatellitePassAssessment::receiver_unreachable&&
            !stronger.transfer&&!stronger.sensitivity_deficit_db&&
            stronger.failure==SatellitePassAssessment::receiver_unreachable&&
            lower&&lower->link.plan.margin_db>=13&&lower->latest_end_utc<area.window.end_utc&&
            lower->receiver_margin_db&&*lower->receiver_margin_db>=13&&general&&!general->receiver_margin_db&&
            general->opening==lower->opening&&general->end_utc==lower->end_utc&&
            lower->coverage_fraction==.5&&general->link.cn0_db_hz==lower->link.cn0_db_hz,
            "receiver area retimed the broadcast or changed the sensitivity diagnosis");
    require(!live_path_fits(orbit,*center,{},cedar,nearby,1000,continuous({2.5,0,15}),center->start_utc)&&
            live_path_fits(orbit,*lower,{},cedar,nearby,1000,continuous({6,0,13}),lower->start_utc),
            "live launch admitted a center-only profile or rejected the regional profile");
    // This high-reserve profile uses the full aperture. Its complete
    // DATA word serves the quarter-area reference even though the
    // weakest instant falls below reserve. The shorter waveforms in
    // the declared-channel replay below require the six-window search.
    const auto bank=plan_transfer(orbit,rs,cedar,nearby,continuous({1,6,24}),now,1,1);
    require(bank&&bank->payload_words==1&&bank->link.plan.profile.coded_mfsk&&
            bank->link.plan.profile.position_count()==32&&
            bank->link.plan.search.mfsk_windows()==1&&bank->coverage_fraction==.25&&bank->link.plan.profile.copies==47&&
            bank->link.plan.profile.mfsk_interleave_depth()==4&&
            bank->link.plan.profile.fsk_rate_hz()==6.25&&bank->link.plan.profile.mfsk_looks==10&&
            bank->weakest_sample_margin_db&&*bank->weakest_sample_margin_db<24&&
            bank->link.plan.margin_db>=24&&std::abs(bank->end_utc-bank->start_utc-240.64)<1.e-5&&
            std::abs(bank->end_utc-bank->start_utc-bank->link.plan.word_seconds)<1.e-6,
            "guarded one-word calendar missing from satellite transfer");
    matrix::Simulation signal;
    apply_transfer(signal,*bank);
    require(signal.scheduled_data_utc==bank->opening&&signal.path_gains.size()==49&&
            std::abs(signal.common_doppler_hz-8.34308)<.01,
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
            absent.failure==SatellitePassAssessment::receiver_unreachable,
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

    SatelliteSettings controlled{0,3,13,NoiseEnvironment::typical,true};
    const double preset=satellite_pass_watts(orbit,rs,cedar,controlled,now);
    require(preset==50,"RS-44 Auto lost the low-angle VHF setting");
    const auto omni=continuous({0,0,13,NoiseEnvironment::typical,true});
    for(int k=0;k<=128;++k) {
        const auto at=rs.window.start_utc+.25+(rs.window.end_utc-rs.window.start_utc-.5)*k/128.;
        const auto up=orbit.at(at,cedar);
        require(up&&satellite_pass_watts(orbit,rs,cedar,controlled,at)==
                satellite_drive_watts(catalog()[0],*up,omni),
                "tracking preset did not follow the transmitter elevation independently of gain");
    }
    const Position close{0,0,100,0,90,100,0};
    require(satellite_drive_watts(catalog()[0],close,omni)==50&&
            satellite_drive_watts(catalog()[1],close,omni)==35&&
            satellite_drive_watts(catalog()[4],close,omni)==35,
            "Matrix Auto lost the high-angle setting on a linear relay");
    // Keep the original 2.5 W sensitivity experiment at the same drive.
    // The half-area reference now fits one long word at depth one.
    const auto limited=continuous({2.5,0,13,NoiseEnvironment::typical,true});
    const auto nominal=assess_transfer(orbit,rs,cedar,nearby,limited,now,1,1);
    require(nominal.transfer&&!nominal.sensitivity_deficit_db&&
            nominal.transfer->link.effective_watts==2.5&&nominal.transfer->coverage_fraction==.5&&
            nominal.transfer->link.plan.profile.mfsk_interleave_depth()==1&&
            nominal.transfer->link.plan.profile.copies==103&&nominal.transfer->min_margin_db>=13.&&
            std::abs(nominal.transfer->end_utc-nominal.transfer->start_utc-527.36)<1.e-5&&
            nominal.transfer->end_utc<=nominal.transfer->latest_end_utc,
            "broadcast lost modeled linear amplification");
    // Same geometry, 13 dB reserve and an explicit station limit.
    // The unresolved gain can change eligibility and the whole train.
    struct GainCase {double gain,duration,deficit,area;};
    for(const auto [gain,duration,deficit,fraction]:{GainCase{-10.,0.,2.75,0.},GainCase{-7.5,0.,.25,0.},
            GainCase{-6.,240.64,0.,.0625},GainCase{-5.,240.64,0.,.125},
            GainCase{7.,20.48,0.,.5},GainCase{10.,3.072,0.,.5}}) {
        auto choice=limited;
        choice.relay_model.gain_delta_db=gain;
        auto unrestricted=controlled;
        unrestricted.relay_model=choice.relay_model;
        require(satellite_pass_watts(orbit,rs,cedar,unrestricted,now)==preset,
                "a simulated gain hypothesis changed Auto drive");
        const auto forecast=assess_transfer(orbit,rs,cedar,nearby,choice,now,1,1);
        const auto& train=forecast.transfer;
        require(satellite_pass_watts(orbit,rs,cedar,choice,now)==2.5&&
                (duration?(train&&train->link.effective_watts==2.5&&
                  train->coverage_fraction==fraction&&train->min_margin_db>=13.&&
                  train->link.plan.profile.mfsk_interleave_depth()>1&&
                  std::abs(train->end_utc-train->start_utc-duration)<1.e-5&&
                  train->end_utc<=train->latest_end_utc&&
                  !train->gains.empty()&&std::abs(train->link.relay.linear_gain_db-
                      transponder(catalog()[0]).gain_db()-gain)<1.e-6):
                  (!train&&forecast.sensitivity_deficit_db&&
                   std::abs(*forecast.sensitivity_deficit_db-deficit)<.01)),
                "relay hypothesis did not reach the whole pass at fixed drive");
        if(gain==-6.) {
            // The nearby receiver now qualifies. Farther east the relay
            // remains visible throughout, but the same train falls short.
            const Site distant{nearby.latitude_deg,nearby.longitude_deg+15.,0};
            auto local=rs;local.check_receiver=false;
            const auto fallback=plan_transfer(orbit,local,cedar,distant,choice,now,1,1);
            const auto remote=assess_transfer(orbit,rs,cedar,distant,choice,now,1,1);
            const auto first=orbit.at(train->start_utc,distant),last=orbit.at(train->end_utc,distant);
            require(first&&last&&first->elevation_deg>25.&&last->elevation_deg>25.&&
                    fallback&&fallback->coverage_fraction==fraction&&fallback->opening==train->opening&&
                    fallback->end_utc==train->end_utc&&!remote.transfer&&!remote.sensitivity_deficit_db&&
                    remote.failure==SatellitePassAssessment::receiver_unreachable,
                    "marginal local offer ignored a weak real downlink");
        }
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
        {0,0,0,NoiseEnvironment::typical,true},now,1,1);
    require(low_reserve&&low_reserve->link.effective_watts==satellite_pass_watts(orbit,rs,cedar,omni,low_reserve->start_utc)&&
            std::abs(low_reserve->link.inputs.transmit_dbm-
                (30+10*std::log10(low_reserve->link.effective_watts)))<1.e-9&&
            !low_reserve->gains.empty(),
            "automatic transfer lost the opening PEP or physical path");
    for(auto kind:{SatelliteSchedule::simulated,SatelliteSchedule::conditional}) {
        const auto pass=plan_transfer(orbit,rs,cedar,nearby,omni,now,1,1,{},kind);
        require(pass&&pass->link.effective_watts==50&&
                pass->link.plan.profile.mfsk_interleave_depth()>1&&
                std::abs(pass->end_utc-pass->start_utc-2.048)<1.e-5&&
                pass->latest_end_utc<rs.window.end_utc,
                "full-range Auto lost the 0 dBi broadcast drive or calendar");
    }
    auto full=controlled;
    full.gain_db=-6;full.margin_db=0;
    for(double watts:{5.,40.,4.}) {
        full.watts=watts;
        require(satellite_pass_watts(orbit,rs,cedar,full,now)==watts,
                "explicit station watts were reinterpreted as Auto");
        for(auto kind:{SatelliteSchedule::simulated,SatelliteSchedule::conditional}) {
            const auto plan=plan_transfer(orbit,rs,cedar,nearby,full,now,1,1,{},kind);
            require(plan&&plan->link.effective_watts==watts&&
                    std::abs(plan->link.inputs.transmit_dbm-30-10*std::log10(watts))<1.e-9,
                    "scheduled transfer lost its fixed drive");
        }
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
    controlled.watts=0;controlled.gain_db=36;
    require(satellite_pass_watts(orbit,rs,cedar,controlled,now)==preset,
            "antenna gain imposed a hidden Auto drive limit");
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
    auto station=continuous({0,0,13,NoiseEnvironment::typical,true});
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
    const auto channel=matrix::SatelliteChannel::scheduled(mode.norad);
    auto receive=shared_satellite_plan(channel,mode.uplink_hz+op.offset,*peer.shared_cn0_db_hz,
                                       peer.margin_db,matrix_interruption(mode,peer.gap_seconds));
    const auto& send=offer->link.plan.profile;
    const auto& listen=receive.profile;
    require(listen.channel_address().satellite_channel==channel&&send.channel_address()==listen.channel_address(),
            "shared-profile receiver did not use the sender's scheduled spacecraft address");
    require(receive.fits&&send.waveform==listen.waveform&&send.position_pool==listen.position_pool&&
            send.copies==listen.copies&&send.cells_per_tone==listen.cells_per_tone&&
            send.coded_mfsk==listen.coded_mfsk&&send.mfsk_looks==listen.mfsk_looks&&
            send.nominal_carrier_hz()==listen.nominal_carrier_hz()&&send.utc_uniform_calendar()&&
            send.utc_opening_period()==listen.utc_opening_period(),"endpoints chose different profiles");
    require(receive.search.carrier_radius_hz>=290&&
            offer->link.plan.search.carrier_radius_hz==receive.search.carrier_radius_hz,
            "shared endpoints did not retain the complete relay RF envelope");
    shifted_reception(send,receive,offer->opening,{-290.,-250.,-62.5,0.,62.5,250.,290.});
    const auto uhf=shared_satellite_plan(matrix::SatelliteChannel::scheduled(catalog()[1].norad),
                                         catalog()[1].uplink_hz,40,13,{});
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
        const auto passes=predict_passes(orbit,tx,now,86400.);
        require(!passes.empty(),"missing modeled receive path");
        auto station=continuous({0,0,13,NoiseEnvironment::typical,true});
        station.shared_cn0_db_hz=reference;
        station.indoor_loss_db=loss;
        const SatelliteOpportunity op{i,passes.front(),0,{}};
        const auto transfer=plan_transfer(orbit,op,tx,rx,station,now,words.size(),2,{},SatelliteSchedule::simulated);
        require(transfer&&transfer->link.plan.fits,"no modeled two-word satellite train");
        const auto& tx_plan=transfer->link.plan;
        // The independent receiver knows the shared waveform and reserve,
        // with no information about the sender's power or building loss.
        const auto peer=shared_satellite_plan(matrix::SatelliteChannel::scheduled(relay.norad),
                                              relay.uplink_hz,reference,13,{});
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
    const auto passes=predict_passes(orbit,site,now,2400);
    require(passes.size()==1,"missing marginal pass");
    SatelliteOpportunity op{0,passes.front(),0,{}};
    op.launch_slack_seconds=15;
    // The agreed receive threshold can select a new waveform. It must
    // never turn the observed link or its predicted demand into a PEP cap.
    auto station=continuous({0,6,5,NoiseEnvironment::typical,true});
    station.peer_gain_db=0;
    const auto live=SatelliteSchedule::conditional;
    const auto plan=[&]{return plan_transfer(orbit,op,site,peer,station,now,6,2,{},live);};
    constexpr double watts=50.;
    // As the agreed C/N0 increases the same overhead pass can serve
    // progressively less of the 5-degree cap, then only the local return.
    struct Goal {double cn0,fraction;};
    for(const auto [cn0,fraction]:{Goal{46.,.5},Goal{48.,.25},Goal{49.,.25},
                                  Goal{50.,.125},Goal{51.,.125},Goal{52.,.0625},Goal{53.,0.}}) {
        station.shared_cn0_db_hz=cn0;
        const auto fit=plan();
        require(fit&&fit->broadcast&&fit->coverage_fraction==fraction&&fit->receiver_margin_db&&
                fit->link.effective_watts==watts&&
                fit->link.cn0_db_hz>=cn0&&fit->min_margin_db>=station.margin_db&&
                fit->min_carrier_eirp_watts>0&&fit->min_demand_fraction>.6&&
                live_path_fits(orbit,*fit,{},site,peer,0,station,fit->start_utc)&&
                live_path_fits(orbit,*fit,{},site,peer,0,station,fit->start_utc+15),
                "link demand changed the selected high-angle PEP or launch recheck");
        auto fixed=station;fixed.automatic_power=false;fixed.watts=watts;
        double weak=1.e9,peer_weak=1.e9,carrier=1.e9,remaining=1.e9,at_required=1.e9,at_lower_drive=1.e9;
        for(int j=0;j<=128;++j) {
            const auto t=fit->start_utc+(fit->latest_end_utc-fit->start_utc)*j/128.;
            const auto up=*orbit.at(t,site);
            auto down=up;
            if(fraction>0.) {
                // On a sphere, squared slant range minus altitude squared
                // is proportional to cap area. Reconstruct the range and
                // elevation independently from the 5-degree edge.
                constexpr double radius=6400.,rad=std::numbers::pi/180.;
                const double h=up.altitude_km,projection=radius*std::sin(5.*rad);
                const double edge=std::sqrt(projection*projection+h*(2.*radius+h))-projection;
                const double r2=h*h+fraction*(edge*edge-h*h);
                down.range_km=std::sqrt(r2);
                down.elevation_deg=std::asin((h*(2.*radius+h)-r2)/(2.*radius*down.range_km))/rad;
            }
            peer_weak=std::min(peer_weak,satellite_cn0(catalog()[0],up,*orbit.at(t,peer),fixed));
            require(up.elevation_deg>=65&&satellite_pass_watts(orbit,op,site,station,t)==watts,
                    "high-angle reservation lost the plateau within the launch allowance");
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
        const auto agreed=shared_satellite_plan(matrix::SatelliteChannel::scheduled(catalog()[0].norad),
                                                catalog()[0].uplink_hz,cn0,station.margin_db,{});
        require(weak>=cn0&&std::abs(weak-cn0+fit->link.plan.margin_db-fit->min_margin_db)<.01&&
                peer_weak>=cn0&&std::abs(peer_weak-cn0+fit->link.plan.margin_db-*fit->receiver_margin_db)<.01&&
                std::abs(carrier-fit->min_carrier_eirp_watts)<.001&&
                fit->downlink_headroom_db>0&&std::abs(remaining-cn0)<.01&&
                fit->required_carrier_eirp_watts>0&&std::abs(at_required-cn0)<.01&&
                fit->drive_headroom_db>0&&std::abs(at_lower_drive-cn0)<.01&&
                agreed.fits&&fit->link.plan.cn0_db_hz==agreed.cn0_db_hz&&
                fit->link.plan.profile.waveform==agreed.profile.waveform&&
                fit->link.plan.profile.copies==agreed.profile.copies&&
                fit->link.plan.profile.mfsk_looks==agreed.profile.mfsk_looks,
                "train status overstated delivered power or reserve");
        auto tampered=*fit;tampered.link.effective_watts-=.5;
        require(!live_path_fits(orbit,tampered,{},site,peer,0,station,fit->start_utc),
                "altered opening drive entered a live launch");
        auto limited=station;limited.watts=4;
        require(!live_path_fits(orbit,*fit,{},site,peer,0,limited,fit->start_utc),
                "in-flight change to explicit limit ignored");
    }
    // The physical peer falls short of the agreed C/N0 before the local
    // return does. A rejected return must not reopen the search.
    station.shared_cn0_db_hz=54.;
    op.check_receiver=false;
    const auto local=plan();
    op.check_receiver=true;
    bool rejected=false;
    require(local&&local->broadcast&&local->coverage_fraction==0.&&!local->receiver_margin_db&&
            !plan_transfer(orbit,op,site,peer,station,now,6,2,{},live,&rejected)&&rejected,
            "local return and unreachable receiver were conflated");
    station.margin_db=13;
    station.shared_cn0_db_hz=48;
    const auto high_reserve=plan();
    const auto agreed_high=shared_satellite_plan(matrix::SatelliteChannel::scheduled(catalog()[0].norad),
                                                 catalog()[0].uplink_hz,48,13,{});
    require(high_reserve&&high_reserve->link.effective_watts==watts&&high_reserve->min_margin_db>=13&&
            agreed_high.fits&&high_reserve->link.plan.cn0_db_hz==agreed_high.cn0_db_hz&&
            high_reserve->link.plan.profile.waveform==agreed_high.profile.waveform&&
            high_reserve->link.plan.profile.copies==agreed_high.profile.copies&&
            high_reserve->link.plan.profile.mfsk_looks==agreed_high.profile.mfsk_looks,
            "13 dB reserve changed the shared waveform or selected PEP");
    station.shared_cn0_db_hz=55.;
    require(!plan(),"an unattainable receive reference caused an automatic power escalation");
    station.shared_cn0_db_hz=48.;
    station.auto_scale=.5;
    const auto scaled=plan();
    require(scaled&&scaled->link.effective_watts==25.&&
            live_path_fits(orbit,*scaled,{},site,peer,0,station,scaled->start_utc),
            "scaled Auto failed to reserve the requested fraction of high-angle PEP");
    station.auto_scale=1.;
    require(!live_path_fits(orbit,*scaled,{},site,peer,0,station,scaled->start_utc),
            "a change in Auto scale reused the previous drive reservation");
    station.relay_model.gain_delta_db=3.;
    const auto simulated=plan_transfer(orbit,op,site,peer,station,now,6,2);
    require(simulated&&simulated->link.effective_watts==watts&&
            simulated->link.relay.compression_db>0,
            "a simulated gain change or compression reduced the requested PEP");

}
void interval_power() {
    // Both distant points share most of this pass. Only one can sustain
    // the chosen broadcast, including its live launch allowance.
    {
        const auto elements=builtin_elements().at(44909);
        const Orbit orbit(elements.line1,elements.line2);
        constexpr double now=1797778980.-1200;
        const Site tx{30.5129,-97.8187},rx{44.,-90.},east{41.7,-74.};
        const auto passes=predict_passes(orbit,tx,now,2400.);
        require(!passes.empty(),"missing remote RS-44 fixture");
        SatelliteOpportunity op{0,passes.front(),0,{}};
        op.launch_slack_seconds=15;
        const auto omni=continuous({0,0,13,NoiseEnvironment::typical,true});
        const auto live=SatelliteSchedule::conditional;
        auto self=op;
        self.check_receiver=false;
        const auto base=plan_transfer(orbit,self,tx,tx,omni,now,60,2,{},live);
        const auto plan=plan_transfer(orbit,op,tx,rx,omni,now,60,2,{},live);
        require(base&&base->broadcast&&base->coverage_fraction==.5&&!base->receiver_margin_db&&
                plan&&plan->receiver_margin_db&&*plan->receiver_margin_db>=13&&
                plan->opening==base->opening&&plan->start_utc==base->start_utc&&
                plan->end_utc==base->end_utc&&plan->latest_end_utc==base->latest_end_utc&&
                plan->coverage_fraction==base->coverage_fraction&&plan->min_margin_db==base->min_margin_db&&
                plan->link.plan.profile.waveform==base->link.plan.profile.waveform&&
                plan->link.plan.profile.copies==base->link.plan.profile.copies&&
                plan->link.plan.profile.mfsk_looks==base->link.plan.profile.mfsk_looks&&
                plan->link.effective_watts==base->link.effective_watts&&plan->link.effective_watts==46.&&
                plan->min_margin_db>=13&&std::abs(plan->end_utc-plan->start_utc-122.88)<.001&&
                live_path_fits(orbit,*plan,{},tx,rx,0,omni,plan->start_utc)&&
                live_path_fits(orbit,*plan,{},tx,rx,0,omni,plan->start_utc+15),
                "a viable distant receiver moved the broadcast or changed its waveform or drive");
        const auto overlap=predict_common_passes(orbit,tx,east,now,2400.);
        const auto skip=assess_transfer(orbit,op,tx,east,omni,now,60,2,{},live);
        require(!overlap.empty()&&overlap.front().start_utc<base->start_utc&&
                overlap.front().end_utc>base->latest_end_utc&&overlap.front().peak_utc>base->latest_end_utc&&
                !skip.transfer&&skip.failure==SatellitePassAssessment::receiver_unreachable&&
                !skip.sensitivity_deficit_db&&
                !live_path_fits(orbit,*plan,{},tx,east,0,omni,plan->start_utc),
                "an underpowered receiver retimed the train toward its later common peak");
        const auto short_train=plan_transfer(orbit,op,tx,east,omni,now,1,2,{},live);
        require(short_train&&short_train->receiver_margin_db&&*short_train->receiver_margin_db>=13&&
                std::abs(short_train->end_utc-short_train->start_utc-2.048)<.001&&
                live_path_fits(orbit,*short_train,{},tx,east,0,omni,short_train->start_utc),
                "reachable short broadcast was vetoed with the longer train");
        auto fixed=omni;
        fixed.automatic_power=false;
        fixed.watts=50;
        const auto full=plan_transfer(orbit,op,tx,rx,fixed,now,60,2,{},live);
        require(full&&full->link.effective_watts==50.&&full->coverage_fraction==.5&&
                full->opening==plan->opening&&full->end_utc==plan->end_utc&&
                full->min_margin_db>plan->min_margin_db&&
                live_path_fits(orbit,*full,{},tx,rx,0,fixed,full->start_utc),
                "fixed full power did not improve the same half-area broadcast");
        auto indoor=omni;
        indoor.indoor_loss_db=16;
        bool rejected=false;
        require(!plan_transfer(orbit,op,tx,rx,indoor,now,1,2,{},live,&rejected)&&rejected,
                "Auto silently escalated to full power in a weak remote window");
        indoor.watts=50.;
        const auto sheltered=plan_transfer(orbit,op,tx,rx,indoor,now,1,2,{},live);
        require(sheltered&&sheltered->min_margin_db>=13&&sheltered->link.effective_watts==50&&
                sheltered->receiver_margin_db&&*sheltered->receiver_margin_db>=13&&
                live_path_fits(orbit,*sheltered,{},tx,rx,0,indoor,sheltered->start_utc),
                "fixed full power missed the remote opening with 16 dB building loss");
        indoor.indoor_loss_db=17;
        require(!plan_transfer(orbit,op,tx,rx,indoor,now,1,2,{},live,&rejected)&&rejected,
                "fixed full power ignored a weak receiver at 17 dB building loss");
        indoor.watts=0.;
        indoor.indoor_loss_db=15;
        const auto marginal=plan_transfer(orbit,op,tx,rx,indoor,now,1,2,{},live);
        require(marginal&&marginal->min_margin_db>=13&&marginal->link.effective_watts==35.&&
                marginal->weakest_sample_margin_db&&*marginal->weakest_sample_margin_db<13.&&
                marginal->receiver_margin_db&&*marginal->receiver_margin_db>=13.&&
                live_path_fits(orbit,*marginal,{},tx,rx,0,indoor,marginal->start_utc),
                "Auto lost a viable remote opening with 15 dB building loss");
        auto thin=omni;
        thin.gain_db=6;
        thin.peer_gain_db=0;
        thin.indoor_loss_db=3;
        op.prefer_current=true;
        const Site gulf{30.,-92.};
        const auto cushion=plan_transfer(orbit,op,tx,gulf,thin,op.window.peak_utc-260.,1,2,{},live);
        require(cushion&&cushion->link.effective_watts==30.&&cushion->min_margin_db>=13&&
                cushion->receiver_margin_db&&*cushion->receiver_margin_db>14&&
                std::abs(cushion->end_utc-cushion->start_utc-4.096)<.001&&
                live_path_fits(orbit,*cushion,{},tx,gulf,0,thin,cushion->start_utc),
                "Auto missed a short remote opening in the 30 W range");
    }
    const auto el=builtin_elements().at(44909);
    const Orbit orbit(el.line1,el.line2);
    const Site site{30.5129,-97.8187},peer{27.5129,-97.8187};
    const auto passes=predict_passes(orbit,site,1797777780.,2400);
    require(passes.size()==1,"missing interval power pass");
    SatelliteOpportunity op{0,passes.front(),0,{}};
    op.prefer_current=true;
    op.launch_slack_seconds=15;
    const auto peak=op.window.peak_utc;
    auto station=continuous({0,6,13,NoiseEnvironment::typical,true});
    station.peer_gain_db=0;
    const auto& mode=catalog()[0];
    const auto live=SatelliteSchedule::conditional;
    const auto trial=[&](double t,SatelliteSettings settings,SatelliteSchedule schedule) {
        const auto plan=plan_transfer(orbit,op,site,peer,settings,t,6,2,{},schedule);
        require(plan&&plan->start_utc>=t,"no interval power plan");
        require(plan->link.effective_watts==satellite_pass_watts(orbit,op,site,settings,plan->start_utc),
                "opening PEP did not match the actual transmitter elevation");
        const auto& link=plan->link;
        require(link.plan.margin_db>=settings.margin_db&&plan->weakest_sample_margin_db&&plan->receiver_margin_db&&
                *plan->receiver_margin_db>=settings.margin_db,"power change lost reserve");
        const double threshold=link.plan.cn0_db_hz-link.plan.margin_db;
        double weakest=std::numeric_limits<double>::infinity();
        for(int n=0;n<=128;++n) {
            const double when=plan->start_utc+(plan->latest_end_utc-plan->start_utc)*n/128.;
            const auto up=*orbit.at(when,site);
            const auto down=plan->coverage_fraction>0.?
                *broadcast_downlink(up.altitude_km,plan->coverage_fraction):up;
            auto fixed=settings;
            fixed.automatic_power=false;
            fixed.watts=satellite_pass_watts(orbit,op,site,settings,when);
            weakest=std::min(weakest,satellite_cn0(mode,up,down,fixed)-threshold);
            require(satellite_cn0(mode,up,*orbit.at(when,peer),fixed)+1e-7>=threshold+settings.margin_db,
                    "instantaneous drive lost the nearby receiver's reserve");
        }
        require(std::abs(weakest-*plan->weakest_sample_margin_db)<1.e-6&&
                plan->min_margin_db+1.e-7>=weakest,
                "broadcast confused integrated word margin with the instantaneous power floor");
        if(schedule==live)require(live_path_fits(orbit,*plan,{},site,peer,0,settings,plan->start_utc),
                                  "consistent interval power failed launch check");
        return *plan;
    };
    const auto rising=trial(peak-330,station,live);
    auto excessive=trial(peak-120,station,live);
    const auto centered=trial(peak-12,station,live);
    const auto setting=trial(peak+120,station,live);
    require(rising.link.effective_watts==30.&&excessive.link.effective_watts==35.&&
            centered.latest_end_utc>peak&&centered.link.effective_watts==50.&&
            setting.link.effective_watts==35.,"short trains ignored the local elevation");
    excessive.link.effective_watts+=.5;
    require(!live_path_fits(orbit,excessive,{},site,peer,0,station,excessive.start_utc),
            "live opening admitted an extra VHF power step");
    // A complete pass crosses the 30, 35 and 50 W plateaus. The physical
    // channel must follow the same predicted commands as the radio.
    auto long_train=station;
    long_train.orbit_scenario=OrbitScenario::exact;
    long_train.fill_pass=true;
    long_train.gap_seconds.reset();
    const auto full_pass=[&](SatelliteSchedule schedule) {
        return plan_transfer(orbit,op,site,peer,long_train,op.window.start_utc-1.,1,
                             matrix::satellite_quiet_slots,{},schedule);
    };
    const auto reservation=full_pass(live);
    require(reservation&&reservation->link.effective_watts==30.&&
            live_path_fits(orbit,*reservation,{},site,peer,0,long_train,reservation->start_utc)&&
            live_path_fits(orbit,*reservation,{},site,peer,0,long_train,reservation->start_utc+15.),
            "live recheck froze the drive over a full pass");
    auto held=long_train;
    held.watts=reservation->link.effective_watts;
    require(!live_path_fits(orbit,*reservation,{},site,peer,0,held,reservation->start_utc),
            "a matching opening PEP concealed a changed full-pass power policy");
    const auto simulation=full_pass(SatelliteSchedule::simulated);
    require(simulation&&simulation->gains.size()>=16,"missing moving physical path");
    bool low=false,mid=false,high=false,ramp=false;
    for(const auto& segment:simulation->gains) {
        const double when=simulation->start_utc+segment.interval.start_seconds+.5*segment.interval.duration_seconds;
        const auto up=*orbit.at(when,site),down=*orbit.at(when,peer);
        const auto watts=satellite_pass_watts(orbit,op,site,long_train,when);
        low|=watts==30.;mid|=watts==35.;high|=watts==50.;ramp|=watts>35.&&watts<50.;
        auto fixed=long_train;
        fixed.automatic_power=false;
        fixed.watts=watts;
        const double expected=satellite_cn0(mode,up,down,fixed)-simulation->link.cn0_db_hz;
        require(segment.gain_db&&std::abs(*segment.gain_db-expected)<1.e-6,
                "simulated path did not track the predicted instantaneous power");
    }
    require(low&&mid&&high&&ramp,"full pass missed one of the elevation levels or its ramp");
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
        // With the original Auto option the envelope can change as the
        // overlap clears. Neither envelope changes the radio PEP.
        auto clear_op=op;
        clear_op.courtesy_orbits=nullptr;
        auto automatic=continuous({0,16,8,NoiseEnvironment::typical,true});
        auto voice=automatic;
        voice.courtesy=matrix::AveragePower::voice;
        const auto at=op.window.peak_utc;
        require(satellite_pass_watts(o,clear_op,site,automatic,at)==35.&&
                satellite_pass_watts(o,clear_op,site,voice,at)==35.&&
                satellite_pass_watts(o,op,site,voice,at)==35.,
                "transient overlap or voice envelope changed the radio setting");
        const auto mixed=plan_transfer(o,op,site,site,automatic,t,6,2);
        require(mixed&&mixed->link.effective_watts==35.&&mixed->affected&&
                mixed->link.courtesy==matrix::AveragePower::voice&&
                mixed->full_drive_intervals.size()==1&&mixed->full_drive_intervals[0].start_seconds>0,
                "Auto did not restore full drive after the uplink cleared the other relay");
        matrix::Simulation sim;
        apply_transfer(sim,*mixed);
        const auto clear=sim.full_drive_intervals.at(0);
        require(std::abs(clear.start_seconds+clear.duration_seconds-(mixed->end_utc-mixed->start_utc))<1e-6,
                "missing clear interval at end of mixed-power transfer");
        automatic.avoid_fragile=true;
        for(const auto kind:{SatelliteSchedule::simulated,SatelliteSchedule::conditional}) {
            require(!plan_transfer(o,op,site,site,automatic,t,6,2,{},kind)&&
                    !plan_transfer(o,clear_op,site,site,automatic,t,6,2,{},kind),
                    "Avoid Fragile allowed an overlapping or unresolved AO-7 path");
            // FO-29 can hear this channel, but AO-7 cannot. Overlap alone
            // must not command the voice envelope or inhibit scheduling.
            auto other=op;
            other.offset=10000.;
            const auto accepted=plan_transfer(o,other,site,site,automatic,t,6,2,{},kind);
            require(accepted&&!accepted->affected&&accepted->full_drive_intervals.empty()&&
                    accepted->link.courtesy==matrix::AveragePower::full,
                    "Avoid Fragile reduced full drive on a clear RS-44 channel");
        }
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
        if(i>=3&&i<=6) {
            auto exposed=op;
            exposed.courtesy_orbits=&all;
            SatelliteSettings automatic{0,0,8,NoiseEnvironment::typical,true};
            automatic.avoid_fragile=true;
            const auto protected_plan=plan_transfer(o,exposed,site,site,automatic,t-330,1,1,0,
                                                      SatelliteSchedule::conditional);
            if(i==5||i==6) {
                require(protected_plan&&!protected_plan->affected&&protected_plan->full_drive_intervals.empty()&&
                        protected_plan->link.courtesy==(i==6?matrix::AveragePower::voice:matrix::AveragePower::full),
                        "Avoid Fragile did not reserve the FO-29-only voice envelope");
            } else {
                require(!protected_plan&&!plan_transfer(o,exposed,site,site,automatic,t-330,1,1,0),
                        "Avoid Fragile scheduled a direct AO-7 uplink");
                automatic.avoid_fragile=false;
                const double drive=i==3?50.:35.;
                for(auto kind:{SatelliteSchedule::simulated,SatelliteSchedule::conditional}) {
                    const auto plan=plan_transfer(o,exposed,site,site,automatic,t-330,1,1,0,kind);
                    require(plan&&plan->affected&&plan->link.courtesy==matrix::AveragePower::voice&&
                            plan->link.effective_watts==drive&&plan->full_drive_intervals.empty()&&
                            std::abs(plan->link.mean_watts()-.2*drive)<1.e-8,
                            "original Auto lost the voice envelope or changed the radio PEP");
                }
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
            // Integrated reservations and playback use the same unrounded
            // energy reference. The keyed edge debit enters exactly once.
            const auto& input=reduced->link.inputs;
            const double quoted=input.transmit_dbm-input.noise_dbm_hz-input.path_loss_db;
            require(reduced->edge_ramp_loss_db>0&&reduced->link.plan.fits&&
                    reduced->weakest_sample_margin_db&&std::abs(reduced->link.cn0_db_hz-quoted)<1e-9&&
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
                             reduced->edge_ramp_loss_db)<1e-9,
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
        settings.watts=0.;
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
        require(planned==50.,"FM Auto did not request 50 W");
        auto scaled=settings;
        scaled.auto_scale=.5;
        require(satellite_pass_watts(orbit,op,station,scaled,now)==25.,"FM Auto ignored scaling");
        const auto transfer=plan_transfer(orbit,op,station,station,choice,now,1,
            matrix::satellite_quiet_slots,{},SatelliteSchedule::simulated);
        require(transfer&&transfer->link.plan.fits&&transfer->link.effective_watts==50.&&
                transfer->link.courtesy==matrix::AveragePower::full&&!transfer->affected&&
                transfer->full_drive_intervals.empty(),
                "FM plan used linear demand escalation, courtesy reduction or overlap protection");
        require(transfer->quiet==matrix::satellite_quiet_slots&&
                transfer->pass_target_seconds==pass_data_target(*found)&&
                transfer->pass_target_seconds>=20.&&transfer->pass_target_seconds<=30.,
                "FM plan did not reserve its brief, published Matrix exposure window");
        if(id==27607) {
            require(!plan_transfer(orbit,op,station,station,choice,now,1,
                                   matrix::satellite_quiet_slots,{},SatelliteSchedule::conditional),
                    "SO-50 used a short fallback without enough time for UTC alignment");
            op.launch_slack_seconds=so50_launch_slack_seconds;
        }
        const auto live=plan_transfer(orbit,op,station,station,choice,now,1,
            matrix::satellite_quiet_slots,{},SatelliteSchedule::conditional);
        require(live&&live->pass_target_seconds==transfer->pass_target_seconds&&
                live_path_fits(orbit,*live,{},station,station,0,choice,live->start_utc),
                "FM live launch recheck lost the same public window or captured path");
        if(id==27607) {
            auto expired_timer=*live;
            expired_timer.latest_end_utc=expired_timer.start_utc+so50_timer_seconds+1.;
            require(!live_path_fits(orbit,expired_timer,{},station,station,0,choice,expired_timer.start_utc),
                    "SO-50 live train outlasted a newly activated ten-minute timer");
            require(std::abs(live->latest_end_utc-live->end_utc-so50_launch_slack_seconds)<.001,
                    "SO-50 preparation allowance was absent from the full pass reservation");
        }
        const auto spectrum=matrix_courtesy_spectrum(*found,0.,choice,live->link.plan.profile);
        require(spectrum.low_hz<0&&spectrum.high_hz>0&&
                (!found->matrix_fm_audio()||(spectrum.low_hz<-matrix::fm::deviation_hz&&
                  spectrum.high_hz>matrix::fm::deviation_hz)),
                "FM protection omitted a side of the occupied uplink");
        if(id==101101) {
            const auto& profile=live->link.plan.profile;
            const auto tones=satellite_tone_range(profile);
            const double skirt=std::max(.5*profile.tone_spacing_hz(),profile.fsk_rate_hz());
            require(profile.so131_narrow&&!profile.fm_compact&&profile.position_count()==16&&
                    (profile.tone_spacing_hz()==31.25||profile.tone_spacing_hz()==62.5)&&
                    tones.low_hz==-8*profile.tone_spacing_hz()&&tones.high_hz==7*profile.tone_spacing_hz()&&
                    profile.tone_samples()==profile.mfsk_looks*profile.mfsk_base_look_samples()&&
                    spectrum.low_hz==satellite::so131_low_hz-skirt&&
                    spectrum.high_hz==satellite::so131_high_hz+skirt,
                    "SO-131 target grid changed the historical transmit command or RF guard");
        }
        auto protected_fm=choice;
        protected_fm.avoid_fragile=true;
        const auto guarded=plan_transfer(orbit,op,station,station,protected_fm,now,1,
            matrix::satellite_quiet_slots,{},SatelliteSchedule::conditional);
        require(bool(guarded)==(id==25544)&&(!guarded||guarded->link.courtesy==matrix::AveragePower::full),
                "missing AO-7 data did not distinguish overlapping FM channels from clear ISS FM");
        auto wrong_grid=*live;
        wrong_grid.link.plan.profile.fm_compact=!found->matrix_fm_audio();
        require(!live_path_fits(orbit,wrong_grid,{},station,station,0,choice,live->start_utc),
                "FM live launch accepted an alphabet that the receiver will not search");
        auto wrong_so131_grid=*live;
        wrong_so131_grid.link.plan.profile.so131_narrow=!wrong_so131_grid.link.plan.profile.so131_narrow;
        require(!live_path_fits(orbit,wrong_so131_grid,{},station,station,0,choice,live->start_utc),
                "SO-131 live launch accepted a narrow alphabet that the receiver will not search");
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
                tx.so131_narrow==(id==101101)&&
                std::ranges::any_of(bank,[&](const auto& plan) {
                    const auto& rx=plan.profile;
                    return rx.fm_compact==tx.fm_compact&&rx.so131_narrow==tx.so131_narrow&&
                           rx.waveform==tx.waveform&&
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
        if(id==101101)
            require(!live->link.plan.profile.fm_compact&&live->link.plan.profile.so131_narrow&&
                    sim.fm_relay->so131_compensation&&
                    sim.fm_relay->deviation_scale==satellite::so131_fitted_gain&&
                    std::abs(sim.fm_relay->discriminator_highpass_hz-
                             1./(2.*std::numbers::pi*satellite::so131_fitted_tau_seconds))<1.e-12,
                    "SO-131 narrow simulation lost direct USB-D or fitted precompensation");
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
    const auto passes=predict_passes(orbit,site,now,2400);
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
    // Frozen Cedar Park geometry, default reserve, one word. Use the first
    // local pass even when the earlier common-window comparison started later.
    const Site cedar{30.5129,-97.8187,0},nearby{27.5129,-97.8187,0};
    constexpr double now=1797778980.-1200;
    // Repeat the earlier gain comparison at the original station watts
    // and separately exercise the elevation profile on the same orbits.
    struct Comparison {unsigned index; double fixed,automatic,fixed_deficit,auto_deficit;};
    for(const auto [i,fixed,automatic,fixed_deficit,auto_deficit]:{
            Comparison{1,2.1,35,0,0},Comparison{5,2.8,35,0,0},
            Comparison{6,10,50,4.75,0},Comparison{7,9.8,35,16.25,10.75}}) {
        const auto elements=builtin_elements().at(catalog()[i].norad);
        const Orbit orbit(elements.line1,elements.line2);
        const auto passes=predict_passes(orbit,cedar,now,86400.);
        require(!passes.empty(),"comparison has no local pass");
        const SatelliteOpportunity op{i,passes.front(),0,{},5};
        auto broadcast=op;
        broadcast.check_receiver=false;
        // The original weakest-sample forecast needed 10% for half
        // coverage. Usable word energy reaches that area at 7%, at the
        // cost of a much longer train. Further drive buys back airtime.
        constexpr std::array seconds{34.816,209.920,87.040,71.680,61.440,53.248};
        if(i==1)for(int percent=6;percent<=11;++percent) {
            const double watts=35.*percent/100.;
            const SatelliteSettings station{watts,0,13,NoiseEnvironment::typical,true};
            const auto result=assess_transfer(orbit,op,cedar,nearby,station,now,1,1);
            const auto& t=result.transfer;
            require(t&&!result.sensitivity_deficit_db&&t->link.effective_watts==watts&&
                    t->coverage_fraction==(percent==6?.25:.5)&&t->receiver_margin_db>=station.margin_db&&
                    t->weakest_sample_margin_db&&(percent==6||*t->weakest_sample_margin_db<station.margin_db)&&
                    t->link.plan.margin_db>=station.margin_db&&t->link.plan.search.carrier_radius_hz>435&&
                    std::abs(t->end_utc-t->start_utc-seconds[percent-6])<1.e-5&&
                    t->end_utc<=op.window.end_utc,
                    "JO-97 power step lost coverage or changed its public train");
        }
        for(bool auto_power:{false,true}) {
            SatelliteSettings s{auto_power?0.:fixed,0,13,NoiseEnvironment::typical,auto_power};
            const double power=auto_power?automatic:fixed;
            const auto reference=assess_transfer(orbit,op,cedar,nearby,s,now,1,1);
            const double shortfall=auto_power?auto_deficit:fixed_deficit;
            const auto local=plan_transfer(orbit,broadcast,cedar,cedar,s,now,1,1);
            require(satellite_pass_watts(orbit,op,cedar,s,now)==power&&
                    bool(local)==!shortfall&&bool(reference.transfer)==(i==1||i==5)&&
                    (shortfall?reference.sensitivity_deficit_db==shortfall:!reference.sensitivity_deficit_db),
                    "profile comparison changed or timing penalty became sensitivity");
            if(reference.transfer) {
                const auto& t=*reference.transfer;
                require(local&&local->broadcast&&!local->receiver_margin_db&&
                        local->coverage_fraction==(auto_power?.5:.25)&&
                        t.coverage_fraction==local->coverage_fraction&&t.opening==local->opening&&
                        t.end_utc==local->end_utc&&t.link.effective_watts==local->link.effective_watts&&
                        t.receiver_margin_db>=s.margin_db&&t.min_margin_db==local->min_margin_db,
                        "reachable receiver changed the reference broadcast");
            } else if(local) {
                require(reference.failure==SatellitePassAssessment::receiver_unreachable&&
                        local->coverage_fraction==.0625&&local->link.effective_watts==41.5&&
                        local->min_margin_db>=s.margin_db&&
                        std::abs(local->end_utc-local->start_utc-384.)<1.e-5,
                        "receiver veto changed the narrowest area train or became a link deficit");
            }
            s.relay_model.gain_basis=RelayGainBasis::idle_minus12;
            // Each sample must respect its own solo ceiling. The usable
            // energy of this one DATA word is bounded by the integral of
            // those ceilings, even when the weakest instant falls below it.
            const auto bounded=[&](const SatelliteTransfer& t) {
                const auto& relay=t.link.relay;
                if(relay.cn0_db_hz>relay.solo_ceiling_cn0_db_hz+1.e-8)return false;
                const auto& mode=catalog()[i];
                const double span=t.end_utc-t.start_utc;
                const int cells=std::max(16,int(std::ceil(span/5.)));
                double sum=0.;
                for(int j=0;j<=cells;++j) {
                    const double at=t.start_utc+span*j/cells;
                    const auto up=orbit.at(at,cedar);
                    if(!up)return false;
                    const auto down=broadcast_downlink(up->altitude_km,t.coverage_fraction);
                    if(!down)return false;
                    auto budget=s;
                    budget.health=planning_health(orbit,mode,at,s);
                    const auto b=satellite_budget(mode,*up,*down,budget,op.offset);
                    if(!(b.cn0_db_hz<=b.solo_ceiling_cn0_db_hz+1.e-8))return false;
                    sum+=(j==0||j==cells?.5:1.)*std::pow(10.,b.solo_ceiling_cn0_db_hz/10.);
                }
                return t.link.cn0_db_hz<=10*std::log10(sum/cells)+1.e-8;
            };
            const auto alternate=plan_transfer(orbit,broadcast,cedar,cedar,s,now,1,1);
            const auto checked=assess_transfer(orbit,op,cedar,nearby,s,now,1,1);
            require(alternate&&alternate->coverage_fraction==.5&&alternate->min_margin_db>=s.margin_db&&
                    satellite_pass_watts(orbit,op,cedar,s,now)==power&&alternate->link.effective_watts==
                    satellite_pass_watts(orbit,op,cedar,s,alternate->start_utc)&&!alternate->gains.empty()&&
                    alternate->end_utc<=op.window.end_utc&&bounded(*alternate),
                    "modeled pass exceeded instantaneous drive, duration or noise bound");
            require(!checked.sensitivity_deficit_db&&((i==1||i==5)?
                    checked.transfer&&checked.transfer->opening==alternate->opening&&
                    checked.transfer->receiver_margin_db>=s.margin_db:
                    !checked.transfer&&checked.failure==SatellitePassAssessment::receiver_unreachable),
                    "alternate gain bypassed the receiver veto or retimed the broadcast");
            const auto live=assess_transfer(orbit,op,cedar,nearby,s,now,1,1,{},SatelliteSchedule::conditional);
            require(live.failure==reference.failure&&live.sensitivity_deficit_db==reference.sensitivity_deficit_db&&
                    bool(live.transfer)==bool(reference.transfer)&&(!live.transfer||(live.transfer->link.effective_watts==
                    satellite_pass_watts(orbit,op,cedar,s,live.transfer->start_utc)&&
                    live.transfer->link.cn0_db_hz==reference.transfer->link.cn0_db_hz&&
                    live.transfer->opening==reference.transfer->opening)),
                    "simulation comparison changed the conditional live train");
            if(i==7&&auto_power) {
                // On the former common window, Auto took 126.976 s and
                // 35 W missed by 0.25 dB. Here both hit the same opening,
                // but compression still puts them in different loss bins.
                // The integrated margin uses the unrounded physical loss.
                auto fixed_35=s;
                fixed_35.watts=35.;
                const auto control=plan_transfer(orbit,broadcast,cedar,cedar,fixed_35,now,1,1);
                const auto fixed_rx=assess_transfer(orbit,op,cedar,nearby,fixed_35,now,1,1);
                require(!fixed_rx.transfer&&fixed_rx.failure==SatellitePassAssessment::receiver_unreachable&&
                        !fixed_rx.sensitivity_deficit_db&&control&&control->link.effective_watts==35.&&
                        alternate->link.effective_watts==33.25&&
                        control->opening==alternate->opening&&control->end_utc==alternate->end_utc&&
                        alternate->link.relay.compression_db>0&&
                        control->link.relay.compression_db>alternate->link.relay.compression_db&&
                        std::ceil(alternate->link.path_loss_db)==177&&std::ceil(control->link.path_loss_db)==178&&
                        control->min_margin_db>alternate->min_margin_db&&
                        control->link.plan.margin_db>alternate->link.plan.margin_db&&
                        std::abs(control->min_margin_db-control->link.plan.margin_db)<1.e-8&&
                        std::abs(alternate->min_margin_db-alternate->link.plan.margin_db)<1.e-8&&
                        std::abs(alternate->end_utc-alternate->start_utc-56.32)<1e-5&&
                        alternate->end_utc<op.window.end_utc,
                        "TO-108 rounded link or ordinary omnidirectional forecast changed");
                // Changing the modeled antenna can change the profile.
                // Checking the receiver location must leave it intact.
                s.peer_gain_db=6;
                const auto directional=plan_transfer(orbit,op,cedar,nearby,s,now,1,1);
                const auto unfiltered=plan_transfer(orbit,broadcast,cedar,cedar,s,now,1,1);
                require(directional&&unfiltered&&directional->opening==unfiltered->opening&&
                        directional->end_utc==unfiltered->end_utc&&directional->receiver_margin_db>=s.margin_db&&
                        directional->coverage_fraction==.5&&directional->min_margin_db==unfiltered->min_margin_db&&
                        !directional->gains.empty()&&bounded(*directional)&&
                        directional->link.effective_watts==33.25&&directional->min_margin_db>=13&&
                        directional->link.plan.profile.copies==110&&
                        directional->link.plan.profile.mfsk_interleave_depth()==2&&
                        directional->link.plan.profile.fsk_rate_hz()==62.5&&
                        directional->link.plan.profile.mfsk_looks==1&&
                        std::abs(directional->end_utc-directional->start_utc-56.32)<1e-5&&
                        directional->end_utc<=directional->latest_end_utc&&
                        directional->latest_end_utc<=op.window.end_utc,
                        "TO-108 directional receive did not recover a bounded full-pass train");
                const auto live_rx=assess_transfer(orbit,op,cedar,nearby,s,now,1,1,{},
                    SatelliteSchedule::conditional);
                require(!live_rx.transfer&&live_rx.sensitivity_deficit_db==4.75,
                        "TO-108 conditional directional forecast inherited simulated relay gain");
            }
        }
    }
}
void to108_cedar_opportunity() {
    // Reproduce the Dec 28 2026 Cedar Park pass with the elements used
    // at the time, independently of the current built-in prediction set.
    constexpr double now=1798505240.;
    const Site cp{30.5052,-97.8203,240};
    std::map<int,Orbit> orbits;
    for(const auto& [id,e]:builtin_elements())orbits.emplace(id,Orbit(e));
    auto& orbit=orbits.at(44881);
    orbit=Orbit(GeneralPerturbations{44881,1798412233.717728,97.733,69.2567,0.00137625,
                                     162.9869,197.1811,14.86758027,9.9296905e-05,8.32e-06,0});
    auto modes=catalog();
    const auto mode=std::ranges::find(modes,44881,&Mode::norad);
    const auto passes=predict_passes(orbit,cp,now,10*3600);
    const auto pass=std::ranges::find_if(passes,[](const auto& p){return p.peak_elevation_deg>50.;});
    require(mode!=modes.end()&&pass!=passes.end()&&std::abs(pass->peak_elevation_deg-59.)<.1,
            "Missing Cedar Park TO-108 pass");
    std::map<int,Adjustment> corrections;
    SatelliteOpportunity op{std::size_t(mode-modes.begin()),*pass,matrix_channel(*mode).offset_hz,
                            {},5,&orbits,&corrections,15.};
    SatelliteSettings settings{40,0,13};
    settings.automatic_power=settings.automatic_courtesy=settings.fill_pass=true;
    const auto quote=[&](SatelliteSettings s,unsigned words=1) {
        return plan_transfer(orbit,op,cp,cp,s,now+30,words,matrix::satellite_quiet_slots,
                             {},SatelliteSchedule::conditional);
    };
    const auto offer=quote(settings);
    require(offer&&offer->broadcast&&offer->coverage_fraction==.0625&&offer->receiver_margin_db>=13.&&
            offer->link.plan.profile.mfsk_sparse_utc&&offer->min_margin_db>=13.&&
            offer->link.effective_watts==35.&&std::abs(offer->start_utc-1798517354.496)<.001&&
            std::abs(offer->end_utc-offer->start_utc-98.304)<.001&&
            offer->estimated_launch_delay()==12.288&&
            offer->end_utc+offer->estimated_launch_delay()<=offer->latest_end_utc&&
            live_path_fits(orbit,*offer,{},cp,cp,0,settings,offer->start_utc),
            "Missed the intermediate UTC calendar on the 59 degree TO-108 pass");
    auto wrong=*offer;
    wrong.link.plan.profile.mfsk_sparse_utc=false;
    require(!live_path_fits(orbit,wrong,{},cp,cp,0,settings,wrong.start_utc),
            "Live preflight accepted the wrong UTC grid");
    wrong=*offer;
    wrong.payload_words=3;
    require(!live_path_fits(orbit,wrong,{},cp,cp,0,settings,wrong.start_utc),
            "Short page accepted a third word");
    // The next opening still supplies enough energy despite its weak
    // descending edge. One grid step later only the preceding opening fits.
    op.window.peak_utc+=5.;
    const auto later=quote(settings);
    require(later&&later->opening==offer->opening+offer->link.plan.profile.utc_opening_period()&&
            later->coverage_fraction==offer->coverage_fraction&&later->weakest_sample_margin_db&&
            *later->weakest_sample_margin_db<13.&&later->min_margin_db>=13.&&
            live_path_fits(orbit,*later,{},cp,cp,0,settings,later->start_utc),
            "A weak descending edge excluded a viable integrated TO-108 word");
    op.window.peak_utc+=offer->grid_seconds();
    const auto adjacent=quote(settings);
    require(adjacent&&adjacent->opening==later->opening&&adjacent->coverage_fraction==later->coverage_fraction,
            "Rounding up skipped a valid adjacent public opening");
    op.window=*pass;
    for(double floor:{45.,270.}) {
        auto fixed=settings;
        fixed.minimum_word_seconds=floor;
        require(!quote(fixed),"Unexpected fit on the original TO-108 calendars");
    }
    auto weak=settings;
    weak.watts=4.;
    require(!quote(weak),"Scheduling ignored the selected power limit");
    auto strong=settings;
    strong.gain_db=12.;
    const auto longer=quote(strong,5);
    require(longer&&longer->coverage_fraction==.5&&!longer->link.plan.profile.mfsk_sparse_utc&&
            longer->link.plan.profile.mfsk_interleave_depth()>=5,
            "Short page displaced five-word interleaving");
    op.launch_slack_seconds=10.;
    const auto brief=quote(settings);
    require(!brief||!brief->link.plan.profile.mfsk_sparse_utc,"Scheduled an unreachable first DATA grid");
}
void conditional_schedule() {
    to108_cedar_opportunity();
    // Put the station under a genuine AO-7 position while the illustrative
    // alternating schedule has mode A off. The live forecast cannot infer
    // an actual mode decision from that artificial simulation calendar.
    constexpr double at=1797784380.;
    const auto elements=builtin_elements().at(7530);
    const Orbit orbit(elements.line1,elements.line2);
    const auto p=orbit.at(at,{});
    require(bool(p),"missing AO-7 geometry for conditional forecast");
    const Site station{p->latitude_deg,p->longitude_deg,0};
    const auto passes=predict_passes(orbit,station,at-600,1200.);
    require(passes.size()==1,"missing overhead AO-7 conditional window");
    const SatelliteOpportunity op{3,passes.front(),0,{}};
    const SatelliteSettings settings{4,24,0};
    const auto live=assess_transfer(orbit,op,station,station,settings,at-600,1,1,{},
        SatelliteSchedule::conditional);
    require(live.transfer&&!live.sensitivity_deficit_db&&live.transfer->broadcast&&
            live.transfer->receiver_margin_db>=settings.margin_db&&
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
    settings.watts=0.;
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
    require(!plan_transfer(orbit,op,london,amsterdam,settings,now,1,2)&&
            !plan_transfer(orbit,op,london,amsterdam,settings,now,1,2,{},SatelliteSchedule::conditional)&&
            satellite_pass_watts(orbit,op,london,settings,now)==0,
            "converters allowed IC-7100 control of a QO-100 uplink");
    settings.automatic_power=false;
    settings.auto_scale=4.;
    require(plan_transfer(orbit,op,london,amsterdam,settings,now,1,2).has_value(),
            "representable 739.6 MHz IF rejected by stock tuning table");
    for(double edge:{144e6,430e6}) {
        auto converted=settings;
        converted.qo100->tx_lo_hz=2400100000.-edge-1550;
        bool below=false,above=false;
        const double fixed=satellite_pass_watts(orbit,op,london,converted,now);
        require(fixed==.1,"converted GEO pass did not retain the static default");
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
    require(watts==.1,"QO-100 applied an elevation curve or an Auto multiplier");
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
#include "matrix_satellite_energy.hpp"
#include "matrix_so50_coverage.hpp"
#include "matrix_so50_placement.hpp"
#include "matrix_so131_passes.hpp"
#include "matrix_so131_coverage.hpp"
#include "matrix_so131_placement.hpp"
#include "matrix_so131_sparse.hpp"
#include "matrix_ao7_diversity.hpp"
int main(int argc, char** argv) try {
    if(argc==2&&std::string_view(argv[1])=="--pass-bank"){check_matrix_pass_bank();return 0;}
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
    if(argc==2&&std::string_view(argv[1])=="--short-page-replay"){replay_pass(44881,true);return 0;}
    if(argc==2&&std::string_view(argv[1])=="--replay-fm-pass"){
        for(bool weak:{false,true})for(int id:{25544,27607})replay_fm_pass(id,weak);
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--timing-pass"){measure_pass_bank();return 0;}
    if(argc==2&&std::string_view(argv[1])=="--timing-fm-pass"){measure_pass_bank(25544);measure_pass_bank(27607);return 0;}
    if(argc==2&&std::string_view(argv[1])=="--so50-sparse"){check_so50_auto(true);return 0;}
    if(argc==3&&std::string_view(argv[1])=="--so50-week"){check_so50_auto(false,argv[2]);return 0;}
    check_satellite_energy();
    check_matrix_pass_bank();
    check_so50_path();
    check_so50_placement();
    check_so50_auto();
    check_so131_path();
    check_so131_placement();
    check_so131_sparse();
    check_ao7_diversity();
    ao73_thermal_windows();
    check_pass_durations();
    installed_coverage();
    test();reception_area();marginal_power();interval_power();shared_profile();declared_relay_reception();comparative_passes();conditional_schedule();ao7_illumination();physical_scenarios();fm_transfer();severe_residuals();geo_transfer();std::cout<<"Satellite transfer checks passed\n";}
catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
