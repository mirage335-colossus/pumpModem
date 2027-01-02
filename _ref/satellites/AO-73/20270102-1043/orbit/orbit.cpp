// Frozen observation geometry for the 2027-01-02 AO-73 experiment.
// All orbital dynamics, pass crossings and uncertainties use Data Pump.
#include "datapump/satellite/ao73.hpp"
#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/illumination.hpp"
#include "datapump/satellite/orbital_files.hpp"
#include "datapump/satellite/passes.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace datapump::satellite;
constexpr int first = 1798886100, last = 1798888800;
constexpr double start = 1798887086., stop = 1798887373.;
constexpr double ul = 435142000., dl = 145958000., c = 299792.458;

Orbit load(const fs::path& file) {
    std::ifstream f(file);
    if (!f) throw std::runtime_error(file.string());
    std::string bytes{std::istreambuf_iterator<char>(f), {}};
    return Orbit((file.extension() == ".tle" ? parse_tle_file(bytes)
                                              : parse_gp_kvn(bytes)).at(39444));
}

std::ofstream output(const fs::path& file, int digits = 8) {
    std::ofstream f;
    f.exceptions(std::ios::badbit | std::ios::failbit);
    f.open(file);
    f << std::fixed << std::setprecision(digits);
    return f;
}

void geometry(const Orbit& orbit, const Site& site, const fs::path& path) {
    auto f = output(path, 11);
    f << "unix_utc\taz_deg\tel_deg\trange_km\trange_rate_km_s\tsunlight_fraction\n";
    for (int t = first; t <= last; ++t) {
        const auto p = orbit.at(t, site).value();
        f << t << '\t' << p.azimuth_deg << '\t' << p.elevation_deg << '\t'
          << p.range_km << '\t' << p.range_rate_km_s << '\t'
          << sunlight_fraction(p, t) << '\n';
    }
    f.close();
}

int main(int argc, char** argv) try {
    if (argc != 3) throw std::runtime_error("usage: orbit INPUT_DIRECTORY OUTPUT_DIRECTORY");
    const fs::path src(argv[1]), out(argv[2]);
    fs::create_directories(out / "stations");
    const std::vector<std::pair<std::string, Orbit>> sets{
        {"fresh", load(src / "39444-OMM.kvn")},
        {"cached", load(src / "cached-OMM.kvn")},
        {"direct_TLE", load(src / "39444-TLE.tle")},
        {"staged_OMM", load(src / "2027-01-02-10_46-OMM.kvn")},
        {"staged_TLE", load(src / "2027-01-02-10_46-TLE.tle")},
        {"group", load(src / "group-39444-OMM.kvn")}
    };
    const auto& fresh = sets.front().second;
    auto thermal = output(out / "thermal-events.tsv");
    thermal << "unix_utc\tshadow\teligible\tacquisition_prior_hz\n";
    bool previous_shadow = false, previous_eligibility = false;
    double previous_prior = 0.;
    for (int t = first; t <= last; ++t) {
        const bool shadow = sunlight_fraction(fresh.at(t, {}).value(), t) < .5;
        const bool eligible = ao73_thermal_eligible(fresh, t);
        const double prior = ao73_acquisition_prior_hz(fresh, t);
        if (t == first || shadow != previous_shadow || eligible != previous_eligibility || prior != previous_prior)
            thermal << t << '\t' << shadow << '\t' << eligible << '\t' << prior << '\n';
        previous_shadow = shadow;
        previous_eligibility = eligible;
        previous_prior = prior;
    }
    thermal.close();
    auto times = output(out / "pass-times.tsv");
    times << "site\trise_utc\tpeak_utc\tpeak_deg\tset_utc\tend_uncertainty_s\tboundary_utc\n";
    auto log = output(out / "orbit-check.txt");
    log << "time = unix UTC seconds. Uplink and downlink model RF centers in Hz. No local correction.\n";
    std::ifstream sites(src / "sites.tsv");
    std::string tag, header;
    std::getline(sites, header);
    Site site;
    int count = 0;
    while (sites >> tag >> site.latitude_deg >> site.longitude_deg >> site.altitude_m) {
        ++count;
        geometry(fresh, site, out / "stations" / (tag + "39444.orbit.tsv"));
        log << tag << " latitude " << site.latitude_deg << " longitude " << site.longitude_deg << '\n';
        for (const auto& [kind, orbit] : sets) {
            log << kind << " epoch " << orbit.epoch_utc() << '\n';
            for (double el : {0., 5., 10.}) {
                const auto passes = predict_passes(orbit, site, start - 1500., 3000., {}, el);
                for (const auto& p : passes) {
                    if (p.start_utc >= stop || p.end_utc <= start) continue;
                    if (el == 0. && kind == "fresh") {
                        const auto now = p.start_utc <= start ? start : std::min(stop, p.peak_utc);
                        const auto uncertainty = pass_uncertainty(orbit, site, now, p, 0., 5);
                        if (!uncertainty.end_seconds || *uncertainty.end_seconds > 180.)
                            throw std::runtime_error("unqualified boundary for " + tag);
                        const double u = *uncertainty.end_seconds, boundary = p.end_utc + u + 3.;
                        times << tag << '\t' << p.start_utc << '\t' << p.peak_utc << '\t'
                              << p.peak_elevation_deg << '\t' << p.end_utc << '\t'
                              << u << '\t' << boundary << '\n';
                        log << "  pass " << tag << " 0 degree set " << p.end_utc
                            << " uncertainty " << u << " boundary " << boundary << '\n';
                    }
                    log << "  altitude " << el << " rise " << p.start_utc << " peak " << p.peak_utc
                        << " elevation " << p.peak_elevation_deg << " set " << p.end_utc << '\n';
                }
            }
            double dUL = 0., dDL = 0., dEL = 0., sun = 0.;
            for (int i = 0; i <= 2870; ++i) {
                const double t = start + .1 * i;
                const auto a = fresh.at(t, site).value(), b = orbit.at(t, site).value();
                const double q = 1. - a.range_rate_km_s / c, r = 1. - b.range_rate_km_s / c;
                dUL = std::max(dUL, std::abs(ul / q - ul / r));
                dDL = std::max(dDL, std::abs(dl * (q - r)));
                dEL = std::max(dEL, std::abs(a.elevation_deg - b.elevation_deg));
                sun = std::max(sun, sunlight_fraction(b, t));
                if (i == 0 || i == 2870)
                    log << "  t " << t << " elevation " << b.elevation_deg << " UL " << ul / r
                        << " DL " << dl * r << '\n';
            }
            log << "  max vs fresh dUL " << dUL << " dDL " << dDL << " dEL " << dEL
                << " max sun " << sun << '\n';
        }
    }
    if (!sites.eof() || count != 17) throw std::runtime_error("unexpected site inventory");
    times.close();
    log.close();
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
