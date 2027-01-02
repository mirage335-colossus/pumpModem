#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/passive_references.hpp"
#include "datapump/satellite/passes.hpp"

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
    std::size_t start=2;
    if(norad>=100000) {
        constexpr std::string_view alpha5="ABCDEFGHJKLMNPQRSTUVWXYZ";
        const auto prefix=alpha5.find(s[start++]);
        if(prefix==alpha5.npos)return false;
        id=10+static_cast<int>(prefix);
    }
    for (std::size_t i = start; i < 7; ++i) {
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
        {"FO-29 V/u",24278}, {"TO-108 U/v",44881}, {"LASARsat CW",62391},
        {"SO-50 FM",27607}, {"ISS FM",25544}, {"SO-131 / UNNE-1B FM",101101},
        {"SONATE-2",59112}
    };
    const std::map<int, std::pair<double,double>> centers{
        {44909,{145965000,435640000}}, {43803,{435110000,145865000}},
        {43700,{2400250000.0,10489750000.0}}, {39444,{435140000,145960000}},
        {24278,{145950000,435850000}}, {44881,{435280000,145925000}}
    };
    if (modes.size() != expected.size() || elements.size() != 12 || !elements.contains(59112) ||
        !elements.contains(101101)) return 1;
    const std::map<std::string_view, std::pair<double,double>> widths_and_beacons{
        {"RS-44 V/u",{60000,435605000}}, {"JO-97 U/v",{20000,0}},
        {"QO-100 NB",{500000,10489500000.0}}, {"AO-7 A",{100000,29502000}},
        {"AO-7 B",{50000,145977500}}, {"AO-73 U/v",{20000,145935000}},
        {"FO-29 V/u",{100000,435795000}}, {"TO-108 U/v",{20000,145910000}},
        {"LASARsat CW",{0,436925000}}, {"SO-50 FM",{0,0}}, {"ISS FM",{0,0}},
        {"SO-131 / UNNE-1B FM",{0,0}}, {"SONATE-2",{0,145840000}}
    };
    std::set<std::string_view> names;
    std::set<int> used;
    std::map<double,std::set<int>> references;
    for (const auto& m : modes) {
        visit_references(m,[&](PassiveSource,double hz){references[hz].insert(m.norad);});
        if (m.geostationary() != (m.norad == 43700)) return 12;
        if (!names.insert(m.name).second || !expected.contains(m.name) ||
            expected.at(m.name) != m.norad || !elements.contains(m.norad) ||
            !std::isfinite(m.uplink_hz) || !std::isfinite(m.downlink_hz) ||
            !std::isfinite(m.bandwidth_hz) || m.downlink_hz <= 0 || m.advisory.empty()) return 2;
        if (m.beacon_only != (m.norad == 62391 || m.norad == 59112)) return 2;
        if (m.fm_only != (m.norad==27607||m.norad==25544||m.norad==101101)) return 2;
        if (m.fm_only) {
            const double uplink=m.norad==27607?145850000:m.norad==25544?145990000:145925000;
            const double downlink=m.norad==27607?436795000:m.norad==25544?437800000:436888000;
            const bool audio=m.norad!=101101;
            if (m.uplink_hz!=uplink || m.bandwidth_hz || m.inverting || m.downlink_hz!=downlink ||
                !m.receive_only() || !m.matrix_fm() || m.matrix_fm_audio()!=audio ||
                m.matrix_receive_only()) return 2;
        } else if (m.beacon_only) {
            if (m.uplink_hz != 0 || m.bandwidth_hz != 0 || m.inverting ||
                m.downlink_hz != m.beacon_hz || !m.matrix_receive_only()) return 2;
        } else if (m.uplink_hz <= 0 || m.bandwidth_hz <= 0) return 2;
        const auto [width, beacon] = widths_and_beacons.at(m.name);
        if (m.bandwidth_hz != width || m.beacon_hz != beacon) return 8;
        const double auxiliary=m.norad==43803?145840000.:m.norad==44881?145890000.:0.;
        if (m.auxiliary_beacon_hz!=auxiliary||m.selected_beacon_hz()!=(beacon>0?beacon:auxiliary))return 13;
        if (direct_carrier(m)!=(m.norad==44909||m.norad==7530||m.norad==24278||m.norad==62391||m.norad==59112))
            return 14;
        if (centers.contains(m.norad)) {
            const auto [up, down] = centers.at(m.norad);
            if (m.uplink_hz != up || m.downlink_hz != down || m.inverting != (m.norad != 43700)) return 3;
        }
        if (m.name == "AO-7 A" &&
            (m.inverting || m.uplink_hz != 145900000 || m.downlink_hz != 29450000)) return 4;
        if (m.name == "AO-7 B" &&
            (!m.inverting || m.uplink_hz != 432150000 || m.downlink_hz != 145950000)) return 5;
        if (m.name == "QO-100 NB" && m.inverting) return 6;
        if (!m.fm_only && (m.matrix_fm() || m.matrix_fm_audio() ||
                           (m.beacon_only != m.matrix_receive_only()))) return 15;
        if (m.norad==101101 && m.name!="SO-131 / UNNE-1B FM") return 16;
        used.insert(m.norad);
    }
    for (const auto& [hz, ids] : references)
        for (const int a : ids) for (const int b : ids)
            if (a != b && competing_reference(a,hz) != b) return 17;
    for (const auto& [id, tle] : elements) {
        if (!used.contains(id) || !valid_line(tle.line1,'1',id) ||
            !valid_line(tle.line2,'2',id)) {
            std::cerr << "Invalid TLE for " << id << '\n';
            return 7;
        }
        // This executable deliberately uses the production snapshot. Keep a
        // dated floor so a fixture or stale fallback cannot silently pass.
        const Orbit orbit(tle);
        if(orbit.norad()!=id || orbit.epoch_utc()<1798588800.) { // 2026-12-30 UTC
            std::cerr<<"Stale production elements for "<<id<<'\n';
            return 9;
        }
        const auto position=orbit.at(orbit.epoch_utc()+60.,{30.5129,-97.8187,0});
        if(!position || !std::isfinite(position->range_km) || position->range_km<=0 ||
           !std::isfinite(position->range_rate_km_s)) return 10;
    }
    const auto& rs=elements.at(44909);
    const Orbit rs44(rs);
    const Site cedar{30.5129,-97.8187,0};
    const double epoch=rs44.epoch_utc();
    const auto passes=predict_passes(rs44,cedar,epoch,86400.);
    const auto best=next_excellent_pass(passes,epoch,20.);
    const auto peak=best?rs44.at(best->peak_utc,cedar):std::nullopt;
    if(!best || !peak || best->peak_utc<epoch || best->peak_utc>epoch+86400. ||
       peak->elevation_deg<20.) {
        std::cerr<<"Production RS-44 Cedar Park pass unavailable\n";
        return 11;
    }
    std::cout << "Satellite catalog and dated TLE checks passed\n";
}
