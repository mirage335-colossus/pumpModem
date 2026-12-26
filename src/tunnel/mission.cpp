#include "datapump/tunnel/mission.hpp"

#include "datapump/satellite/gp.hpp"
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
                      "Intermittent relay carrier; receive centering only, never a stable orbit reference."},
    AcquisitionTarget{"iss-uhf", "ISS UHF packet carrier", 25544, 437825000, false,
                      "Intermittent alternate ARISS carrier; verify the active service."},
    AcquisitionTarget{"sonate-2", "SONATE-2 APRS carrier", 59112, 145825000, false,
                      "Only during announced activation; relay carrier supplies receive centering only."},
    AcquisitionTarget{"sonate-cw", "SONATE-2 CW beacon", 59112, 145840000, true,
                      "Sporadic CW beacon, not a continuously available reference; require measured Doppler motion and later passes."},
    AcquisitionTarget{"ao-129", "AO-129 GMSK carrier", 101098, 435900000, false,
                      "Numeric carrier observation only; no CCSDS or packet decoding is performed."},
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
bool direct_sample(const AcquisitionTarget& t, const Position& p, double rf) {
    const double q = 1. - p.range_rate_km_s / light_km_s;
    if (!satellite::beacon_candidate(t.norad, t.frequency_hz, rf, q, false)) return false;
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
        satellite::Recovery recovery;
        // Accepted observations only, at most 96 per reference, separated by
        // at least four seconds. Their original UTC and absolute RF survive save.
        std::vector<std::pair<double, double>> samples;
        double last = -1;
        Evidence(int norad, double frequency) : track(norad, frequency) {}
    };
    struct CachedPasses {
        double since, minimum, horizon;
        satellite::Adjustment adjustment;
        std::vector<Pass> passes;
    };
    Site site{};
    std::uint64_t receiver_tag = 0;
    std::map<int, Elements> elements = fallback_elements();
    std::map<int, satellite::Orbit> orbits;
    std::map<std::string, Evidence, std::less<>> evidence;
    std::map<int, satellite::Adjustment> corrections;
    mutable std::map<int, CachedPasses> forecasts;
    std::vector<std::string> warnings;
    mutable bool learning_dirty = false;

    Impl() {
        for (const auto& [id, e] : elements) if (known(id)) orbits.emplace(id, satellite::Orbit(e));
    }
    void clear_learning() {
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
        corrections.erase(id);
        forecasts.erase(id);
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
int Mission::reload(const std::filesystem::path& directory) {
    const auto data = satellite::load_latest(directory, fallback_elements());
    impl_->warnings = data.warnings;
    const int count = impl_->merge(data.elements);
    // Existing ISS/direct-reference learning remains usable only with its
    // exact shared parent, station and receiver context.
    if (impl_->receiver_tag && data.receiver_tag == impl_->receiver_tag && data.site == impl_->site) {
        for (const auto& [id, a] : data.adjustments) {
            const auto found = data.elements.find(id);
            if (!known(id) || found == data.elements.end() || impl_->elements.at(id) != found->second) continue;
            const auto old = impl_->corrections.find(id);
            if (old == impl_->corrections.end() || old->second.reference_utc < a.reference_utc) {
                impl_->corrections.insert_or_assign(id, a);
                impl_->forecasts.erase(id);
            }
        }
    }
    return count;
}
const std::vector<std::string>& Mission::warnings() const { return impl_->warnings; }
satellite::OrbitalFiles Mission::export_elements() const {
    std::map<int, Elements> selected;
    for (const auto& r : relay_catalog) selected.insert_or_assign(r.norad, impl_->elements.at(r.norad));
    return satellite::orbital_files(selected, false);
}
std::optional<satellite::Adjustment> Mission::correction(int norad, double utc) const {
    const auto it = impl_->corrections.find(norad);
    return it != impl_->corrections.end() && it->second.current(utc) ? std::optional{it->second} : std::nullopt;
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
    const auto& orbit = found->second;
    result.element_age_days = (utc - orbit.epoch_utc()) / 86400.;
    const auto adjustment = correction(r->norad, utc);
    result.corrected = adjustment.has_value();
    result.look = satellite::adjusted_position(orbit, utc, impl_->site, adjustment.value_or(satellite::Adjustment{}));
    if (result.look) result.tuning = doppler_tuning(*r, result.look->range_rate_km_s);
    horizon = std::min(horizon, satellite::pass_forecast_seconds);
    auto cached = impl_->forecasts.find(r->norad);
    const auto a = adjustment.value_or(satellite::Adjustment{});
    if (cached == impl_->forecasts.end() || utc < cached->second.since || utc - cached->second.since >= 30 ||
        minimum != cached->second.minimum || horizon != cached->second.horizon || a != cached->second.adjustment) {
        auto passes = satellite::predict_passes(orbit, impl_->site, utc, horizon, a, minimum);
        cached = impl_->forecasts.insert_or_assign(r->norad,
            Impl::CachedPasses{utc, minimum, horizon, a, std::move(passes)}).first;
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
        const auto o = orbit(r.norad);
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
        const auto o = orbit(t.norad);
        if (!o) continue;
        const auto p = satellite::adjusted_position(*o, utc, impl_->site,
            correction(t.norad, utc).value_or(satellite::Adjustment{}));
        if (!p || p->elevation_deg < minimum) continue;
        result.push_back({t, *p, t.frequency_hz * (1. - p->range_rate_km_s / light_km_s), p->elevation_deg < center});
    }
    return result;
}
MaintenanceResult Mission::observe(const Observation& observation) {
    MaintenanceResult result;
    valid_utc(observation.utc);
    const auto* t = target(observation.target_id);
    if (!t || !std::isfinite(observation.received_rf_hz) || observation.received_rf_hz < 1.e6 ||
        observation.received_rf_hz > 1.e11 ||
        std::abs(observation.received_rf_hz - t->frequency_hz) > t->frequency_hz * 100.e-6 + 5000.)
        return result;
    const auto o = orbit(t->norad);
    if (!o) return result;
    const auto p = o->at(observation.utc, impl_->site);
    if (!p || p->elevation_deg < 0 || (t->direct_reference && !direct_sample(*t, *p, observation.received_rf_hz))) return result;
    auto [it, inserted] = impl_->evidence.try_emplace(std::string(t->id), t->norad, t->frequency_hz);
    auto& evidence = it->second;
    // A time reversal or duplicate callback must not manufacture evidence.
    if (observation.utc <= evidence.last) return result;
    evidence.last = observation.utc;
    const double predicted = t->frequency_hz * (1. - p->range_rate_km_s / light_km_s);
    result.motion = evidence.track.observe(observation.utc, observation.received_rf_hz, predicted, false,
        observation.physical_audio_hz, observation.peak_db);
    result.receive_bias_hz = evidence.track.bias(observation.utc);
    if (result.motion != satellite::BeaconTrack::Motion::moving || !impl_->receiver_tag || !t->direct_reference)
        return result;
    const auto old = correction(t->norad, observation.utc);
    auto fit = evidence.recovery.prepare(*o, impl_->site, t->frequency_hz, observation.utc,
                                         observation.received_rf_hz, old, 0);
    const auto saved = evidence.recovery.samples();
    if (saved != evidence.samples) impl_->learning_dirty = true;
    evidence.samples = saved;
    if (fit) {
        result.fit_attempted = true;
        const auto checked = fit();
        impl_->forecasts.erase(t->norad);
        if (checked) {
            impl_->corrections.insert_or_assign(t->norad, *checked);
            result.validated = true;
        } else impl_->corrections.erase(t->norad);
    }
    return result;
}
std::size_t Mission::observation_count(std::string_view id) const {
    const auto it = impl_->evidence.find(id);
    return it == impl_->evidence.end() ? 0 : it->second.samples.size();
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
        if (!t.direct_reference) continue;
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
        if (!t || !t->direct_reference || in.get() != '\n')
            throw std::invalid_argument("Unknown Tunnel direct reference");
        std::string gp(size, '\0');
        in.read(gp.data(), static_cast<std::streamsize>(size));
        if (!in) throw std::invalid_argument("Incomplete Tunnel parent elements");
        const auto parent = satellite::parse_gp_kvn(gp);
        if (parent.size() != 1 || !parent.contains(t->norad) ||
            satellite::Orbit(parent.at(t->norad)).gp() != impl_->orbits.at(t->norad).gp())
            throw std::invalid_argument("Tunnel observation parent differs");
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
            const auto position = impl_->orbits.at(t->norad).at(utc, impl_->site);
            if (!position || position->elevation_deg < 0 || !direct_sample(*t, *position, rf))
                throw std::invalid_argument("Tunnel measurement outside direct reference window");
            previous_utc = utc;
            if (utc <= as_of) samples.emplace_back(utc, rf);
        }
        // Files are local numeric evidence, not a claim that the physical
        // carrier moved. Reconstruct motion screening before fitting. Mark
        // the original coherent contributors to each confirmed 90 s arc.
        satellite::BeaconTrack screen(t->norad, t->frequency_hz);
        std::vector<bool> accepted(samples.size(), false);
        std::vector<double> residual;
        for (std::size_t i = 0; i < samples.size(); ++i) {
            const auto [utc, rf] = samples[i];
            const auto p = impl_->orbits.at(t->norad).at(utc, impl_->site);
            const double predicted = t->frequency_hz * (1. - p->range_rate_km_s / light_km_s);
            residual.push_back(rf - predicted);
            if (screen.observe(utc, rf, predicted) == satellite::BeaconTrack::Motion::moving) {
                for (std::size_t j = i + 1; j-- > 0;) {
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
    // Reconstruct through the actual native fitter. No serialized claim of
    // validity or correction is trusted, and a failed parse changes nothing.
    std::size_t count = 0;
    for (const auto& [id, samples] : restored) {
        impl_->evidence.erase(id);
        const auto* t = target(id);
        impl_->corrections.erase(t->norad);
        impl_->forecasts.erase(t->norad);
        auto [it, inserted] = impl_->evidence.try_emplace(id, t->norad, t->frequency_hz);
        auto& evidence = it->second;
        for (auto [utc, rf] : samples) {
            const auto& o = impl_->orbits.at(t->norad);
            const auto p = o.at(utc, impl_->site);
            if (!p || p->elevation_deg < 0) continue;
            // Saved samples were motion-screened at collection; replay still
            // needs independent geometric passes and a held-out fit.
            auto fit = evidence.recovery.prepare(o, impl_->site, t->frequency_hz, utc, rf, correction(t->norad, utc), 0);
            if (fit) {
                const auto checked = fit();
                if (checked) impl_->corrections.insert_or_assign(t->norad, *checked);
                else impl_->corrections.erase(t->norad);
            }
            evidence.samples = evidence.recovery.samples();
            evidence.last = utc;
            evidence.track.observe(utc, rf, t->frequency_hz * (1. - p->range_rate_km_s / light_km_s));
            ++count;
        }
        evidence.track.recheck_saved_arc();
    }
    impl_->learning_dirty = false;
    return count;
}
std::size_t Mission::load_learning_directory(const std::filesystem::path& directory, double as_of) {
    if (!satellite::local_path(directory)) throw std::invalid_argument("Tunnel observations need a local directory");
    std::error_code ec;
    if (!std::filesystem::exists(directory, ec)) {
        if (ec) throw std::filesystem::filesystem_error("Inspect Tunnel observations", directory, ec);
        return 0;
    }
    std::vector<std::pair<std::pair<std::string, unsigned>, std::filesystem::path>> files;
    for (const auto& entry : std::filesystem::directory_iterator(directory)) {
        const auto key = learning_key(entry.path().filename().string());
        if (!key) continue;
        if (files.size() >= 4096) throw std::invalid_argument("Too many Tunnel observation events");
        files.emplace_back(*key, entry.path());
    }
    std::ranges::sort(files, std::greater<>{});
    for (const auto& [key, file] : files) {
        try { return load_learning(file, as_of); }
        catch (const std::exception& e) {
            if (impl_->warnings.size() < 32) impl_->warnings.push_back("Skipped " + file.filename().string() + ": " + e.what());
        }
    }
    return 0;
}
bool Mission::learning_changed() const { return impl_->learning_dirty; }

} // namespace datapump::tunnel
