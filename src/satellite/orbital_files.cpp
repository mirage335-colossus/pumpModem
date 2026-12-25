#include "datapump/satellite/orbital_files.hpp"
#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/orbit.hpp"

#include <algorithm>
#include <stdexcept>

namespace datapump::satellite {

bool is_gp_kvn(std::string_view input) {
    const auto start = input.find_first_not_of(" \t\r\n");
    return start != input.npos && input.substr(start).starts_with("CCSDS_OMM_VERS");
}

std::map<int, Elements> parse_tle_file(std::string_view input) {
    if (input.size() > max_orbit_bytes || input.find('\0') != input.npos)
        throw std::invalid_argument("Invalid TLE file size or NUL byte");
    std::map<int, Elements> result;
    std::string_view first;
    bool named = false;
    std::size_t lines = 0;
    while (!input.empty()) {
        auto line = input.substr(0, input.find('\n'));
        input.remove_prefix(line.size() + (line.size() < input.size()));
        if (line.ends_with('\r')) line.remove_suffix(1);
        if (line.size() > 512 || ++lines > max_orbit_records * 4)
            throw std::invalid_argument("TLE input exceeds line limits");
        if (!first.empty()) {
            if (!line.starts_with("2 ") || line.size() != 69)
                throw std::invalid_argument("Expected a 69-character TLE line 2");
            const int id = Orbit(first, line).norad();
            if (result.size() >= max_orbit_records ||
                !result.emplace(id, Elements{std::string(first), std::string(line)}).second)
                throw std::invalid_argument("Too many TLE records or duplicate satellite");
            first = {};
            named = false;
        } else if (line.starts_with("1 ")) {
            if (line.size() != 69) throw std::invalid_argument("Expected a 69-character TLE line 1");
            first = line;
        } else if (const auto start = line.find_first_not_of(" \t"); start != line.npos) {
            if (named || line.starts_with("2 ") || std::string_view("<[{}").find(line[start]) != line.npos ||
                std::any_of(line.begin(), line.end(), [](unsigned char c) { return c < 32 || c == 127; }))
                throw std::invalid_argument("Unexpected data between TLE records");
            named = true;
        }
    }
    if (!first.empty() || named || result.empty()) throw std::invalid_argument("Incomplete TLE input");
    return result;
}

OrbitalFiles orbital_files(const std::map<int, Elements>& elements, bool regenerate_tle) {
    if (elements.empty() || elements.size() > max_orbit_records)
        throw std::invalid_argument("Invalid satellite count");
    OrbitalFiles result;
    for (const auto& [id, e] : elements) {
        const auto gp = Orbit(e).gp();
        if (gp.norad != id || e.line1.size() != 69 || e.line2.size() != 69)
            throw std::invalid_argument("Invalid TLE or catalog number");
        const auto tle = regenerate_tle ? Orbit(gp).tle(id) : e;
        result.tle += tle.line1 + '\n' + tle.line2 + '\n';
        result.kvn += gp_kvn(gp);
        if (result.tle.size() > max_orbit_bytes || result.kvn.size() > max_orbit_bytes)
            throw std::invalid_argument("Orbital publication exceeds 4 MiB");
    }
    return result;
}

} // namespace datapump::satellite
