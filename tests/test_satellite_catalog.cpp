#include "datapump/satellite/catalog.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>
#include <set>
#include <string_view>

using namespace datapump::satellite;

namespace {
bool valid_line(std::string_view s, char number, int norad) {
    if (s.size() != 69 || s[0] != number || s[1] != ' ' ||
        s[68] < '0' || s[68] > '9') return false;
    int id = 0;
    for (std::size_t i = 2; i < 7; ++i) {
        if (s[i] < '0' || s[i] > '9') return false;
        id = id * 10 + s[i] - '0';
    }
    if (id != norad) return false;
    int sum = 0;
    for (std::size_t i = 0; i < 68; ++i)
        sum += s[i] >= '0' && s[i] <= '9' ? s[i] - '0' : s[i] == '-' ? 1 : 0;
    return sum % 10 == s[68] - '0';
}
}

int main() {
    const auto modes = catalog();
    const auto elements = builtin_elements();
    const std::map<std::string_view, int> expected{
        {"RS-44 V/u",44909}, {"JO-97 U/v",43803}, {"QO-100 NB",43700},
        {"AO-7 A",7530}, {"AO-7 B",7530}, {"AO-73 U/v",39444},
        {"FO-29 V/u",24278}, {"TO-108 U/v",44881}
    };
    const std::map<int, std::pair<double,double>> centers{
        {44909,{145965000,435640000}}, {43803,{435110000,145865000}},
        {43700,{2400250000.0,10489750000.0}}, {39444,{435140000,145960000}},
        {24278,{145950000,435850000}}, {44881,{435280000,145925000}}
    };
    if (modes.size() != expected.size() || elements.size() != 7) return 1;
    const std::map<std::string_view, std::pair<double,double>> widths_and_beacons{
        {"RS-44 V/u",{60000,435605000}}, {"JO-97 U/v",{20000,0}},
        {"QO-100 NB",{500000,10489500000.0}}, {"AO-7 A",{100000,29502000}},
        {"AO-7 B",{50000,145977500}}, {"AO-73 U/v",{20000,145935000}},
        {"FO-29 V/u",{100000,435795000}}, {"TO-108 U/v",{20000,145910000}}
    };
    std::set<std::string_view> names;
    std::set<int> used;
    for (const auto& m : modes) {
        if (!names.insert(m.name).second || !expected.contains(m.name) ||
            expected.at(m.name) != m.norad || !elements.contains(m.norad) ||
            !std::isfinite(m.uplink_hz) || !std::isfinite(m.downlink_hz) ||
            !std::isfinite(m.bandwidth_hz) || m.uplink_hz <= 0 ||
            m.downlink_hz <= 0 || m.bandwidth_hz <= 0 || m.advisory.empty()) return 2;
        const auto [width, beacon] = widths_and_beacons.at(m.name);
        if (m.bandwidth_hz != width || m.beacon_hz != beacon) return 8;
        if (centers.contains(m.norad)) {
            const auto [up, down] = centers.at(m.norad);
            if (m.uplink_hz != up || m.downlink_hz != down || m.inverting != (m.norad != 43700)) return 3;
        }
        if (m.name == "AO-7 A" &&
            (m.inverting || m.uplink_hz != 145900000 || m.downlink_hz != 29450000)) return 4;
        if (m.name == "AO-7 B" &&
            (!m.inverting || m.uplink_hz != 432150000 || m.downlink_hz != 145950000)) return 5;
        if (m.name == "QO-100 NB" && m.inverting) return 6;
        used.insert(m.norad);
    }
    for (const auto& [id, tle] : elements) {
        if (!used.contains(id) || !valid_line(tle.line1,'1',id) ||
            !valid_line(tle.line2,'2',id)) {
            std::cerr << "Invalid TLE for " << id << '\n';
            return 7;
        }
    }
    std::cout << "Satellite catalog and dated TLE checks passed\n";
}
