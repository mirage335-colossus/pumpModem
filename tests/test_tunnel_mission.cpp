#include "datapump/tunnel/mission.hpp"

#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/observation_exchange.hpp"
#include "datapump/satellite/storage.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <sstream>
#include <iomanip>
#include <stdexcept>
#include <string>
#include <tuple>

namespace {
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
template<class Function> void rejects(Function action, const char* message) {
    try { action(); } catch (const std::exception&) { return; }
    throw std::runtime_error(message);
}
struct Scratch {
    std::filesystem::path path;
    Scratch() : path(std::filesystem::temp_directory_path() /
        ("datapump-tunnel-mission-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) {
        if (!std::filesystem::create_directory(path)) throw std::runtime_error("Cannot create mission test scratch");
    }
    ~Scratch() { std::error_code ec; std::filesystem::remove_all(path, ec); }
};
void write(const std::filesystem::path& path, const std::string& bytes) {
    std::ofstream out(path, std::ios::binary);
    out << bytes;
    if (!out) throw std::runtime_error("Cannot write mission test input");
}

std::vector<std::pair<double, double>> moving_samples(const datapump::satellite::Orbit& orbit,
        datapump::satellite::Site site, double frequency_hz, double from_utc) {
    constexpr double light = 299792.458;
    for (const auto& pass : datapump::satellite::predict_passes(orbit, site, from_utc,
             14. * 86400., {}, 5.)) {
        if (pass.peak_elevation_deg < 25. || pass.end_utc - pass.start_utc < 100.) continue;
        std::vector<std::pair<double, double>> samples;
        const double start = std::max(pass.start_utc + 30., pass.peak_utc - 120.);
        for (double utc = start; utc < start + 45.; utc += 5.) {
            const auto p = orbit.at(utc, site);
            if (!p || p->elevation_deg < 0.) { samples.clear(); break; }
            samples.emplace_back(utc, frequency_hz * (1. - p->range_rate_km_s / light));
        }
        if (samples.size() == 9) return samples;
    }
    throw std::runtime_error("Cannot construct a moving numeric Tunnel reference arc");
}

std::string mixed_learning_file(const datapump::tunnel::Mission& mission,
        datapump::satellite::Site site, std::uint64_t receiver, double from_utc) {
    using namespace datapump;
    std::ostringstream out;
    out << std::setprecision(std::numeric_limits<double>::max_digits10)
        << "DATAPUMP-TUNNEL-OBSERVATIONS 1\n" << receiver << ' ' << site.latitude_deg << ' '
        << site.longitude_deg << ' ' << site.altitude_m << '\n';
    for (const auto [id, norad, frequency] : {
            std::tuple{"iss-vhf", 25544, 145825000.},
            std::tuple{"sonate-cw", 59112, 145840000.}}) {
        const auto orbit = mission.orbit(norad);
        if (!orbit) throw std::runtime_error("Missing parent for mixed learning file");
        const auto parent = satellite::gp_kvn(orbit->gp());
        const auto samples = moving_samples(*orbit, site, frequency, from_utc);
        out << "REFERENCE " << id << ' ' << parent.size() << ' ' << samples.size() << '\n' << parent;
        for (const auto [utc, rf] : samples) out << utc << ' ' << rf << '\n';
    }
    out << "END\n";
    return out.str();
}
}

int main() try {
    using namespace datapump;
    using namespace datapump::tunnel;
    Scratch scratch;
    auto unsupported=*relay("iss-vhf");
    unsupported.symbol_rate_hz=9600;
    check(!available(unsupported,1)&&!available(unsupported,100),"Wrong native uplink accepted");
    const auto before = satellite::catalog().size();
    check(relays().size() == 3, "Independent Tunnel catalog has wrong RF profile count");
    for (const auto& r : relays()) {
        check(r.activation_required && !r.advisory.empty(), "Relay activation warning missing");
        for (unsigned divider : {1U, 2U, 3U, 5U, 10U, 25U, 50U, 100U}) {
            check(available(r, divider) == (r.format == RelayFormat::ax25_afsk1200_fm), "Waveform availability inconsistent");
            if (available(r, divider)) check(effective_symbol_rate(r, divider) == 1200. / divider, "Effective rate wrong");
        }
        check(!available(r, 0) && !available(r, 4) && !available(r, 20), "Unsupported rate divider accepted");
    }
    check(relay("iss-vhf")->uplink_hz == 145825000 && relay("iss-uhf")->downlink_hz == 437825000,
          "ARISS frequencies wrong");
    check(relay("sonate-2")->norad == 59112 && relay("sonate-2")->digipeater_path == "DP0SNX", "SONATE profile wrong");
    check(!relay("unsupported-target") && !relay("missing"), "Unsupported target was added to the relay catalog");
    const auto modes = satellite::catalog();
    const auto sonate_mode = std::ranges::find(modes, 59112, &satellite::Mode::norad);
    check(modes.size() == before && std::ranges::count(modes, 59112, &satellite::Mode::norad) == 1 &&
          sonate_mode->beacon_only && sonate_mode->beacon_hz == 145840000. &&
          sonate_mode->matrix_receive_only() && !sonate_mode->uplink_hz,
          "SONATE-2 must expose only a receive reference outside Tunnel");

    const auto zero = doppler_tuning(*relay("iss-vhf"), 0);
    const auto receding = doppler_tuning(*relay("iss-vhf"), 7);
    const auto approaching = doppler_tuning(*relay("iss-vhf"), -7);
    check(zero.uplink_offset_hz == 0 && zero.downlink_offset_hz == 0 && receding.uplink_offset_hz > 0 &&
          receding.downlink_offset_hz < 0 && approaching.uplink_offset_hz < 0 && approaching.downlink_offset_hz > 0,
          "Doppler direction wrong");
    rejects([&] { doppler_tuning(*relay("iss-vhf"), std::numeric_limits<double>::quiet_NaN()); }, "Invalid Doppler accepted");

    Mission mission;
    mission.station({30.5052, -97.8203, 240});
    mission.receiver(873);
    check(mission.orbit(25544)->norad() == 25544 && mission.orbit(59112)->norad() == 59112,
          "Fallback elements for the two Tunnel spacecraft are missing");
    const double utc = mission.orbit(25544)->epoch_utc();
    const auto map = mission.map_positions(utc);
    check(map.size() == 2 && std::ranges::count(map, 25544, &MapPosition::norad) == 1,
          "Map duplicated ISS frequencies or retained a removed spacecraft");
    const auto forecast = mission.forecast("iss-vhf", utc);
    check(forecast.look && forecast.tuning && (forecast.current || forecast.next) && !forecast.passes.empty(),
          "ISS pass forecast unavailable");
    check(std::ranges::is_sorted(forecast.passes, {}, &Pass::start_utc) &&
          (!forecast.next || std::ranges::find(forecast.passes, forecast.next->start_utc, &Pass::start_utc) != forecast.passes.end()),
          "Forecast omitted or misordered a pass in its horizon");
    const auto pass = forecast.next ? *forecast.next : *forecast.current;
    const double inside = pass.start_utc + std::min(30., (pass.end_utc - pass.start_utc) / 4.);
    const auto current = mission.forecast("iss-vhf", inside);
    const auto later = mission.forecast("iss-vhf", inside + 31.);
    check(current.current && later.current && std::abs(current.current->start_utc - pass.start_utc) < .1 &&
          std::abs(later.current->start_utc - current.current->start_utc) < .1, "Current pass start drifted with cache refresh");
    check(std::ranges::any_of(current.passes,[&](const auto& p){return p.start_utc==current.current->start_utc;}) &&
          current.passes.size()>=1,"Current forecast did not include all cached horizon passes");
    rejects([&] { mission.forecast("missing", utc); }, "Unknown target forecast accepted");
    rejects([&] { mission.station({91, 0, 0}); }, "Invalid station accepted");
    check(mission.station().latitude_deg == 30.5052, "Invalid station changed mission");

    // Import, full-precision promotion and six-digit identities all use the
    // same production numeric GP parser. Complete invalid input is atomic.
    auto sonate = mission.orbit(59112)->gp();
    sonate.epoch_utc += 86400.;
    sonate.mean_anomaly_deg = std::fmod(sonate.mean_anomaly_deg + .2, 360.);
    const auto fresh = satellite::gp_kvn(sonate);
    check(mission.import_elements(fresh) == 1 && mission.orbit(59112)->gp() == sonate, "Fresh GP import failed");
    check(mission.import_elements(fresh) == 0, "Identical GP reimport changed state");
    auto conflict = sonate;
    conflict.mean_anomaly_deg += 1;
    check(mission.import_elements(satellite::gp_kvn(conflict)) == 0 && mission.orbit(59112)->gp() == sonate,
          "Conflicting equal epoch replaced publication");
    conflict.epoch_utc -= 100;
    check(mission.import_elements(satellite::gp_kvn(conflict)) == 0, "Older publication replaced newer orbit");
    const auto saved_parent = mission.orbit(59112)->gp();
    rejects([&] { mission.import_elements(fresh + "CCSDS_OMM_VERS = 2.0\nNORAD_CAT_ID = malformed\n"); },
            "Incomplete GP accepted");
    check(mission.orbit(59112)->gp() == saved_parent, "Invalid import changed orbit");
    auto iss = mission.orbit(25544)->gp();
    iss.epoch_utc += 86400.;
    iss.mean_anomaly_deg += .0000123;
    const auto precise_iss = satellite::parse_gp_kvn(satellite::gp_kvn(iss)).at(25544);
    const auto tle = precise_iss.line1 + '\n' + precise_iss.line2 + '\n';
    check(mission.import_elements(tle) == 1 && !mission.elements().at(25544).precise, "ISS TLE import failed");
    const auto iss_promoted = mission.import_elements(satellite::gp_kvn(iss));
    check(iss_promoted == 1 && mission.elements().at(25544).precise &&
          mission.orbit(25544)->gp() == satellite::Orbit(precise_iss).gp(), "Matching TLE companion did not gain GP precision");
    const auto exported = mission.export_elements();
    check(satellite::parse_gp_kvn(exported.kvn).size() == 2 && exported.tle.find("25544") != std::string::npos,
          "Tunnel export omitted a supported spacecraft or exported maintenance targets");

    // Exercise the shared file editor and the normal live reader together.
    // A manager import is effective before an explicit save, even during a
    // cached directory interval. Discard must undo exactly those overrides.
    {
        Scratch offline;
        Mission reader;
        auto exchange = std::make_shared<satellite::ObservationExchange>();
        reader.exchange(exchange);
        reader.reload(offline.path, utc);
        auto baseline = satellite::load_latest(offline.path);
        const auto original = baseline.elements;
        auto edited = baseline;
        auto unknown = sonate;
        unknown.norad = 99999;
        rejects([&] { satellite::import_elements(edited, satellite::gp_kvn(unknown)); },
                "Shared import installed a non-catalog object");
        check(satellite::import_elements(edited, fresh) == 1, "Shared import skipped SONATE-2");
        exchange->publish_imports(edited, baseline);
        check(reader.reload(offline.path, utc) == 1 && reader.orbit(59112)->gp() == sonate &&
              reader.elements().at(25544) == original.at(25544), "Partial session import did not reach Tunnel");
        check(satellite::import_elements(edited, satellite::gp_kvn(iss)) == 1, "Shared import skipped ISS");
        exchange->publish_imports(edited, baseline);
        check(reader.reload(offline.path, utc) == 1 && reader.elements().at(25544) == precise_iss &&
              reader.orbit(59112)->gp() == sonate && std::filesystem::is_empty(offline.path),
              "Successive pending imports lost the first object or wrote to disk");
        Mission simulation;
        simulation.exchange(exchange->imports_only());
        exchange->clear_imports();
        simulation.reload(offline.path, utc);
        check(simulation.orbit(59112)->gp() == sonate && simulation.elements().at(25544) == precise_iss,
              "Simulated pass did not retain its isolated imported orbit snapshot");
        check(reader.reload(offline.path, utc) == 2 && reader.elements() == original,
              "Discard failed to return Tunnel to the actual disk set");
        exchange->publish_imports(edited, baseline);
        check(reader.reload(offline.path, utc) == 2, "Repeat manager import failed");
        satellite::save_prediction_changes(offline.path, edited, baseline, utc);
        exchange->clear_imports();
        reader.reload(offline.path, utc);
        check(reader.orbit(59112)->gp() == sonate && reader.orbit(25544)->gp() == satellite::Orbit(precise_iss).gp(),
              "Clearing committed imports exposed a stale disk snapshot");
    }

    // Reuse the script's timestamped local event shape; application code
    // consumes only sanitized numeric files and never performs a download.
    auto disk = sonate;
    disk.epoch_utc += 86400.;
    write(scratch.path / "2026-12-27-00_00-OMM.kvn", satellite::gp_kvn(disk));
    check(satellite::load_latest(scratch.path).tracking_orbit(59112).gp() == disk,
          "Shared replay did not load the Tunnel object with full precision");
    check(satellite::load_latest(scratch.path, Mission{}.elements()).elements.contains(59112),
          "Independent shared replay omitted its base object");
    auto mismatched_base = Mission{}.elements();
    mismatched_base[59112] = mismatched_base.at(25544);
    rejects([&] { satellite::load_latest(scratch.path, mismatched_base); }, "Mismatched independent base accepted");
    check(mission.reload(scratch.path) == 1 && mission.orbit(59112)->gp() == disk, "Offline updater event did not reload");
    check(mission.reload(scratch.path / "absent") == 0, "Missing prediction directory changed state");
    rejects([&] { mission.reload("invalid-scheme://example.test/orbit"); }, "Network prediction path accepted");

    // One complete physical arc is enough to retain numeric samples but
    // cannot qualify a multi-pass orbit correction. A stationary RF spur
    // and a wrong-reference carrier must contribute no orbital samples.
    const auto rs = *mission.orbit(44909);
    const auto passes = satellite::predict_passes(rs, mission.station(), utc, 86400., {}, 5);
    check(!passes.empty(), "No direct-reference fixture pass");
    const double begin = passes.front().peak_utc - 65.;
    Mission manual, superseded, simulated;
    for (auto* receiver : {&manual, &superseded, &simulated}) {
        receiver->station(mission.station());
        receiver->receiver(mission.receiver());
        receiver->exchange(std::make_shared<satellite::ObservationExchange>());
    }
    simulated.exchange(std::make_shared<satellite::ObservationExchange>()->imports_only());
    for (int n = 0; n < 26; ++n) {
        const double at = begin + n * 5.;
        const auto position = rs.at(at, mission.station());
        if (!position || position->elevation_deg < 0) continue;
        for (auto* receiver : {&mission, &manual, &superseded, &simulated})
            receiver->observe({"rs-44-cw", at, 435605000. * (1. - position->range_rate_km_s / 299792.458) + 42., {}, {}});
    }
    check(mission.observation_count("rs-44-cw") >= 3 && mission.observation_count("rs-44-cw") <= 16 &&
          !mission.correction(44909, begin + 200) && mission.learning_changed(), "Single-pass learning policy wrong");
    const auto original_count = mission.observation_count("rs-44-cw");
    {
        Scratch manager;
        const double now = begin + 200.;
        auto baseline = satellite::load_latest(manager.path);
        check(simulated.learning_changed() && simulated.prediction_review(now).empty() &&
              !simulated.save_predictions(manager.path, now, baseline) && std::filesystem::is_empty(manager.path),
              "Simulated observations reached the live Tunnel manager");
        const auto row = manual.prediction_review(now).at(44909);
        check(row.samples == original_count && row.pending_samples && !row.pending_orbit &&
              !row.pending_phase && row.validated_utc == 0 && std::filesystem::is_empty(manager.path),
              "Manager confused pending Tunnel samples with a verified fit or saved on review");
        auto mismatched = baseline;
        mismatched.elements.erase(44909);
        check(!manual.prediction_review(now,&mismatched).contains(44909)&&
              manual.prediction_review(now,&baseline).at(44909).samples==original_count,
              "Import preview reused or destroyed Tunnel evidence from a different parent");
        rejects([&] { manual.save_predictions(manager.path, now, mismatched); },
                "Tunnel saved numeric evidence without the accepted parent");
        check(manual.learning_changed() && std::filesystem::is_empty(manager.path),
              "A failed Tunnel save lost pending evidence or wrote an event");
        check(manual.save_predictions(manager.path, now, baseline) && !manual.learning_changed() &&
              !manual.prediction_review(now).at(44909).pending_samples &&
              !manual.save_predictions(manager.path, now, baseline),
              "Manual Tunnel save missed numeric learning or repeated a clean save");
        Mission replay;
        replay.station(manual.station());
        replay.receiver(manual.receiver());
        check(replay.load_learning_directory(manager.path, now) == original_count &&
              !replay.save_predictions(manager.path, now, baseline) &&
              std::distance(std::filesystem::directory_iterator(manager.path),
                            std::filesystem::directory_iterator{}) == 1,
              "Saved Tunnel samples did not replay once as clean evidence");

        auto replacement = rs.gp();
        replacement.epoch_utc += 86400.;
        auto edited = baseline;
        check(satellite::import_elements(edited, satellite::gp_kvn(replacement)) == 1,
              "Could not prepare a replacement Tunnel parent");
        satellite::save_prediction_changes(manager.path, edited, baseline, now);
        check(!superseded.save_predictions(manager.path, now, satellite::load_latest(manager.path)) &&
              !superseded.learning_changed() && superseded.observation_count("rs-44-cw") == 0,
              "Changed parent republished obsolete Tunnel measurements or reported an empty save");
    }
    check(!mission.observe({"rs-44-cw", begin + 500, 400000000., {}, {}}).validated &&
          mission.observation_count("rs-44-cw") == original_count, "Out-of-band observation changed learning");
    const auto learning = mission.save_learning(scratch.path, utc);
    check(!mission.learning_changed() && learning.extension() == ".tunnelobs", "Learning save did not clear change flag");
    rejects([&] { mission.save_learning(learning); }, "Learning file was overwritten");
    const auto event_dir = scratch.path / "events";
    Mission empty_events;
    empty_events.station(mission.station());
    empty_events.receiver(873);
    const auto event1 = empty_events.save_learning(event_dir, utc);
    const auto event2 = mission.save_learning(event_dir, utc);
    Mission latest_event;
    latest_event.station(mission.station());
    latest_event.receiver(873);
    check(latest_event.load_learning_directory(event_dir) == original_count,
          "Unsuffixed event sorted ahead of newer numeric suffix");
    std::filesystem::remove(event1);
    const auto event3 = mission.save_learning(event_dir, utc);
    check(event2.filename().string().ends_with("-001.tunnelobs") &&
          event3.filename().string().ends_with("-002.tunnelobs"), "Deleted learning event suffix was reused");
    Mission restored;
    restored.station(mission.station());
    restored.receiver(873);
    check(restored.load_learning(learning) == original_count && restored.observation_count("rs-44-cw") == original_count &&
          !restored.correction(44909, begin + 200) && !restored.learning_changed(), "Bound numeric learning did not restore");
    check(restored.load_learning_directory(scratch.path) == original_count, "Newest matching learning event not found");
    restored.receiver(874);
    check(restored.observation_count("rs-44-cw") == 0, "Receiver change retained learning");
    rejects([&] { restored.load_learning(learning); }, "Different receiver accepted learning");
    restored.receiver(873);
    restored.station({31, -97, 0});
    rejects([&] { restored.load_learning(learning); }, "Different station accepted learning");
    restored.station(mission.station());
    auto new_rs = rs.gp();
    new_rs.epoch_utc += 86400.;
    restored.import_elements(satellite::gp_kvn(new_rs));
    rejects([&] { restored.load_learning(learning); }, "Different parent orbit accepted learning");
    std::ifstream input(learning);
    std::string bytes((std::istreambuf_iterator<char>(input)), {});
    write(scratch.path / "broken.tunnelobs", bytes + "EXTRA\n");
    rejects([&] { mission.load_learning(scratch.path / "broken.tunnelobs"); }, "Trailing learning fields accepted");
    check(mission.observation_count("rs-44-cw") == original_count, "Invalid learning partially changed mission");
    // Restoring a future-dated capture must not pin evidence.last in the
    // future and block today's receiver. Saved correction claims are absent.
    Mission future;
    future.station(mission.station());
    future.receiver(873);
    check(future.load_learning(learning, begin - 1.) == 0 && future.observation_count("rs-44-cw") == 0,
          "Future observations were restored");
    for (int n = 0; n < 26; ++n) {
        const double at = begin + n * 5.;
        const auto p = rs.at(at, future.station());
        if (p && p->elevation_deg >= 0)
            future.observe({"rs-44-cw", at, 435605000. * (1. - p->range_rate_km_s / 299792.458) + 42., {}, {}});
    }
    check(future.observation_count("rs-44-cw") >= 3, "Discarded future sample blocked current observations");
    // Numeric files must independently demonstrate motion, even when their
    // parent, station, receiver and frequencies are all well formed.
    const auto parent_text = satellite::gp_kvn(rs.gp());
    std::ostringstream forged;
    forged << std::setprecision(17) << "DATAPUMP-TUNNEL-OBSERVATIONS 1\n873 "
           << mission.station().latitude_deg << ' ' << mission.station().longitude_deg << ' '
           << mission.station().altitude_m << "\nREFERENCE rs-44-cw " << parent_text.size() << " 5\n" << parent_text;
    const double stationary_rf = 435605000. * (1. - rs.at(passes.front().peak_utc, mission.station())->range_rate_km_s / 299792.458);
    for (int n = 0; n < 5; ++n) forged << passes.front().peak_utc - 8. + n * 4. << ' ' << stationary_rf << '\n';
    forged << "END\n";
    write(scratch.path / "stationary.tunnelobs", forged.str());
    Mission forged_mission;
    forged_mission.station(mission.station());
    forged_mission.receiver(873);
    check(forged_mission.load_learning(scratch.path / "stationary.tunnelobs") == 0 &&
          forged_mission.observation_count("rs-44-cw") == 0, "Serialized stationary RF trained an orbit");
    Mission stationary;
    stationary.station(mission.station());
    stationary.receiver(873);
    for (int n = 0; n < 26; ++n) stationary.observe({"rs-44-cw", begin + n * 5., 435605000., {}, {}});
    check(stationary.observation_count("rs-44-cw") == 0, "Stationary RF carrier became an orbit reference");
    const auto acquisitions = mission.acquisition(passes.front().peak_utc - 40.);
    check(std::ranges::any_of(acquisitions, [](const auto& a) { return a.target.id == "rs-44-cw"; }),
          "Additional direct beacon acquisition missing");

    // When two different spacecraft have plausible carrier Doppler at the
    // same shared 145.825 MHz channel, neither candidate may train identity
    // or prediction state. Use a new SONATE record cloned from the ISS mean
    // elements at a future pass so both predictions are intentionally near
    // identical without giving either target a privileged alias.
    Mission ambiguous;
    ambiguous.station({30.5052, -97.8203, 240});
    ambiguous.receiver(881);
    const auto iss_parent = ambiguous.orbit(25544);
    check(iss_parent.has_value(), "Missing ISS parent for shared-frequency ambiguity fixture");
    const double overlap_search = std::max(iss_parent->epoch_utc(), ambiguous.orbit(59112)->epoch_utc()) + 86400.;
    const auto iss_passes = satellite::predict_passes(*iss_parent, ambiguous.station(), overlap_search,
        86400., {}, 5.);
    const auto overlap = std::ranges::find_if(iss_passes, [](const auto& p) { return p.peak_elevation_deg >= 25.; });
    check(overlap != iss_passes.end(), "No ISS pass for shared-frequency ambiguity fixture");
    const auto mean = iss_parent->mean_elements_at(overlap->peak_utc);
    check(mean.has_value(), "Cannot seed cloned ISS orbit at shared-frequency pass");
    const auto clone = satellite::Orbit::from_mean_elements(59112, overlap->peak_utc,
        mean->inclination_deg, mean->node_deg, mean->eccentricity, mean->perigee_deg,
        mean->mean_anomaly_deg, mean->revs_per_day);
    check(ambiguous.import_elements(satellite::gp_kvn(clone.gp())) == 1,
          "Could not install a fresh numeric SONATE identity clone");
    const auto clone_pos = ambiguous.orbit(59112)->at(overlap->peak_utc, ambiguous.station());
    const auto iss_pos = ambiguous.orbit(25544)->at(overlap->peak_utc, ambiguous.station());
    check(clone_pos && iss_pos && clone_pos->elevation_deg >= 0. && iss_pos->elevation_deg >= 0. &&
          std::abs(clone_pos->range_rate_km_s - iss_pos->range_rate_km_s) < .02,
          "Shared-frequency spacecraft candidates do not have matched Doppler");
    for (int n = -2; n <= 2; ++n) {
        const double at = overlap->peak_utc + n * 5.;
        const auto p = ambiguous.orbit(25544)->at(at, ambiguous.station());
        check(p && p->elevation_deg >= 0., "Ambiguity sample is below the horizon");
        const double rf = 145825000. * (1. - p->range_rate_km_s / 299792.458);
        ambiguous.observe({"iss-vhf", at, rf, 1500., -10.});
        ambiguous.observe({"sonate-2", at, rf, 1500., -10.});
    }
    check(ambiguous.observation_count("iss-vhf") == 0 && ambiguous.observation_count("sonate-2") == 0,
          "Ambiguous ISS/SONATE shared-frequency carrier was used for prediction learning");

    // One combined numeric event can contain independently useful objects.
    // Direct file loading remains strict about any parent mismatch. Directory
    // loading can preserve the exact-parent sibling while skipping a changed
    // SONATE parent, so updating one spacecraft does not erase another.
    Mission mixed_source;
    const satellite::Site mixed_site{30.5052, -97.8203, 240};
    mixed_source.station(mixed_site);
    mixed_source.receiver(882);
    const double mixed_from = std::max(mixed_source.orbit(25544)->epoch_utc(),
                                       mixed_source.orbit(59112)->epoch_utc()) + 20. * 86400.;
    const auto mixed_bytes = mixed_learning_file(mixed_source, mixed_site, 882, mixed_from);
    const auto mixed_dir = scratch.path / "mixed-learning";
    std::filesystem::create_directories(mixed_dir);
    const auto mixed_file = mixed_dir / "2026-12-25-14_30.tunnelobs";
    write(mixed_file, mixed_bytes);

    auto changed_sonate = mixed_source.orbit(59112)->gp();
    changed_sonate.epoch_utc += 86400.;
    changed_sonate.mean_anomaly_deg = std::fmod(changed_sonate.mean_anomaly_deg + .2, 360.);
    Mission strict_mixed;
    strict_mixed.station(mixed_site);
    strict_mixed.receiver(882);
    check(strict_mixed.import_elements(satellite::gp_kvn(changed_sonate)) == 1,
          "Could not install unrelated newer SONATE parent");
    rejects([&] { strict_mixed.load_learning(mixed_file, mixed_from + 30. * 86400.); },
            "Single mixed learning file accepted an incompatible spacecraft parent");
    check(strict_mixed.observation_count("iss-vhf") == 0 && strict_mixed.observation_count("sonate-cw") == 0,
          "Strict mixed-file rejection partially changed receiver evidence");
    const auto restored_count = strict_mixed.load_learning_directory(mixed_dir, mixed_from + 30. * 86400.);
    check(restored_count > 0 && strict_mixed.observation_count("iss-vhf") > 0 &&
          strict_mixed.observation_count("sonate-cw") == 0,
          "Directory replay did not preserve the valid ISS sibling while skipping changed SONATE data");
    std::cout << "Tunnel mission checks passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "Tunnel mission: " << e.what() << '\n';
    return 1;
}
