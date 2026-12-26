#include "datapump/satellite/storage.hpp"
#include "datapump/satellite/observation_exchange.hpp"
#include "datapump/satellite/downlink.hpp"
#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/orbital_files.hpp"
#include "datapump/satellite/region.hpp"
#include <openssl/evp.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <numbers>
#include <ranges>
#include <set>
#include <span>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <tuple>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace datapump::satellite {
namespace {
constexpr std::size_t max_bytes = max_orbit_bytes;
constexpr std::size_t max_records = max_orbit_records;
constexpr std::size_t max_samples = 96;
constexpr std::size_t max_relay_samples = 9 * 32;
constexpr std::size_t max_relay_total = 8192;
constexpr std::string_view magic = "DATAPUMP-SATELLITES 1";
constexpr std::string_view station_magic = "DATAPUMP-STATION 1";
constexpr std::string_view legacy_learning_magic = "DATAPUMP-LEARNING 1";
constexpr std::string_view learning_magic = "DATAPUMP-LEARNING 2";
enum class Event { elements, station, learning };

[[noreturn]] void invalid(const char* message) {
    throw std::invalid_argument(message);
}

std::string_view trim(std::string_view s) {
    const auto first = s.find_first_not_of(" \t\r");
    if (first == s.npos) return {};
    return s.substr(first, s.find_last_not_of(" \t\r") - first + 1);
}

std::vector<std::string_view> lines(std::string_view text) {
    if (text.size() > max_bytes || text.find('\0') != text.npos)
        invalid("Satellite file is too large or contains NUL bytes");
    std::vector<std::string_view> result;
    while (!text.empty()) {
        if (result.size() > max_records * 4) invalid("Too many satellite file lines");
        const auto n = text.find('\n');
        auto line = text.substr(0, n);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        result.push_back(line);
        if (n == text.npos) break;
        text.remove_prefix(n + 1);
    }
    return result;
}

void validate_site(const Site& s) {
    if (!std::isfinite(s.latitude_deg) || !std::isfinite(s.longitude_deg) ||
        !std::isfinite(s.altitude_m) || std::abs(s.latitude_deg) > 90 ||
        std::abs(s.longitude_deg) > 180 || s.altitude_m < -1000 ||
        s.altitude_m > 100000)
        invalid("Invalid ground station coordinates");
}

bool valid_radius(unsigned radius) {
    return radius == 0 || std::find(region_miles.begin(), region_miles.end(), radius) != region_miles.end();
}

void validate_adjustment(const Adjustment& a) {
    if (!std::isfinite(a.shift_seconds) || !std::isfinite(a.rate) ||
        !std::isfinite(a.reference_utc) || a.reference_utc < 0 || a.reference_utc >= 253402300800. ||
        std::abs(a.shift_seconds) > 86400 ||
        std::abs(a.rate) > 0.003)
        invalid("Invalid satellite adjustment");
}

bool same_site(const Site& a, const Site& b) {
    return a.latitude_deg == b.latitude_deg && a.longitude_deg == b.longitude_deg &&
        a.altitude_m == b.altitude_m;
}

std::string radius_line(unsigned radius) {
    return "RADIUS " + (radius ? std::to_string(radius) : "exact");
}

// Stream extraction into an unsigned integer accepts a leading minus.
std::uint64_t receiver_tag_value(const std::string& token) {
    std::uint64_t value = 0;
    const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), value);
    if (error != std::errc{} || end != token.data() + token.size() || !value)
        invalid("Invalid satellite receiver tag");
    return value;
}

// A snapshot may predate the independent receiver record. Infer its
// binding from tagged peaks when possible, and reject contradictory tags.
std::uint64_t effective_receiver_tag(const Predictions& p) {
    auto tag = p.receiver_tag;
    for (const auto& [id, samples] : p.observations) {
        (void)id;
        for (const auto& sample : samples) {
            if (!sample.receiver_tag) continue;
            if (tag && tag != sample.receiver_tag)
                invalid("Conflicting satellite receiver contexts");
            tag = sample.receiver_tag;
        }
    }
    return tag;
}

bool has_learned_data(const Predictions& p) {
    return !p.adjustments.empty() || !p.observations.empty() || !p.relay_observations.empty();
}

// Numeric orbit and direct-beacon calibration is eligible for prediction
// files. The local receiver binding preserves calibration applicability.
// Relayed traffic contains details about other stations and remains in memory,
// including when prediction saving is explicitly enabled.
Predictions prediction_file_data(const Predictions& source) {
    Predictions result=source;
    result.relay_observations.clear();
    result.validations.clear();
    return result;
}

void clear_station_learning(Predictions& p) {
    p.validations.clear();
    p.adjustments.clear();
    p.observations.clear();
    p.relay_observations.clear();
    p.receiver_tag = 0;
}

bool direct_beacon(int id, double frequency) {
    const auto modes = catalog();
    return std::any_of(modes.begin(), modes.end(), [&](const Mode& m) {
        return m.norad == id && m.beacon_hz == frequency && direct_carrier(m);
    });
}

Site parse_site_line(std::string_view line) {
    std::istringstream in{std::string(line)};
    in.imbue(std::locale::classic());
    std::string tag, extra;
    Site s{};
    if (!(in >> tag >> s.latitude_deg >> s.longitude_deg >> s.altitude_m) ||
        tag != "SITE" || (in >> extra)) invalid("Invalid snapshot site");
    validate_site(s);
    return s;
}

void validate_samples(int id, const std::vector<BeaconSample>& samples) {
    if (samples.empty() || samples.size() > max_samples)
        invalid("Invalid satellite observation count");
    double previous = -1;
    const auto modes = catalog();
    for (const auto& sample : samples) {
        const bool known_beacon = std::any_of(modes.begin(), modes.end(), [&](const Mode& m) {
            return m.norad == id && m.beacon_hz >= 1000000 &&
                m.beacon_hz == sample.beacon_hz;
        });
        if (!known_beacon || (sample.receiver_tag && !direct_beacon(id, sample.beacon_hz)) ||
            !std::isfinite(sample.utc) || sample.utc < 0 ||
            sample.utc >= 253402300800.0 || sample.utc <= previous ||
            !plausible_beacon_sample(id,sample.beacon_hz,sample.received_rf_hz))
            invalid("Invalid or unordered satellite beacon observation");
        previous = sample.utc;
    }
}

using RelayKey = std::pair<int,std::int64_t>;
void validate_relay(RelayKey key, const std::vector<RelayObservation>& samples) {
    const auto modes = catalog();
    const auto mode = std::find_if(modes.begin(), modes.end(), [&](const Mode& m) {
        return m.norad == key.first && !m.receive_only() &&
            std::isfinite(m.downlink_hz) && m.downlink_hz == double(key.second);
    });
    if (mode == modes.end() || samples.empty() || samples.size() > max_relay_samples)
        invalid("Invalid satellite relay observation count or mode");
    double previous = 0;
    std::set<std::tuple<double,std::uint32_t,int>> seen;
    for (const auto& r : samples) {
        if (!std::isfinite(r.utc) || r.utc <= 0 || r.utc >= 253402300800. ||
            r.utc < previous || !std::isfinite(r.rf_drift_hz_s) ||
            std::abs(r.rf_drift_hz_s) > 1000 ||
            !std::isfinite(r.uncertainty_hz_s) || r.uncertainty_hz_s <= 0 ||
            r.uncertainty_hz_s > .20 || !r.caller ||
            (r.kind != Detection::ft4 && r.kind != Detection::ft8) ||
            !seen.emplace(r.utc,r.caller,int(r.kind)).second)
            invalid("Invalid or unordered satellite relay observation");
        if (r.qth && (!std::isfinite(r.qth->latitude_deg) ||
            !std::isfinite(r.qth->longitude_deg) || std::abs(r.qth->latitude_deg) > 90 ||
            std::abs(r.qth->longitude_deg) > 180 || r.qth->altitude_m != 0))
            invalid("Invalid satellite relay grid");
        // Receive RF includes the local Doppler shift and tuning error.
        if (r.rf_hz && !blind_downlink(*mode,1000).contains(*r.rf_hz))
            invalid("Invalid satellite relay RF");
        previous = r.utc;
    }
}

int validated_id(std::string_view a, std::string_view b) {
    if (a.size() != 69 || b.size() != 69)
        invalid("TLE lines must each contain exactly 69 characters");
    return Orbit(a, b).norad();
}

// Preserve v2 fingerprints for ordinary TLEs. Higher precision parents use
// the complete numeric revision. Two such parents may have identical TLEs.
// No imported name, label or orbital text is written to the learning file.
std::string parent_fingerprint(const Elements& e) {
    if (e.line1.size()!=69 || e.line2.size()!=69) invalid("Invalid prediction parent length");
    const auto lines=e.precise ? gp_kvn(*e.precise) : e.line1+e.line2;
    std::array<unsigned char,32> digest{};
    unsigned size=0;
    if (EVP_Digest(lines.data(),lines.size(),digest.data(),&size,EVP_sha256(),nullptr)!=1 ||
        size!=digest.size()) invalid("Cannot identify prediction parent");
    constexpr std::string_view hex="0123456789abcdef";
    std::string result;
    result.reserve(64);
    for (auto byte : digest) {
        result+=hex[byte>>4];
        result+=hex[byte&15];
    }
    return result;
}

struct Snapshot {
    Event kind;
    Predictions data;
    bool compatible=true;
};

// Read and validate the entire event before changing any live prediction.
Snapshot parse_snapshot(std::string_view text, const Predictions& published) {
    const auto ls = lines(text);
    if (ls.size() < 3) invalid("Incomplete satellite file");
    Snapshot snapshot;
    auto& kind=snapshot.kind;
    const bool fingerprinted=ls.front()==learning_magic;
    if (ls.front() == magic) kind = Event::elements;
    else if (ls.front() == station_magic) kind = Event::station;
    else if (fingerprinted || ls.front()==legacy_learning_magic) kind = Event::learning;
    else invalid("Unknown satellite snapshot format");
    auto& p=snapshot.data;
    std::map<int,std::string> parents;
    const auto has_parent=[&](int id) {
        return fingerprinted ? parents.contains(id) : p.elements.contains(id);
    };
    bool site_seen = false, radius_seen = false, receiver_seen = false, ended = false;
    std::size_t relay_total = 0;
    for (std::size_t i = 1; i < ls.size(); ++i) {
        if (ended) {
            if (!trim(ls[i]).empty()) invalid("Data after snapshot terminator");
            continue;
        }
        std::istringstream in{std::string(ls[i])};
        in.imbue(std::locale::classic());
        std::string tag, extra;
        in >> tag;
        if (tag == "END") {
            if (in >> extra) invalid("Invalid snapshot terminator");
            ended = true;
        } else if (tag == "SITE") {
            Site s{};
            if (site_seen || !(in >> s.latitude_deg >> s.longitude_deg >> s.altitude_m) ||
                (in >> extra)) invalid("Invalid snapshot site");
            validate_site(s);
            p.site = s;
            site_seen = true;
        } else if (tag == "RECEIVER") {
            std::string value;
            if (receiver_seen || !(in >> value) || (in >> extra))
                invalid("Invalid or duplicate satellite receiver context");
            p.receiver_tag = receiver_tag_value(value);
            receiver_seen = true;
        } else if (tag == "RADIUS") {
            // Read the exact decimal spelling. Unsigned stream extraction
            // accepts negative values and can wrap them into a valid radius.
            std::string value;
            if (radius_seen || !(in >> value) || (in >> extra))
                invalid("Invalid or duplicate station radius");
            unsigned radius = 0;
            // A deliberately selected point must be distinguishable from
            // an invalid zero in a legacy file.
            if (value != "exact") for (char c : value) {
                if (c < '0' || c > '9' || radius > 500)
                    invalid("Invalid station radius");
                radius = radius * 10 + static_cast<unsigned>(c - '0');
            }
            if ((!radius && value != "exact") || !valid_radius(radius)) invalid("Invalid station radius");
            p.radius_miles = radius;
            radius_seen = true;
        } else if (fingerprinted && tag == "PARENT") {
            int id = 0;
            std::string digest;
            if (!(in >> id >> digest) || (in >> extra) || id<=0 || id>339999 ||
                digest.size()!=64 || digest.find_first_not_of("0123456789abcdef")!=digest.npos ||
                parents.size()>=max_records || !parents.emplace(id,std::move(digest)).second)
                invalid("Invalid or duplicate satellite parent fingerprint");
        } else if ((kind == Event::elements && tag == "TLE") ||
                   (kind == Event::learning && tag == "PARENT")) {
            int id = 0;
            if (!(in >> id) || (in >> extra) || i + 2 >= ls.size())
                invalid("Invalid snapshot TLE record");
            const auto a = ls[++i], b = ls[++i];
            if (validated_id(a, b) != id || p.elements.contains(id))
                invalid("Mismatched or duplicate satellite ID");
            if (p.elements.size() >= max_records) invalid("Too many satellite records");
            p.elements.emplace(id, Elements{std::string(a), std::string(b)});
        } else if (tag == "ADJUST") {
            int id = 0;
            Adjustment a{};
            if (!(in >> id >> a.shift_seconds >> a.rate >> a.reference_utc) ||
                (in >> extra) || p.adjustments.contains(id) ||
                p.adjustments.size() >= max_records)
                invalid("Invalid or duplicate satellite adjustment");
            validate_adjustment(a);
            p.adjustments.emplace(id, a);
        } else if (!fingerprinted && tag == "RELAYCTX") {
            int id = 0;
            std::int64_t downlink = 0;
            if (!(in >> id >> downlink) || (in >> extra) || !p.site || !radius_seen ||
                !p.elements.contains(id) || p.relay_observations.contains({id, downlink}) ||
                i + 4 >= ls.size())
                invalid("Invalid satellite relay context");
            const auto& e = p.elements.at(id);
            if (ls[++i] != e.line1 || ls[++i] != e.line2 ||
                !same_site(parse_site_line(ls[++i]), *p.site) ||
                ls[++i] != radius_line(p.radius_miles))
                invalid("Satellite relay context does not match TLE, site or radius");
            std::vector<RelayObservation> samples;
            bool closed = false;
            while (++i < ls.size()) {
                std::istringstream row{std::string(ls[i])};
                row.imbue(std::locale::classic());
                std::string record;
                row >> record;
                if (record == "ENDRELAY") {
                    if (row >> extra) invalid("Invalid relay terminator");
                    closed = true;
                    break;
                }
                RelayObservation r{};
                std::int64_t caller = 0;
                int kind = 0, grid = -1;
                if ((record != "RELAY" && record != "RELAYRF") ||
                    !(row >> r.utc >> r.rf_drift_hz_s >> r.uncertainty_hz_s >> caller >> kind >> grid) ||
                    caller <= 0 || caller > std::numeric_limits<std::uint32_t>::max() ||
                    (kind != 4 && kind != 8) || (grid != 0 && grid != 1) ||
                    samples.size() >= max_relay_samples || ++relay_total > max_relay_total)
                    invalid("Invalid satellite relay observation");
                r.caller = static_cast<std::uint32_t>(caller);
                r.kind = kind == 4 ? Detection::ft4 : Detection::ft8;
                if (grid) {
                    Site s{};
                    if (!(row >> s.latitude_deg >> s.longitude_deg)) invalid("Invalid satellite relay grid");
                    r.qth = s;
                }
                if (record == "RELAYRF") {
                    double rf = 0;
                    if (!(row >> rf)) invalid("Invalid satellite relay RF");
                    r.rf_hz = rf;
                }
                if (row >> extra) invalid("Invalid satellite relay observation");
                samples.push_back(r);
            }
            if (!closed) invalid("Incomplete satellite relay context");
            validate_relay({id,downlink}, samples);
            p.relay_observations.emplace(RelayKey{id,downlink}, std::move(samples));
        } else if (tag == "OBSCTX") {
            int id = 0;
            if (!(in >> id) || (in >> extra) || !p.site || !has_parent(id) ||
                p.observations.contains(id) || i + (fingerprinted ? 1 : 3) >= ls.size())
                invalid("Invalid satellite observation context");
            if (!fingerprinted) {
                const auto& e = p.elements.at(id);
                if (ls[++i] != e.line1 || ls[++i] != e.line2)
                    invalid("Satellite observation context does not match TLE");
            }
            if (!same_site(parse_site_line(ls[++i]), *p.site))
                invalid("Satellite observation context does not match site");
            bool bound_radius = false;
            if (i + 1 < ls.size() && ls[i + 1].starts_with("RADIUS ")) {
                if (!radius_seen || ls[++i] != radius_line(p.radius_miles))
                    invalid("Satellite observation context does not match radius");
                bound_radius = true;
            }
            std::vector<BeaconSample> samples;
            bool closed = false;
            while (++i < ls.size()) {
                std::istringstream row{std::string(ls[i])};
                row.imbue(std::locale::classic());
                std::string record;
                row >> record;
                if (record == "ENDOBS") {
                    if (row >> extra) invalid("Invalid observation terminator");
                    closed = true;
                    break;
                }
                BeaconSample sample{};
                if ((record != "OBS" && record != "OBSRX") ||
                    !(row >> sample.beacon_hz >> sample.utc >> sample.received_rf_hz) ||
                    samples.size() >= max_samples)
                    invalid("Invalid satellite beacon observation");
                if (record == "OBSRX") {
                    std::string tag;
                    if (!bound_radius || !(row >> tag)) invalid("Missing satellite receiver context");
                    sample.receiver_tag = receiver_tag_value(tag);
                }
                if (row >> extra) invalid("Invalid satellite beacon observation");
                samples.push_back(sample);
            }
            if (!closed) invalid("Incomplete satellite observation context");
            validate_samples(id, samples);
            p.observations.emplace(id, std::move(samples));
        } else {
            invalid("Unknown satellite snapshot record");
        }
    }
    const bool no_parents=fingerprinted ? parents.empty() : p.elements.empty();
    if (!ended || (no_parents != (kind == Event::station)) ||
        (kind != Event::elements && (!site_seen || !radius_seen)) ||
        (!p.site && has_learned_data(p)))
        invalid("Incomplete satellite snapshot or missing ground station");
    for (const auto& [id, a] : p.adjustments) {
        (void)a;
        if (!has_parent(id)) invalid("Adjustment has no matching TLE");
    }
    if (receiver_seen && (!p.site || !has_learned_data(p)))
        invalid("Satellite receiver context requires learned data and a ground station");
    p.receiver_tag = effective_receiver_tag(p);
    // A superseded parent cannot apply a fit or retire a newer one. Keep
    // other satellites in the same event independently usable.
    for (const auto& [id, digest] : parents) {
        const auto it=published.elements.find(id);
        if (it!=published.elements.end() && parent_fingerprint(it->second)==digest)
            p.elements.emplace(id,it->second);
        else {
            p.adjustments.erase(id);
            p.observations.erase(id);
            snapshot.compatible=false;
        }
    }
    return snapshot;
}

std::string serialize(const Predictions& p, Event kind) {
    if ((p.elements.empty() != (kind == Event::station)) || p.elements.size() > max_records ||
        p.adjustments.size() > max_records || p.observations.size() > max_records ||
        p.relay_observations.size() > max_records)
        invalid("Invalid satellite count");
    if (!p.site || kind == Event::elements)
        invalid("Local prediction data require a ground station");
    if (!valid_radius(p.radius_miles)) invalid("Invalid station radius");
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(std::numeric_limits<double>::max_digits10);
    out << (kind == Event::station ? station_magic : learning_magic) << '\n';
    if (p.site) {
        validate_site(*p.site);
        out << "SITE " << p.site->latitude_deg << ' ' << p.site->longitude_deg
            << ' ' << p.site->altitude_m << '\n';
    }
    out << "RADIUS " << (p.radius_miles ? std::to_string(p.radius_miles) : "exact") << '\n';
    if (const auto tag = effective_receiver_tag(p); tag && has_learned_data(p))
        out << "RECEIVER " << tag << '\n';
    for (const auto& [id, e] : p.elements) {
        if (Orbit(e).norad() != id) invalid("Satellite ID does not match orbit");
        out << "PARENT " << id << ' ' << parent_fingerprint(e) << '\n';
    }
    for (const auto& [id, a] : p.adjustments) {
        if (!p.elements.contains(id)) invalid("Adjustment has no matching TLE");
        validate_adjustment(a);
        out << "ADJUST " << id << ' ' << a.shift_seconds << ' ' << a.rate
            << ' ' << a.reference_utc << '\n';
    }
    for (const auto& [id, samples] : p.observations) {
        if (!p.elements.contains(id)) invalid("Observation has no matching TLE");
        validate_samples(id, samples);
        out << "OBSCTX " << id << '\n';
        out << "SITE " << p.site->latitude_deg << ' ' << p.site->longitude_deg
            << ' ' << p.site->altitude_m << '\n';
        if (std::any_of(samples.begin(), samples.end(), [](const auto& s) { return s.receiver_tag != 0; }))
            out << radius_line(p.radius_miles) << '\n';
        for (const auto& sample : samples) {
            out << (sample.receiver_tag ? "OBSRX " : "OBS ") << sample.beacon_hz << ' ' << sample.utc << ' '
                << sample.received_rf_hz;
            if (sample.receiver_tag) out << ' ' << sample.receiver_tag;
            out << '\n';
        }
        out << "ENDOBS\n";
    }
    // Existing RELAY rows are accepted by the reader for compatibility only.
    out << "END\n";
    auto result = out.str();
    if (result.size() > max_bytes) invalid("Satellite snapshot is too large");
    return result;
}

// Return the lexicographic date plus numeric collision suffix. Only names
// in the event naming convention participate in replay.
std::optional<std::pair<std::string, int>> snapshot_name(std::string_view s) {
    if (s.ends_with(".satpred") || s.ends_with("-TLE.tle") || s.ends_with("-OMM.kvn"))
        s.remove_suffix(8);
    else return {};
    if (s.size() != 16 && s.size() != 20) return {};
    if (s[4] != '-' || s[7] != '-' || s[10] != '-' || s[13] != '_') return {};
    auto number = [&](std::size_t start, std::size_t count) {
        int n = 0;
        for (std::size_t j = start; j < start + count; ++j) {
            if (s[j] < '0' || s[j] > '9') return -1;
            n = n * 10 + s[j] - '0';
        }
        return n;
    };
    const int y = number(0, 4), m = number(5, 2), d = number(8, 2);
    const int h = number(11, 2), minute = number(14, 2);
    if (y < 1970 || m < 1 || d < 1 || h < 0 || h > 23 || minute < 0 || minute > 59 ||
        !std::chrono::year_month_day{std::chrono::year{y}, std::chrono::month{unsigned(m)},
                                     std::chrono::day{unsigned(d)}}.ok()) return {};
    int suffix = 0;
    if (s.size() == 20) {
        suffix = number(17, 3);
        if (s[16] != '-' || suffix < 1) return {};
    }
    return std::pair{std::string(s.substr(0, 16)), suffix};
}

std::string timestamp(double utc) {
    using namespace std::chrono;
    if (!std::isfinite(utc) || utc < 0 || utc >= 253402300800.0)
        invalid("Snapshot time must be UTC between 1970 and 9999");
    const sys_seconds t{seconds{static_cast<long long>(utc)}};
    const auto day = floor<days>(t);
    const year_month_day date{day};
    const hh_mm_ss clock{t - day};
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setfill('0') << std::setw(4) << int(date.year()) << '-'
        << std::setw(2) << unsigned(date.month()) << '-' << std::setw(2)
        << unsigned(date.day()) << '-' << std::setw(2) << clock.hours().count()
        << '_' << std::setw(2) << clock.minutes().count();
    return out.str();
}

std::string read_snapshot(const std::filesystem::path& path) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size > max_bytes) throw std::runtime_error("Cannot read satellite snapshot");
    std::ifstream in(path, std::ios::binary);
    std::string data(static_cast<std::size_t>(size), '\0');
    if (!in || !in.read(data.data(), static_cast<std::streamsize>(size)) ||
        in.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Satellite snapshot changed or could not be read");
    return data;
}

struct Staging {
    std::filesystem::path dir;
    std::vector<std::filesystem::path> files;
    ~Staging() {
        std::error_code ec;
        for (const auto& file : files) std::filesystem::remove(file, ec);
        if (!dir.empty()) std::filesystem::remove(dir, ec);
    }
};
} // namespace

bool Predictions::bind_receiver(std::uint64_t tag) {
    if (!tag) return false;
    const auto previous = effective_receiver_tag(*this);
    const bool invalidated = previous && previous != tag && has_learned_data(*this);
    if (previous && previous != tag) clear_station_learning(*this);
    receiver_tag = tag;
    return invalidated;
}

namespace {
std::string utf8_path(const std::filesystem::path& path) {
    const auto s = path.generic_u8string();
    return {reinterpret_cast<const char*>(s.data()), s.size()};
}

std::filesystem::path user_home() {
#ifdef _WIN32
    if (const auto* p = _wgetenv(L"USERPROFILE"); p && *p) return p;
    if (const auto* p = _wgetenv(L"HOME"); p && *p) return p;
#else
    if (const auto* p = std::getenv("HOME"); p && *p) return p;
#endif
    return {};
}

std::filesystem::path checked_directory(std::filesystem::path path) {
    if (!local_path(path) || !path.is_absolute())
        throw std::runtime_error("Satellite directory must be an absolute local path");
    return path;
}

bool same_component(const std::filesystem::path& a, const std::filesystem::path& b) {
#ifdef _WIN32
    // Windows path comparisons are normally case-insensitive. Use ordinal
    // comparison so the display does not reveal a differently-cased home.
    return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL;
#else
    return a == b;
#endif
}
} // namespace

bool local_path(const std::filesystem::path& path) {
    const auto s8 = path.u8string();
    const std::string_view s{reinterpret_cast<const char*>(s8.data()), s8.size()};
    if (s.empty()) return false;
    const auto separator = [](char c) { return c == '/' || c == '\\'; };
    if (s.size() >= 2 && separator(s[0]) && separator(s[1])) return false;
    for (unsigned char c : s) if (c < 32 || c == 127) return false;
    const auto colon = s.find(':');
    const bool drive = colon == 1 && s.size() >= 3 &&
        ((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= 'a' && s[0] <= 'z')) &&
        separator(s[2]) && s.find(':', 2) == s.npos;
    if (colon != s.npos && !drive) return false;
#ifndef _WIN32
    // A backslash on Unix is a filename character, frequently found in
    // pasted Windows network paths. Do not interpret it as a local path.
    if (s.find('\\') != s.npos) return false;
    if (drive) return false;
#else
    if (s.front() == '\\') return false;
#endif
    return true;
}

std::string display_path(const std::filesystem::path& path, const std::filesystem::path& home) {
    if (home.empty() || !home.is_absolute() || !local_path(home))
        return utf8_path(path);
    const auto normalized = path.lexically_normal();
    auto root = home.lexically_normal();
    if (root != root.root_path() && root.filename().empty()) root = root.parent_path();
    auto p = normalized.begin();
    for (auto h = root.begin(); h != root.end(); ++h, ++p) {
        if (p == normalized.end() || !same_component(*p, *h)) return utf8_path(normalized);
    }
    std::string result = "~/";
    for (; p != normalized.end(); ++p) {
        if (p->empty()) continue;
        if (result.back() != '/') result += '/';
        result += utf8_path(*p);
    }
    return result;
}

std::string display_prediction_directory() {
    return display_path(prediction_directory(), user_home());
}

std::filesystem::path prediction_directory() {
#if defined(_WIN32)
    if (const auto* p = _wgetenv(L"LOCALAPPDATA"); p && *p)
        return checked_directory(std::filesystem::path(p) / "DataPump" / "satellites-predictions");
#elif defined(__APPLE__)
    if (const auto home = user_home(); !home.empty())
        return checked_directory(home / "Library" / "Application Support" /
            "datapump" / "satellites-predictions");
#else
    if (const char* p = std::getenv("XDG_DATA_HOME"); p && *p) {
        const std::filesystem::path root(p);
        if (!local_path(root)) throw std::runtime_error("Satellite directory must be a local path");
        if (root.is_absolute())
            return checked_directory(root / "datapump" / "satellites-predictions");
    }
    if (const auto home = user_home(); !home.empty())
        return checked_directory(home / ".local" / "share" / "datapump" /
            "satellites-predictions");
#endif
    throw std::runtime_error("No user data directory is configured");
}

namespace {
bool same_station(const Predictions& a, const Predictions& b) {
    return a.site == b.site && a.radius_miles == b.radius_miles;
}

template<class Map>
bool same_entry(const Map& a, const Map& b, int id) {
    const auto ai = a.find(id), bi = b.find(id);
    return ai == a.end() ? bi == b.end() : bi != b.end() && ai->second == bi->second;
}

auto relay_range(const Predictions& p, int id) {
    return std::ranges::subrange(p.relay_observations.lower_bound({id, 0}),
        p.relay_observations.upper_bound({id, std::numeric_limits<std::int64_t>::max()}));
}

bool same_learning(const Predictions& a, const Predictions& b, int id) {
    return same_entry(a.adjustments, b.adjustments, id) &&
        same_entry(a.observations, b.observations, id) &&
        std::ranges::equal(relay_range(a, id), relay_range(b, id));
}

bool has_learning(const Predictions& p, int id) {
    return p.adjustments.contains(id) || p.observations.contains(id) ||
        !relay_range(p, id).empty();
}

void clear_learning(Predictions& p, int id) {
    p.validations.erase(id);
    p.adjustments.erase(id);
    p.observations.erase(id);
    const auto rows = relay_range(p, id);
    p.relay_observations.erase(rows.begin(), rows.end());
}

void replace_learning(Predictions& dest, const Predictions& source, int id) {
    clear_learning(dest, id);
    if (const auto it = source.adjustments.find(id); it != source.adjustments.end())
        dest.adjustments.insert(*it);
    if (const auto it = source.observations.find(id); it != source.observations.end())
        dest.observations.insert(*it);
    const auto rows = relay_range(source, id);
    dest.relay_observations.insert(rows.begin(), rows.end());
}

// Merge edits, not whole snapshots. Reset and clock corrections can remove
// part of a history while another panel adds new observations. A validated
// phase also clears the old samples' eligibility for RF centering (tag 0).
void merge_beacons(Predictions& target,int id,const Predictions& live,const Predictions* base) {
    const auto history=[id](const Predictions* source)->std::span<const BeaconSample> {
        if(source&&source->observations.contains(id))return source->observations.at(id);
        return {};
    };
    const auto before=history(base),after=history(&live);
    auto& merged=target.observations[id];
    const auto find=[](auto& rows,double utc) {
        return std::ranges::lower_bound(rows,utc,{},&BeaconSample::utc);
    };
    const auto at=[&](auto rows,double utc) {
        const auto pos=find(rows,utc);
        return pos!=rows.end()&&pos->utc==utc;
    };
    std::erase_if(merged,[&](const auto& sample) {
        return at(before,sample.utc)&&!at(after,sample.utc);
    });
    for(const auto& sample:after) {
        const auto pos=find(merged,sample.utc);
        if(pos==merged.end()||pos->utc!=sample.utc) {
            if(!at(before,sample.utc))merged.insert(pos,sample);
            continue;
        }
        if(pos->beacon_hz!=sample.beacon_hz||pos->received_rf_hz!=sample.received_rf_hz||
           (pos->receiver_tag&&sample.receiver_tag&&pos->receiver_tag!=sample.receiver_tag))
            invalid("Conflicting beacon measurements at the same UTC.");
        if(!sample.receiver_tag)pos->receiver_tag=0;
    }
    if(merged.size()>max_samples)merged.erase(merged.begin(),merged.end()-max_samples);
    if(merged.empty())target.observations.erase(id);
}

// A learning file identifies its parent orbit. It can never install that
// orbit, even if the operator later removes the original publication.
bool apply_event(Predictions& result, const Predictions& event, Event kind) {
    if (event.site && !same_station(result, event)) {
        if (kind == Event::learning) return false;
        result.site = event.site;
        result.radius_miles = event.radius_miles;
        clear_station_learning(result);
    }
    bool compatible = true;
    for (const auto& [id, elements] : event.elements) {
        auto it = result.elements.find(id);
        if (it == result.elements.end()) continue; // Publisher may cover other spacecraft.
        if (it->second != elements) {
            if (kind == Event::learning) {
                compatible = false;
                continue;
            }
            it->second = elements;
        } else if (!event.site) continue; // Identical published TLE.
        // Remove all superseded histories before deciding whether the
        // incoming receiver can coexist with the remaining measurements.
        clear_learning(result, id);
    }
    if (!has_learned_data(result)) result.receiver_tag = 0;
    if (!has_learned_data(event)) return compatible;
    for (const auto& [id, elements] : event.elements) {
        if (!has_learning(event, id) || !same_entry(result.elements, event.elements, id)) continue;
        // Unlike binding a live receiver, replay cannot give unidentified
        // records the identity from a different file. One station can hold
        // only one receiver history. Prefer identified data when mixed.
        if (result.receiver_tag != event.receiver_tag && has_learned_data(result)) {
            if (!event.receiver_tag) return false;
            clear_station_learning(result);
            compatible = false;
        }
        result.receiver_tag = event.receiver_tag;
        replace_learning(result, event, id);
    }
    return compatible;
}
} // namespace

void Predictions::retain_session_learning(const Predictions& session, const Predictions& baseline) {
    if (!same_station(*this, session) ||
        (has_learned_data(*this) && receiver_tag != session.receiver_tag))
        return;
    for (const auto& [id, orbit] : elements) {
        if (!same_entry(elements, session.elements, id) ||
            !same_learning(*this, baseline, id) || same_learning(*this, session, id)) continue;
        replace_learning(*this, session, id);
        if (const auto it = session.validations.find(id); it != session.validations.end())
            validations.insert(*it);
        receiver_tag = session.receiver_tag;
    }
}

namespace {
// Only publication events participate. Accumulate closely spaced epochs
// until a comparison is meaningful and use one anchor per catalog object.
void compare_publication(Predictions& data, std::map<int, Orbit>& anchors,
                         int id, const Elements& elements) {
    const auto current = data.elements.find(id);
    if (current == data.elements.end() || current->second == elements) return;
    const Orbit newer(elements), previous(current->second);
    auto& anchor = anchors.try_emplace(id, previous).first->second;
    const double utc = newer.epoch_utc();
    const double days = (utc - anchor.epoch_utc()) / 86400.;
    if (utc <= previous.epoch_utc() + .01 || days > 28.) {
        // Rollback, conflicting replacement or a long gap starts a new series.
        data.historical_disagreement.erase(id);
        anchor = newer;
        return;
    }
    if (days < .5) {
        // A rapid publication is not an independent vote for low error.
        const auto guard = data.historical_disagreement.find(id);
        if (guard != data.historical_disagreement.end() && guard->second.elements == current->second)
            guard->second.elements = elements;
        return;
    }
    data.historical_disagreement.erase(id);
    const auto prior = anchor;
    anchor = newer;
    // At the newer orbit's subpoint its entire range is vertical. The old
    // forecast's horizontal distance and height difference give the full
    // 3-D separation, independent of station position and beacon data.
    const auto sub = newer.at(utc, {});
    if (!sub) return;
    const Site site{sub->latitude_deg, sub->longitude_deg, 0};
    const auto old = prior.at(utc, site);
    const auto now = newer.at(utc, site);
    if (!old || !now) return;
    const double el = old->elevation_deg * std::numbers::pi / 180.;
    const double km = std::hypot(old->range_km * std::cos(el),
                                 old->range_km * std::sin(el) - now->range_km);
    if (std::isfinite(km) && km > 1.)
        data.historical_disagreement.emplace(id, PredictionGuard{elements, std::min((km-1.)/days, 1000.)});
}
} // namespace

Orbit Predictions::tracking_orbit(int norad) const {
    const auto& element = elements.at(norad);
    Orbit orbit(element);
    if (const auto it = historical_disagreement.find(norad);
        it != historical_disagreement.end() && it->second.elements == element &&
        std::isfinite(it->second.km_per_day) && it->second.km_per_day > 0)
        return orbit.with_disagreement(it->second.km_per_day);
    return orbit;
}

Predictions load_latest(const std::filesystem::path& dir) {
    return load_latest(dir, builtin_elements());
}

Predictions load_latest(const std::filesystem::path& dir, std::map<int, Elements> base) {
    // Validate the complete independent base before examining publications.
    for (const auto& [id, elements] : base)
        if (Orbit(elements).norad() != id) invalid("Satellite base identity differs");
    if (!local_path(dir)) throw std::invalid_argument("Satellite directory must be a local path");
    Predictions result;
    result.elements = std::move(base);
    std::map<int, Orbit> anchors;
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec)) {
        if (ec) result.warnings.push_back("Cannot inspect satellite directory: " + ec.message());
        return result;
    }
    struct EventFiles { std::filesystem::path tle, kvn, local; };
    std::map<std::pair<std::string, int>, EventFiles> files;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const auto name = it->path().filename().string();
        if (auto key = snapshot_name(name)) {
            auto& group = files[*key];
            if (name.ends_with("-TLE.tle")) group.tle = it->path();
            else if (name.ends_with("-OMM.kvn")) group.kvn = it->path();
            else group.local = it->path();
        }
    }
    if (ec) result.warnings.push_back("Cannot list satellite directory: " + ec.message());
    auto warn = [&](std::string message) {
        if (result.warnings.size() < 32) result.warnings.push_back(std::move(message));
    };
    auto read = [&](const std::filesystem::path& path, auto process) {
        if (path.empty()) return;
        try {
            if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(path, ec)) || ec)
                invalid("Expected a regular local file");
            process(read_snapshot(path));
        } catch (const std::exception& e) {
            warn("Skipped " + path.filename().string() + ": " + e.what());
        }
    };
    for (const auto& [key, group] : files) {
        // Merge companions before applying anything. Replaying a rounded TLE
        // and then its precise twin separately would reset valid learning.
        Predictions event;
        read(group.tle, [&](const auto& bytes) { event.elements = parse_tle_file(bytes); });
        read(group.kvn, [&](const auto& bytes) {
            auto precise = parse_gp_kvn(bytes);
            for (auto& [id, orbit] : precise) {
                auto it = event.elements.find(id);
                if (it == event.elements.end()) {
                    event.elements.emplace(id, std::move(orbit));
                    continue;
                }
                // Compare both representations at TLE precision. Descriptive
                // fields may differ. Never pick between conflicting orbits.
                if (Orbit(it->second).gp() != Orbit(orbit.line1, orbit.line2).gp()) {
                    event.elements.erase(it);
                    warn("Conflicting TLE and KVN for satellite " + std::to_string(id) +
                         " in " + group.kvn.filename().string());
                } else it->second.precise = orbit.precise;
            }
        });
        if (!event.elements.empty()) {
            for (const auto& [id, elements] : event.elements)
                compare_publication(result, anchors, id, elements);
            apply_event(result, event, Event::elements);
        }
        read(group.local, [&](const auto& bytes) {
            const auto local = parse_snapshot(bytes, result);
            if (!apply_event(result, local.data, local.kind) || !local.compatible)
                warn("Skipped incompatible observations in " + group.local.filename().string());
        });
    }
    return result;
}

std::optional<Predictions> PredictionWatcher::read_if_changed(
        const std::filesystem::path& dir, bool force) try {
    namespace fs = std::filesystem;
    if (!local_path(dir)) invalid("Satellite directory must be a local path");
    const auto now = Clock::now();
    const bool context_changed = directory_ != dir;
    if (!force && !context_changed && now < next_) return {};
    next_ = now + std::chrono::seconds(2);
    std::map<fs::path, Stamp> files;
    if (fs::exists(dir)) {
        for (const auto& entry : fs::directory_iterator(dir)) {
            if (!snapshot_name(entry.path().filename().string()) ||
                !fs::is_regular_file(entry.symlink_status())) continue;
            files.emplace(entry.path(), Stamp{entry.last_write_time(), entry.file_size()});
        }
    }
    if (!force && !context_changed && files == files_) return {};

    auto replay = load_latest(dir);
    files_ = std::move(files);
    directory_ = dir;
    return replay;
} catch (const std::filesystem::filesystem_error& e) {
    throw std::runtime_error("Cannot refresh satellite predictions: " + e.code().message());
}

std::vector<int> PredictionWatcher::refresh(const std::filesystem::path& dir, Predictions& current,
                                            Predictions& baseline, bool force,
                                            const std::map<int, Elements>* pending) {
    const bool context_changed = current.site != site_ || current.radius_miles != radius_ ||
                                 current.receiver_tag != receiver_;
    const auto replay = read_if_changed(dir, force || context_changed);
    if (!replay) return {};
    const auto& disk = *replay;
    // Local fits and observations belong to one station and receiver. An
    // explicit retirement of the last fit can also remove the receiver tag.
    const bool compatible = current.site && same_station(current, disk) &&
        (current.receiver_tag == disk.receiver_tag || !has_learned_data(disk));
    if (compatible) {
        if (!same_station(baseline, disk) ||
            (disk.receiver_tag && disk.receiver_tag != baseline.receiver_tag))
            clear_station_learning(baseline);
        baseline.site = disk.site;
        baseline.radius_miles = disk.radius_miles;
        baseline.receiver_tag = disk.receiver_tag;
    }
    std::vector<int> changed;
    for (const auto& [id, elements] : disk.elements) {
        if (pending && pending->contains(id)) continue;
        const bool new_parent = !same_entry(current.elements, disk.elements, id);
        // Preserve the original save-conflict check for a pending import.
        if (new_parent && !same_entry(current.elements, baseline.elements, id)) continue;
        bool update = new_parent ||
            !same_entry(current.historical_disagreement, disk.historical_disagreement, id);
        for (auto* target : {&current, &baseline}) {
            if (!same_entry(target->elements, disk.elements, id)) {
                clear_learning(*target, id);
                target->elements.insert_or_assign(id, elements);
            }
            if (auto it = disk.historical_disagreement.find(id); it != disk.historical_disagreement.end())
                target->historical_disagreement.insert_or_assign(id, it->second);
            else target->historical_disagreement.erase(id);
        }
        if (compatible && !same_learning(baseline, disk, id)) {
            const auto fresh = disk.adjustments.find(id);
            const auto local = current.validations.find(id);
            // An older disk measurement must not undo a newer validation
            // or a local rejection still pending save. Retain its baseline
            // so that a subsequent save still detects a concurrent edit.
            const bool keep_local = local != current.validations.end() &&
                !same_entry(current.adjustments, baseline.adjustments, id) &&
                (!local->second.fit || (fresh != disk.adjustments.end() &&
                    local->second.fit->reference_utc > fresh->second.reference_utc));
            if (!keep_local) {
                if (!same_entry(current.adjustments, disk.adjustments, id) ||
                    !same_entry(current.observations, disk.observations, id)) {
                    // Only the direct evidence changes. Relayed observations
                    // stay in memory and continue to use this same parent.
                    current.validations.erase(id);
                    current.adjustments.erase(id);
                    if (fresh != disk.adjustments.end()) current.adjustments.insert(*fresh);
                    if (const auto it = disk.observations.find(id); it != disk.observations.end()) {
                        auto& live = current.observations[id];
                        auto samples = it->second;
                        for (const auto& sample : live)
                            if (samples.empty() || sample.utc > samples.back().utc) samples.push_back(sample);
                        if (samples.size() > max_samples)
                            samples.erase(samples.begin(), samples.end() - max_samples);
                        live = std::move(samples);
                    } else current.observations.erase(id);
                    update = true;
                }
                replace_learning(baseline, disk, id);
            }
        }
        if (update) changed.push_back(id);
    }
    current.warnings = disk.warnings;
    site_ = current.site;
    receiver_ = current.receiver_tag;
    radius_ = current.radius_miles;
    return changed;
}

namespace {
std::filesystem::path publish(const std::filesystem::path& dir,
                              const std::string& data, double utc,
                              const std::string& kvn = {}, const OrbitalFiles& references = {}) try {
    if (!local_path(dir)) throw std::invalid_argument("Satellite directory must be a local path");
    const auto base = timestamp(utc);
    std::filesystem::create_directories(dir);
    Staging stage;
    // mkdir is exclusive even across independent application instances.
    for (int i = 0; i < 10000; ++i) {
        auto candidate = dir / (".datapump-staging-" + std::to_string(i));
        std::error_code ec;
        if (std::filesystem::create_directory(candidate, ec)) {
            stage.dir = std::move(candidate);
#ifndef _WIN32
            std::filesystem::permissions(stage.dir, std::filesystem::perms::owner_all,
                std::filesystem::perm_options::replace);
#endif
            break;
        }
        if (ec) throw std::filesystem::filesystem_error("Create satellite staging directory", candidate, ec);
    }
    if (stage.dir.empty()) throw std::runtime_error("Cannot allocate satellite staging directory");
    auto stage_file = [](const std::filesystem::path& path, const std::string& bytes) {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << bytes;
        out.close();
        if (!out) throw std::runtime_error("Cannot write satellite snapshot");
#ifndef _WIN32
        std::filesystem::permissions(path, std::filesystem::perms::owner_read |
            std::filesystem::perms::owner_write, std::filesystem::perm_options::replace);
#endif
    };
    struct Output { std::filesystem::path directory; std::string suffix; };
    std::vector<Output> outputs;
    auto add = [&](const std::filesystem::path& destination, const std::string& suffix,
                   const std::string& bytes) {
        stage.files.push_back(stage.dir / std::to_string(stage.files.size()));
        stage_file(stage.files.back(), bytes);
        outputs.push_back({destination, suffix});
    };
    if (!references.tle.empty()) {
        // These companions document the parent only. Keep both out of
        // publication replay, and commit the local event last.
        const auto root = dir / "references";
        std::filesystem::create_directory(root);
        if (!std::filesystem::is_directory(std::filesystem::symlink_status(root)))
            invalid("Satellite references must be a local directory");
        add(root, "-TLE.tle", references.tle);
        add(root, "-OMM.kvn", references.kvn);
    }
    add(dir, kvn.empty() ? ".satpred" : "-TLE.tle", data);
    if (!kvn.empty()) add(dir, "-OMM.kvn", kvn);
    // Hard links provide atomic publication without replacement. Fail safely on
    // filesystems that cannot create them.
    int next = 0;
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        const auto key = snapshot_name(entry.path().filename().string());
        if (key && key->first == base) next = std::max(next, key->second + 1);
    }
    for (int i = next; i <= 999; ++i) {
        std::ostringstream suffix;
        suffix.imbue(std::locale::classic());
        if (i) suffix << '-' << std::setfill('0') << std::setw(3) << i;
        const auto stem = base + suffix.str();
        std::vector<std::filesystem::path> paths;
        for (const auto& out : outputs) paths.push_back(out.directory / (stem + out.suffix));
        std::error_code ec;
        std::size_t n = 0;
        for (; n < paths.size(); ++n) {
            std::filesystem::create_hard_link(stage.files[n], paths[n], ec);
            if (ec) break;
        }
        if (!ec) return dir / (stem + (kvn.empty() ? ".satpred" : "-TLE.tle"));
        while (n) {
            --n;
            if (std::filesystem::equivalent(stage.files[n], paths[n])) std::filesystem::remove(paths[n]);
        }
        if (ec != std::errc::file_exists)
            throw std::filesystem::filesystem_error("Publish satellite snapshot", ec);
    }
    throw std::runtime_error("Too many satellite snapshots in one minute");
} catch (const std::filesystem::filesystem_error& e) {
    // filesystem_error::what() embeds full paths, including user names.
    throw std::runtime_error("Cannot save satellite predictions: " + e.code().message());
}

// Validate every output before the first publication. Station and learning
// events have their own timestamps and can never install a parent orbit.
std::filesystem::path write_events(const std::filesystem::path& dir,
                                   const std::map<int, Elements>& publication,
                                   const Predictions* station, const Predictions* learning, double utc) {
    const auto pair = publication.empty() ? OrbitalFiles{} : orbital_files(publication, false);
    const auto site = station ? serialize(*station, Event::station) : std::string{};
    const auto fits = learning ? serialize(*learning, Event::learning) : std::string{};
    std::map<int, Elements> parents;
    if (learning) for (const auto& [id, elements] : learning->elements)
        if (!publication.contains(id)) parents.emplace(id, elements);
    // Regenerate both from checked numeric elements. No descriptive fields
    // or third-party text from the source file cross the autosave boundary.
    const auto references = parents.empty() ? OrbitalFiles{} : orbital_files(parents, true);
    std::filesystem::path last;
    if (!pair.tle.empty()) last = publish(dir, pair.tle, utc, pair.kvn);
    if (!site.empty()) last = publish(dir, site, utc);
    if (!fits.empty()) last = publish(dir, fits, utc, {}, references);
    return last;
}
} // namespace

std::filesystem::path save_predictions(const std::filesystem::path& dir,
                                       const Predictions& p, double utc) {
    auto safe = prediction_file_data(p);
    if (safe.elements.empty() || (!safe.site && has_learned_data(safe)) || !valid_radius(safe.radius_miles))
        invalid("Invalid satellite snapshot or missing ground station");
    Predictions station;
    station.site = safe.site;
    station.radius_miles = safe.radius_miles;
    return write_events(dir, safe.elements, safe.site ? &station : nullptr, safe.site ? &safe : nullptr, utc);
}

std::filesystem::path save_prediction_changes(const std::filesystem::path& dir,
                                              const Predictions& current,
                                              Predictions& baseline, double utc) {
    const auto safe_current=prediction_file_data(current);
    const auto safe_baseline=prediction_file_data(baseline);
    Predictions publication, station, learning;
    const bool moved = !same_station(safe_current, safe_baseline);
    station.site = learning.site = safe_current.site;
    station.radius_miles = learning.radius_miles = safe_current.radius_miles;
    learning.receiver_tag = effective_receiver_tag(safe_current);
    for (const auto& [id, elements] : safe_current.elements) {
        const bool changed = !same_entry(safe_current.elements, safe_baseline.elements, id);
        if (changed) publication.elements.emplace(id, elements);
        // Changing station or elements already invalidates the old evidence.
        // Otherwise an empty replacement explicitly retires a rejected fit.
        const bool save_learning = (changed || moved) ? has_learning(safe_current, id) :
            !same_learning(safe_current, safe_baseline, id);
        if (save_learning) {
            learning.elements.emplace(id, elements);
            replace_learning(learning, safe_current, id);
        }
    }
    if (publication.elements.empty() && !moved && learning.elements.empty()) return {};

    // A second panel or a separate updater may have written since we loaded.
    // Leave unrelated changes alone. Require a reload for conflicting edits.
    const auto disk = load_latest(dir);
    const auto safe_disk=prediction_file_data(disk);
    if (moved || !learning.elements.empty()) {
        if (!same_station(safe_disk, safe_baseline) && !same_station(safe_disk, safe_current))
            invalid("Station changed on disk. Reload predictions before saving.");
    }
    if (has_learned_data(learning) && safe_disk.receiver_tag &&
        safe_disk.receiver_tag != safe_baseline.receiver_tag &&
        safe_disk.receiver_tag != learning.receiver_tag)
        invalid("Receiver changed on disk. Reload predictions before saving.");
    for (const auto& [id, elements] : safe_current.elements) {
        if (!publication.elements.contains(id) && !learning.elements.contains(id)) continue;
        if (!same_entry(safe_disk.elements, safe_baseline.elements, id) &&
            !same_entry(safe_disk.elements, safe_current.elements, id))
            invalid("Orbit changed on disk. Reload predictions before saving.");
        if (learning.elements.contains(id) && !moved && !publication.elements.contains(id) &&
            !same_learning(safe_disk, safe_baseline, id) && !same_learning(safe_disk, safe_current, id))
            invalid("Observations changed on disk. Reload predictions before saving.");
    }

    const auto last = write_events(dir, publication.elements, moved ? &station : nullptr,
                                   learning.elements.empty() ? nullptr : &learning, utc);
    baseline = safe_current;
    return last;
}

PredictionPlan plan_predictions(const Predictions& disk, PredictionDraft editor, PredictionDraft legacy,
                                const ObservationExchange& exchange, double utc) {
    PredictionPlan plan;
    auto& target=plan.accepted;
    target=prediction_file_data(disk);
    if(exchange.simulation())invalid("Cannot save simulated predictions");
    if(!editor.current||!editor.baseline||editor.blocked)
        invalid("Reload the shared predictions before saving");
    plan.deferred=legacy.blocked;
    // A staged publication belongs only to the editor. Other panels may
    // still have the previous (or a discarded) set of parents in memory.
    if(const auto imports=exchange.pending_imports()) {
        for(const auto& [id,e]:*imports) {
            if(!same_entry(*imports,editor.current->elements,id)||
               (!same_entry(disk.elements,editor.baseline->elements,id)&&!same_entry(disk.elements,*imports,id)))
                invalid("Orbit changed on disk. Reload predictions before saving.");
        }
        plan.imports=target.apply_imports(*imports)>0;
    }

    // An unedited fallback map position is not a station edit. Give explicit
    // station changes the same precedence as the shared radio controls.
    const auto chosen=legacy.current&&legacy.chosen>editor.chosen?legacy:editor;
    if(chosen.chosen!=std::chrono::steady_clock::time_point{}&&chosen.current->site&&
       !same_station(*chosen.current,*chosen.baseline)&&!same_station(*chosen.current,disk)) {
        if(!same_station(*chosen.baseline,disk))invalid("Station changed on disk. Reload predictions before saving.");
        clear_station_learning(target);
        target.site=chosen.current->site;
        target.radius_miles=chosen.current->radius_miles;
    }
    // Never merge alternate receivers, different parents, or relayed traffic.
    // Local edits are deltas against that receiver's actual baseline, never
    // a replacement snapshot of all satellites.
    for(const auto draft:{editor,legacy}) {
        if(!draft.current||!draft.baseline||draft.blocked)continue;
        const auto live=prediction_file_data(*draft.current);
        const auto base=prediction_file_data(*draft.baseline);
        const auto receiver=effective_receiver_tag(live);
        for(const auto& [id,e]:live.elements) {
            const bool reset_parent=!same_entry(live.elements,base.elements,id)||!same_station(live,base);
            if(reset_parent?!has_learning(live,id):same_learning(live,base,id))continue;
            if(!same_entry(target.elements,live.elements,id)) {
                if(has_learning(live,id))plan.deferred=true;
                continue;
            }
            if(!target.site&&live.site&&has_learning(live,id)&&!base.site) {
                target.site=live.site;
                target.radius_miles=live.radius_miles;
            }
            if(!live.site||!same_station(target,live)||
               (target.receiver_tag&&receiver!=target.receiver_tag)||
               (has_learned_data(target)&&receiver!=target.receiver_tag)) {
                plan.deferred=true;
                continue;
            }
            if(!reset_parent&&!same_learning(disk,base,id)&&!same_learning(disk,live,id))
                invalid("Observations changed on disk. Reload predictions before saving.");
            if(!target.receiver_tag)target.receiver_tag=receiver;
            if(!same_entry(live.observations,base.observations,id)||reset_parent)
                merge_beacons(target,id,live,reset_parent?nullptr:&base);
            if(!same_entry(live.adjustments,base.adjustments,id)||reset_parent) {
                const auto fit=live.adjustments.find(id);
                if(fit!=live.adjustments.end()) {
                    const auto prev=target.adjustments.find(id);
                    if(prev==target.adjustments.end()||fit->second.reference_utc>prev->second.reference_utc)
                        target.adjustments.insert_or_assign(id,fit->second);
                } else if(same_entry(target.adjustments,base.adjustments,id))target.adjustments.erase(id);
            }
        }
    }
    // Account for newer inter-panel validations and explicit rejections.
    // The exchange itself enforces the original parent/site/radius/tag.
    exchange.overlay_phases(target,utc,target.adjustments);
    plan.station=!same_station(target,disk);
    for(const auto& [id,e]:target.elements) {
        auto& row=plan.direct[id];
        const bool replaced=plan.station||!same_entry(target.elements,disk.elements,id);
        if(const auto samples=target.observations.find(id);samples!=target.observations.end()) {
            row.samples=static_cast<unsigned>(samples->second.size());
            const auto gap=std::max(1800.,.4*target.tracking_orbit(id).period_seconds());
            double last=0;
            for(const auto& s:samples->second) {
                if(!row.passes||s.utc-last>gap)++row.passes;
                last=s.utc;
            }
        }
        if(const auto fit=target.adjustments.find(id);fit!=target.adjustments.end()&&fit->second.reference_utc<=utc)
            row.validated_utc=fit->second.reference_utc;
        row.pending_samples=replaced?row.samples!=0:!same_entry(target.observations,disk.observations,id);
        row.pending_phase=target.adjustments.contains(id)&&(replaced||!same_entry(target.adjustments,disk.adjustments,id));
        row.pending_withdrawal=!replaced&&disk.adjustments.contains(id)&&!target.adjustments.contains(id);
    }
    return plan;
}

bool commit_predictions(const std::filesystem::path& dir, const PredictionPlan& plan, Predictions disk,
                        PredictionDraft editor, PredictionDraft legacy, ObservationExchange& exchange, double utc) {
    if(exchange.simulation())invalid("Cannot save simulated predictions");
    const auto& saved=plan.accepted;
    const bool wrote=!save_prediction_changes(dir,saved,disk,utc).empty();
    exchange.clear_imports();
    for(const auto& [id,fit]:saved.adjustments)exchange.persisted_phase(saved,id,fit.reference_utc);
    // Advance compatible histories only after successful publication. Leave
    // receiver-only tracks and unrelated station contexts in their owners.
    for(const auto draft:{editor,legacy}) {
        if(!draft.current||draft.blocked)continue;
        auto& live=*draft.current;
        auto& base=*draft.baseline;
        // A concurrent change to an unrelated orbit is not an editor
        // import. Leave it for the ordinary watcher to adopt on refresh.
        for(const auto& [id,e]:saved.elements) {
            if(!same_entry(live.elements,saved.elements,id)||same_entry(base.elements,saved.elements,id))continue;
            clear_learning(base,id);
            base.elements.insert_or_assign(id,e);
        }
        if(!same_station(live,saved)||(live.receiver_tag!=saved.receiver_tag&&has_learned_data(saved)))continue;
        base.site=saved.site;
        base.radius_miles=saved.radius_miles;
        base.receiver_tag=saved.receiver_tag;
        for(const auto& [id,e]:saved.elements) {
            if(!same_entry(live.elements,saved.elements,id))continue;
            replace_learning(base,saved,id);
            if(!same_entry(live.adjustments,saved.adjustments,id))live.validations.erase(id);
            live.adjustments.erase(id);
            if(const auto it=saved.adjustments.find(id);it!=saved.adjustments.end())live.adjustments.insert(*it);
            live.observations.erase(id);
            if(const auto it=saved.observations.find(id);it!=saved.observations.end())live.observations.insert(*it);
        }
    }
    return wrote;
}

std::filesystem::path save_validated_prediction_learning(const std::filesystem::path& dir,
                                                         const Predictions& current,
                                                         Predictions& baseline, double utc) {
    if (!current.site || current.validations.empty()) return {};
    auto eligible = prediction_file_data(baseline);
    const bool moved = !same_station(current, baseline);
    if (moved) clear_station_learning(eligible);
    else eligible.bind_receiver(current.receiver_tag);
    eligible.site = current.site;
    eligible.radius_miles = current.radius_miles;
    eligible.receiver_tag = current.receiver_tag;
    bool changed = false;
    for (const auto& [id, validation] : current.validations) {
        if (validation.station != *current.site || validation.radius_miles != current.radius_miles ||
            validation.receiver_tag != current.receiver_tag || !baseline.elements.contains(id) ||
            !same_entry(current.elements, baseline.elements, id)) continue;
        const auto fit = current.adjustments.find(id);
        if (validation.fit) {
            if (fit == current.adjustments.end() || *validation.fit != fit->second) continue;
        } else if (fit != current.adjustments.end() || moved) continue;
        if (!moved && same_entry(current.adjustments, baseline.adjustments, id)) continue;
        if (const auto it=current.observations.find(id); it!=current.observations.end()) {
            for (const auto& sample : it->second)
                if (!direct_beacon(id,sample.beacon_hz)) invalid("Expected a direct beacon for automatic saving");
        }
        replace_learning(eligible, current, id);
        changed = true;
    }
    if (!changed) return {};
    eligible.relay_observations.clear();
    // The other panel may already have saved some or all of these results.
    // Advance only matching entries. The normal writer checks conflicts.
    const auto disk = prediction_file_data(load_latest(dir));
    auto previous = prediction_file_data(baseline);
    if (same_station(disk, eligible) && disk.receiver_tag == eligible.receiver_tag) {
        if (moved) {
            clear_station_learning(previous);
            previous.site = eligible.site;
            previous.radius_miles = eligible.radius_miles;
        }
        for (const auto& [id, validation] : current.validations) {
            if (same_entry(disk.elements, eligible.elements, id) && same_learning(disk, eligible, id))
                replace_learning(previous, disk, id);
        }
    }
    // The shared writer can also publish operator-imported TLEs. Never
    // permit its publication path during an automatic save.
    if (eligible.elements!=previous.elements) invalid("Automatic saving cannot publish orbits");
    const auto path = save_prediction_changes(dir, eligible, previous, utc);
    baseline = prediction_file_data(eligible);
    return path;
}

int import_elements(Predictions& p, std::string_view text) {
    const bool kvn = is_gp_kvn(text);
    const auto ls = kvn ? std::vector<std::string_view>{} : lines(text);
    std::map<int, Elements> incoming;
    bool gpredict = false;
    for (auto l : ls) if (trim(l) == "[Satellite]") gpredict = true;
    if (gpredict) {
        bool inside = false, seen = false;
        std::optional<std::string_view> a, b;
        for (auto raw : ls) {
            const auto l = trim(raw);
            if (l.empty() || l.front() == '#' || l.front() == ';') continue;
            if (l.front() == '[') {
                inside = l == "[Satellite]";
                if (inside && seen) invalid("Duplicate Gpredict Satellite section");
                if (inside) seen = true;
                continue;
            }
            if (!inside) continue;
            const auto eq = l.find('=');
            if (eq == l.npos) continue;
            const auto key = trim(l.substr(0, eq));
            const auto value = trim(l.substr(eq + 1));
            if (key == "TLE1") {
                if (a) invalid("Duplicate Gpredict TLE1");
                a = value;
            } else if (key == "TLE2") {
                if (b) invalid("Duplicate Gpredict TLE2");
                b = value;
            }
        }
        if (!a || !b) invalid("Gpredict Satellite section lacks TLE1 or TLE2");
        incoming.emplace(validated_id(*a, *b), Elements{std::string(*a), std::string(*b)});
    } else incoming = kvn ? parse_gp_kvn(text) : parse_tle_file(text);
    return p.apply_imports(incoming);
}

int Predictions::apply_imports(const std::map<int, Elements>& incoming) {
    // The orbit set includes Tunnel-only objects without adding those
    // services to the Matrix and Legacy radio mode catalog.
    const auto supported = builtin_elements();
    int count = 0, matched = 0;
    for (const auto& [id, e] : incoming) {
        if (!supported.contains(id)) continue;
        ++matched;
        auto old = elements.find(id);
        if (old == elements.end() || old->second != e) {
            elements[id] = e;
            historical_disagreement.erase(id);
            clear_learning(*this, id);
            ++count;
        }
    }
    if (!matched) invalid("No elements for a known satellite were found");
    return count;
}
} // namespace datapump::satellite
