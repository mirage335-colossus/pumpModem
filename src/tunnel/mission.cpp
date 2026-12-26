#include "datapump/tunnel/mission.hpp"

#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/fitting.hpp"
#include "datapump/satellite/observed.hpp"
#include "datapump/satellite/orbit_check.hpp"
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
    Relay{"ao-129", "AO-129 ERMINAZ-2U", 101098, 435900000, 435900000, "", 9600,
          RelayFormat::gmsk9600_ccsds, false, true,
          "Track only: 9600 GMSK with a special CCSDS frame structure is unsupported by the generic AFSK Tunnel modem."},
};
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
    AcquisitionTarget{"ao-129", "AO-129 GMSK carrier", 101098, 435900000, false,
                      "Numeric carrier observation only; no CCSDS or packet decoding is performed."},
    AcquisitionTarget{"ao-129-cw", "AO-129 CW beacon", 101098, 435900000, true,
                      "Listen for narrow CW only. No GMSK center estimate from a partial sideband."},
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
bool stale_fm(const AcquisitionTarget& t, const satellite::Orbit& orbit, double utc, bool corrected) {
    return fm_reference(t) && orbit.published() && !corrected && utc >= orbit.epoch_utc() + 7.*86400.;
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

// A wide capture alone cannot associate a burst with an old orbit. For an
// off-center FM hit, try one local phase displacement at the *first* hit,
// then hold it fixed while the physical RF and audio must demonstrate
// motion. Re-solving on every burst would fit stationary interference too.
// This search cue is never exported, applied to a dial or passed to the fit.
struct AcquisitionArc {
    std::optional<double> shift;
    double since = 0.;
    struct Prediction { double hz; bool restart; };
    std::optional<Prediction> predict(const satellite::Orbit& orbit, Site site, double utc,
                                      double frequency, double rf, double nominal, bool stale) {
        if (!stale || std::abs(rf - nominal) <= satellite::beacon_search_radius_hz) {
            const bool restart = shift.has_value();
            shift.reset();
            return Prediction{nominal, restart};
        }
        const auto displaced = [&](double seconds) {
            return satellite::adjusted_position(orbit, utc, site, {seconds, 0., utc});
        };
        const auto hz = [&](const Position& p) {
            return frequency * (1. - p.range_rate_km_s / light_km_s);
        };
        const bool restart = !shift || utc < since || utc - since > 90.;
        double trial = shift.value_or(0.);
        if (restart) {
            // Downlink Doppler falls through a LEO pass. Limit the trial
            // to three minutes of phase in either direction.
            double lo = -180., hi = 180.;
            for (int n = 0; n < 14; ++n) {
                trial = .5 * (lo + hi);
                const auto p = displaced(trial);
                if (!p) return {};
                if (hz(*p) > rf) lo = trial;
                else hi = trial;
            }
        }
        const auto p = displaced(trial);
        if (!p || p->elevation_deg < 0 ||
            std::abs(hz(*p) - rf) > satellite::beacon_search_radius_hz) return {};
        if (restart) {
            shift = trial;
            since = utc;
        }
        return Prediction{hz(*p), restart};
    }
};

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

std::map<int, Elements> fallback_elements() {
    auto result = satellite::builtin_elements();
    // Dated Space-Track-derived snapshots via SatNOGS, not current telemetry.
    // SONATE-2: https://db.satnogs.org/satellite/59112/ (retrieved 2026-12-25).
    result.emplace(59112, Elements{
        "1 59112U 24043Q   26358.42278226  .00075032  00000-0  39163-3 0  9990",
        "2 59112  97.5588 163.3959 0003779 214.4474 145.6549 15.80665507157695"});
    // AO-129: https://db.satnogs.org/satellite/98207/ (retrieved 2026-12-25;
    // source publication 2026-12-24). Alpha-5 A1098 is NORAD 101098.
    result.emplace(101098, Elements{
        "1 A1098U 26227CL  26357.43402764  .00002136  00000-0  10759-3 0  9997",
        "2 A1098  97.4384  65.5275 0004861 173.1825 186.9476 15.18256293 12546"});
    return result;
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
        AcquisitionArc arc;
        satellite::Recovery recovery;
        // Accepted observations only, at most 96 per reference, separated by
        // at least four seconds. Their original UTC and absolute RF survive save.
        std::vector<std::pair<double, double>> samples;
        double last = -1;
        struct Hit { double utc, rf, residual; };
        std::deque<Hit> pending;
        Evidence(int norad, double frequency) : track(norad, frequency) {}
    };
    struct CachedPasses {
        double since, minimum, horizon;
        satellite::Adjustment adjustment;
        std::vector<Pass> passes;
        double verified;
    };
    Site site{};
    std::uint64_t receiver_tag = 0;
    std::map<int, Elements> elements = fallback_elements();
    std::map<int, satellite::Orbit> orbits;
    std::map<std::string, Evidence, std::less<>> evidence;
    std::map<int, satellite::Adjustment> corrections;
    std::map<int, satellite::Adjustment> imported;
    std::map<int, Elements> disk;
    std::filesystem::path disk_directory;
    std::map<int, satellite::ObservedOrbit> observed;
    std::map<int, satellite::OrbitCheck> checks;
    std::map<int, double> rejected;
    std::set<int> unpublished, withdrawals;
    satellite::ObservedStore store;
    struct Result {
        int id;
        std::uint64_t generation;
        double utc, hz;
        bool primary;
        std::optional<satellite::Adjustment> phase;
        std::optional<satellite::fitting::InitialOrbit> model;
    };
    std::map<int, std::uint64_t> generation;
    std::future<Result> job;
    bool changed = false;
    mutable std::map<int, CachedPasses> forecasts;
    std::vector<std::string> warnings;
    mutable bool learning_dirty = false;

    satellite::Predictions context() const {
        satellite::Predictions data;
        data.site = site;
        data.receiver_tag = receiver_tag;
        data.elements = elements;
        return data;
    }
    const satellite::ObservedOrbit* active(int id, double utc) const {
        const auto it = observed.find(id);
        return it != observed.end() && satellite::observed_current(id, it->second.verified, utc)
            ? &it->second : nullptr;
    }
    void invalidate(int id) {
        ++generation[id];
        forecasts.erase(id);
        checks.erase(id);
        changed = true;
    }
    void apply(Result r) {
        if (r.generation != generation[r.id]) return;
        if (r.model && r.utc > rejected[r.id]) {
            observed.insert_or_assign(r.id, satellite::ObservedOrbit{
                r.model->orbit, r.utc, r.hz, r.model->bias_hz[0]});
            unpublished.insert(r.id);
            invalidate(r.id);
        }
        if (r.primary) {
            if (r.phase) corrections.insert_or_assign(r.id, *r.phase);
            else corrections.erase(r.id);
            forecasts.erase(r.id);
            changed = true;
        }
    }
    Impl() {
        for (const auto& [id, e] : elements) if (known(id)) orbits.emplace(id, satellite::Orbit(e));
    }
    void clear_learning() {
        for (const auto& [id, orbit] : orbits) invalidate(id);
        observed.clear();
        imported.clear();
        unpublished.clear();
        rejected.clear();
        withdrawals.clear();
        evidence.clear();
        corrections.clear();
        forecasts.clear();
        learning_dirty = false;
    }
    void clear_learning(int id) {
        for (auto it = evidence.begin(); it != evidence.end();) {
            const auto* t = target(it->first);
            if (t && t->norad == id) it = evidence.erase(it); else ++it;
        }
        invalidate(id);
        observed.erase(id);
        imported.erase(id);
        corrections.erase(id);
        rejected.erase(id);
        unpublished.erase(id);
        withdrawals.erase(id);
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
int Mission::reload(const std::filesystem::path& directory, double utc) {
    if (std::isnan(utc)) utc = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    valid_utc(utc);
    const auto data = satellite::load_latest(directory, fallback_elements());
    auto& d = *impl_;
    d.warnings = data.warnings;
    int count = d.merge(data.elements);
    // Removing a bad incremental update should work without restarting.
    // Do not roll back an independently imported newer parent.
    if (d.disk_directory != directory) {
        d.disk.clear();
        d.disk_directory = directory;
    }
    for (const auto& [id, old] : d.disk) {
        if (!known(id) || !data.elements.contains(id) || d.elements.at(id) != old ||
            old == data.elements.at(id)) continue;
        d.clear_learning(id);
        d.elements.at(id) = data.elements.at(id);
        d.orbits.at(id) = satellite::Orbit(d.elements.at(id));
        ++count;
    }
    d.disk = data.elements;
    d.imported.clear();
    if (d.receiver_tag && data.receiver_tag == d.receiver_tag && data.site == d.site && data.radius_miles == 5) {
        for (const auto& [id, a] : data.adjustments) {
            if (known(id) && data.elements.contains(id) && d.elements.at(id) == data.elements.at(id))
                d.imported.emplace(id, a);
        }
    }
    auto next = d.store.read(directory, d.context(), utc, true);
    std::erase_if(next, [&](const auto& pair) {
        return !known(pair.first) || pair.second.verified <= d.rejected[pair.first];
    });
    for (const auto& [id, old] : d.observed) {
        if (d.unpublished.contains(id) && satellite::observed_current(id, old.verified, utc) &&
            (!next.contains(id) || next.at(id).verified < old.verified))
            next.insert_or_assign(id, old);
        else d.unpublished.erase(id);
        if (!next.contains(id)) d.invalidate(id);
    }
    for (const auto& [id, fit] : next) {
        auto prior = d.observed.find(id);
        if (prior == d.observed.end() || prior->second.verified != fit.verified ||
            prior->second.orbit.gp() != fit.orbit.gp() || prior->second.bias_hz != fit.bias_hz ||
            prior->second.reference_hz != fit.reference_hz) d.invalidate(id);
    }
    d.observed = std::move(next);
    return count;
}
Mission Mission::snapshot() const {
    Mission view;
    auto& v = *view.impl_;
    v.site = impl_->site;
    v.receiver_tag = impl_->receiver_tag;
    v.elements = impl_->elements;
    v.orbits = impl_->orbits;
    v.observed = impl_->observed;
    v.imported = impl_->imported;
    v.unpublished = impl_->unpublished;
    v.rejected = impl_->rejected;
    v.disk = impl_->disk;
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
double Mission::receive_bias(std::string_view id, double utc) const {
    const auto* t = target(id);
    if (!t) return 0;
    const auto* fit = impl_->active(t->norad, utc);
    return fit && fit->reference_hz == t->frequency_hz ? fit->bias_hz : 0.;
}
bool Mission::prediction_valid(int id, double from, double through) const {
    if (!(from >= 0 && through >= from && through < 253402300800.)) return false;
    if (const auto* active = impl_->active(id, from))
        return satellite::observed_current(id, active->verified, through);
    if (const auto phase = correction(id, from)) return phase->current(through);
    const auto parent = orbit(id);
    return parent && from >= parent->epoch_utc() - 7*86400. && through < parent->epoch_utc() + 7*86400.;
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
        const auto retired = impl_->rejected.find(norad);
        if (it != source->end() && it->second.current(utc) &&
            (retired == impl_->rejected.end() || it->second.reference_utc > retired->second) &&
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
    result.corrected = result.observed || adjustment.has_value();
    result.valid_until_utc = model ? model->verified + satellite::observed_lifetime(r->norad)
        : adjustment ? adjustment->reference_utc + satellite::Adjustment::lifetime
                     : orbit.epoch_utc() + 7*86400.;
    result.look = satellite::adjusted_position(orbit, utc, impl_->site, adjustment.value_or(satellite::Adjustment{}));
    if (result.look) {
        result.tuning = doppler_tuning(*r, result.look->range_rate_km_s);
        const auto bias = receive_bias(id, utc);
        result.tuning->downlink_hz += bias;
        result.tuning->downlink_offset_hz += bias;
    }
    horizon = std::min(horizon, satellite::pass_forecast_seconds);
    auto cached = impl_->forecasts.find(r->norad);
    const auto a = adjustment.value_or(satellite::Adjustment{});
    if (cached == impl_->forecasts.end() || utc < cached->second.since || utc - cached->second.since >= 30 ||
        minimum != cached->second.minimum || horizon != cached->second.horizon || a != cached->second.adjustment ||
        cached->second.verified != (model ? model->verified : 0.)) {
        const auto span = model ? std::min(horizon, result.valid_until_utc - utc) : horizon;
        auto passes = satellite::predict_passes(orbit, impl_->site, utc, span, a, minimum);
        if (model && span < horizon) {
            for (auto& pass : passes) pass.end_utc = std::min(pass.end_utc, result.valid_until_utc);
            auto future = satellite::predict_passes(found->second, impl_->site, result.valid_until_utc,
                horizon - span, correction(r->norad, result.valid_until_utc).value_or(satellite::Adjustment{}), minimum);
            for (auto pass : future) {
                pass.start_utc = std::max(pass.start_utc, result.valid_until_utc);
                passes.push_back(pass);
            }
        }
        cached = impl_->forecasts.insert_or_assign(r->norad,
            Impl::CachedPasses{utc, minimum, horizon, a, std::move(passes), model ? model->verified : 0.}).first;
    }
    result.passes = cached->second.passes;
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
        const auto o = tracking_orbit(t.norad, utc);
        if (!o) continue;
        const auto p = satellite::adjusted_position(*o, utc, impl_->site,
            correction(t.norad, utc).value_or(satellite::Adjustment{}));
        if (!p || p->elevation_deg < minimum) continue;
        result.push_back({t, *p, t.frequency_hz * (1. - p->range_rate_km_s / light_km_s), p->elevation_deg < center});
    }
    return result;
}
bool Mission::ambiguous(const AcquisitionTarget& t, double time, double rf) const {
    if (fm_reference(t)) {
        // The VHF packet channel is shared. A dial selection is not an
        // identity measurement. Reject a hit fitting another visible relay.
        for (const auto& r : relay_catalog) {
            if (r.norad == t.norad || r.downlink_hz != t.frequency_hz) continue;
            const auto other = tracking_orbit(r.norad, time);
            if (!other) continue;
            const auto phase = correction(r.norad, time);
            const auto rival = satellite::adjusted_position(*other, time, impl_->site,
                phase.value_or(satellite::Adjustment{}));
            // A stale co-channel rival may be displaced by the same amount
            // as the source being acquired, even when our own model is fresh.
            const double radius = stale_fm(t, *other, time, phase.has_value()) ? stale_fm_reach : 1000.;
            if (rival && rival->elevation_deg >= 0 && std::abs(rf -
                r.downlink_hz * (1. - rival->range_rate_km_s / light_km_s)) <= radius) return true;
        }
    }
    return false;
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
    const auto o = tracking_orbit(t->norad, time);
    if (!o || (!t->direct_reference && !fm_reference(*t))) return result;
    if (fm_reference(*t) && !observation.physical_audio_hz) return result;
    if ((observation.physical_audio_hz && !std::isfinite(*observation.physical_audio_hz)) ||
        (observation.peak_db && !std::isfinite(*observation.peak_db))) return result;
    const auto phase = correction(t->norad, time);
    const auto p = satellite::adjusted_position(*o, time, impl_->site,
        phase.value_or(satellite::Adjustment{}));
    const bool stale = stale_fm(*t, *o, time, phase.has_value());
    if (!p || p->elevation_deg < 0 || !direct_sample(*t, *p, rf, stale)) return result;
    if (ambiguous(*t, time, rf)) return result;
    auto& d = *impl_;
    auto& e = d.evidence.try_emplace(std::string(t->id), t->norad, t->frequency_hz).first->second;
    if (time <= e.last) return result;
    const double predicted = t->frequency_hz * (1. - p->range_rate_km_s / light_km_s);
    const auto trial = e.arc.predict(*o, d.site, time, t->frequency_hz, rf, predicted, stale);
    if (!trial) return result;
    if (trial->restart) {
        e.track.reset();
        e.pending.clear();
    }
    e.last = time;
    result.motion = e.track.observe(time, rf, trial->hz, false, observation.physical_audio_hz, observation.peak_db);
    if (!e.arc.shift) result.receive_bias_hz = e.track.bias(time);
    while (!e.pending.empty() && (time - e.pending.front().utc > 90. || e.pending.size() >= 192))
        e.pending.pop_front();
    if (result.motion == satellite::BeaconTrack::Motion::provisional)
        e.pending.push_back({time, rf, rf - trial->hz});
    if (result.motion != satellite::BeaconTrack::Motion::moving || e.track.disputed(time) || !d.receiver_tag)
        return result;
    const auto& parent = d.orbits.at(t->norad);
    // Include early, compatible bursts only after the moving arc is
    // confirmed. In particular, three separated packets need not become
    // just the last sample. Never replace the absolute RF by a centered RF.
    satellite::Recovery::Fit fit;
    const auto add = [&](double utc, double hz) {
        // Onset samples are live. seed() marks a restored holdout as
        // previously used and would silently suppress a late first fit.
        auto job = e.recovery.prepare(parent, d.site, t->frequency_hz, utc, hz, correction(t->norad, utc), 5);
        if (job) fit = std::move(job);
    };
    if (e.track.onset()) {
        for (const auto& hit : e.pending) {
            // The tracker's onset marks only the last ten seconds. A
            // keyed reference can have several silent intervals in the
            // same confirmed 90-second arc. Retain its agreeing hits.
            if (time - hit.utc >= 4. &&
                std::abs(hit.residual - (rf - trial->hz)) <= 12.)
                add(hit.utc, hit.rf);
        }
    }
    e.pending.clear();
    if (auto* active = d.active(t->norad, time); active &&
        active->reference_hz == t->frequency_hz && time - active->verified > 1800.) {
        const auto check = d.checks[t->norad].observe(active->verified, o->period_seconds(), time, rf,
                                                       rf - predicted - active->bias_hz);
        if (check == satellite::OrbitCheck::Result::retire) {
            d.rejected[t->norad] = active->verified;
            d.withdrawals.insert(t->norad);
            d.unpublished.erase(t->norad);
            d.observed.erase(t->norad);
            d.corrections.erase(t->norad);
            d.invalidate(t->norad);
            e.track.reset();
            return result;
        }
        if (check == satellite::OrbitCheck::Result::renew) {
            d.observed.at(t->norad).verified = time;
            d.unpublished.insert(t->norad);
            d.invalidate(t->norad);
            result.validated = true;
        }
    }
    add(time, rf);
    const auto saved = e.recovery.samples();
    if (saved != e.samples) d.learning_dirty = true;
    e.samples = saved;
    if (!fit || d.job.valid()) return result;
    result.fit_attempted = true;
    // One independent, bounded fit. Refine the operational orbit, but
    // always bind both measurements and eventual publication to the
    // original parent. Never mix different transmitter intercepts.
    auto work = [r = Impl::Result{t->norad, d.generation[t->norad], time, t->frequency_hz,
                                  t->direct_reference, {}, {}},
                 fit = std::move(fit), initial = *o, site = d.site,
                 arcs = e.recovery.samples(satellite::Recovery::History::complete)]() mutable {
        const bool confirm = r.utc - initial.epoch_utc() >= 6. * 86400.;
        r.model = satellite::fitting::refresh_orbit(initial, site, r.hz, arcs, {}, nullptr, nullptr, confirm);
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
        const auto it = impl_->evidence.find(t.id);
        if (it == impl_->evidence.end() || it->second.samples.empty()) continue;
        const double utc = it->second.samples.back().first;
        if (!latest || utc > *latest) latest = utc;
    }
    return latest;
}
void Mission::reset_observation_clock() {
    auto& d = *impl_;
    // An outstanding numerical fit owns a frozen copy of the previous
    // samples. Invalidate its generation, without blocking the capture owner.
    for (const auto& [id, orbit] : d.orbits) d.invalidate(id);
    d.evidence.clear();
    d.learning_dirty = false;
}

void Mission::save_learning(const std::filesystem::path& file) const {
    if (!satellite::local_path(file)) throw std::invalid_argument("Tunnel learning must use a local file");
    if (!impl_->receiver_tag) throw std::invalid_argument("Tunnel learning needs a receiver binding");
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(std::numeric_limits<double>::max_digits10);
    out << "DATAPUMP-TUNNEL-OBSERVATIONS 1\n" << impl_->receiver_tag << ' ' << impl_->site.latitude_deg << ' '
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
    impl_->learning_dirty = false;
}
std::filesystem::path Mission::save_learning(const std::filesystem::path& directory, double utc) const {
    valid_utc(utc);
    if (!satellite::local_path(directory)) throw std::invalid_argument("Tunnel observations need a local directory");
    using namespace std::chrono;
    const auto whole = static_cast<std::int64_t>(std::floor(utc));
    const auto day = floor<days>(sys_seconds{seconds{whole}});
    const auto date = year_month_day{day};
    const auto clock = hh_mm_ss{sys_seconds{seconds{whole}} - day};
    std::ostringstream prefix;
    prefix << std::setfill('0') << std::setw(4) << int(date.year()) << '-' << std::setw(2) << unsigned(date.month())
        << '-' << std::setw(2) << unsigned(date.day()) << '-' << std::setw(2) << clock.hours().count()
        << '_' << std::setw(2) << clock.minutes().count();
    std::filesystem::create_directories(directory);
    auto& d = *impl_;
    const auto scope = d.context();
    // Each spacecraft gets an independent checked pair. Neither raw bursts
    // nor a phase-only fit can be mistaken for new mean elements.
    for (const int id : d.withdrawals) {
        if (satellite::observed_current(id, d.rejected.at(id), utc))
            d.store.reject(directory, scope, id, d.rejected.at(id), utc);
    }
    d.withdrawals.clear();
    for (const int id : d.unpublished) {
        if (const auto* model = d.active(id, utc))
            d.store.save(directory, scope, {{id, *model}}, utc);
    }
    d.unpublished.clear();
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
    if (!std::getline(in, line) || line != "DATAPUMP-TUNNEL-OBSERVATIONS 1")
        throw std::invalid_argument("Invalid Tunnel observation version");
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
        // the original coherent contributors to each confirmed 90 s arc.
        satellite::BeaconTrack screen(t->norad, t->frequency_hz);
        AcquisitionArc arc;
        std::size_t first = 0;
        std::vector<bool> accepted(samples.size(), false);
        std::vector<double> residual(samples.size(), std::numeric_limits<double>::infinity());
        const auto& model = impl_->observed.contains(t->norad) ?
            impl_->observed.at(t->norad).orbit : impl_->orbits.at(t->norad);
        for (std::size_t i = 0; i < samples.size(); ++i) {
            const auto [utc, rf] = samples[i];
            const auto phase = correction(t->norad, utc);
            const auto p = satellite::adjusted_position(model, utc, impl_->site,
                phase.value_or(satellite::Adjustment{}));
            const bool stale = stale_fm(*t, model, utc, phase.has_value());
            if (!p || p->elevation_deg < 0 || !direct_sample(*t, *p, rf, stale) || ambiguous(*t, utc, rf))
                continue;
            const double predicted = t->frequency_hz * (1. - p->range_rate_km_s / light_km_s);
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
            if (!p || p->elevation_deg < 0) continue;
            // A restart must not present old validation passes again,
            // especially after a shared fit was withdrawn. New live data
            // are needed to qualify a fresh trajectory.
            evidence.recovery.seed(o, impl_->site, t->frequency_hz, utc, rf);
            evidence.samples = evidence.recovery.samples();
            evidence.last = utc;
            const auto trial = evidence.arc.predict(model, impl_->site, utc, t->frequency_hz, rf,
                t->frequency_hz * (1. - p->range_rate_km_s / light_km_s),
                stale_fm(*t, model, utc, phase.has_value()));
            if (trial) {
                if (trial->restart) evidence.track.reset();
                evidence.track.observe(utc, rf, trial->hz);
            }
            ++count;
        }
        evidence.track.recheck_saved_arc();
    }
    if (!incremental) impl_->learning_dirty = false;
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
        impl_->evidence.insert_or_assign(id, std::move(evidence));
    }
    return count;
}
bool Mission::learning_changed() const { return impl_->learning_dirty || !impl_->unpublished.empty() || !impl_->withdrawals.empty(); }

} // namespace datapump::tunnel
