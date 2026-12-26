#include "datapump/tunnel/mission.hpp"
#include "datapump/tunnel/transmit.hpp"

#include "datapump/satellite/passes.hpp"
#include "datapump/satellite/observed.hpp"
#include "datapump/satellite/gp.hpp"
#include "gui/tunnel/probe.hpp"
#include "gui/tunnel/session.hpp"
#include "tunnel_clock_replay.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

// Bounded offline endurance model. The emitter is synthetic numeric RF only:
// an SGP4 orbit derived from the same catalog GP, with a phase and mean-motion
// offset, receiver carrier intercept, capture loss, and measurement noise. The
// fixed mean-motion error accumulates slowly; there is no maneuver or injected
// orbit state change. Results concern repeated observability and stale-forecast
// refusal, not a year-long unobserved orbit or guaranteed real-space recovery.
namespace {
using namespace datapump;
constexpr double light_km_s = 299792.458;
constexpr satellite::Site site{30.5052, -97.8203, 240};
constexpr std::array<double, 13> survey_offsets{
    -60., -50., -40., -30., -20., -10., 0., 10., 20., 30., 40., 50., 60.};
constexpr std::array<unsigned, 3> horizons{30, 90, 365};

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

struct Treatment {
    std::string_view name;
    bool beacon = false;
    bool probes = false;
    bool clock_correction = false;
    bool replay = false;
};
constexpr std::array<Treatment, 9> treatments{{
    {"packet + beacon + clock", true, false, true},
    {"packet + beacon + probes + clock", true, true, true},
    {"packet + beacon, no clock", true, false, false},
    {"packet + beacon + probes, no clock", true, true, false},
    {"passive packet + clock", false, false, true},
    {"passive packet, no clock", false, false, false},
    {"packet + probes + clock", false, true, true},
    {"packet + beacon + broadcast replay", true, false, false, true},
    {"passive packet + broadcast replay", false, false, false, true},
}};
struct Score {
    unsigned held_out = 0, valid = 0, stale_rejections = 0, misses = 0, probes_sent = 0;
    unsigned late_held_out = 0, late_valid = 0;
    unsigned offline_probes = 0, returns = 0, lost = 0;
    unsigned within_packet_lifetime = 0;
    double latest_packet = 0.;
    double squared_error_hz = 0;
};

unsigned feed_samples(tunnel::Mission& mission, const satellite::Orbit& truth,
                  std::string_view target, double freq_hz, double peak_utc,
                  double timestamp_error_s, std::span<const double> offsets,
                  std::uint64_t sample_seed) {
    unsigned received = 0;
    for (std::size_t i = 0; i < offsets.size(); ++i) {
        const double true_utc = peak_utc + offsets[i];
        const auto actual = truth.at(true_utc, site);
        // A stale predicted pass can be displaced below the actual horizon.
        // That is a missed observation, not malformed input or test failure.
        if (!actual || actual->elevation_deg <= 0.) continue;
        // Paired, stateless noise gives every policy the same physical sample.
        std::mt19937_64 noise_rng(sample_seed + i * 0x9e3779b97f4a7c15ULL);
        std::normal_distribution<double> rf_noise(0., 1.5);
        const double rf = freq_hz * (1. - actual->range_rate_km_s / light_km_s)
                        + 31. + rf_noise(noise_rng);
        const double dial = std::round((rf - 1700.) / 1000.) * 1000.;
        mission.observe({target, true_utc + timestamp_error_s, rf, rf - dial, -11.});
        // Ten simulated seconds separate these measurements. Let the
        // asynchronous solver finish instead of racing a compressed year.
        mission.finish_learning();
        ++received;
    }
    mission.finish_learning();
    return received;
}

std::vector<satellite::Pass> sampled_passes(const satellite::Orbit& orbit,
                                            double utc, double horizon_s,
                                            std::size_t maximum = 3) {
    auto passes = satellite::predict_passes(orbit, site, utc, horizon_s, {}, 8.);
    passes.erase(std::remove_if(passes.begin(), passes.end(), [&](const auto& p) {
        return p.peak_utc < utc || p.peak_utc >= utc + horizon_s ||
               p.peak_elevation_deg < 15. || p.peak_utc - p.start_utc < 100. ||
               p.end_utc - p.peak_utc < 45.;
    }), passes.end());
    std::stable_sort(passes.begin(), passes.end(), [](const auto& a, const auto& b) {
        return a.peak_elevation_deg > b.peak_elevation_deg;
    });
    if (passes.size() > maximum) passes.resize(maximum);
    std::sort(passes.begin(), passes.end(), [](const auto& a, const auto& b) {
        return a.peak_utc < b.peak_utc;
    });
    return passes;
}

void consider_probes(gui::tunnel_ui::MaintenanceProbe& probe, gui::tunnel_ui::ProbeHistory& history,
                     tunnel::Mission& mission, const satellite::Orbit& truth,
                     const satellite::Pass& opportunity, std::uint64_t pass_id,
                     double day0, bool spacecraft_available, std::mt19937_64& draws,
                     double timestamp_error_s, Score& score) {
    using namespace gui::tunnel_ui;
    // Use the common opportunity only to identify this pass. The local
    // prediction supplies the actual window and the policy supplies its slots.
    // Sample at host-clock acquisition, not once just before it when the host
    // happens to lag UTC by a few milliseconds.
    const auto forecast = mission.forecast("sonate-2", opportunity.start_utc - 600., 5., 86400.);
    const auto found = std::ranges::find_if(forecast.passes, [&](const auto& candidate) {
        return std::abs(candidate.peak_utc - opportunity.peak_utc) < 900.;
    });
    if (found == forecast.passes.end()) return;
    const auto& pass = *found;
    const auto make_context = [&](double host) {
        ProbeContext c;
        const double physical = host - timestamp_error_s;
        c.mono_now = ProbeMonoClock::time_point{} +
            std::chrono::duration_cast<ProbeMonoClock::duration>(
                std::chrono::duration<double>(physical - day0));
        c.utc_now = host;
        c.pass_start_utc = pass.start_utc;
        c.pass_peak_utc = pass.peak_utc;
        c.pass_end_utc = pass.end_utc;
        c.pass_id = pass_id;
        c.maintenance_window(forecast);
        c.relay_id = "sonate-2";
        c.callsign = "AB3PI";
        c.useful_passive_rf_age_seconds = history.age(host, mission.last_observation(59112));
        c.monitor_age_seconds = std::max(0., physical - day0);
        c.live_probe_enabled = c.operator_approval = c.pinned_supported_target = true;
        c.operator_monitoring = true;
        c.prediction_valid = mission.prediction_valid(59112, host, host + 6.);
        return c;
    };
    const auto status = probe.update(make_context(pass.start_utc));
    if (!status.planned) return;

    std::bernoulli_distribution return_capture(.46);
    for (unsigned slot = 0; slot < status.planned_utc.size(); ++slot) {
        const double host = status.planned_utc[slot];
        const auto context = make_context(host);
        const auto frame = probe.prepare(context, slot);
        if (!frame) continue;
        const std::vector<std::uint8_t> payload(frame->status_text.begin(), frame->status_text.end());
        const auto pcm = tunnel::transmit(frame->callsign, frame->via, payload);
        constexpr double sample_rate_hz = 48000.;
        const double duration = static_cast<double>(pcm.size()) / sample_rate_hz;
        if (host + duration + 2. >= pass.end_utc) continue;
        if (!probe.reserve(context, slot, frame->sequence, duration)) continue;
        ++score.probes_sent;
        history.expect_return(host, host + duration + 2.);
        // Only the RF model knows about an outage. Even a failed attempt
        // costs its full slot. Evaluate the delayed echo at physical UTC.
        if (!spacecraft_available) {
            ++score.offline_probes;
            continue;
        }
        const std::array delay{duration + 1.};
        if (return_capture(draws) && feed_samples(mission, truth, "sonate-2", 145825000.,
                host - timestamp_error_s, timestamp_error_s, delay, 0x51f15eULL + pass_id * 5ULL + slot))
            ++score.returns;
        else ++score.lost;
    }
}

auto simulate() {
    using namespace datapump::tunnel;
    // One continuous controller run with an extra day for the last
    // holdout. No RX correction participates in probe authorization.
    const test::BroadcastClockReplay timing(18, horizons.back()+1);
    using Capture=gui::tunnel_ui::CaptureClock;
    std::array<std::optional<Capture>,treatments.size()> timelines;
    int next_tick=0;
    std::cout << "366-day broadcast replay: " << timing.steps() << " simulated steps, first at "
              << timing.first_step_s() << " s, " << timing.host_rms_ms() << " ms host RMS, "
              << timing.receive_rms_ms() << " ms RX RMS, " << timing.worst_receive_ms()
              << " ms worst RX, " << timing.jumps() << " RX jumps over 250 ms\n";
    check(timing.steps() >= 330 && timing.first_step_s() >= 10800 &&
          timing.receive_rms_ms() < 70. && timing.jumps() < 100 &&
          timing.receive_rms_ms() < timing.host_rms_ms(), "Broadcast replay lost UTC continuity");
    std::array<Mission, treatments.size()> missions;
    std::array<gui::tunnel_ui::MaintenanceProbe, treatments.size()> probe_policies;
    std::array<gui::tunnel_ui::ProbeHistory, treatments.size()> probe_histories;
    for (auto& mission : missions) {
        mission.station(site);
        mission.receiver(88031);
    }
    const auto catalog = missions[0].orbit(59112);
    check(catalog.has_value(), "Endurance fixture has no SONATE-2 catalog orbit");
    // The live built-in SONATE TLE carries high recent drag. For this
    // controlled long-horizon experiment, import a future-epoch numeric GP
    // with deliberately low but nonzero BSTAR and zero ndot terms. The same
    // GP drives nominal propagation and synthetic truth; a separate small
    // mean-motion perturbation supplies the held-out error.
    auto nominal = catalog->gp();
    nominal.epoch_utc += 2. * 86400.;
    nominal.bstar = 0.000015;
    nominal.half_ndot = 0.;
    nominal.sixth_nddot = 0.;
    const auto publication = satellite::gp_kvn(nominal);
    for (auto& mission : missions)
        check(mission.import_elements(publication) == 1,
              "Could not import controlled low-drag synthetic GP");
    const auto parent = missions[0].orbit(59112);
    check(parent.has_value(), "Controlled synthetic GP was not installed");
    auto true_elements = parent->gp();
    const double phase_rate = true_elements.revs_per_day * 360. / 86400.;
    true_elements.mean_anomaly_deg = std::fmod(true_elements.mean_anomaly_deg + 3.5 * phase_rate, 360.);
    // This is a slowly diverging but deliberately benign model, not an orbital
    // decay forecast: the only independent truth perturbation is mean motion.
    true_elements.revs_per_day += 0.000018;
    const satellite::Orbit truth(true_elements);
    const double day0 = parent->epoch_utc() + 1. * 86400.;
    std::array<Score, treatments.size()> running{};
    std::array<std::array<Score, treatments.size()>, 3> snapshots{};
    constexpr double catalog_lifetime_end = 7. * 86400.;

    for (unsigned day = 0; day < horizons.back(); ++day) {
        // One real SGP4 day search supplies one to three strong opportunities
        // for all paired policies. Scoring checks a later pass, never the same
        // arc used for training.
        const double utc = day0 + day * 86400.;
        const auto passes = sampled_passes(*parent, utc, 86400.);
        std::mt19937_64 day_rng(0x544e4c00ULL + day * 0x9e3779b97f4a7c15ULL);
        std::bernoulli_distribution ordinary_available(.92);
        const bool ordinary = ordinary_available(day_rng);
        std::normal_distribution<double> clock_noise(0., .025);
        const double independent_clock_residual = clock_noise(day_rng);
        const unsigned outage_phase = day % 37;
        // Three consecutive fully silent days every 37 days; probes cannot
        // recover a powered-off spacecraft or a return path that is absent.
        const bool spacecraft_available = ordinary && !(outage_phase >= 11 && outage_phase <= 13);

        if (!passes.empty() && !spacecraft_available)
            for (auto& score : running) ++score.misses;

        for (std::size_t pass_index = 0; pass_index < passes.size(); ++pass_index) {
            const auto& pass = passes[pass_index];
            const auto helds = sampled_passes(truth, pass.end_utc + 1., 86400., 1);
            const std::optional<satellite::Pass> held = helds.empty()
                ? std::nullopt : std::optional<satellite::Pass>(helds.front());
            const std::uint64_t pass_id = static_cast<std::uint64_t>(day) * 3 + pass_index + 1;
            std::mt19937_64 pass_rng(0x70617373ULL + pass_id * 0x9e3779b97f4a7c15ULL);
            std::bernoulli_distribution packet_capture(.69), beacon_capture(.76);
            const bool packet = packet_capture(pass_rng);
            const bool beacon = beacon_capture(pass_rng);
            for (std::size_t i = 0; i < treatments.size(); ++i) {
                auto& score = running[i];
                const auto& t = treatments[i];
                if (t.replay) {
                    // Exercise the production continuity boundary even in
                    // long gaps with no spacecraft observations. RX-only
                    // jumps never step the mock host or advance a receipt.
                    auto& line=timelines[i];
                    if (!line) line.emplace(Capture::Time{},day0,0,0);
                    for (int tick=next_tick;tick<=pass.peak_utc-day0;tick+=5) {
                        const auto err=timing.host_error(tick);
                        const int ms=int(std::lround(1000.*(timing.receive_error(tick)-err)));
                        line->advance(missions[i],Capture::Time{}+std::chrono::seconds(tick),
                                      day0+tick+err,ms,0,false,false);
                    }
                }
                const double timestamp_error = t.replay ? timing.receive_error(pass.peak_utc - day0)
                    : t.clock_correction ? independent_clock_residual
                    : day * 86400. * 18.e-6; // low-quality free-running host clock
                bool passive = false;
                const auto sample_seed = 0x51f15eULL + pass_id * 0x9e3779b97f4a7c15ULL;
                if (spacecraft_available && day % 3 == 0 && packet) {
                    passive = feed_samples(missions[i], truth, "sonate-2", 145825000., pass.peak_utc,
                                           timestamp_error, survey_offsets,
                                           sample_seed) > 0;
                    if (passive) score.latest_packet=pass.peak_utc+survey_offsets.back()+timestamp_error;
                }
                if (spacecraft_available && t.beacon && day % 5 != 2 && beacon) {
                    passive |= feed_samples(missions[i], truth, "sonate-cw", 145840000., pass.peak_utc,
                                            timestamp_error, survey_offsets,
                                            sample_seed) > 0;
                }
                if (t.probes && !passive && day >= 2) {
                    std::mt19937_64 probe_seed(0x706f7274ULL + pass_id * 0x9e3779b97f4a7c15ULL);
                    consider_probes(probe_policies[i], probe_histories[i], missions[i], truth,
                                    pass, pass_id, day0, spacecraft_available, probe_seed,
                                    timestamp_error, score);
                }

                if (held && held->peak_utc > parent->epoch_utc() + catalog_lifetime_end) {
                    ++score.held_out;
                    if (held->peak_utc >= parent->epoch_utc() + 350. * 86400.)
                        ++score.late_held_out;
                    const double held_day = (held->peak_utc - day0) / 86400.;
                    const double held_clock_error = t.replay ? timing.receive_error(held->peak_utc - day0)
                        : t.clock_correction ? independent_clock_residual
                        : held_day * 86400. * 18.e-6;
                    const double radio_utc = held->peak_utc + held_clock_error;
                    // Optimistic ceiling for passive packet-only tracking:
                    // even granting every captured pass a perfect orbit at its
                    // last scheduled sample cannot bridge a longer silence.
                    if (radio_utc+1. < score.latest_packet+satellite::observed_lifetime(59112))
                        ++score.within_packet_lifetime;
                    const auto forecast = missions[i].forecast("sonate-2", radio_utc, 5., 600.);
                    if (missions[i].prediction_valid(59112, radio_utc, radio_utc + 1.) &&
                        forecast.current && forecast.look) {
                        const auto actual = truth.at(held->peak_utc, site);
                        if (actual) {
                            const double expected_hz = 145825000. * (1. - actual->range_rate_km_s / light_km_s);
                            const double predicted_hz = 145825000. * (1. - forecast.look->range_rate_km_s / light_km_s);
                            score.squared_error_hz += std::pow(predicted_hz - expected_hz, 2);
                            ++score.valid;
                            if (held->peak_utc >= parent->epoch_utc() + 350. * 86400.)
                                ++score.late_valid;
                        }
                    } else {
                        ++score.stale_rejections;
                    }
                }
            }
            next_tick=5*(static_cast<int>((pass.peak_utc-day0)/5.)+1);
        }
        for (std::size_t h = 0; h < horizons.size(); ++h) {
            if (day + 1 == horizons[h]) snapshots[h] = running;
        }
    }
    return snapshots;
}

} // namespace

int main() try {
    const auto results = simulate();
    for (std::size_t h = 0; h < horizons.size(); ++h) {
        for (std::size_t i = 0; i < treatments.size(); ++i) {
            const auto& score = results[h][i];
            std::cout << horizons[h] << "d " << treatments[i].name << ": " << score.valid << "/"
                      << score.held_out << " post-catalog held-outs, " << score.misses
                      << " unavailable days, " << score.stale_rejections << " refused stale, "
                      << score.probes_sent << " gated probes (" << score.returns << " captured, "
                      << score.offline_probes << " offline, " << score.lost << " lost), " << score.late_valid << "/"
                      << score.late_held_out << " late-year valid, ";
            if (!treatments[i].beacon && !treatments[i].probes) {
                std::cout << score.within_packet_lifetime << " within packet reach, ";
                check(score.valid<=score.within_packet_lifetime,"Packet forecast outlived its evidence");
            }
            if (score.valid) std::cout << std::sqrt(score.squared_error_hz / score.valid) << " Hz RMS\n";
            else std::cout << "n/a RMS\n";
            check(score.probes_sent == score.returns + score.offline_probes + score.lost,
                  "Probe accounting lost an attempted transmission");
            check(score.held_out > 0, "No visible post-catalog held-out passes were evaluated");
            check(score.valid + score.stale_rejections == score.held_out,
                  "Held-out accounting lost a pass");
        }
    }
    check(results.back()[0].valid > 0,
          "Independent clock correction plus passive beacon observations never renewed a forecast");
    check(results.back()[0].late_held_out > 0,
          "The year-end held-out interval was not reached by the 365-day simulation");
    check(results.back()[0].late_valid > 0,
          "Independent clock correction plus passive beacon observation never maintained a late-year forecast");
    check(results.back()[1].probes_sent > 0,
          "A clock-controlled probe arm never reached a production-allowed probe slot");
    check(results.back()[6].returns && results.back()[6].offline_probes && results.back()[6].lost,
          "Packet-only probe arm did not exercise successful, offline and lost returns");
    const auto& combined=results.back()[7];
    const auto& packets=results.back()[8];
    // Leave headroom for updates to the seed elements. For passive packets
    // the relevant denominator excludes checks beyond the last possible renewal.
    check(combined.valid*10 >= combined.held_out*9 && combined.late_valid &&
          packets.within_packet_lifetime && packets.within_packet_lifetime<packets.held_out &&
          packets.valid*3 >= packets.within_packet_lifetime*2 && packets.late_valid,
          "Broadcast replay lost too many eligible forecasts");
    for (const auto* score : {&combined,&packets})
        check(score->squared_error_hz < score->valid*15.*15.,
              "Broadcast replay accepted excessive Doppler error");
    // Sparse probe RF is intentionally not required to beat the no-probe arm:
    // the deterministic capture model can leave only a few three-point returns.
    std::cout << "Synthetic horizons describe recurring observation plus expiry, not indefinite validity.\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "tunnel endurance failure: " << e.what() << '\n';
    return 1;
}
