#include "datapump/tunnel/mission.hpp"
#include "../satellite/packet_history.hpp"

#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/fitting.hpp"
#include "datapump/satellite/observed.hpp"
#include "datapump/satellite/observation_exchange.hpp"
#include "datapump/satellite/orbit_error.hpp"
#include "datapump/satellite/orbit_check.hpp"
#include "datapump/satellite/passive_references.hpp"
#include <future>
#include <deque>
#include <set>
#include "datapump/satellite/beacon_acquisition.hpp"
#include "datapump/satellite/downlink.hpp"
#include "datapump/satellite/storage.hpp"
#include "datapump/tunnel/symbols.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace datapump::tunnel {
using satellite::PacketHistory;
namespace {
constexpr double light_km_s = 299792.458;
constexpr std::array relay_catalog{
    Relay{"iss-vhf", "ISS ARISS 145.825", 25544, 145825000, 145825000, "ARISS", 1200,
          RelayFormat::ax25_afsk1200_fm, true, true,
          "Check current ARISS packet configuration; ISS also switches to voice, SSTV and other activities."},
    Relay{"iss-uhf", "ISS ARISS 437.825", 25544, 437825000, 437825000, "ARISS", 1200,
          RelayFormat::ax25_afsk1200_fm, true, true,
          "Alternative ARISS packet frequency; select only when the announced configuration uses 437.825 MHz."},
    Relay{"sonate-2", "SONATE-2 DP0SNX", 59112, 145825000, 145825000, "DP0SNX", 1200,
          RelayFormat::ax25_afsk1200_fm, true, true,
          "APRS digipeater activates only during operator-announced windows. Telemetry and CW are separate services."},
};

// A packet service inherits its spacecraft's trajectory, never another
// service's RF limits. Require a reviewed orbital regime for each relay.
struct PacketOrbit {
    int norad;
    double min_motion,max_motion,min_inclination,max_inclination,max_eccentricity;
    double max_bstar,max_half_ndot;
    bool positive_drag;

    bool covers(const satellite::GeneralPerturbations& gp) const {
        return gp.revs_per_day>=min_motion&&gp.revs_per_day<=max_motion&&
               gp.inclination_deg>=min_inclination&&gp.inclination_deg<=max_inclination&&
               gp.eccentricity<=max_eccentricity&&
               (!positive_drag||(gp.bstar>0.&&gp.half_ndot>0.))&&
               std::abs(gp.bstar)<=max_bstar&&std::abs(gp.half_ndot)<=max_half_ndot;
    }
};
constexpr std::array packet_orbits{
    PacketOrbit{25544,15.45,15.55,51.6,51.7,.001,.0012,.0007,false},
    PacketOrbit{59112,15.39,15.83,97.5,97.6,.002,.0012,.0015,true},
};
static_assert(std::ranges::all_of(relay_catalog,[](const Relay& r) {
    return std::ranges::find(packet_orbits,r.norad,&PacketOrbit::norad)!=packet_orbits.end();
}));

constexpr std::array targets{
    AcquisitionTarget{"iss-vhf", "ISS VHF packet carrier", 25544, 145825000, false,
                      "Regenerated FM center only. Shared VHF channel requires separation from SONATE-2."},
    AcquisitionTarget{"iss-uhf", "ISS UHF packet carrier", 25544, 437825000, false,
                      "Intermittent alternate ARISS carrier; verify the active service."},
    AcquisitionTarget{"iss-voice", "ISS FM repeater", 25544, 437800000, false,
                      "Supplementary receive-only FM center, independent of packet activation."},
    AcquisitionTarget{"iss-sstv", "ISS VHF voice / SSTV", 25544, 145800000, false,
                      "Intermittent receive-only FM center. No image or voice content is decoded."},
    AcquisitionTarget{"sonate-2", "SONATE-2 APRS carrier", 59112, 145825000, false,
                      "Intermittent packet service. Keep its RF intercept separate from CW."},
    AcquisitionTarget{"sonate-cw", "SONATE-2 CW beacon", 59112, 145840000, true,
                      "Sporadic CW beacon, not a continuously available reference; require measured Doppler motion and later passes."},
    AcquisitionTarget{"rs-44-cw", "RS-44 CW beacon", 44909, 435605000, true,
                      "Additional receive-only direct reference; not a Tunnel relay."},
    AcquisitionTarget{"ao-7-cw", "AO-7 CW beacon", 7530, 145977500, true,
                      "Conditional spacecraft service; not a Tunnel relay."},
    AcquisitionTarget{"fo-29-cw", "FO-29 CW beacon", 24278, 435795000, true,
                      "Conditional spacecraft service; not a Tunnel relay."},
};

bool valid_divider(unsigned divider) {
    return std::ranges::find(rate_dividers, divider) != rate_dividers.end();
}
void valid_site(Site s) {
    if (!std::isfinite(s.latitude_deg) || std::abs(s.latitude_deg) > 90 ||
        !std::isfinite(s.longitude_deg) || std::abs(s.longitude_deg) > 180 ||
        !std::isfinite(s.altitude_m) || s.altitude_m < -1000 || s.altitude_m > 100000)
        throw std::invalid_argument("Invalid Tunnel ground station");
}
void valid_utc(double utc) {
    if (!std::isfinite(utc) || utc < 0 || utc >= 253402300800.)
        throw std::invalid_argument("Invalid Tunnel observation time");
}
bool known(int norad) {
    return std::ranges::any_of(targets, [=](const auto& t) { return t.norad == norad; }) ||
           std::ranges::any_of(relay_catalog, [=](const auto& r) { return r.norad == norad; });
}
const AcquisitionTarget* target(std::string_view id) {
    const auto it = std::ranges::find(targets, id, &AcquisitionTarget::id);
    return it == targets.end() ? nullptr : &*it;
}
bool fm_reference(const AcquisitionTarget& t) {
    if (t.id == "iss-voice" || t.id == "iss-sstv") return true;
    const auto* r = relay(t.id);
    return r && r->format == RelayFormat::ax25_afsk1200_fm;
}
constexpr double stale_fm_reach = 4000.;
using satellite::catalog_span;
double survey_reach(const satellite::Orbit& orbit, Site site, double utc, double hz) {
    if (!orbit.published()) return 0.;
    const auto p=orbit.at(utc,site);
    if(!p)return stale_fm_reach;
    const double km=PredictionEnvelope::publication(orbit,utc-orbit.epoch_utc()).displacement_km();
    const double reach=satellite::spatial_rate_error_km_s(orbit,*p,{km,false,true})*hz/light_km_s;
    if(!std::isfinite(reach))return stale_fm_reach;
    // Keep at least one adjacent pair in the historical broad-acquisition
    // regime. A small radial error at the shoulder can grow rapidly.
    const auto minimum=std::abs(utc-orbit.epoch_utc())>=catalog_span(orbit)?900.:0.;
    return std::max(minimum,reach>700.?std::min(stale_fm_reach,reach):0.);
}
bool stale_fm(const AcquisitionTarget& t, const satellite::Orbit& orbit, Site site, double utc, bool corrected) {
    return fm_reference(t) && !corrected && survey_reach(orbit, site, utc, t.frequency_hz) > 0.;
}
bool direct_sample(const AcquisitionTarget& t, const Position& p, double rf, bool stale) {
    const double q = 1. - p.range_rate_km_s / light_km_s;
    if (!satellite::beacon_candidate(t.norad, t.frequency_hz, rf, q, false))
        return stale && std::abs(rf - t.frequency_hz*q) <= stale_fm_reach &&
            satellite::beacon_candidate(t.norad, t.frequency_hz, rf, q, true);
    // An FM digipeater regenerates its own RF carrier. Linear relay
    // passband tones can instead contain arbitrary ground station offsets.
    if (fm_reference(t)) return true;
    // A nearby relay return can carry arbitrary station modulation. It is
    // never a direct reference, even when it has apparent Doppler motion.
    for (const auto& mode : satellite::catalog())
        if (mode.norad == t.norad && !mode.receive_only() &&
            satellite::downlink_candidate(mode, rf, q, false)) return false;
    return true;
}

std::optional<std::pair<std::string, unsigned>> learning_key(std::string_view name) {
    if (!name.ends_with(".tunnelobs")) return {};
    name.remove_suffix(10);
    if ((name.size() != 16 && name.size() != 20) || name[4] != '-' || name[7] != '-' ||
        name[10] != '-' || name[13] != '_') return {};
    const auto number = [&](std::size_t offset, std::size_t count) -> int {
        int result = 0;
        for (const char c : name.substr(offset, count)) {
            if (c < '0' || c > '9') return -1;
            result = result * 10 + c - '0';
        }
        return result;
    };
    const auto y = number(0, 4), m = number(5, 2), d = number(8, 2), h = number(11, 2), minute = number(14, 2);
    if (y < 1970 || m < 1 || d < 1 || h < 0 || h > 23 || minute < 0 || minute > 59 ||
        !std::chrono::year_month_day{std::chrono::year{y}, std::chrono::month{unsigned(m)},
            std::chrono::day{unsigned(d)}}.ok()) return {};
    int suffix = 0;
    if (name.size() == 20) {
        if (name[16] != '-' || (suffix = number(17, 3)) < 0) return {};
    }
    return std::pair{std::string(name.substr(0, 16)), static_cast<unsigned>(suffix)};
}

}

std::span<const Relay> relays() { return relay_catalog; }
const Relay* relay(std::string_view id) {
    const auto it = std::ranges::find(relay_catalog, id, &Relay::id);
    return it == relay_catalog.end() ? nullptr : &*it;
}
std::string_view unavailable_reason(const Relay& r, unsigned divider) {
    if (!valid_divider(divider)) return "Choose a supported rate divider";
    if (r.format != RelayFormat::ax25_afsk1200_fm)
        return "Track only: 9600 GMSK / CCSDS Tunnel waveform is unsupported";
    if (r.symbol_rate_hz != native_baud)
        return "Unsupported native AFSK rate. The Tunnel uplink requires 1200 baud over FM.";
    if (divider != 1 && !r.rate_division_supported)
        return "This relay does not support divided payload symbols";
    return {};
}
bool available(const Relay& r, unsigned divider) { return unavailable_reason(r, divider).empty(); }
double effective_symbol_rate(const Relay& r, unsigned divider) {
    return available(r, divider) ? r.symbol_rate_hz / divider : 0.;
}
Tuning doppler_tuning(const Relay& r, double rate) {
    if (!std::isfinite(rate) || std::abs(rate) >= light_km_s ||
        !std::isfinite(r.uplink_hz) || !std::isfinite(r.downlink_hz) ||
        r.uplink_hz <= 0 || r.downlink_hz <= 0)
        throw std::invalid_argument("Invalid Tunnel Doppler input");
    const double ratio = 1. - rate / light_km_s;
    const double tx = r.uplink_hz / ratio, rx = r.downlink_hz * ratio;
    return {tx, rx, tx - r.uplink_hz, rx - r.downlink_hz};
}
std::span<const AcquisitionTarget> acquisition_targets() { return targets; }

struct Mission::Impl {
    struct Evidence {
        satellite::BeaconTrack track;
        satellite::Recovery recovery;
        // Accepted observations only, at most 96 per reference, separated by
        // at least four seconds. Their original UTC and absolute RF survive save.
        std::vector<std::pair<double, double>> samples;
        double last = -1;
        PacketHistory packets;
        Evidence(int norad, double frequency) : track(norad, frequency) {}
    };
    struct CachedPasses {
        double since, minimum, horizon;
        satellite::Adjustment adjustment;
        std::vector<Pass> passes;
        double verified;
    };
    Site site{};
    unsigned radius = 5;
    std::shared_ptr<satellite::ObservationExchange> exchange;
    satellite::ObservationExchange::Imports pending_imports;
    std::uint64_t receiver_tag = 0;
    std::map<int, Elements> elements = satellite::builtin_elements();
    std::map<int, satellite::Orbit> orbits;
    // Non-targets can veto a measurement without becoming Tunnel services.
    struct Rival {
        satellite::Orbit publication;
        std::optional<satellite::Adjustment> phase;
        std::optional<satellite::ObservedOrbit> hint;
    };
    std::map<int, Rival> rivals;
    std::map<std::string, Evidence, std::less<>> evidence;
    std::map<int, satellite::Adjustment> corrections;
    std::map<int, satellite::Adjustment> imported;
    satellite::PredictionWatcher watcher;
    satellite::Predictions baseline;
    std::set<int> manual;
    // The seed, temporary curvature and last mixed-pass attempt are
    // acquisition state. None can establish TX eligibility.
    std::map<int, satellite::ObservedOrbit> seeds;
    struct Curve { satellite::fitting::ReceiveCurve fit; double hz; };
    std::map<int, Curve> curves;
    std::map<int, double> mixed_attempt;
    struct ClockGap {
        decltype(evidence) history;
        decltype(mixed_attempt) attempts;
        std::set<int> dirty;
    };
    std::optional<ClockGap> clock_gap;
    std::set<int> phase_pending;
    std::map<int, double> rejected_phase;
    std::filesystem::path disk_directory;
    std::map<int, satellite::ObservedOrbit> observed;
    std::map<int, satellite::OrbitCheck> checks;
    std::map<int, double> rejected, shared_rejections;
    double retirement(int id) const {
        const auto at=[id](const auto& records) {
            const auto it=records.find(id);
            return it==records.end()?0.:it->second;
        };
        return std::max(at(rejected),at(shared_rejections));
    }
    bool contradicted(int id,double utc) const {
        const auto last=retirement(id);
        return last>0. && orbits.contains(id) && last>=orbits.at(id).epoch_utc() &&
            satellite::observed_seed_current(id,last,utc);
    }
    std::set<int> unpublished, withdrawals;
    satellite::ObservedStore store;
    struct Result {
        int id;
        std::uint64_t generation;
        double utc, hz;
        bool primary;
        std::optional<satellite::Adjustment> phase;
        std::optional<satellite::fitting::InitialOrbit> model;
        std::optional<satellite::fitting::ReceiveCurve> curve;
    };
    std::map<int, std::uint64_t> generation;
    std::future<Result> job;
    bool changed = false;
    // The horizon overview and the operating mask are requested together.
    // Keep the two bounded entries under the same model invalidation key.
    mutable std::map<int, std::array<std::optional<CachedPasses>,2>> forecasts;
    std::vector<std::string> warnings;
    std::set<int> dirty_samples;

    satellite::Predictions context() const {
        satellite::Predictions data;
        data.site = site;
        data.radius_miles = radius;
        data.receiver_tag = receiver_tag;
        data.elements = elements;
        return data;
    }
    const satellite::ObservedOrbit* active(int id, double utc) const {
        const auto it = observed.find(id);
        return it != observed.end() && satellite::observed_usable(id, it->second, utc)
            ? &it->second : nullptr;
    }
    const satellite::ObservedOrbit* prior(int id, double utc) const {
        auto it = seeds.find(id);
        return it != seeds.end() && satellite::observed_seed_current(id, it->second.verified, utc)
            ? &it->second : nullptr;
    }
    const Curve* temporary(int id, double utc) const {
        auto it = curves.find(id);
        return it != curves.end() && utc >= it->second.fit.verified && utc < it->second.fit.expires
            ? &it->second : nullptr;
    }
    const satellite::Orbit* pointing_hint(int id, double utc) const {
        const auto* curve = temporary(id, utc);
        const auto* seed = prior(id, utc);
        const auto* hint = curve ? &curve->fit.orbit : seed ? &seed->orbit : nullptr;
        if (!hint) return nullptr;
        const auto pos = hint->at(utc, site);
        if (!pos) return nullptr;
        if (pos->elevation_deg < 5.) {
            const auto nominal = orbits.at(id).at(utc, site);
            if (nominal && nominal->elevation_deg >= 0. &&
                nominal->elevation_deg > pos->elevation_deg) return nullptr;
        }
        return hint;
    }
    void publish(int id) {
        const auto& fit = observed.at(id);
        if (exchange) exchange->publish(context(), id, fit);
        seeds.insert_or_assign(id, fit);
        curves.erase(id);
        unpublished.insert(id);
        invalidate(id);
    }
    void invalidate(int id) {
        clock_gap.reset();
        ++generation[id];
        forecasts.erase(id);
        checks.erase(id);
        changed = true;
    }
    void retire_shared_phases(const satellite::Predictions& scope) {
        if (!exchange) return;
        std::erase_if(corrections, [&](const auto& row) {
            const auto& [id, local] = row;
            if (!exchange->phase_superseded(scope, id, local)) return false;
            phase_pending.erase(id);
            invalidate(id);
            return true;
        });
    }
    void apply(Result r) {
        if (r.generation != generation[r.id]) return;
        if (r.model && r.utc > retirement(r.id)) {
            observed.insert_or_assign(r.id, satellite::ObservedOrbit{
                r.model->orbit, r.utc, r.hz, r.model->bias_hz[0],
                r.model->tested_span_seconds, r.model->rms_hz});
            publish(r.id);
        } else if (r.curve && !active(r.id, r.utc) && r.utc > retirement(r.id)) {
            curves.insert_or_assign(r.id, Curve{*r.curve, r.hz});
            changed = true;
        }
        if (r.primary && !r.model) {
            if (r.phase) {
                if (exchange) {
                    const auto scope = context();
                    exchange->publish_phase(scope, r.id, *r.phase);
                    if (exchange->phase_superseded(scope, r.id, *r.phase)) return;
                }
                corrections.insert_or_assign(r.id, *r.phase);
                phase_pending.insert(r.id);
            } else {
                for (auto* source : {&corrections, &imported}) {
                    const auto it = source->find(r.id);
                    if (it == source->end() || !it->second.current(r.utc)) continue;
                    const double checked = it->second.reference_utc;
                    if (exchange) exchange->reject_phase(context(), r.id, checked);
                    rejected_phase[r.id] = std::max(rejected_phase[r.id], checked);
                    source->erase(it);
                    phase_pending.insert(r.id);
                }
            }
            forecasts.erase(r.id);
            changed = true;
        }
    }
    Impl() {
        for (const auto& [id, e] : elements) if (known(id)) orbits.emplace(id, satellite::Orbit(e));
        for (const auto& t : targets) {
            const int id = satellite::competing_reference(t.norad, t.frequency_hz);
            if (id && !known(id) && elements.contains(id))
                rivals.emplace(id, Rival{satellite::Orbit(elements.at(id)), {}, {}});
        }
    }
    void clear_learning() {
        for (const auto& [id, orbit] : orbits) invalidate(id);
        observed.clear();
        for (auto& [id, rival] : rivals) { rival.phase.reset(); rival.hint.reset(); }
        seeds.clear();curves.clear();mixed_attempt.clear();phase_pending.clear();rejected_phase.clear();
        imported.clear();
        unpublished.clear();
        rejected.clear();
        shared_rejections.clear();
        withdrawals.clear();
        evidence.clear();
        corrections.clear();
        forecasts.clear();
        dirty_samples.clear();
    }
    void clear_learning(int id) {
        for (auto it = evidence.begin(); it != evidence.end();) {
            const auto* t = target(it->first);
            if (t && t->norad == id) it = evidence.erase(it); else ++it;
        }
        invalidate(id);
        observed.erase(id);
        seeds.erase(id);curves.erase(id);mixed_attempt.erase(id);phase_pending.erase(id);rejected_phase.erase(id);
        imported.erase(id);
        corrections.erase(id);
        rejected.erase(id);
        shared_rejections.erase(id);
        unpublished.erase(id);
        withdrawals.erase(id);
        dirty_samples.erase(id);
    }
    int merge(const std::map<int, Elements>& incoming) {
        // Parsing constructs and validates all candidates before publication.
        std::map<int, satellite::Orbit> parsed;
        for (const auto& [id, e] : incoming) {
            const satellite::Orbit candidate(e);
            if (candidate.norad() != id) throw std::invalid_argument("Tunnel element identity mismatch");
            if (known(id)) parsed.emplace(id, candidate);
        }
        int count = 0;
        for (auto& [id, candidate] : parsed) {
            const auto previous = orbits.find(id);
            const auto& e = incoming.at(id);
            if (previous != orbits.end()) {
                const auto& old = elements.at(id);
                const bool precision_upgrade = !old.precise && e.precise &&
                    satellite::Orbit(old.line1, old.line2).gp() == satellite::Orbit(e.line1, e.line2).gp();
                // An equal-epoch conflicting publication is not newer. Only
                // a matching rounded companion may add full GP precision.
                if (!precision_upgrade && candidate.epoch_utc() <= previous->second.epoch_utc()) continue;
                if (elements.at(id) == e) continue;
            }
            clear_learning(id);
            manual.insert(id);
            elements.insert_or_assign(id, e);
            orbits.insert_or_assign(id, candidate);
            ++count;
        }
        return count;
    }
};

Mission::Mission() : impl_(std::make_unique<Impl>()) {}
Mission::~Mission() = default;
Mission::Mission(Mission&&) noexcept = default;
Mission& Mission::operator=(Mission&&) noexcept = default;
void Mission::station(Site site) {
    valid_site(site);
    if (site != impl_->site) { impl_->site = site; impl_->clear_learning(); }
}
Site Mission::station() const { return impl_->site; }
void Mission::radius_miles(unsigned radius) {
    if (radius && std::ranges::find(satellite::region_miles, radius)==satellite::region_miles.end())
        throw std::invalid_argument("Unsupported Tunnel station radius");
    if (radius != impl_->radius) { impl_->radius = radius; impl_->clear_learning(); }
}
unsigned Mission::radius_miles() const { return impl_->radius; }
void Mission::exchange(std::shared_ptr<satellite::ObservationExchange> exchange) {
    impl_->exchange = std::move(exchange);
}
void Mission::receiver(std::uint64_t tag) {
    if (tag != impl_->receiver_tag) { impl_->receiver_tag = tag; impl_->clear_learning(); }
}
std::uint64_t Mission::receiver() const { return impl_->receiver_tag; }
const std::map<int, Elements>& Mission::elements() const { return impl_->elements; }
std::optional<satellite::Orbit> Mission::orbit(int norad) const {
    const auto it = impl_->orbits.find(norad);
    return it == impl_->orbits.end() ? std::nullopt : std::optional{it->second};
}
int Mission::import_elements(std::string_view text) {
    const auto incoming = satellite::is_gp_kvn(text) ? satellite::parse_gp_kvn(text) : satellite::parse_tle_file(text);
    if (std::ranges::none_of(incoming, [](const auto& e) { return known(e.first); }))
        throw std::invalid_argument("No elements for a Tunnel or maintenance target");
    return impl_->merge(incoming);
}
int Mission::reload(const std::filesystem::path& directory, double utc, bool force) {
    if (std::isnan(utc)) utc = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    valid_utc(utc);
    auto& d = *impl_;
    const bool new_root = d.disk_directory != directory;
    const auto pending = d.exchange ? d.exchange->pending_imports() : nullptr;
    // Import, discard and save must be visible even inside the normal
    // directory polling interval. Keep the real disk baseline for writers.
    if (auto loaded = d.watcher.read_if_changed(directory, force || new_root ||
                                               d.baseline.elements.empty() || pending != d.pending_imports)) {
        if (new_root && !d.disk_directory.empty() && !std::filesystem::exists(directory)) return 0;
        d.disk_directory = directory;
        d.baseline = std::move(*loaded);
        for (auto& [id, rival] : d.rivals) {
            const bool staged = pending && pending->contains(id);
            d.elements.at(id) = staged ? pending->at(id) : d.baseline.elements.at(id);
            rival.publication = staged ? satellite::Orbit(pending->at(id)) : d.baseline.tracking_orbit(id);
        }
    }
    d.pending_imports = pending;
    const auto& data = d.baseline;
    if (d.warnings != data.warnings) d.changed = true;
    d.warnings = data.warnings;
    int count = 0;
    for (const auto& [id, published] : data.elements) {
        if (!known(id)) continue;
        const bool staged = pending && pending->contains(id);
        const auto& element = staged ? pending->at(id) : published;
        auto& orbit = d.orbits.at(id);
        const auto& old = d.elements.at(id);
        if (old != element) {
            auto candidate = staged ? satellite::Orbit(element) : data.tracking_orbit(id);
            // The shared event timestamp is authoritative, even for an
            // intentional rollback. Protect an unsaved direct import.
            if (!staged && d.manual.contains(id) && candidate.epoch_utc() <= orbit.epoch_utc() &&
                !(element.precise && !old.precise &&
                  satellite::Orbit(element.line1,element.line2).gp()==orbit.gp())) continue;
            d.clear_learning(id);
            d.elements.at(id) = element;
            orbit = std::move(candidate);
            ++count;
        }
        d.manual.erase(id);
        const auto guard = data.historical_disagreement.find(id);
        const double disagreement = guard != data.historical_disagreement.end() &&
            guard->second.elements == element ? guard->second.km_per_day : 0.;
        if (disagreement != orbit.disagreement_km_day()) {
            orbit = orbit.with_disagreement(disagreement);
            d.forecasts.erase(id);
            d.changed = true;
        }
    }
    auto previous = std::move(d.imported);
    d.imported.clear();
    if (d.receiver_tag && data.receiver_tag == d.receiver_tag && data.site == d.site &&
        data.radius_miles == d.radius) {
        for (const auto& [id, a] : data.adjustments)
            if ((known(id) || d.rivals.contains(id)) && data.elements.contains(id) && d.elements.at(id) == data.elements.at(id))
                d.imported.emplace(id, a);
    }
    const auto scope = d.context();
    if (d.exchange) {
        for (const auto& [id, a] : d.imported)
            d.exchange->persisted_phase(scope, id, a.reference_utc);
        d.retire_shared_phases(scope);
        d.exchange->overlay_phases(scope, utc, d.imported);
    }
    for (auto& [id, rival] : d.rivals) {
        rival.phase.reset();
        if (d.imported.contains(id)) rival.phase = d.imported.at(id);
    }
    std::erase_if(d.imported, [&](const auto& entry) {
        const auto [id, a] = entry;
        return !known(id) || (d.rejected_phase.contains(id) && a.reference_utc <= d.rejected_phase.at(id));
    });
    if (previous != d.imported) {
        for (const auto& [id, orbit] : d.orbits) {
            const auto was = previous.find(id), now = d.imported.find(id);
            if (was == previous.end() && now == d.imported.end()) continue;
            if (was != previous.end() && now != d.imported.end() && was->second == now->second) continue;
            // A shared validation must supersede jobs using the old incumbent.
            if (now == d.imported.end() || !d.corrections.contains(id) ||
                d.corrections.at(id) != now->second) d.invalidate(id);
            else d.changed = true;
        }
    }
    auto next = d.store.read(directory, scope, utc, force);
    auto hints = d.store.seeds();
    auto retirements = d.store.rejected();
    if (d.exchange) d.exchange->superseded(scope, hints);
    // Only locally produced, unpublished fits survive withdrawal of a
    // disk file. Never promote an expired seed back to operational state.
    for (const int id : d.unpublished) {
        const auto it = d.seeds.find(id);
        if (it == d.seeds.end()) continue;
        const auto& fit = it->second;
        if (d.exchange && !d.exchange->owns(scope, id, fit.verified)) continue;
        if (satellite::observed_seed_current(id, fit.verified, utc) &&
            (!hints.contains(id) || hints.at(id).verified < fit.verified)) hints.insert_or_assign(id, fit);
        if (satellite::observed_usable(id, fit, utc) &&
            (!next.contains(id) || next.at(id).verified < fit.verified)) next.insert_or_assign(id, fit);
    }
    if (d.exchange) {
        for (const auto& [id, verified] : d.store.rejected()) d.exchange->reject(scope, id, verified, false);
        d.exchange->overlay(scope, utc, next, hints, &retirements);
    }
    if (retirements != d.shared_rejections) {
        for (const auto& [id, verified] : retirements)
            if (known(id) && verified > d.retirement(id)) d.invalidate(id);
        d.shared_rejections = std::move(retirements);
        d.changed = true;
    }
    // Take only scoped, unretired hints after disk and session reconciliation.
    for (auto& [id, rival] : d.rivals) {
        rival.hint.reset();
        if (hints.contains(id) && hints.at(id).verified > d.retirement(id)) rival.hint = hints.at(id);
    }
    const auto ineligible = [&](const auto& item) {
        const auto& [id, fit] = item;
        return !known(id) || fit.verified <= d.retirement(id);
    };
    std::erase_if(next, ineligible);
    std::erase_if(hints, ineligible);
    std::erase_if(d.unpublished, [&](int id) {
        return !hints.contains(id) || !d.seeds.contains(id) ||
               hints.at(id).verified != d.seeds.at(id).verified ||
               (d.exchange && !d.exchange->owns(scope, id, hints.at(id).verified));
    });
    // Withdrawing a seed or exposing an older one must also discard
    // its in-flight numerical work and any partial renewal credit.
    const auto differs = [](int id, const auto& before, const auto& after) {
        const auto a = before.find(id), b = after.find(id);
        if (a == before.end() || b == after.end())
            return (a == before.end()) != (b == after.end());
        return a->second.verified != b->second.verified || a->second.orbit.gp() != b->second.orbit.gp() ||
               a->second.tested_span_seconds != b->second.tested_span_seconds ||
               a->second.tested_error_hz != b->second.tested_error_hz ||
               a->second.bias_hz != b->second.bias_hz || a->second.reference_hz != b->second.reference_hz;
    };
    for (const auto& [id, orbit] : d.orbits) {
        if (differs(id, d.seeds, hints) || differs(id, d.observed, next)) {
            d.invalidate(id);
            d.curves.erase(id);
        }
    }
    d.seeds = std::move(hints);
    d.observed = std::move(next);
    return count;
}
Mission Mission::snapshot() const {
    Mission view;
    auto& v = *view.impl_;
    v.site = impl_->site;
    v.radius = impl_->radius;
    v.exchange = impl_->exchange;
    v.pending_imports = impl_->pending_imports;
    v.manual = impl_->manual;
    v.seeds = impl_->seeds;
    v.curves = impl_->curves;
    v.receiver_tag = impl_->receiver_tag;
    v.elements = impl_->elements;
    v.orbits = impl_->orbits;
    v.rivals = impl_->rivals;
    v.observed = impl_->observed;
    v.imported = impl_->imported;
    v.unpublished = impl_->unpublished;
    v.rejected = impl_->rejected;
    v.shared_rejections = impl_->shared_rejections;
    v.rejected_phase = impl_->rejected_phase;
    v.baseline = impl_->baseline;
    v.disk_directory = impl_->disk_directory;
    v.corrections = impl_->corrections;
    v.warnings = impl_->warnings;
    return view;
}
bool Mission::poll_learning() {
    if (impl_->job.valid() && impl_->job.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        impl_->apply(impl_->job.get());
    return std::exchange(impl_->changed, false);
}
void Mission::finish_learning() {
    if (impl_->job.valid()) impl_->apply(impl_->job.get());
}
std::optional<satellite::Orbit> Mission::tracking_orbit(int id, double utc) const {
    if (const auto* active = impl_->active(id, utc)) return active->orbit;
    return orbit(id);
}
std::optional<satellite::Orbit> Mission::search_orbit(int id, double utc) const {
    if (const auto* fit = impl_->active(id, utc)) return fit->orbit;
    if (!correction(id, utc))
        if (const auto* hint = impl_->pointing_hint(id,utc)) return *hint;
    return orbit(id);
}
double Mission::search_bias(std::string_view id, double utc) const {
    const auto* t = target(id);
    if (!t) return 0.;
    if (impl_->active(t->norad, utc) || correction(t->norad, utc)) return receive_bias(id, utc);
    if (!impl_->pointing_hint(t->norad,utc)) return 0.;
    if (const auto* curve = impl_->temporary(t->norad, utc))
        return curve->hz == t->frequency_hz ? curve->fit.bias_hz : 0.;
    const auto* seed = impl_->prior(t->norad, utc);
    return seed && seed->reference_hz == t->frequency_hz ? seed->bias_hz : 0.;
}
double Mission::receive_bias(std::string_view id, double utc) const {
    const auto* t = target(id);
    if (!t) return 0;
    const auto* fit = impl_->active(t->norad, utc);
    return fit && fit->reference_hz == t->frequency_hz ? fit->bias_hz : 0.;
}
bool Mission::reference_current(int id, double from, double through) const {
    if (!(from >= 0 && through >= from && through < 253402300800.)) return false;
    if (const auto* active = impl_->active(id, from))
        return satellite::observed_usable(id, *active, through);
    if (const auto phase = correction(id, from)) return phase->current(through);
    const auto parent = orbit(id);
    return parent && !impl_->contradicted(id,from) && from >= parent->epoch_utc() - catalog_span(*parent) &&
        through < parent->epoch_utc() + catalog_span(*parent);
}
std::optional<PredictionEnvelope> Mission::prediction_envelope(int id,double from,double through) const {
    if(!(from>=0&&through>=from&&through<253402300800.))return {};
    const auto parent=impl_->orbits.find(id);
    if(parent==impl_->orbits.end())return {};
    const auto* checked=impl_->active(id,from);
    const auto phase=correction(id,from);
    if(checked!=impl_->active(id,through)||phase!=correction(id,through)||
       (!checked&&!phase&&(impl_->contradicted(id,from)||impl_->contradicted(id,through))))return {};
    const auto& orbit=parent->second;
    const auto reference=checked?checked->verified:phase?phase->reference_utc:orbit.epoch_utc();
    const double age=std::max(std::abs(from-reference),std::abs(through-reference));
    if(!checked&&!phase)return PredictionEnvelope::publication(orbit,from<reference?-age:age);
    const double days=age/86400.;
    const double curve=checked?satellite::checked_curvature(id,*checked):satellite::drift_curvature(id);
    return PredictionEnvelope{1.+curve*days*days};
}

PredictionEnvelope PredictionEnvelope::publication(const satellite::Orbit& orbit,double age_seconds) {
    const double days=std::abs(age_seconds)/86400.;
    const double drift=1.+satellite::drift_curvature(orbit.norad())*days*days;
    const double history=1.+orbit.disagreement_km_day()*days;
    const PredictionEnvelope sphere{std::max(drift,history)};
    if(!orbit.published()||age_seconds<0.||drift<=100.)return sphere;
    const auto profile=std::ranges::find(packet_orbits,orbit.norad(),&PacketOrbit::norad);
    if(profile==packet_orbits.end()||!profile->covers(orbit.gp()))return sphere;
    // Keep the first 100 km and all independent disagreement in 3-D.
    // Both replays show much smaller residuals after phase alignment.
    // Do not scale the timing stress down with the ISS maintenance
    // curvature. Reboosts can exceed even the entire phase search.
    // See _ref/satellite/Astra-6.3/{iss,sonate}-aging.md.
    const double along=1.+2.5*days*days;
    // The receiver only tests phase within this local search. Beyond
    // it, use the whole growing distance rather than clipping the arc.
    if(along/7.5>packet_phase_limit_s)return PredictionEnvelope{std::max(along,history)};
    return PredictionEnvelope{std::max(history,100.),along/7.5,1.+.5*days,.002+.0005*days};
}
std::optional<double> Mission::displacement_km(int id,double from,double through) const {
    const auto bounds=prediction_envelope(id,from,through);
    if(!bounds)return {};
    return bounds->displacement_km();
}
double Mission::page_guard_seconds(int id,double through) const {
    // Residual clock skew plus a separate along-track timing allowance.
    const auto km=displacement_km(id,through,through);
    return km?1.+(*km+impl_->radius*1.609344)/7.5:std::numeric_limits<double>::infinity();
}
bool Mission::probe_prediction_valid(int id,double from,double through) const {
    if(!(from>=0. && through>=from && through<253402300800.))return false;
    if(impl_->active(id,from)||correction(id,from))return reference_current(id,from,through);
    // No extra permission from an expired seed, a receive-only hint or a
    // contradictory pass. Only an independent publication can qualify.
    const auto parent=orbit(id);
    if(!parent || impl_->pointing_hint(id,from) || impl_->contradicted(id,from))return false;
    return from>=parent->epoch_utc()-catalog_span(*parent) &&
           through<parent->epoch_utc()+catalog_span(*parent,true);
}
const std::vector<std::string>& Mission::warnings() const { return impl_->warnings; }
satellite::OrbitalFiles Mission::export_elements() const {
    std::map<int, Elements> selected;
    for (const auto& r : relay_catalog) selected.insert_or_assign(r.norad, impl_->elements.at(r.norad));
    return satellite::orbital_files(selected, false);
}
std::optional<satellite::Adjustment> Mission::correction(int norad, double utc) const {
    if (impl_->active(norad, utc)) return {};
    std::optional<satellite::Adjustment> best;
    for (const auto* source : {&impl_->corrections, &impl_->imported}) {
        const auto it = source->find(norad);
        if (it != source->end() && it->second.current(utc) &&
            it->second.reference_utc > impl_->retirement(norad) &&
            (!best || it->second.reference_utc > best->reference_utc)) best = it->second;
    }
    return best;
}
Forecast Mission::forecast(std::string_view id, double utc, double minimum, double horizon) const {
    valid_utc(utc);
    if (!std::isfinite(minimum) || minimum < 0 || minimum > 90 ||
        !std::isfinite(horizon) || horizon <= 0)
        throw std::invalid_argument("Invalid Tunnel pass interval");
    const auto* r = relay(id);
    if (!r) throw std::invalid_argument("Unknown Tunnel relay");
    Forecast result;
    const auto found = impl_->orbits.find(r->norad);
    if (found == impl_->orbits.end()) return result;
    const auto* model = impl_->active(r->norad, utc);
    const auto& orbit = model ? model->orbit : found->second;
    result.element_age_days = (utc - found->second.epoch_utc()) / 86400.;
    const auto adjustment = correction(r->norad, utc);
    result.observed = model != nullptr;
    if (model && model->reference_hz==r->downlink_hz)
        if (const auto check=impl_->checks.find(r->norad);check!=impl_->checks.end())
            result.renewal_credit=check->second.credit(model->verified);
    if (const auto it=impl_->evidence.find(id);it!=impl_->evidence.end()) {
        const auto& e=it->second;
        result.training_passes=e.recovery.ready_passes();
        // Six well-spaced measurements on this pass are enough to give
        // the fitter a dense arc. This is an inhibit only, never a renewal.
        const auto& samples=e.samples;
        if (samples.size()>=6) {
            const auto& [last,hz]=samples.back();
            const auto& first=samples[samples.size()-6];
            result.packet_arc_ready=utc>=last&&utc-last<1200.&&last-first.first>=40.&&
                last-first.first<1200.&&first.second-hz>80.;
        }
    }
    result.corrected = result.observed || adjustment.has_value();
    if (!result.corrected) {
        result.receive_hint = impl_->pointing_hint(r->norad,utc) != nullptr;
        result.receive_search_hz = result.receive_hint||impl_->contradicted(r->norad,utc) ? stale_fm_reach :
            survey_reach(orbit, impl_->site, utc, r->downlink_hz);
        result.historical_guard = result.receive_search_hz > 0 && orbit.disagreement_km_day() > 0.;
    }
    result.valid_until_utc = model ? satellite::observed_expiry(r->norad,*model)
        : adjustment ? adjustment->reference_utc + satellite::Adjustment::lifetime
                     : orbit.epoch_utc() + catalog_span(orbit);
    result.probe_until_utc = result.corrected ? result.valid_until_utc :
        orbit.epoch_utc() + catalog_span(orbit,true);
    if (!result.corrected && impl_->contradicted(r->norad,utc))
        result.probe_until_utc = result.valid_until_utc = impl_->retirement(r->norad);
    result.look = satellite::adjusted_position(orbit, utc, impl_->site, adjustment.value_or(satellite::Adjustment{}));
    if (result.look) {
        result.tuning = doppler_tuning(*r, result.look->range_rate_km_s);
        const auto bias = receive_bias(id, utc);
        result.tuning->downlink_hz += bias;
        result.tuning->downlink_offset_hz += bias;
    }
    horizon = std::min(horizon, satellite::pass_forecast_seconds);
    auto& cached = impl_->forecasts[r->norad][minimum==0 ? 1 : 0];
    const auto a = adjustment.value_or(satellite::Adjustment{});
    if (!cached || utc < cached->since || utc - cached->since >= 30 ||
        minimum != cached->minimum || horizon != cached->horizon || a != cached->adjustment ||
        cached->verified != (model ? model->verified : 0.)) {
        const auto span = result.corrected ? std::min(horizon, result.valid_until_utc - utc) : horizon;
        auto passes = satellite::predict_passes(orbit, impl_->site, utc, span, a, minimum);
        if (result.corrected && span < horizon) {
            for (auto& pass : passes) pass.end_utc = std::min(pass.end_utc, result.valid_until_utc);
            auto future = satellite::predict_passes(found->second, impl_->site, result.valid_until_utc,
                horizon - span, correction(r->norad, result.valid_until_utc).value_or(satellite::Adjustment{}), minimum);
            for (auto pass : future) {
                pass.start_utc = std::max(pass.start_utc, result.valid_until_utc);
                passes.push_back(pass);
            }
        }
        cached = Impl::CachedPasses{utc, minimum, horizon, a, std::move(passes), model ? model->verified : 0.};
    }
    result.passes = cached->passes;
    for (const auto& pass : result.passes) {
        if (pass.start_utc <= utc && utc < pass.end_utc) result.current = pass;
        else if (pass.start_utc > utc && !result.next) result.next = pass;
    }
    return result;
}
std::vector<MapPosition> Mission::map_positions(double utc) const {
    valid_utc(utc);
    std::vector<MapPosition> result;
    for (const auto& r : relay_catalog) {
        // ISS's frequency alternatives are one physical map object.
        if (std::ranges::any_of(result, [&](const auto& p) { return p.norad == r.norad; })) continue;
        const auto o = tracking_orbit(r.norad, utc);
        if (o) if (auto p = satellite::adjusted_position(*o, utc, impl_->site,
                correction(r.norad, utc).value_or(satellite::Adjustment{})))
            result.push_back({r.id, r.norad, *p});
    }
    return result;
}
std::vector<Acquisition> Mission::acquisition(double utc, double minimum, double center) const {
    valid_utc(utc);
    if (!std::isfinite(minimum) || !std::isfinite(center) || minimum < 0 || center > 90 || center < minimum)
        throw std::invalid_argument("Invalid Tunnel acquisition elevations");
    std::vector<Acquisition> result;
    for (const auto& t : targets) {
        const auto o = search_orbit(t.norad, utc);
        if (!o) continue;
        const auto p = satellite::adjusted_position(*o, utc, impl_->site,
            correction(t.norad, utc).value_or(satellite::Adjustment{}));
        if (!p || p->elevation_deg < minimum) continue;
        result.push_back({t, *p, t.frequency_hz * (1. - p->range_rate_km_s / light_km_s), p->elevation_deg < center});
    }
    return result;
}
bool Mission::ambiguous(const AcquisitionTarget& t, double time, double rf) const {
    const int id = satellite::competing_reference(t.norad, t.frequency_hz);
    if (!id) return false;
    const bool packet = satellite::sonate_packet(t.norad, t.frequency_hz);
    const auto matches = [&](const satellite::Orbit& other, satellite::Adjustment phase = {}) {
        if (packet) {
            const auto own = search_orbit(t.norad, time);
            return !own || satellite::packet_overlap(*own,
                correction(t.norad, time).value_or(satellite::Adjustment{}), other, phase, impl_->site, time, rf);
        }
        return satellite::reference_overlap(other, impl_->site, time, t.frequency_hz, rf, phase,
            !impl_->active(id, time) && !correction(id, time) && impl_->contradicted(id, time));
    };
    if (const auto it = impl_->rivals.find(id); it != impl_->rivals.end()) {
        const auto& r = it->second;
        return matches(r.publication) ||
            (r.phase && r.phase->current(time) && r.phase->reference_utc > impl_->retirement(id) &&
             matches(r.publication, *r.phase)) ||
            (r.hint && satellite::observed_seed_current(id, r.hint->verified, time) && matches(r.hint->orbit));
    }
    const auto publication = orbit(id);
    if (!publication) return !packet;
    if (matches(*publication)) return true;
    if (const auto phase = correction(id, time)) return matches(*publication, *phase);
    const auto hint = search_orbit(id, time);
    return hint && !hint->same_propagator(*publication) && matches(*hint);
}
MaintenanceResult Mission::observe(const Observation& observation) {
    MaintenanceResult result;
    valid_utc(observation.utc);
    const auto* t = target(observation.target_id);
    if (!t || !std::isfinite(observation.received_rf_hz) || observation.received_rf_hz < 1.e6 ||
        observation.received_rf_hz > 1.e11 ||
        std::abs(observation.received_rf_hz - t->frequency_hz) > t->frequency_hz * 100.e-6 + 5000.)
        return result;
    const double time = observation.utc, rf = observation.received_rf_hz;
    const auto o = search_orbit(t->norad, time);
    if (!o || (!t->direct_reference && !fm_reference(*t))) return result;
    if (fm_reference(*t) && !observation.physical_audio_hz) return result;
    if ((observation.physical_audio_hz && !std::isfinite(*observation.physical_audio_hz)) ||
        (observation.peak_db && !std::isfinite(*observation.peak_db))) return result;
    const auto phase = correction(t->norad, time);
    const auto p = satellite::adjusted_position(*o, time, impl_->site,
        phase.value_or(satellite::Adjustment{}));
    // A search hint may itself have drifted. Keep the publication's
    // widened search and require the same independent motion checks.
    const bool stale = !impl_->active(t->norad,time) && !phase && fm_reference(*t) &&
        (impl_->contradicted(t->norad,time) ||
         stale_fm(*t, impl_->orbits.at(t->norad), impl_->site, time, false));
    const bool sonate = satellite::sonate_packet(t->norad, t->frequency_hz);
    const auto* active = impl_->active(t->norad, time);
    if (!p || (!sonate && (p->elevation_deg < 0 || !direct_sample(*t, *p, rf, stale)))) return result;
    const auto adjustment = phase.value_or(satellite::Adjustment{});
    const auto match = sonate ? satellite::sonate_match(*o, *p, time, rf, impl_->radius, active, adjustment)
                              : satellite::PacketMatch::compatible;
    if (match == satellite::PacketMatch::reject) return result;
    if (ambiguous(*t, time, rf)) return result;
    auto& d = *impl_;
    d.clock_gap.reset();
    auto& e = d.evidence.try_emplace(std::string(t->id), t->norad, t->frequency_hz).first->second;
    if (time <= e.last) return result;
    const double predicted = t->frequency_hz * (1. - p->range_rate_km_s / light_km_s);
    if (sonate) e.packets.use_reference(e.track, *o, adjustment);
    const bool packet = fm_reference(*t) && relay(t->id);
    const bool search = match == satellite::PacketMatch::acquisition;
    double expected = predicted;
    if (!search) {
        const auto trial = e.packets.arc.predict(*o, d.site, time, t->frequency_hz, rf, predicted,
                                                  sonate ? !active : stale, match);
        if (!trial) return result;
        if (trial->restart) {
            e.track.reset();
            e.packets.pending.clear();
        }
        expected = trial->hz;
        result.motion = e.track.observe(time, rf, expected, false, observation.physical_audio_hz,
                                        observation.peak_db, packet);
        if (!e.packets.arc.shift) result.receive_bias_hz = e.track.bias(time);
    }
    e.last = time;
    const auto& parent = d.orbits.at(t->norad);
    const double gap = std::max(1800., .4 * parent.period_seconds());
    const bool eligible = d.receiver_tag && d.radius <= 5;
    const bool curve = !phase && o->published() &&
        !satellite::observed_seed_current(t->norad, d.retirement(t->norad), time);
    const auto early = e.packets.contributors(e.track, result.motion,
        {time, rf, rf - expected, observation.physical_audio_hz}, *o, d.site,
        t->frequency_hz, packet, eligible, curve, match, active);
    if (!eligible || e.track.disputed(time) || result.motion != satellite::BeaconTrack::Motion::moving)
        return result;
    // Include early, compatible bursts only after the moving arc is
    // confirmed. In particular, three separated packets need not become
    // just the last sample. Never replace the absolute RF by a centered RF.
    satellite::Recovery::Fit fit;
    // A lapse in traffic can outlast the operating lifetime. To regain
    // confidence in a frozen seed require wholly new passes *after*
    // expiry, with its original oscillator intercept and no retuning fit.
    const auto* frozen = active ? active : (!phase && !d.temporary(t->norad,time) ?
        d.prior(t->norad,time) : nullptr);
    const auto check_epoch = active ? active->verified :
        frozen ? satellite::observed_expiry(t->norad,*frozen) : 0.;
    const bool recheck = !search && !e.packets.arc.horizon && frozen && frozen->reference_hz == t->frequency_hz &&
                         time - check_epoch > 1800.;
    const auto support = recheck && packet ? e.packets.corroborating_pairs(
        frozen->orbit,d.site,t->frequency_hz,frozen->bias_hz,check_epoch,time,gap) : 0u;
    auto check = satellite::OrbitCheck::Result::pending;
    const auto add = [&](double utc, double hz) {
        // Onset samples are live. seed() marks a restored holdout as
        // previously used and would silently suppress a late first fit.
        if (recheck && check==satellite::OrbitCheck::Result::pending && utc>check_epoch) {
            // Re-evaluate onset points against the frozen trajectory.
            // Never use the locally recentered search residual as a vote.
            if (const auto point=frozen->orbit.at(utc,d.site);point && point->elevation_deg>=0.) {
                const auto error=hz-t->frequency_hz*(1.-point->range_rate_km_s/light_km_s)-frozen->bias_hz;
                if (!sonate || std::abs(error) <= satellite::packet_check_limit_hz)
                    check=d.checks[t->norad].observe(check_epoch,frozen->orbit.period_seconds(),
                                                     utc,hz,error,fm_reference(*t),support);
            }
        }
        if (packet && e.packets.defer(e.samples,utc,hz,gap)) return;
        const auto submit = [&](double stamp, double frequency) {
            auto job = e.recovery.prepare(parent, d.site, t->frequency_hz, stamp, frequency,
                                          correction(t->norad,stamp), d.radius);
            if (job) fit = std::move(job);
        };
        for (const auto& [stamp,frequency] : e.packets.staged) submit(stamp,frequency);
        e.packets.staged.clear();
        submit(utc,hz);
    };
    for (const auto& [utc, hz] : early) add(utc, hz);
    add(time, rf);
    if (recheck) {
        if (check == satellite::OrbitCheck::Result::retire) {
            d.rejected[t->norad] = frozen->verified;
            d.withdrawals.insert(t->norad);
            d.unpublished.erase(t->norad);
            if (d.exchange) d.exchange->reject(d.context(), t->norad, frozen->verified);
            d.seeds.erase(t->norad);
            d.curves.erase(t->norad);
            d.observed.erase(t->norad);
            d.corrections.erase(t->norad);
            d.invalidate(t->norad);
            for (auto& [name, evidence] : d.evidence)
                if (target(name)->norad==t->norad) evidence.packets={};
            e.track.reset();
            return result;
        }
        if (check == satellite::OrbitCheck::Result::renew) {
            auto verified = *frozen;
            // Only two or more independent later arcs against the same
            // frozen orbit can lengthen its demonstrated baseline.
            verified.tested_span_seconds+=time-verified.verified;
            verified.tested_error_hz=std::max(verified.tested_error_hz,
                d.checks.at(t->norad).qualifying_error_hz());
            verified.verified = time;
            d.observed.insert_or_assign(t->norad, verified);
            d.publish(t->norad);
            result.validated = true;
        }
    }
    const auto saved = e.recovery.samples();
    if (saved != e.samples) d.dirty_samples.insert(t->norad);
    e.samples = saved;
    if (d.job.valid()) return result;
    // A second service can supply *different passes* before either
    // service has five. Try it only once per new completed pass, never
    // reopening the same saved holdout on a new burst or a restart.
    using satellite::Recovery;
    using namespace satellite::fitting;
    auto arcs = e.recovery.samples(Recovery::History::complete);
    std::vector<PacketHistory::Point> supplemented;
    if (packet) {
        const auto recent=PacketHistory::recent(arcs,time,gap);
        supplemented=e.packets.training(arcs,recent,time,gap);
    }
    std::vector<Reading> mixed;
    double other_hz = 0.;
    if (!arcs.empty() && arcs.back().first == time && time > d.mixed_attempt[t->norad] + gap &&
        e.recovery.ready_passes() >= 2) {
        std::vector<std::pair<double,double>> second;
        for (const auto& [name, evidence] : d.evidence) {
            const auto* ref = target(name);
            if (!ref || ref->norad != t->norad || ref->frequency_hz == t->frequency_hz ||
                evidence.recovery.ready_passes() < 2 ||
                evidence.recovery.ready_passes()+e.recovery.ready_passes() < 5) continue;
            auto candidate = evidence.recovery.samples(Recovery::History::complete);
            if (candidate.empty() || candidate.back().first > time ||
                (!second.empty() && candidate.back().first <= second.back().first)) continue;
            second = std::move(candidate);
            other_hz = ref->frequency_hz;
        }
        if (other_hz) {
            for (auto [utc, hz] : arcs) mixed.push_back({utc,hz,0});
            for (auto [utc, hz] : second) mixed.push_back({utc,hz,1});
            std::stable_sort(mixed.begin(),mixed.end(),[](const Reading& a,const Reading& b){return a.utc<b.utc;});
            d.mixed_attempt[t->norad] = time;
        }
    }
    if (t->norad==59112) if (const auto* incumbent=d.active(t->norad,time)) {
        if (sonate && !PacketHistory::fresh_holdouts(arcs,incumbent->verified,gap)) {
            fit={};
            supplemented.clear();
        }
        if (!PacketHistory::fresh_holdouts(mixed,incumbent->verified,gap)) mixed.clear();
    }
    if (!fit && mixed.empty() && supplemented.empty()) return result;
    result.fit_attempted = true;
    // A curve may point the dial but must never initialize or validate a
    // saved fit. The last expired, verified orbit can initialize a search
    // against the unmodified source publication.
    const auto initial = *tracking_orbit(t->norad,time);
    std::optional<satellite::Orbit> seed;
    if (initial.published()) if (auto prior=d.prior(t->norad,time)) seed=prior->orbit;
    auto work = [r = Impl::Result{t->norad, d.generation[t->norad], time, t->frequency_hz,
                                  t->direct_reference && bool(fit), {}, {}, {}},
                 fit = std::move(fit), initial, seed, site = d.site, other_hz, packet,
                 arcs = std::move(arcs), mixed = std::move(mixed),
                 supplemented = std::move(supplemented)]() mutable {
        // Do not wait until the catalog has already expired to check
        // an unchanged, accurate orbit on independent passes.
        const bool confirm = r.utc - initial.epoch_utc() >= .5*catalog_span(initial);
        const auto* start = seed ? &*seed : nullptr;
        const auto mode=!confirm?PublicationCheck::none:
            packet?PublicationCheck::packet:PublicationCheck::narrow;
        if (fit) r.model = refresh_orbit(initial, site, r.hz, arcs, {}, start, &r.curve, mode);
        if (!r.model && !mixed.empty()) {
            std::optional<ReceiveCurve> curve;
            r.model = refresh_orbit_pair(initial, site, {r.hz,other_hz}, mixed, {}, start, &curve, confirm);
            if (curve) r.curve = std::move(curve);
        }
        if (!r.model && !supplemented.empty())
            r.model = refresh_packet_orbit(initial, site, r.hz, supplemented, start);
        if (r.primary && !r.model) r.phase = fit();
        return r;
    };
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
    d.job = std::async(std::launch::async, std::move(work));
#else
    d.apply(work());
#endif
    return result;
}
std::size_t Mission::observation_count(std::string_view id) const {
    const auto it = impl_->evidence.find(id);
    return it == impl_->evidence.end() ? 0 : it->second.samples.size();
}
std::optional<double> Mission::last_observation(int norad) const {
    std::optional<double> latest;
    for (const auto& t : targets) {
        if (t.norad != norad) continue;
        // Loss of a time vote cannot manufacture silence for probing.
        const auto& history = impl_->clock_gap ? impl_->clock_gap->history : impl_->evidence;
        const auto it = history.find(t.id);
        if (it == history.end() || it->second.samples.empty()) continue;
        const double utc = std::max(it->second.samples.back().first,it->second.packets.last_motion);
        if (!latest || utc > *latest) latest = utc;
    }
    return latest;
}
void Mission::suspend_observation_clock() {
    auto& d=*impl_;
    Impl::ClockGap gap{std::move(d.evidence),std::move(d.mixed_attempt),std::move(d.dirty_samples)};
    reset_observation_clock();
    if (!gap.history.empty()) d.clock_gap.emplace(std::move(gap));
}

bool Mission::finish_observation_gap(bool continuous) {
    auto& d=*impl_;
    if (!d.clock_gap) return false;
    const bool restored=continuous && d.evidence.empty();
    if (restored) {
        d.evidence=std::move(d.clock_gap->history);
        d.mixed_attempt=std::move(d.clock_gap->attempts);
        d.dirty_samples=std::move(d.clock_gap->dirty);
    }
    d.clock_gap.reset();
    return restored;
}

void Mission::reset_observation_clock() {
    auto& d = *impl_;
    // An outstanding numerical fit owns a frozen copy of the previous
    // samples. Invalidate its generation, without blocking the capture owner.
    for (const auto& [id, orbit] : d.orbits) d.invalidate(id);
    d.evidence.clear();
    d.mixed_attempt.clear();
    d.curves.clear();
    d.dirty_samples.clear();
}

satellite::PredictionReview Mission::prediction_review(double utc, const satellite::Predictions* accepted) const {
    valid_utc(utc);
    const auto& d = *impl_;
    satellite::PredictionReview review;
    if (d.exchange && d.exchange->simulation()) return review;
    std::map<int, std::vector<double>> complete;
    for (const auto& t : targets) {
        const auto it = d.evidence.find(t.id);
        if (it == d.evidence.end() || it->second.samples.empty()) continue;
        const auto& e = it->second;
        auto& row = review[t.norad];
        row.samples += static_cast<unsigned>(e.samples.size());
        row.pending_samples = d.dirty_samples.contains(t.norad);
        for (const auto& sample : e.recovery.samples(satellite::Recovery::History::complete))
            complete[t.norad].push_back(sample.first);
    }
    // Different RF references can observe the same physical pass.
    for (auto& [id, times] : complete) {
        std::ranges::sort(times);
        const double gap = std::max(1800., .4 * d.orbits.at(id).period_seconds());
        double previous = -gap;
        for (double time : times) {
            if (time - previous >= gap) ++review[id].passes;
            previous = time;
        }
    }
    const auto scope = d.context();
    for (const auto& [id, fit] : d.corrections) {
        if (fit.reference_utc > utc || fit.reference_utc <= d.retirement(id) ||
            (d.exchange && d.exchange->phase_superseded(scope, id, fit))) continue;
        auto& row = review[id];
        row.validated_utc = fit.reference_utc;
        row.pending_phase = d.phase_pending.contains(id) && fit.current(utc) &&
            (!d.imported.contains(id) || d.imported.at(id).reference_utc <= fit.reference_utc);
    }
    for (const auto& [id, fit] : d.seeds) {
        if (fit.verified > utc || fit.verified <= d.retirement(id)) continue;
        auto& row = review[id];
        row.validated_utc = std::max(row.validated_utc, fit.verified);
        row.pending_orbit = d.unpublished.contains(id) && d.active(id, utc) &&
            (!d.exchange || d.exchange->owns(scope, id, fit.verified));
    }
    for (int id : d.withdrawals)
        if (satellite::observed_seed_current(id, d.rejected.at(id), utc))
            review[id].pending_withdrawal = true;
    for (int id : d.phase_pending)
        if (!d.corrections.contains(id) && d.rejected_phase.contains(id) &&
            d.baseline.adjustments.contains(id) &&
            d.baseline.adjustments.at(id).reference_utc <= d.rejected_phase.at(id))
            review[id].pending_withdrawal = true;
    // A staged publication has not changed the live receiver's parents.
    // Hide incompatible rows until it is saved or discarded.
    if(accepted)std::erase_if(review,[&](const auto& entry) {
        const auto id=entry.first;
        return !accepted->elements.contains(id)||!d.elements.contains(id)||
               accepted->elements.at(id)!=d.elements.at(id);
    });
    return review;
}

bool Mission::save_predictions(const std::filesystem::path& directory, double utc,
                               const satellite::Predictions& accepted) {
    valid_utc(utc);
    if (!satellite::local_path(directory)) throw std::invalid_argument("Tunnel observations need a local directory");
    auto& d = *impl_;
    if (d.exchange && d.exchange->simulation()) return false;
    finish_learning();
    if (!learning_changed()) return false;
    // A newly installed parent cancels only its own learning. A staged
    // catalog which has not reached disk cannot authorize a dependent fit.
    reload(directory, utc, true);
    if (!learning_changed()) return false;
    if (!d.receiver_tag) throw std::invalid_argument("Tunnel learning needs a receiver binding");
    const auto& disk = d.baseline;
    std::erase_if(d.phase_pending, [&](int id) {
        if (const auto it = d.corrections.find(id); it != d.corrections.end()) {
            const auto& fit = it->second;
            const bool saved = disk.site == d.site && disk.radius_miles == d.radius &&
                disk.receiver_tag == d.receiver_tag && disk.adjustments.contains(id) &&
                disk.adjustments.at(id).reference_utc >= fit.reference_utc;
            if (!saved && fit.current(utc) && fit.reference_utc > d.retirement(id)) return false;
            d.corrections.erase(it);
            return true;
        }
        return !d.rejected_phase.contains(id) || !disk.adjustments.contains(id) ||
            disk.adjustments.at(id).reference_utc > d.rejected_phase.at(id);
    });
    // Only the forced replay above guarantees that these cached disk records
    // describe this exact directory, parent, station and receiver.
    std::erase_if(d.withdrawals, [&](int id) {
        return d.store.rejected().contains(id) && d.store.rejected().at(id) >= d.rejected.at(id);
    });
    std::erase_if(d.unpublished, [&](int id) {
        const auto* model = d.active(id, utc);
        return !model || (d.store.seeds().contains(id) && d.store.seeds().at(id).verified >= model->verified);
    });
    for (const auto* pending : {&d.dirty_samples, &d.phase_pending, &d.withdrawals, &d.unpublished})
        for (int id : *pending)
            if (!accepted.elements.contains(id) || !disk.elements.contains(id) ||
                accepted.elements.at(id) != d.elements.at(id) || disk.elements.at(id) != d.elements.at(id))
                throw std::runtime_error("Tunnel observations deferred. Reload changed satellite predictions.");
    const auto conflicts = [&](const satellite::Predictions& catalog) {
        return (catalog.site && (*catalog.site != d.site || catalog.radius_miles != d.radius)) ||
               (catalog.receiver_tag && catalog.receiver_tag != d.receiver_tag);
    };
    // Sample files and observed orbit pairs have their own receiver scope.
    // Only a phase event could replace another station's global learning.
    const bool defer = !d.phase_pending.empty() && (conflicts(accepted) || conflicts(disk));
    bool wrote = publish_models(directory, utc, !defer);
    if (!d.dirty_samples.empty()) {
        std::filesystem::create_directories(directory);
        save_samples(directory, utc);
        wrote = true;
    }
    if (defer) throw std::runtime_error("Tunnel phase not saved. Match the station, radius and receiver first.");
    return wrote;
}

void Mission::save_learning(const std::filesystem::path& file) const {
    if(impl_->exchange&&impl_->exchange->simulation())throw std::logic_error("Cannot persist simulated measurements");
    if (!satellite::local_path(file)) throw std::invalid_argument("Tunnel learning must use a local file");
    if (!impl_->receiver_tag) throw std::invalid_argument("Tunnel learning needs a receiver binding");
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(std::numeric_limits<double>::max_digits10);
    out << "DATAPUMP-TUNNEL-OBSERVATIONS 2\n" << impl_->radius << ' ' << impl_->receiver_tag << ' ' << impl_->site.latitude_deg << ' '
        << impl_->site.longitude_deg << ' ' << impl_->site.altitude_m << '\n';
    for (const auto& t : targets) {
        if (!t.direct_reference && !fm_reference(t)) continue;
        const auto it = impl_->evidence.find(t.id);
        if (it == impl_->evidence.end() || it->second.samples.empty()) continue;
        const auto gp = satellite::gp_kvn(impl_->orbits.at(t.norad).gp());
        out << "REFERENCE " << t.id << ' ' << gp.size() << ' ' << it->second.samples.size() << '\n' << gp;
        for (auto [utc, rf] : it->second.samples) out << utc << ' ' << rf << '\n';
    }
    out << "END\n";
    const auto bytes = out.str();
    // Publish a private staged file with an exclusive hard link. An existing
    // destination, including a symlink, is never opened or overwritten.
    struct Staging {
        std::filesystem::path directory;
        ~Staging() { if (!directory.empty()) { std::error_code ec; std::filesystem::remove_all(directory, ec); } }
    } stage;
    for (unsigned n = 0; n < 128; ++n) {
        auto candidate = file;
        candidate += ".stage-" + std::to_string(n);
        std::error_code ec;
        if (std::filesystem::create_directory(candidate, ec)) { stage.directory = candidate; break; }
        if (ec && ec != std::errc::file_exists) throw std::filesystem::filesystem_error("Stage Tunnel learning", candidate, ec);
    }
    if (stage.directory.empty()) throw std::runtime_error("Cannot stage Tunnel observations");
    std::filesystem::permissions(stage.directory, std::filesystem::perms::owner_all,
        std::filesystem::perm_options::replace);
    const auto staged = stage.directory / "observations";
    std::ofstream stream(staged, std::ios::binary);
    stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    stream.close();
    if (!stream) throw std::runtime_error("Cannot save Tunnel observations");
    std::filesystem::permissions(staged, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
        std::filesystem::perm_options::replace);
    std::filesystem::create_hard_link(staged, file);
    impl_->dirty_samples.clear();
}
std::filesystem::path Mission::save_learning(const std::filesystem::path& directory, double utc) const {
    if(impl_->exchange&&impl_->exchange->simulation())throw std::logic_error("Cannot persist simulated measurements");
    valid_utc(utc);
    if (!satellite::local_path(directory)) throw std::invalid_argument("Tunnel observations need a local directory");
    std::filesystem::create_directories(directory);
    publish_models(directory, utc, true);
    return save_samples(directory, utc);
}

bool Mission::publish_models(const std::filesystem::path& directory, double utc, bool include_phase) const {
    bool wrote = false;
    auto& d = *impl_;
    const auto scope = d.context();
    // Another modem can reject or save a result between a fit and
    // the next polling interval. Do not publish the old result again.
    d.retire_shared_phases(scope);
    if (include_phase && !d.phase_pending.empty()) {
        auto checked = scope;
        if (d.baseline.elements.empty()) d.baseline = satellite::load_latest(directory);
        for (int id : d.phase_pending) {
            // A phase-only update must not erase the other modem's usable
            // samples or roll back a newer independently validated fit.
            if (d.baseline.site == scope.site && d.baseline.receiver_tag == scope.receiver_tag &&
                d.baseline.radius_miles == scope.radius_miles &&
                d.baseline.observations.contains(id))
                checked.observations.emplace(id, d.baseline.observations.at(id));
            if (const auto fit=d.corrections.find(id);fit!=d.corrections.end()) {
                if (d.imported.contains(id) && d.imported.at(id).reference_utc > fit->second.reference_utc)
                    continue;
                checked.finish_validation(id,fit->second);
            } else if (d.rejected_phase.contains(id) && d.baseline.site == scope.site &&
                       d.baseline.radius_miles == scope.radius_miles && d.baseline.receiver_tag == scope.receiver_tag &&
                       d.baseline.adjustments.contains(id) &&
                       d.baseline.adjustments.at(id).reference_utc <= d.rejected_phase.at(id)) {
                checked.adjustments[id]=d.baseline.adjustments.at(id);
                checked.finish_validation(id,{});
            }
        }
        wrote = !satellite::save_validated_prediction_learning(directory,checked,d.baseline,utc).empty();
        if (d.baseline.site == scope.site && d.baseline.receiver_tag == scope.receiver_tag &&
            d.baseline.radius_miles == scope.radius_miles) {
            for (int id : d.phase_pending) {
                if (!d.baseline.elements.contains(id) || d.baseline.elements.at(id) != scope.elements.at(id))
                    continue;
                const auto saved = d.baseline.adjustments.find(id);
                if (saved == d.baseline.adjustments.end()) d.imported.erase(id);
                else {
                    d.imported.insert_or_assign(id,saved->second);
                    if (d.exchange) d.exchange->persisted_phase(scope,id,saved->second.reference_utc);
                    // Once saved, follow edits and withdrawals in the same
                    // way as a correction produced by the other modems.
                    if (auto local=d.corrections.find(id); local!=d.corrections.end() &&
                        local->second.reference_utc <= saved->second.reference_utc)
                        d.corrections.erase(local);
                }
            }
        }
        d.phase_pending.clear();
    }
    // Each spacecraft gets an independent checked pair. Neither raw bursts
    // nor a phase-only fit can be mistaken for new mean elements.
    // A partial I/O failure must leave only uncommitted events to retry.
    while (!d.withdrawals.empty()) {
        const int id = *d.withdrawals.begin();
        const double verified = d.rejected.at(id);
        if (satellite::observed_seed_current(id, verified, utc)) {
            d.store.reject(directory, scope, id, verified, utc);
            wrote = true;
        }
        d.withdrawals.erase(id);
    }
    while (!d.unpublished.empty()) {
        const int id = *d.unpublished.begin();
        if (const auto* model = d.active(id, utc); model &&
            (!d.exchange || d.exchange->owns(scope, id, model->verified))) {
            d.store.save(directory, scope, {{id, *model}}, utc);
            if (d.exchange) d.exchange->persisted(scope, id, model->verified);
            wrote = true;
        }
        d.unpublished.erase(id);
    }
    return wrote;
}

std::filesystem::path Mission::save_samples(const std::filesystem::path& directory, double utc) const {
    using namespace std::chrono;
    const auto whole = static_cast<std::int64_t>(std::floor(utc));
    const auto day = floor<days>(sys_seconds{seconds{whole}});
    const auto date = year_month_day{day};
    const auto clock = hh_mm_ss{sys_seconds{seconds{whole}} - day};
    std::ostringstream prefix;
    prefix << std::setfill('0') << std::setw(4) << int(date.year()) << '-' << std::setw(2) << unsigned(date.month())
        << '-' << std::setw(2) << unsigned(date.day()) << '-' << std::setw(2) << clock.hours().count()
        << '_' << std::setw(2) << clock.minutes().count();
    int highest = -1;
    for (const auto& entry : std::filesystem::directory_iterator(directory)) {
        if (const auto key = learning_key(entry.path().filename().string()); key && key->first == prefix.str())
            highest = std::max(highest, static_cast<int>(key->second));
    }
    for (unsigned n = static_cast<unsigned>(highest + 1); n < 1000; ++n) {
        std::ostringstream name;
        name << prefix.str();
        if (n) name << '-' << std::setfill('0') << std::setw(3) << n;
        name << ".tunnelobs";
        const auto file = directory / name.str();
        try { save_learning(file); return file; }
        catch (const std::filesystem::filesystem_error& e) {
            if (e.code() != std::errc::file_exists) throw;
        }
    }
    throw std::runtime_error("Too many Tunnel observation saves in this minute");

}
std::size_t Mission::load_learning(const std::filesystem::path& file, double as_of) {
    return restore(file, as_of, false);
}
std::size_t Mission::restore(const std::filesystem::path& file, double as_of, bool incremental) {
    if (std::isnan(as_of)) as_of = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    valid_utc(as_of);
    if (!satellite::local_path(file) || !std::filesystem::is_regular_file(std::filesystem::symlink_status(file)))
        throw std::invalid_argument("Tunnel learning needs a regular local file");
    if (std::filesystem::file_size(file) > 256 * 1024) throw std::invalid_argument("Tunnel observations too large");
    std::ifstream stream(file, std::ios::binary);
    std::string bytes(256 * 1024 + 1, '\0');
    stream.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (stream.bad() || !stream.eof()) throw std::invalid_argument("Cannot read bounded Tunnel observations");
    bytes.resize(static_cast<std::size_t>(stream.gcount()));
    if (bytes.find('\0') != bytes.npos) throw std::invalid_argument("Invalid Tunnel observation bytes");
    std::istringstream in(bytes);
    in.imbue(std::locale::classic());
    std::string line;
    const bool header=bool(std::getline(in, line));
    unsigned radius = 5;
    if (!header || (line != "DATAPUMP-TUNNEL-OBSERVATIONS 1" &&
        !(line == "DATAPUMP-TUNNEL-OBSERVATIONS 2" && (in >> radius))) || radius != impl_->radius)
        throw std::invalid_argument("Invalid Tunnel observation version or radius");
    std::uint64_t receiver = 0;
    Site site;
    if (!(in >> receiver >> site.latitude_deg >> site.longitude_deg >> site.altitude_m) ||
        !receiver || receiver != impl_->receiver_tag || site != impl_->site)
        throw std::invalid_argument("Tunnel observation station or receiver differs");
    valid_site(site);
    std::map<std::string, std::vector<std::pair<double,double>>, std::less<>> restored;
    while (in >> line) {
        if (line == "END") break;
        std::string id;
        std::size_t size = 0, count = 0;
        if (line != "REFERENCE" || !(in >> id >> size >> count) || size > 4096 || !size || count > 96 || !count ||
            restored.contains(id)) throw std::invalid_argument("Invalid Tunnel reference record");
        const auto* t = target(id);
        if (!t || (!t->direct_reference && !fm_reference(*t)) || in.get() != '\n')
            throw std::invalid_argument("Unknown Tunnel direct reference");
        std::string gp(size, '\0');
        in.read(gp.data(), static_cast<std::streamsize>(size));
        if (!in) throw std::invalid_argument("Incomplete Tunnel parent elements");
        // A newer compatible snapshot already supplies this reference.
        // Check framing and bounded measurements, but avoid reinitializing
        // SGP4 for every duplicate in a long-running station's history.
        bool compatible = !incremental || !impl_->evidence.contains(id);
        if (compatible) {
            const auto parent = satellite::parse_gp_kvn(gp);
            if (parent.size() != 1 || !parent.contains(t->norad))
                throw std::invalid_argument("Invalid Tunnel observation parent");
            compatible = satellite::Orbit(parent.at(t->norad)).gp() == impl_->orbits.at(t->norad).gp();
            if (!compatible && !incremental)
                throw std::invalid_argument("Tunnel observation parent differs");
        }
        auto& samples = restored[id];
        double previous_utc = -1;
        for (std::size_t i = 0; i < count; ++i) {
            double utc = 0, rf = 0;
            if (!(in >> utc >> rf)) throw std::invalid_argument("Incomplete Tunnel measurements");
            valid_utc(utc);
            if (!std::isfinite(rf) || rf < 1.e6 || rf > 1.e11 ||
                std::abs(rf - t->frequency_hz) > t->frequency_hz * 100.e-6 + 5000. ||
                (previous_utc >= 0 && utc - previous_utc < 4.))
                throw std::invalid_argument("Invalid Tunnel measurements");
            if (!satellite::plausible_beacon_sample(t->norad, t->frequency_hz, rf))
                throw std::invalid_argument("Tunnel measurement outside direct reference window");
            previous_utc = utc;
            if (compatible && utc <= as_of) samples.emplace_back(utc, rf);
        }
        if (incremental && (samples.empty() || impl_->evidence.contains(id))) {
            samples.clear();
            continue;
        }
        // Files are local numeric evidence, not a claim that the physical
        // carrier moved. Reconstruct motion screening before fitting. Mark
        // the original coherent contributors to each confirmed arc.
        const bool packet = satellite::sonate_packet(t->norad, t->frequency_hz);
        satellite::BeaconTrack screen(t->norad, t->frequency_hz);
        PacketHistory history;
        auto& arc = history.arc;
        std::size_t first = 0;
        std::vector<bool> accepted(samples.size(), false);
        std::vector<double> residual(samples.size(), std::numeric_limits<double>::infinity());
        const auto* checked = impl_->observed.contains(t->norad) ? &impl_->observed.at(t->norad) : nullptr;
        const auto& model = checked ? checked->orbit : impl_->orbits.at(t->norad);
        for (std::size_t i = 0; i < samples.size(); ++i) {
            const auto [utc, rf] = samples[i];
            const auto phase = correction(t->norad, utc);
            const auto adjustment = phase.value_or(satellite::Adjustment{});
            const auto p = satellite::adjusted_position(model, utc, impl_->site, adjustment);
            if (!p || ambiguous(*t, utc, rf)) continue;
            const double predicted = t->frequency_hz * (1. - p->range_rate_km_s / light_km_s);
            if (packet) {
                const auto match = satellite::sonate_match(model, *p, utc, rf, impl_->radius, checked, adjustment);
                if (match == satellite::PacketMatch::reject) continue;
                history.use_reference(screen, model, adjustment);
                auto motion = satellite::BeaconTrack::Motion::provisional;
                double expected = predicted;
                if (match != satellite::PacketMatch::acquisition) {
                    const auto trial = arc.predict(model, impl_->site, utc, t->frequency_hz, rf, predicted, !checked, match);
                    if (!trial) continue;
                    if (trial->restart) {
                        screen.reset();
                        history.pending.clear();
                    }
                    expected = trial->hz;
                    motion = screen.observe(utc, rf, expected, false, {}, {}, true);
                }
                const bool curve = !phase && model.published() &&
                    !satellite::observed_seed_current(t->norad, impl_->retirement(t->norad), utc);
                const auto early = history.contributors(screen, motion, {utc,rf,rf-expected,{}},
                    model, impl_->site, t->frequency_hz, true, true, curve, match, checked,
                    PacketHistory::Source::saved_rf);
                if (motion == satellite::BeaconTrack::Motion::moving && !screen.disputed(utc)) {
                    accepted[i] = true;
                    for (const auto& point : early)
                        accepted[std::lower_bound(samples.begin(), samples.end(), point)-samples.begin()] = true;
                }
                continue;
            }
            const bool stale = stale_fm(*t, model, impl_->site, utc, phase.has_value());
            if (p->elevation_deg < 0 || !direct_sample(*t, *p, rf, stale)) continue;
            const auto trial = arc.predict(model, impl_->site, utc, t->frequency_hz, rf, predicted, stale);
            if (!trial) continue;
            if (trial->restart) {
                screen.reset();
                first = i;
            }
            residual[i] = rf - trial->hz;
            if (screen.observe(utc, rf, trial->hz) == satellite::BeaconTrack::Motion::moving) {
                for (std::size_t j = i + 1; j-- > first;) {
                    if (utc - samples[j].first > 90.) break;
                    if (std::abs(residual[j] - residual[i]) <= 12.) accepted[j] = true;
                }
            }
        }
        std::vector<std::pair<double,double>> screened;
        for (std::size_t i = 0; i < samples.size(); ++i) if (accepted[i]) screened.push_back(samples[i]);
        samples = std::move(screened);
    }
    if (line != "END" || (in >> line)) throw std::invalid_argument("Trailing or incomplete Tunnel observations");
    // Seed the native fitter with screened history. No serialized claim of
    // validity or correction is trusted, and a failed parse changes nothing.
    std::size_t count = 0;
    for (const auto& [id, samples] : restored) {
        if (incremental && samples.empty()) continue;
        impl_->evidence.erase(id);
        const auto* t = target(id);
        ++impl_->generation[t->norad];
        if (!incremental && t->direct_reference) impl_->corrections.erase(t->norad);
        impl_->forecasts.erase(t->norad);
        auto [it, inserted] = impl_->evidence.try_emplace(id, t->norad, t->frequency_hz);
        auto& evidence = it->second;
        for (auto [utc, rf] : samples) {
            const auto& o = impl_->orbits.at(t->norad);
            const auto& model = impl_->observed.contains(t->norad) ?
                impl_->observed.at(t->norad).orbit : o;
            const auto phase = correction(t->norad, utc);
            const auto p = satellite::adjusted_position(model, utc, impl_->site,
                phase.value_or(satellite::Adjustment{}));
            const bool packet = satellite::sonate_packet(t->norad, t->frequency_hz);
            if (!p || (!packet && p->elevation_deg < 0)) continue;
            // A restart must not present old validation passes again,
            // especially after a shared fit was withdrawn. New live data
            // are needed to qualify a fresh trajectory.
            evidence.recovery.seed(o, impl_->site, t->frequency_hz, utc, rf);
            impl_->mixed_attempt[t->norad] = std::max(impl_->mixed_attempt[t->norad],utc);
            evidence.samples = evidence.recovery.samples();
            evidence.last = utc;
            evidence.packets.last_attempt = evidence.packets.last_motion = utc;
            ++count;
            // A saved SONATE arc can seed recovery. It has no live audio
            // witness for receiver centering or a new validation vote.
            if (packet) continue;
            const auto trial = evidence.packets.arc.predict(model, impl_->site, utc, t->frequency_hz, rf,
                t->frequency_hz * (1. - p->range_rate_km_s / light_km_s),
                stale_fm(*t, model, impl_->site, utc, phase.has_value()));
            if (trial) {
                if (trial->restart) evidence.track.reset();
                evidence.track.observe(utc, rf, trial->hz);
            }
        }
        evidence.track.recheck_saved_arc();
    }
    if (!incremental) impl_->dirty_samples.clear();
    return count;
}
std::size_t Mission::load_learning_directory(const std::filesystem::path& directory, double as_of) {
    if (!satellite::local_path(directory)) throw std::invalid_argument("Tunnel observations need a local directory");
    std::error_code ec;
    if (!std::filesystem::exists(directory, ec)) {
        if (ec) throw std::filesystem::filesystem_error("Inspect Tunnel observations", directory, ec);
        return 0;
    }
    // Long-running stations keep many incremental events. Bound work to
    // recent candidates instead of disabling all maintenance at event 4097.
    std::map<std::pair<std::string, unsigned>, std::filesystem::path, std::greater<>> files;
    for (const auto& entry : std::filesystem::directory_iterator(directory)) {
        const auto key = learning_key(entry.path().filename().string());
        if (!key) continue;
        files.emplace(*key, entry.path());
        if (files.size() > 4096) files.erase(std::prev(files.end()));
    }
    // Newest compatible evidence wins independently per reference. Never
    // replace a newer live arc by replaying it from an older snapshot.
    // Restore into an isolated staging set so reading an unrelated or
    // older directory cannot discard unsaved live measurements.
    auto staged = snapshot();
    std::size_t count = 0;
    for (const auto& [key, file] : files) {
        try {
            count += staged.restore(file, as_of, true);
            if (std::ranges::all_of(targets, [&](const AcquisitionTarget& t) {
                return (!t.direct_reference && !fm_reference(t)) || staged.impl_->evidence.contains(t.id);
            })) break;
        }
        catch (const std::exception& e) {
            if (impl_->warnings.size() < 32) impl_->warnings.push_back("Skipped " + file.filename().string() + ": " + e.what());
        }
    }
    for (auto& [id, evidence] : staged.impl_->evidence) {
        const auto current = impl_->evidence.find(id);
        if (current != impl_->evidence.end() && current->second.last >= evidence.last) continue;
        auto& last_attempt = impl_->mixed_attempt[target(id)->norad];
        last_attempt = std::max(last_attempt, evidence.last);
        impl_->evidence.insert_or_assign(id, std::move(evidence));
    }
    return count;
}
bool Mission::learning_changed() const { return !impl_->dirty_samples.empty() || !impl_->phase_pending.empty() || !impl_->unpublished.empty() || !impl_->withdrawals.empty(); }

} // namespace datapump::tunnel
