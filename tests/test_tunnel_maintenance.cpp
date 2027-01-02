#include "datapump/tunnel/mission.hpp"

#include "datapump/satellite/passes.hpp"
#include "datapump/satellite/observed.hpp"
#include "datapump/satellite/observation_exchange.hpp"
#include "datapump/satellite/orbit_check.hpp"
#include "datapump/satellite/storage.hpp"
#include "datapump/satellite/gp.hpp"
#include "gui/tunnel/session.hpp"
#include "gui/tunnel/observation.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
constexpr double c_km_s = 299792.458;

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

struct Scratch {
    std::filesystem::path path;
    Scratch() : path(std::filesystem::temp_directory_path() /
        ("datapump-tunnel-maintenance-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()))) {
        if (!std::filesystem::create_directory(path))
            throw std::runtime_error("Cannot create Tunnel maintenance scratch directory");
    }
    ~Scratch() { std::error_code ec; std::filesystem::remove_all(path, ec); }
};

struct Case {
    std::string_view target, relay_a;
    int norad;
    double frequency_hz;
    bool edges;
    double shift_seconds = 4.;
    int cw_phase = -1;
};

void shared_history(const std::filesystem::path& folder) {
    using namespace datapump;
    constexpr double epoch = 1820000000.;
    satellite::Predictions snapshot;
    auto gp = satellite::Orbit::from_mean_elements(25544, epoch, 51.6, 120.,
        .00045, 30., 80., 15.52).gp();
    auto publish = [&] {
        snapshot.elements = satellite::parse_gp_kvn(satellite::gp_kvn(gp));
        satellite::save_predictions(folder, snapshot, gp.epoch_utc);
    };
    publish();
    gp.epoch_utc += 86400.;
    gp.mean_anomaly_deg = std::fmod(gp.mean_anomaly_deg + gp.revs_per_day*360. + 9.123456789, 360.);
    publish();
    const auto disk = satellite::load_latest(folder).tracking_orbit(25544);
    const auto utc = gp.epoch_utc + 2.*86400.;
    auto p = disk.at(utc, {});
    check(p && disk.disagreement_km_day() > 1., "Missing publication disagreement fixture");
    tunnel::Mission m;
    m.station({p->latitude_deg,p->longitude_deg,0.});
    m.reload(folder, utc);
    auto f = m.forecast("iss-uhf",utc);
    check(m.orbit(25544)->gp()==gp && m.orbit(25544)->disagreement_km_day()==disk.disagreement_km_day()
          && f.historical_guard && f.receive_search_hz>700. && f.receive_search_hz<=4000.,
          "Tunnel did not widen acquisition for published disagreement");
    check(!f.corrected && f.valid_until_utc<utc && f.probe_until_utc<utc &&
          !m.reference_current(25544,utc,utc+60.) && !m.probe_prediction_valid(25544,utc,utc+6.),
          "Large publication disagreement did not shorten both horizons");
    m.poll_learning();
    m.reload(folder,utc+1.,false);
    check(!m.poll_learning(), "Unchanged disk replay invalidated the forecast");
}

void early_contradiction(const std::filesystem::path& folder) {
    using namespace datapump;
    auto exchange=std::make_shared<satellite::ObservationExchange>();
    tunnel::Mission m;
    m.station({30.5052,-97.8203,240.});
    m.receiver(54321);
    m.exchange(exchange);
    const auto now=m.orbit(25544)->epoch_utc()+3600.;
    m.reload(folder,now,true);
    check(m.reference_current(25544,now,now+60.)&&m.probe_prediction_valid(25544,now,now+6.),
          "Fresh ISS publication unavailable before contradiction");
    satellite::Predictions scope;
    scope.site=m.station();
    scope.radius_miles=m.radius_miles();
    scope.receiver_tag=m.receiver();
    scope.elements=m.elements();
    exchange->reject(scope,25544,now-1.);
    m.reload(folder,now,true);
    const auto snapshot=m.snapshot();
    for(const auto* view:std::array<const tunnel::Mission*,2>{&m,&snapshot}) {
        const auto f=view->forecast("iss-vhf",now);
        check(!view->displacement_km(25544,now,now+60.)&&
              !view->reference_current(25544,now,now+60.)&&
              !view->probe_prediction_valid(25544,now,now+6.)&&
              f.valid_until_utc<now&&f.probe_until_utc<now&&f.receive_search_hz>700.,
              "Fresh catalog bypassed a shared contradictory orbit check");
    }
    m.receiver(54322);
    m.reload(folder,now,true);
    check(m.reference_current(25544,now,now+60.),"Cross-receiver rejection leaked to another context");
}

void sparse_confirmations() {
    using Check = datapump::satellite::OrbitCheck;
    Check packets, dense_only, unstable, supplemented, single_pair;
    for(int arc=1;arc<=2;++arc) for(int j=0;j<3;++j) {
        const double time=1.e6+arc*5400.+j*40.;
        const double rf=145825000.-j*100.;
        check(supplemented.observe(1.e6,5400.,time,rf,2.,true,4)==
              (arc==2&&j==2?Check::Result::renew:Check::Result::pending),
              "Corroborating pairs must also have two confirmed later passes");
        check(single_pair.observe(1.e6,5400.,time,rf,2.,true,1)==Check::Result::pending,
              "One isolated pair extended validity");
    }
    for (int arc=1;arc<=4;++arc) for (int j=0;j<3;++j) {
        const double time = 1.e6 + arc*5400. + j*40.;
        const double rf = 145825000. - j*100.;
        const auto proof = packets.observe(1.e6,5400.,time,rf,1.,true);
        check(proof == (arc==4 && j==2 ? Check::Result::renew : Check::Result::pending),
              "Sparse packet renewal counted too many or too few arcs");
        check(dense_only.observe(1.e6,5400.,time,rf,1.) == Check::Result::pending &&
              unstable.observe(1.e6,5400.,time,rf,8.,true) == Check::Result::pending,
              "Unqualified sparse arc renewed a fit");
    }
}

void alternating_iss() {
    using namespace datapump;
    constexpr satellite::Site site{30.5052,-97.8203,240.};
    constexpr double epoch = 1820000000., day = 86400.;
    satellite::GeneralPerturbations gp{25544,epoch,51.6324,72.1812,.0006647,
        167.1757,192.9402,15.4999616,0.};
    tunnel::Mission m;
    m.station(site);
    m.receiver(55);
    check(m.import_elements(satellite::gp_kvn(gp))==1,"Missing alternating-band fixture");
    gp.mean_anomaly_deg += .17;
    const satellite::Orbit truth(gp);
    auto passes = satellite::predict_passes(truth,site,epoch+9.*day,7.*day);
    std::erase_if(passes,[](const auto& p){return p.peak_elevation_deg<12.;});
    check(passes.size()>=7,"Not enough ISS passes");
    for (int i=0;i<6;++i) {
        const auto target = i%2 ? "iss-uhf" : "iss-sstv";
        const auto frequency = i%2 ? 437825000. : 145800000.;
        for (int j=-6;j<=6;++j) {
            const double utc = passes[i].peak_utc+j*10.;
            const auto p = truth.at(utc,site);
            check(p && p->elevation_deg>0., "Alternating arc not visible");
            const double rf = frequency*(1.-p->range_rate_km_s/c_km_s)+(i%2 ? -75. : 115.);
            const double dial = std::round((rf-1500.)/1000.)*1000.;
            m.observe({target,utc,rf,rf-dial,-11.});
        }
        m.finish_learning();
        if (i<4) check(!m.forecast("iss-uhf",passes[i].end_utc).observed,
                       "Insufficient independent mixed passes");
    }
    const auto utc = passes[6].peak_utc;
    const auto result = m.forecast("iss-uhf",utc);
    check(result.observed && result.look && std::abs(result.look->range_rate_km_s-
              truth.at(utc,site)->range_rate_km_s)*437825000./c_km_s<12.,
          "Alternating ISS services failed to maintain a forecast");
    check(m.receive_bias("iss-vhf",utc)==0., "Mixed reference leaked RF bias to a third channel");
}

void displaced_packet_arc(const std::filesystem::path& folder) {
    using namespace datapump;
    using namespace datapump::tunnel;
    constexpr double epoch = 1820000000.;
    // Place the receiver beneath the propagated ground track. Exercise an
    // actual change of Doppler *shape*, not a constant receiver bias.
    for (const bool stale : {false, true}) {
        Mission mission;
        const auto gp = satellite::Orbit::from_mean_elements(25544, epoch, 51.6, 120.,
            .00045, 30., 80., 15.52).gp();
        check(mission.import_elements(satellite::gp_kvn(gp)) == 1, "No displaced packet fixture");
        const auto parent = *mission.orbit(25544);
        const double peak = epoch + (stale ? 9. : 1.) * 86400.;
        const auto overhead = parent.at(peak, {});
        check(overhead.has_value(), "Missing displaced packet pass");
        mission.station({overhead->latitude_deg, overhead->longitude_deg, 0.});
        mission.receiver(671);
        auto stationary = mission.snapshot();
        auto wrong = mission.snapshot();
        auto rival = mission.snapshot();
        auto duplicate = gp;
        duplicate.norad = 59112;
        check(rival.import_elements(satellite::gp_kvn(duplicate)) == 1, "No stale co-channel fixture");
        const auto hz = [&](double utc, double shift, double reference) {
            const auto p = satellite::adjusted_position(parent, utc, mission.station(), {shift, 0., utc});
            check(p && p->elevation_deg > 0, "Displaced packet fixture not visible");
            return reference * (1. - p->range_rate_km_s / c_km_s);
        };
        const double fixed = hz(peak, 12., 437825000.);
        for (int i = -3; i <= 3; ++i) {
            const double utc = peak + i * 4.;
            const double rf = hz(utc, 12., 437825000.);
            const double center = hz(utc, 0., 437825000.);
            const double vhf = hz(utc, 32., 145825000.);
            const double separation = std::abs(vhf - hz(utc, 0., 145825000.));
            check(std::abs(rf - center) > 500. && std::abs(rf - center) < 4000. &&
                  separation > 1000. && separation < 4000., "Displaced packet not in intended search window");
            const auto result = mission.observe({"iss-uhf", utc, rf, 12000. + rf - center, {}});
            check(!result.receive_bias_hz, "Displaced acquisition leaked into oscillator calibration");
            stationary.observe({"iss-uhf", utc, fixed, 12000. + fixed - center, {}});
            wrong.observe({"iss-uhf", utc, center - 8000., 12000., {}});
            rival.observe({"iss-vhf", utc, vhf, 12000. + vhf - 145825000., {}});
            rival.observe({"sonate-2", utc, vhf, 12000. + vhf - 145825000., {}});
        }
        check(!stationary.last_observation(25544) && !wrong.last_observation(25544) &&
              !rival.last_observation(25544) && !rival.last_observation(59112),
              "Static, wrong-frequency or ambiguous FM trained an orbit");
        if (!stale) {
            check(!mission.last_observation(25544), "Fresh elements lost the narrow attribution gate");
            continue;
        }
        check(mission.observation_count("iss-uhf") >= 5 && mission.last_observation(25544) == peak + 12. &&
              !mission.reference_current(25544, peak + 12., peak + 13.) && !mission.last_observation(59112),
              "Stale phase did not produce an isolated, receive-only moving arc");
        const auto file = folder / "displaced.tunnelobs";
        mission.save_learning(file);
        auto restored = mission.snapshot();
        check(restored.load_learning(file, peak + 20.) >= 5 &&
              restored.last_observation(25544) == mission.last_observation(25544),
              "Stale arc failed motion screening on restart");
        // Exercise the production worker boundary with real admitted
        // observations. The OS step may occur between two paused polls.
        using Timeline = gui::tunnel_ui::CaptureClock;
        using namespace std::chrono_literals;
        const auto mono = Timeline::Time{};
        const auto host = peak + 20.;
        const auto count = restored.observation_count("iss-uhf");
        {
            auto model=restored.snapshot();
            Timeline accelerated(mono,host,0,7);
            const auto continuous=accelerated.advance(model,mono+100ms,host+144.,0,7,false,false,false);
            check(!continuous.rebase&&!continuous.host_step&&!continuous.reset,
                  "Ordinary acceleration looked like a physical clock step");
            const auto skipped=accelerated.advance(model,mono+101ms,host+3600.,0,7,false,false,true);
            check(skipped.rebase&&skipped.reset&&!skipped.host_step&&accelerated.last_host==host+3600.,
                  "Virtual jump failed to rebase pass timing");
        }
        for (int offset : {1500, -1500}) {
            const double step = .001 * offset;
            Timeline clock(mono, host, offset, 7);
            check(clock.advance(restored, mono + 100ms, host + .1, offset, 7, true, false).paused &&
                  clock.advance(restored, mono + 200ms, host + .2 + step, 0, 7, true, false).paused,
                  "Clock adjustment admitted capture during application");
            const auto change = clock.advance(restored, mono + 300ms, host + .3 + step, 0, 7, false, false);
            check(change.reset && change.rebase && change.host_step &&
                  std::abs((clock.last_host + .001 * clock.applied_ms) - (host + step) - .3) < 1e-6 &&
                  restored.observation_count("iss-uhf") == count,
                  "Replacing an RX offset with its OS step dropped continuous UTC evidence");
            Timeline cancel(mono, host, offset, 7);
            cancel.advance(restored, mono + 100ms, host + .1, 0, 7, true, false);
            const auto failed = cancel.advance(restored, mono + 200ms, host + .2, offset, 7, false, false);
            check(failed.reset && failed.rebase && !failed.host_step && cancel.applied_ms == offset &&
                  restored.observation_count("iss-uhf") == count,
                  "Cancelled clock adjustment lost evidence or kept a partial capture");
        }
        Timeline missing(mono,host,1500,7);
        missing.advance(restored,mono+1s,host+1.,0,7,false,false);
        check(!restored.observation_count("iss-uhf")&&!restored.learning_changed()&&
              restored.last_observation(25544),"Clock gap exposed training or manufactured radio silence");
        missing.advance(restored,mono+600s,host+600.,1510,7,false,false);
        check(restored.observation_count("iss-uhf")==count,"Short quiet gap erased compatible training");
        missing.advance(restored,mono+601s,host+601.,0,7,false,false);
        missing.advance(restored,mono+610s,host+610.,0,8,false,false);
        missing.advance(restored,mono+630s,host+630.,1510,8,false,false);
        check(!restored.observation_count("iss-uhf")&&!restored.last_observation(25544),
              "Clear during a clock gap resurrected rejected history");
        check(restored.load_learning(file,host)>=5,"Cannot restore veto fixture");
        for (int scenario=0;scenario<3;++scenario) {
            Timeline gap(mono,host,1500,7);
            gap.advance(restored,mono+1s,host+1.,0,7,false,false);
            if (scenario==2) {
                // A valid burst in the host-time interval precludes
                // restoring the original arc, even if the offset returns.
                const double t=host+5.;
                auto pos=restored.search_orbit(25544,t)->at(t,restored.station());
                check(bool(pos),"Missing in-gap geometry");
                const double rf=437825000.*(1.-pos->range_rate_km_s/c_km_s);
                restored.observe({"iss-uhf",t,rf,600.,-8.});
            }
            const auto delay=scenario==0 ? 3660s : 120s;
            gap.advance(restored,mono+delay,host+delay.count(),scenario==1 ? -1500 : 1500,7,false,false);
            check(!restored.observation_count("iss-uhf")&&!restored.last_observation(25544),
                  "Expired, incompatible or occupied clock gap restored old history");
            check(restored.load_learning(file,host)>=5,"Cannot restore clock gap fixture");
        }
        Timeline clear(mono, host, 1500, 7);
        check(clear.advance(restored, mono + 100ms, host + .1, 0, 8, false, false).reset &&
              clear.applied_ms == 0 && !restored.last_observation(25544),
              "Clear retained observations in a rejected UTC frame");
        check(restored.load_learning(file, host) >= 5, "Cannot restore external-step fixture");
        Timeline external(mono, host, 0, 8);
        check(external.advance(restored, mono + 100ms, host + 1.6, 0, 8, false, false).host_step,
              "Missed external clock discontinuity");
        check(!restored.last_observation(25544) && !restored.learning_changed() &&
              restored.observation_count("iss-uhf") == 0,
              "Clock change left partial training or queued a write");
    }
}

void run_case(const Case& c, const std::filesystem::path& folder) {
    using namespace datapump;
    using namespace datapump::tunnel;
    const satellite::Site site{30.5052, -97.8203, 240};
    std::filesystem::create_directories(folder);
    Mission mission;
    mission.station(site);
    mission.receiver(73001);
    const bool manager_save = c.target == "sonate-2";
    if (manager_save) mission.exchange(std::make_shared<satellite::ObservationExchange>());
    const auto parent = mission.orbit(c.norad);
    check(parent.has_value(), "Maintenance fixture has no parent orbit");

    // The independent emitter follows the same stale input elements with a
    // configurable phase displacement. This gives the fitter a known model
    // error while preserving the published TLE's mean motion and drag.
    auto perturbed = parent->gp();
    const double phase_rate = perturbed.revs_per_day * 360. / 86400.;
    perturbed.mean_anomaly_deg = std::fmod(perturbed.mean_anomaly_deg + c.shift_seconds * phase_rate, 360.);
    satellite::Orbit truth(perturbed);
    const double first_utc = parent->epoch_utc() + 35. * 86400.;
    check((first_utc - parent->epoch_utc()) / 86400. > 30.,
          "Fixture must begin with a prediction older than thirty days");

    std::vector<satellite::Pass> passes;
    // A rolling 24-hour forecast follows production's bounded cache horizon.
    // Select by peak time so a pass clipped at a day boundary appears once.
    for (unsigned day = 0; day < 14 && passes.size() < 20; ++day) {
        const double day_utc = first_utc + day * 86400.;
        for (const auto& pass : satellite::predict_passes(*parent, site, day_utc,
                 86400., {}, 5.)) {
            if (pass.peak_utc < day_utc || pass.peak_utc >= day_utc + 86400. ||
                pass.peak_elevation_deg < 12. || (c.edges && pass.end_utc-pass.start_utc < 300.)) continue;
            if (!passes.empty() && pass.peak_utc - passes.back().peak_utc <
                0.7 * parent->period_seconds()) continue;
            passes.push_back(pass);
            if (passes.size() == 20) break;
        }
    }
    check(passes.size() >= 6, "Could not construct six independent strong maintenance passes");

    gui::tunnel_ui::Observation survey;
    std::size_t moving = 0, used = 0;
    for (std::size_t pass_index = 0; pass_index + 1 < passes.size(); ++pass_index) {
        const auto& pass = passes[pass_index];
        // Packet bursts can be tracked in-band. For the separate CW
        // channel exercise only the production receive-only shoulders.
        // These are measurements at the numeric estimator boundary.
        const double center_utc = pass.peak_utc;
        const auto center = parent->at(center_utc, site);
        check(center.has_value(), "No parent position at the pass peak");
        double dial = c.frequency_hz * (1. - center->range_rate_km_s / c_km_s) - 1500.;
        const double begin = c.edges ? pass.start_utc : std::max(pass.start_utc + 20., pass.peak_utc - 110.);
        const double end = c.edges ? pass.end_utc : std::min(pass.end_utc - 20., pass.peak_utc + 110.);
        const double apron = c.cw_phase >= 0 ? 90. : 0.;
        for (double utc = begin-apron; utc <= end+apron; utc += c.edges ? 1. : 5.) {
            const bool in_pass = utc >= begin && utc < end;
            const bool edge = gui::tunnel_ui::observation_edge(pass, utc, false, 0);
            if (c.cw_phase>=0) {
                // One short callsign every 30 seconds. Exercise the live
                // visit selector, including a real dial and retune gaps.
                if (in_pass && !edge) {survey.pause();continue;}
                const auto visit = survey.dial(mission,utc,edge?c.norad:0,edge?c.relay_a:"");
                if (!visit || survey.target_id()!=c.target || std::fmod(utc+c.cw_phase,30.)>=5.)continue;
                dial = *visit;
            } else if (c.edges && !edge) continue;
            const auto p = truth.at(utc, site);
            if (c.cw_phase>=0 && p && p->elevation_deg<=0.)continue;
            check(p && p->elevation_deg > 0., "Synthetic carrier sample fell below the horizon");
            const double rf = c.frequency_hz * (1. - p->range_rate_km_s / c_km_s) + 35.;
            if (c.cw_phase<0 && (rf - dial < 400. || rf - dial > 2600.)) dial = std::round(rf - 1700.);
            const double physical_audio = rf - dial;
            check(physical_audio > 300. && physical_audio < 2700.,
                  "Fixed receive dial moved the synthetic carrier outside USB capture");
            const auto result = mission.observe({c.target, utc, rf, physical_audio, -12.});
            if (result.motion == satellite::BeaconTrack::Motion::moving) ++moving;
            mission.poll_learning();
        }
        // Fitting is asynchronous in the application owner. Drain here at a
        // physical pass boundary, preserving that production lifecycle.
        mission.finish_learning();

        if (pass_index < 4) {
            check(!mission.reference_current(c.norad,end,end+5.), "Training-only pass authorized a stale orbit");
        } else {
            const double test_utc = pass.peak_utc + 400.;
            const auto operational = mission.tracking_orbit(c.norad, test_utc);
            check(operational.has_value(), "No operational orbit after five observed passes");
            if (mission.reference_current(c.norad, test_utc, test_utc + 120.) &&
                mission.forecast(c.relay_a, test_utc).observed) {
                used = pass_index + 1;
                break;
            }
        }
    }

    check(moving > 0, "Moving spacecraft carrier was never distinguished from a stationary signal");
    check(used >= 5, "No checked orbit from the available observation windows");
    const auto& unseen = passes[used];
    const double checked_utc = unseen.start_utc - 60.;
    const auto operational = mission.tracking_orbit(c.norad, checked_utc);
    check(operational.has_value(), "Maintained trajectory unavailable for the unseen sixth pass");
    const auto status = mission.forecast(c.relay_a, checked_utc);
    check(status.corrected && status.observed && status.valid_until_utc > checked_utc,
          "Forecast did not expose its checked, expiring observed trajectory");
    check(mission.reference_current(c.norad, checked_utc, checked_utc + 300.),
          "Maintained orbit cannot schedule the current packet window");

    // The last physical pass is a holdout from the earlier checked fit. A
    // confirmed unchanged model must preserve the published trajectory.
    double parent_error = 0., maintained_error = 0.;
    unsigned checks = 0;
    for (double utc = unseen.peak_utc - 100.; utc <= unseen.peak_utc + 100.; utc += 10.) {
        const auto actual = truth.at(utc, site);
        const auto old = parent->at(utc, site);
        const auto fitted = operational->at(utc, site);
        if (!actual || !old || !fitted) continue;
        const double expected = c.frequency_hz * (1. - actual->range_rate_km_s / c_km_s);
        parent_error += std::pow(c.frequency_hz * (1. - old->range_rate_km_s / c_km_s) - expected, 2);
        maintained_error += std::pow(c.frequency_hz * (1. - fitted->range_rate_km_s / c_km_s) - expected, 2);
        ++checks;
    }
    std::cout << c.target << " after " << used << " passes, next pass RMS " << std::sqrt(parent_error/checks) << " -> "
              << std::sqrt(maintained_error/checks) << " Hz\n";
    check(checks >= 10 && (c.shift_seconds ? maintained_error < parent_error * .5 :
           maintained_error < 1.e-8 && operational->epoch_utc() == parent->epoch_utc()),
          "Held-out Doppler trajectory did not materially improve over stale elements");

    // Actually exercise the live Auto page selector on the corrected
    // rise and set times, before the as-yet-unobserved following pass.
    gui::tunnel_ui::Settings settings;
    settings.live = true;
    settings.site = mission.station();
    settings.radius_miles = mission.radius_miles();
    const auto plan = gui::tunnel_ui::schedule(settings, *relay(c.relay_a), status.passes,
                                               checked_utc+3., 5, false, nullptr, false, &mission);
    check(plan.window.repetitions && mission.reference_current(c.norad, plan.window.open,
        plan.window.open+plan.exchanges()*plan.train.exchange), "No usable Auto page on the maintained orbit");
    check(std::abs(mission.receive_bias(c.target, checked_utc)-35.)<6.,
          "Lost the fitted reference intercept");
    const auto tuning = doppler_tuning(*relay(c.relay_a),status.look->range_rate_km_s);
    check(status.tuning->uplink_hz == tuning.uplink_hz, "Receive bias changed the uplink frequency");
    if (c.norad == 25544) {
        const auto other = c.target=="iss-vhf" ? "iss-uhf" : "iss-vhf";
        check(mission.receive_bias(other,checked_utc)==0., "ISS intercept leaked across bands");
        const auto vhf = mission.forecast("iss-vhf", checked_utc);
        const auto uhf = mission.forecast("iss-uhf", checked_utc);
        const auto vhf_orbit = mission.tracking_orbit(25544, checked_utc);
        const auto uhf_orbit = mission.tracking_orbit(25544, checked_utc);
        check(vhf.observed && uhf.observed && vhf_orbit && uhf_orbit &&
              vhf_orbit->same_propagator(*uhf_orbit),
              "ISS aliases did not share the same checked spacecraft trajectory");
        const auto positions = mission.map_positions(checked_utc);
        check(std::ranges::count(positions, 25544, &MapPosition::norad) == 1,
              "ISS aliases created duplicate map objects");
    }

    if (manager_save) {
        const auto catalog = satellite::load_latest(folder);
        const auto row = mission.prediction_review(checked_utc).at(c.norad);
        check(row.pending_samples && row.samples && row.pending_orbit &&
              row.validated_utc > 0 && row.validated_utc <= checked_utc,
              "Pending checked Tunnel orbit was missing from the predictions manager");
        check(mission.save_predictions(folder, checked_utc, catalog) &&
              !mission.save_predictions(folder, checked_utc, catalog),
              "Manual save missed or duplicated a checked Tunnel orbit");
        const auto after = mission.prediction_review(checked_utc).at(c.norad);
        check(!after.pending_samples && !after.pending_orbit && after.validated_utc == row.validated_utc &&
              std::ranges::count_if(std::filesystem::directory_iterator(folder), [](const auto& entry) {
                  return entry.path().extension() == ".tunnelobs";
              }) == 1, "Manual save failed to retain clean evidence and a single numeric event");
    } else {
        const auto saved = mission.save_learning(folder, checked_utc);
        check(!saved.empty() && std::filesystem::exists(saved), "Numeric maintenance event was not saved");
    }
    bool tle = false, kvn = false;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(folder)) {
        if (!entry.is_regular_file()) continue;
        tle |= entry.path().filename().string().ends_with("-TLE.tle");
        kvn |= entry.path().filename().string().ends_with("-OMM.kvn");
    }
    check(tle && kvn, "Maintained trajectory was not saved as matching TLE and higher-precision KVN");

    Mission restored;
    restored.station(site);
    restored.receiver(73001);
    restored.reload(folder, checked_utc);
    restored.load_learning_directory(folder, checked_utc);
    const auto after_restart = restored.tracking_orbit(c.norad, checked_utc);
    check(after_restart && after_restart->gp()==operational->gp() &&
          restored.forecast(c.relay_a,checked_utc).valid_until_utc==status.valid_until_utc &&
          restored.reference_current(c.norad, checked_utc, checked_utc + 300.),
          "Offline reload did not restore a current maintained prediction");
    Mission reacquire;
    reacquire.station(site);
    reacquire.receiver(73001);
    // A CW pass can validate a phase correction before a later pass
    // confirms a full orbit. Their independent deadlines can overlap.
    double search_time = status.valid_until_utc + 5.;
    if (const auto phase = restored.correction(c.norad, search_time)) {
        const auto fallback = restored.forecast(c.relay_a, search_time);
        const double phase_end = phase->reference_utc + satellite::Adjustment::lifetime;
        check(!fallback.observed && fallback.corrected && !fallback.receive_hint &&
              fallback.valid_until_utc == phase_end &&
              restored.tracking_orbit(c.norad, search_time)->gp() == parent->gp() &&
              restored.reference_current(c.norad, search_time, search_time) &&
              !restored.reference_current(c.norad, search_time, phase_end),
              "Expired observed orbit did not fall back to the independently checked phase");
        search_time = phase_end + 5.;
    }
    reacquire.reload(folder, search_time);
    check(reacquire.search_orbit(c.norad,search_time)->gp()==operational->gp() &&
          reacquire.tracking_orbit(c.norad,search_time)->gp()==parent->gp() &&
          !reacquire.reference_current(c.norad,search_time,search_time+1.) &&
          reacquire.forecast(c.relay_a,search_time).receive_hint &&
          reacquire.forecast(c.relay_a,search_time).receive_search_hz==4000. &&
          !reacquire.forecast(c.relay_a,search_time).corrected &&
          reacquire.receive_bias(c.target,search_time)==0.,
          "Expired fit failed RX-only reacquisition across restart or leaked into TX");
    const double too_old = checked_utc + satellite::seed_horizon(c.norad)+1.;
    check(reacquire.search_orbit(c.norad,too_old)->gp()==parent->gp(),
          "Expired seed outlived the spacecraft acquisition horizon");
    restored.reset_observation_clock();
    check(!restored.last_observation(c.norad) &&
          restored.forecast(c.relay_a,checked_utc).valid_until_utc == status.valid_until_utc &&
          restored.reference_current(c.norad, checked_utc, checked_utc + 300.),
          "Clock change revoked or prolonged an independently verified model");

    satellite::Predictions context;
    context.site = site;
    context.receiver_tag = 73001;
    context.elements = c.norad == 25544 ? satellite::builtin_elements() : mission.elements();
    satellite::ObservedStore shared;
    auto checked = shared.read(folder,context,checked_utc);
    check(checked.contains(c.norad) && checked.at(c.norad).orbit.gp()==operational->gp(),
          "Shared prediction store could not read the exact checked orbit");
    check(!restored.reference_current(c.norad,status.valid_until_utc-1.,status.valid_until_utc),
          "Planned train could overrun checked model validity");
    if (!c.shift_seconds) {
        // After a silence longer than operational validity, the unchanged
        // seed is strictly RX-only until two new independent moving arcs.
        Mission delayed;
        delayed.station(site);
        delayed.receiver(73001);
        delayed.reload(folder,search_time);
        unsigned new_passes = 0;
        for (const auto& pass : passes) {
            if (pass.peak_utc < search_time+3600.) continue;
            for (int j=-5;j<=5;++j) {
                const auto utc=pass.peak_utc+10.*j;
                const auto p=truth.at(utc,site);
                check(p && p->elevation_deg>0., "Recovery test below horizon");
                const double rf=c.frequency_hz*(1.-p->range_rate_km_s/c_km_s)+35.;
                const auto dial=std::round((rf-1500.)/1000.)*1000.;
                delayed.observe({c.target,utc,rf,rf-dial,-12.});
            }
            delayed.finish_learning();
            const double t = pass.peak_utc+55.;
            ++new_passes;
            check(delayed.forecast(c.relay_a,t).observed==(new_passes==2),
                  "A frozen seed requires two fresh post-expiry checks");
            if (new_passes==2) break;
        }
        check(new_passes==2,"No independent passes for post-expiry test");
        // A second station process receives only the checked publication.
        // No training history, first-pass renewal, or disk timestamp can
        // extend the deadline. Miss one opportunity after each good pair.
        Mission rolling;
        rolling.station(site);
        rolling.receiver(73001);
        rolling.reload(folder, checked_utc);
        auto last_expiry = status.valid_until_utc;
        bool extended = false, retired = false;
        for (std::size_t i = used; i < passes.size(); ++i) {
            if ((i-used)%3 == 2 && !extended) continue;
            const auto& pass = passes[i];
            const auto start = pass.peak_utc - 80.;
            check(rolling.reference_current(c.norad,start,start+160.),
                  "An intermittent source did not maintain its validated prediction");
            for (double utc = start; utc < start+160.; utc += 5.) {
                const auto p = truth.at(utc,site);
                check(p.has_value(), "Missing rolling reference position");
                const double rf = c.frequency_hz * (1. - p->range_rate_km_s/c_km_s)
                                  + 35. + (extended ? 90. : 0.);
                const double dial = std::round((rf-1500.)/1000.)*1000.;
                rolling.observe({c.target,utc,rf,rf-dial,-12.});
                if (!rolling.reference_current(c.norad,utc,utc)) {
                    retired = true;
                    break;
                }
            }
            rolling.finish_learning();
            if (retired) break;
            const auto expiry = rolling.forecast(c.relay_a,start+160.).valid_until_utc;
            if (i==used) check(expiry==last_expiry, "Just one later pass renewed a fit");
            if (i==used+1) check(expiry>last_expiry, "Two strong later arcs did not renew a fit");
            last_expiry = expiry;
            extended = start > status.valid_until_utc;
        }
        check(extended && retired, "A strong but inconsistent later pass failed to retire a renewed fit");
    }
    if (c.target == "sonate-2") {
        // A competing moving line on the shared channel must not reach
        // OrbitCheck and withdraw the checked SONATE trajectory. Preserve
        // the fitted station intercept and add a distinct +90 Hz
        // carrier on two independent later passes.
        const auto initial_count=mission.observation_count(c.target);
        const auto initial_last=mission.last_observation(c.norad);
        const auto initial_model=mission.tracking_orbit(c.norad,checked_utc);
        const auto bias=mission.receive_bias(c.target,checked_utc);
        const auto initial_expiry=mission.forecast(c.relay_a,checked_utc).valid_until_utc;
        check(used+2<passes.size()&&initial_model&&initial_count>0&&initial_expiry>checked_utc,
              "No checked packet model before foreign-carrier control");
        for (std::size_t pass_index=used;pass_index<used+2;++pass_index) {
            const auto& pass=passes[pass_index];
            for (double utc=pass.peak_utc-55.;utc<=pass.peak_utc+55.;utc+=5.) {
                const auto position=initial_model->at(utc,site);
                check(position&&position->elevation_deg>0.,
                      "Foreign packet control fell below the horizon");
                const double rf=c.frequency_hz*(1.-position->range_rate_km_s/c_km_s)+bias+90.;
                const double dial=std::round((rf-1500.)/1000.)*1000.;
                const auto result=mission.observe({c.target,utc,rf,rf-dial,-12.});
                check(result.motion!=satellite::BeaconTrack::Motion::moving,
                      "Foreign packet motion entered SONATE prediction checks");
            }
            mission.finish_learning();
        }
        const auto after_foreign=mission.tracking_orbit(c.norad,checked_utc);
        check(mission.observation_count(c.target)==initial_count&&
              mission.last_observation(c.norad)==initial_last&&after_foreign&&
              after_foreign->gp()==initial_model->gp()&&
              mission.forecast(c.relay_a,checked_utc).valid_until_utc==initial_expiry&&
              mission.reference_current(c.norad,checked_utc,checked_utc+300.),
              "Foreign shared-frequency packets changed or withdrew checked SONATE predictions");

        // A valid packet trajectory remains learnable after the alien bursts.
        const auto& pass=passes[used+2];
        for (double utc=pass.peak_utc-55.;utc<=pass.peak_utc+55.;utc+=5.) {
            const auto position=initial_model->at(utc,site);
            check(position&&position->elevation_deg>0.,
                  "Compatible packet control fell below the horizon");
            const double rf=c.frequency_hz*(1.-position->range_rate_km_s/c_km_s)+bias;
            const double dial=std::round((rf-1500.)/1000.)*1000.;
            mission.observe({c.target,utc,rf,rf-dial,-12.});
        }
        mission.finish_learning();
        const auto last=mission.last_observation(c.norad);
        check(last&&*last>=pass.peak_utc-55.&&mission.orbit(c.norad)->gp()==parent->gp()&&
              mission.reference_current(c.norad,pass.peak_utc+60.,pass.peak_utc+65.),
              "Compatible SONATE packets were rejected or altered the publication");
    }
    shared.reject(folder,context,c.norad,checked.at(c.norad).verified,checked_utc+1.);
    restored.reload(folder,checked_utc+2.);
    check(!restored.forecast(c.relay_a,checked_utc+2.).observed,
          "Shared withdrawal left the Tunnel prediction active");
    reacquire.reload(folder,search_time);
    check(!reacquire.forecast(c.relay_a,search_time).receive_hint &&
          reacquire.search_orbit(c.norad,search_time)->gp()==parent->gp(),
          "Retired orbital fit remained a search hint");
    Mission withdrawn;
    withdrawn.station(site);
    withdrawn.receiver(73001);
    withdrawn.reload(folder,checked_utc+2.);
    withdrawn.load_learning_directory(folder,checked_utc+2.);
    check(!withdrawn.reference_current(c.norad,checked_utc+2.,checked_utc+4.),
          "Replaying historical measurements undid a shared withdrawal");
    // Stored observations cannot make a fit immortal. After the configured
    // local lifetime, forecast users must stop scheduling until new passes
    // validate and renew the trajectory.
    check(!restored.reference_current(c.norad, checked_utc + 8. * 86400.,
                                     checked_utc + 8. * 86400. + 300.),
          "Expired local observations remained eligible for offline scheduling");
}

void sonate_cw_cochannel_attribution(const std::filesystem::path& folder) {
    using namespace datapump;
    using namespace datapump::tunnel;
    constexpr double epoch = 1820000000.;
    constexpr double reference = 145840000.;
    constexpr int sonate_id = 59112, jo97_id = 43803;
    auto publication = satellite::Orbit(satellite::builtin_elements().at(sonate_id)).gp();
    publication.epoch_utc = epoch;
    const satellite::Orbit sonate(publication);

    // Give the historical JO-97 telemetry reference an independent local
    // publication. Exact overlap is the adverse control. Opposite orbital
    // phase makes it geometrically unavailable during SONATE's pass.
    for (int scenario = 0; scenario != 4; ++scenario) {
        const bool separated = scenario != 0;
        const bool checked_rival = scenario >= 2;
        const bool mismatched_receiver = scenario == 3;
        auto rival = publication;
        rival.norad = jo97_id;
        if (separated) rival.mean_anomaly_deg = std::fmod(rival.mean_anomaly_deg + 180., 360.);
        satellite::Predictions shared;
        shared.elements = satellite::builtin_elements();
        auto sonate_elements = sonate.tle(sonate_id);
        sonate_elements.precise = publication;
        auto rival_elements = satellite::Orbit(rival).tle(jo97_id);
        rival_elements.precise = rival;
        shared.elements.insert_or_assign(sonate_id, std::move(sonate_elements));
        shared.elements.insert_or_assign(jo97_id, std::move(rival_elements));
        const auto directory = folder / (separated ? "jo97-separated" : "jo97-overlap");
        satellite::save_predictions(directory, shared, epoch);

        Mission mission;
        mission.receiver(8100 + static_cast<std::uint64_t>(scenario));
        mission.reload(directory, epoch, true);
        const auto parent = mission.orbit(sonate_id);
        check(parent.has_value(), "Shared SONATE parent was not reloaded");
        const double peak = epoch + 3600.;
        const auto overhead = parent->at(peak, {});
        check(overhead.has_value(), "No SONATE position at attribution control time");
        mission.station({overhead->latitude_deg, overhead->longitude_deg, 0.});
        if (checked_rival) {
            // The publication leaves JO-97 on the opposite side of its orbit,
            // but a checked in-memory fit for this exact receiver/site says
            // it is co-located. The rival veto must use that active fit.
            satellite::Predictions context;
            context.elements = mission.elements();
            context.site = mission.station();
            context.receiver_tag = mission.receiver() + (mismatched_receiver ? 1 : 0);
            auto exchange = std::make_shared<satellite::ObservationExchange>();
            auto fitted = satellite::Orbit::from_observed_elements(
                jo97_id, epoch, sonate.mean_elements(), 0.);
            exchange->publish(context, jo97_id,
                {fitted, epoch, reference, 0.});
            mission.exchange(std::move(exchange));
            mission.reload(directory, peak, true);
        }
        const auto trajectory = *mission.orbit(sonate_id);

        unsigned moving = 0;
        for (int offset = -60; offset <= 60; offset += 5) {
            const double utc = peak + offset;
            const auto p = trajectory.at(utc, mission.station());
            check(p && p->elevation_deg > 0., "SONATE attribution control fell below horizon");
            const double rf = reference * (1. - p->range_rate_km_s / c_km_s) + 35.;
            const auto result = mission.observe({"sonate-cw", utc, rf, 1500., -12.});
            if (result.motion == satellite::BeaconTrack::Motion::moving) ++moving;
            if (!separated || (checked_rival && !mismatched_receiver)) {
                check(result.motion != satellite::BeaconTrack::Motion::moving &&
                      !mission.last_observation(sonate_id),
                      "JO-97 co-channel CW generated SONATE prediction evidence");
            }
        }
        if (!separated || (checked_rival && !mismatched_receiver))
            check(!mission.last_observation(sonate_id),
                  "Ambiguous JO-97 CW control retained a SONATE observation");
        else
            check(moving > 0 && mission.observation_count("sonate-cw") > 0,
                  "Separated JO-97 control rejected SONATE CW motion");
    }
}
} // namespace

int main() try {
    Scratch scratch;
    sparse_confirmations();
    shared_history(scratch.path / "history");
    early_contradiction(scratch.path / "early");
    alternating_iss();
    displaced_packet_arc(scratch.path);
    sonate_cw_cochannel_attribution(scratch.path);
    run_case({"iss-vhf", "iss-vhf", 25544, 145825000., false}, scratch.path / "iss");
    run_case({"sonate-cw", "sonate-2", 59112, 145840000., true}, scratch.path / "sonate");
    run_case({"sonate-2", "sonate-2", 59112, 145825000., false}, scratch.path / "sonate-packet");
    run_case({"iss-vhf", "iss-vhf", 25544, 145825000., false, 0.}, scratch.path / "unchanged");
    run_case({"iss-uhf", "iss-uhf", 25544, 437825000., false}, scratch.path / "iss-secondary");
    for (int phase : {0, 10, 20})
        run_case({"sonate-cw", "sonate-2", 59112, 145840000., true, 4., phase},
                 scratch.path / ("keyed-"+std::to_string(phase)));
    std::cout << "Tunnel observation-maintenance checks passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "Tunnel maintenance: " << e.what() << '\n';
    return 1;
}
