#include "datapump/satellite/storage.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>

namespace {
using namespace datapump::satellite;
namespace fs = std::filesystem;

void require(bool value, const char* why) {
    if (!value) throw std::runtime_error(why);
}

template<class F> void require_error(F&& f, const char* why) {
    try { f(); } catch (const std::exception&) { return; }
    throw std::runtime_error(why);
}

struct TemporaryDirectory {
    fs::path path;
    TemporaryDirectory() {
        const auto seed = std::chrono::steady_clock::now().time_since_epoch().count();
        for (int i = 0; i < 100; ++i) {
            auto candidate = fs::temp_directory_path() /
                ("datapump-satellite-storage-test-" + std::to_string(seed) + "-" + std::to_string(i));
            if (fs::create_directory(candidate)) { path = std::move(candidate); break; }
        }
        if (path.empty()) throw std::runtime_error("Cannot create test directory");
    }
    ~TemporaryDirectory() { std::error_code ec; fs::remove_all(path, ec); }
};

// Historical RS-44 pair, from the documented AMSAT-BB replay.
constexpr const char* tle1 =
    "1 44909U 19096E   20121.19801016  .00000010  00000-0  00000+0 0  9993";
constexpr const char* tle2 =
    "2 44909  82.5240  27.3787 0217431 339.6534  19.6000 12.79706684 16018";

void paths() {
    require(local_path("satellites/file.satpred"), "Relative local path rejected");
    for (const auto* path : {"", "//server/share/file", R"(\\server\share\file)",
                             R"(\\?\C:\file)", "https" "://example.org/file",
                             "file://server/share", "smb://server/share", "C:relative"})
        require(!local_path(path), "Nonlocal path accepted");
    require(!local_path(fs::path(std::string("a\0b", 3))), "NUL path accepted");
#ifdef _WIN32
    require(local_path(R"(C:\Users\test\file.satpred)"), "Windows drive path rejected");
    require(local_path("C:/Users/test/file.satpred"), "Windows slash path rejected");
    const fs::path home = R"(C:\Users\test\)";
    require(display_path(R"(C:\Users\test\DataPump\file)", home) == "~/DataPump/file",
            "Windows home not abbreviated");
    require(display_path(R"(c:\USERS\Test\DataPump\file)", home) == "~/DataPump/file",
            "Differently cased Windows home not abbreviated");
    require(display_path(R"(C:\USERS\test-other\file)", home) != "~/file",
            "Windows home prefix confused with component");
#else
    require(!local_path(R"(server\share)"), "Backslash path accepted on Unix");
    require(!local_path("C:/Users/test/file"), "Foreign drive path accepted on Unix");
    const fs::path home = "/home/test/";
    require(display_path("/home/test/DataPump/file", home) == "~/DataPump/file",
            "Home not abbreviated");
    require(display_path("/home/test-other/file", home) == "/home/test-other/file",
            "Home prefix confused with component");
    require(display_path("/home/Test/file", home) == "/home/Test/file",
            "Unix paths treated as case-insensitive");
    require(display_path("/home/test/../other/file", home) == "/home/other/file",
            "Unnormalized home leaked");
    require(display_path("/home/test", home) == "~/", "Home itself not abbreviated");
#endif
    Predictions p;
    p.elements = builtin_elements();
    require_error([&] { load_latest("//server/share"); }, "Remote directory loaded");
    require_error([&] { save_predictions("//server/share", p, 1700000000); },
                  "Remote directory saved");
    TemporaryDirectory tmp;
    const auto file = tmp.path / "not-a-directory";
    std::ofstream(file) << "file";
    bool failed = false;
    try {
        save_predictions(file / "child", p, 1700000000);
    } catch (const std::exception& e) {
        failed = true;
        require(std::string(e.what()).find(tmp.path.string()) == std::string::npos,
                "Storage error exposed the destination path");
    }
    require(failed, "Invalid destination accepted");
}

void mixed_beacons() {
    TemporaryDirectory tmp;
    Predictions p;
    p.elements = builtin_elements();
    p.site = Site{40, -78, 0};
    // AO-7 switches between modes A and B. Both references belong to the
    // same orbit and station, and are stored in chronological order.
    auto& samples = p.observations[7530];
    for (int i = 0; i < 96; ++i) {
        const double beacon = i % 2 ? 145977500 : 29502000;
        samples.push_back({beacon, 1700000000. + i * 60., beacon + 100});
    }
    save_predictions(tmp.path, p, 1700000000);
    const auto loaded = load_latest(tmp.path);
    require(loaded.observations.at(7530).size() == 96 &&
            loaded.observations.at(7530)[0].beacon_hz == 29502000 &&
            loaded.observations.at(7530)[1].beacon_hz == 145977500,
            "Mixed AO-7 references lost on round trip");
    samples.push_back({29502000, 1700006000., 29502100});
    require_error([&] { save_predictions(tmp.path, p, 1700000000); },
                  "Combined beacon sample limit exceeded");
    samples.pop_back();
    samples[0].beacon_hz = 435605000;
    require_error([&] { save_predictions(tmp.path, p, 1700000000); },
                  "Another satellite's beacon accepted");
}

void radii() {
    TemporaryDirectory tmp;
    auto p = load_latest(tmp.path);
    require(p.radius_miles == 5, "Default station radius");
    p.site = Site{40, -78, 123.5};
    // A displaced beacon at the lower sweep edge must survive both the
    // sparse recovery store and a round trip through a local snapshot.
    const auto& el=p.elements.at(44909);
    const Orbit orbit(el.line1,el.line2);
    Recovery recovery;
    recovery.seed(orbit,*p.site,435605000.,1700000000.,435589000.);
    recovery.seed(orbit,*p.site,435605000.,1700000020.,435588000.);
    require(recovery.samples().size()==1&&recovery.samples().front().second==435589000.,
            "raw sample bounds differ from RS-44 scan");
    p.observations[44909]={{435605000,1700000000,435589000}};
    save_predictions(tmp.path,p,1699999920);
    require(load_latest(tmp.path).observations.at(44909).front().received_rf_hz==435589000.,
            "displaced RS-44 observation lost on restart");
    for(double rf:{435588000.,435620000.}) {
        p.observations[44909].front().received_rf_hz=rf;
        require_error([&]{save_predictions(tmp.path,p,1699999921);},"outlying RS-44 observation saved");
    }
    p.observations[44909] = {{435605000, 1700000000, 435605100}};
    for (unsigned radius : {0u, 5u, 10u, 25u, 50u, 100u, 250u, 500u}) {
        p.radius_miles = radius;
        save_predictions(tmp.path, p, 1700000000);
        const auto restored = load_latest(tmp.path);
        require(restored.radius_miles == radius && restored.site &&
                restored.site->latitude_deg == 40 &&
                restored.observations.at(44909).size() == 1,
                "Station radius or observation context lost");
    }
    p.radius_miles = 7;
    require_error([&] { save_predictions(tmp.path, p, 1700000000); }, "Invalid radius saved");
    const auto latest = save_predictions(tmp.path, [&] { auto copy = p; copy.radius_miles = 5; return copy; }(),
                                         1700000300);
    std::ifstream input(latest);
    std::string old{std::istreambuf_iterator<char>(input), {}};
    const auto radius_line = old.find("RADIUS 5\n");
    require(radius_line != old.npos, "Missing station radius");
    old.erase(radius_line, std::string("RADIUS 5\n").size());
    // Older snapshots have no radius record and retain their original site
    // and observation context. Malformed new snapshots must be skipped.
    {
        std::ofstream legacy(tmp.path / "2023-11-15-01_00.satpred");
        legacy << old;
    }
    auto restored = load_latest(tmp.path);
    require(restored.radius_miles == 5 && restored.site &&
            restored.observations.at(44909).size() == 1, "Legacy snapshot radius");
    unsigned minute = 1;
    for (const std::string value : {"-4294967291", "501", "5 extra", "5\nRADIUS 10", "+5", "0"}) {
        const auto pos = old.find("SITE ");
        require(pos != old.npos, "Missing site");
        auto malformed = old;
        malformed.insert(pos, "RADIUS " + value + "\n");
        {
            std::ofstream bad(tmp.path / ("2023-11-15-01_0" + std::to_string(minute++) + ".satpred"));
            bad << malformed;
        }
        restored = load_latest(tmp.path);
        require(restored.radius_miles == 5 && !restored.warnings.empty(),
                "Malformed radius was accepted");
    }
}

void exercise() {
    TemporaryDirectory tmp;
    auto p = load_latest(tmp.path);
    require(p.elements.contains(44909), "Missing RS-44 fallback");
    p.adjustments[44909] = Adjustment{3.25, 0.00001, 1700000000.0};
    p.site = Site{40.0, -78.0, 123.5};
    const std::string sat = "[Satellite]\r\nNAME=RS-44\r\nTLE1=" +
        std::string(tle1) + "\r\nTLE2=" + tle2 + "\r\nSTATUS=+\r\n";
    // Force a different previous revision so this test does not depend on
    // the age of the compiled-in catalog.
    p.elements.erase(44909);
    require(import_elements(p, sat) == 1, "Gpredict import failed");
    require(!p.adjustments.contains(44909), "Stale adjustment survived import");
    p.adjustments[44909] = Adjustment{3.25, 0.00001, 1700000000.0};
    p.observations[44909] = {{435605000, 1700000000, 435605100},
                             {435605000, 1700000010, 435605095}};
    require(import_elements(p, std::string("RS-44\n") + tle1 + "\n" + tle2 + "\n") == 0 &&
            p.adjustments.contains(44909), "Unchanged import invalidated adjustment");
    const auto old = p.elements.at(44909).line1;
    auto bad = std::string(tle1);
    bad.back() = bad.back() == '9' ? '0' : char(bad.back() + 1);
    require_error([&] { import_elements(p, bad + "\n" + tle2); }, "Bad checksum accepted");
    require(p.elements.at(44909).line1 == old && p.adjustments.contains(44909),
            "Failed import modified predictions");
    require_error([&] { import_elements(p, "1 44909\n"); }, "Incomplete TLE accepted");
    require_error([&] { import_elements(p, std::string(4 * 1024 * 1024 + 1, 'x')); },
                  "Oversized input accepted");
    require_error([&] { import_elements(p, std::string(tle1) + "\n" + tle2 + "\n" +
                                           tle1 + "\n" + tle2); }, "Duplicate ID accepted");
    auto first = save_predictions(tmp.path, p, 1700000000.0);
    require(first.filename() == "2023-11-14-22_13.satpred", "UTC filename mismatch");
    auto restarted = load_latest(tmp.path);
    require(restarted.observations.at(44909).size() == 2 &&
            restarted.observations.at(44909)[1].received_rf_hz == 435605095,
            "Beacon evidence lost on restart");
    {
        std::ifstream in(first);
        std::string contents{std::istreambuf_iterator<char>(in), {}};
        const auto position = contents.rfind("SITE 40 -78 123.5");
        require(position != contents.npos, "Missing observation site context");
        contents.replace(position, 17, "SITE 41 -78 123.5");
        std::ofstream out(tmp.path / "2023-11-14-22_14.satpred");
        out << contents;
    }
    restarted = load_latest(tmp.path);
    require(restarted.observations.at(44909).size() == 2 && !restarted.warnings.empty(),
            "Mismatched observation context was not rejected");
    auto changed = p;
    require(import_elements(changed, std::string(tle1) + "\n" + tle2) == 0 &&
            changed.observations.contains(44909), "Unchanged import removed evidence");
    changed.elements[44909] = builtin_elements().at(44909);
    require(import_elements(changed, sat) == 1 && !changed.observations.contains(44909) &&
            !changed.adjustments.contains(44909), "Changed TLE kept stale evidence");
    auto invalid = p;
    invalid.site.reset();
    require_error([&] { save_predictions(tmp.path, invalid, 1700000000); },
                  "Evidence without site accepted");
    invalid = p;
    invalid.observations[44909][1].utc = 1700000000;
    require_error([&] { save_predictions(tmp.path, invalid, 1700000000); },
                  "Unordered evidence accepted");
    invalid = p;
    invalid.observations[44909][0].received_rf_hz = 435700000;
    require_error([&] { save_predictions(tmp.path, invalid, 1700000000); },
                  "Out-of-band beacon accepted");
    invalid = p;
    invalid.observations[44909][0].beacon_hz = 123456789;
    require_error([&] { save_predictions(tmp.path, invalid, 1700000000); },
                  "Unknown beacon accepted");
    invalid = p;
    invalid.observations[44909].clear();
    for (int i = 0; i < 97; ++i)
        invalid.observations[44909].push_back({435605000, 1700000000.0 + i, 435605100});
    require_error([&] { save_predictions(tmp.path, invalid, 1700000000); },
                  "Excess evidence accepted");
    invalid = p;
    invalid.adjustments[44909].rate = 0.00301;
    require_error([&] { save_predictions(tmp.path, invalid, 1700000000); },
                  "Excess rate accepted");
    invalid = p;
    invalid.adjustments[44909].shift_seconds = -86401;
    require_error([&] { save_predictions(tmp.path, invalid, 1700000000); },
                  "Excess phase accepted");
    p.observations.clear(); // site change invalidates the old station's evidence
    p.adjustments.clear();
    p.adjustments[44909] = Adjustment{3.25, 0.00001, 1700000000.0};
    p.site = Site{-12.5, 150, 2};
    auto second = save_predictions(tmp.path, p, 1700000000.0);
    require(second != first && fs::exists(first), "Same-minute save overwrote file");
    auto loaded = load_latest(tmp.path);
    require(loaded.site && loaded.site->latitude_deg == -12.5 &&
            loaded.adjustments.at(44909).shift_seconds == 3.25, "Round trip mismatch");
    {
        std::ofstream corrupt(tmp.path / "2023-11-15-01_00.satpred");
        corrupt << "DATAPUMP-SATELLITES 1\nTLE 44909\n";
    }
    loaded = load_latest(tmp.path);
    require(loaded.site && loaded.site->latitude_deg == -12.5 && !loaded.warnings.empty(),
            "Corrupt newest snapshot did not fall back with a warning");
    require(loaded.finish_validation(44909, std::nullopt), "Rejected validation did not retire previous fit");
    save_predictions(tmp.path, loaded, 1700000300.0);
    const auto reverted = load_latest(tmp.path);
    require(!reverted.adjustments.contains(44909) && reverted.elements.at(44909).line1 == tle1,
            "Restart restored a rejected correction or lost its original orbit");
    p.site = Site{91, 0, 0};
    require_error([&] { save_predictions(tmp.path, p, 1700000000.0); },
                  "Invalid site accepted");
    p.site = Site{0, 0, 0};
    require_error([&] { save_predictions(tmp.path, p, -1); }, "Invalid timestamp accepted");
    p.elements.erase(44909);
    require_error([&] { save_predictions(tmp.path, p, 1700000000.0); },
                  "Orphan adjustment accepted");
}

void relay_persistence() {
    TemporaryDirectory tmp;
    const auto& mode = catalog()[1];
    const auto elements = builtin_elements().at(mode.norad);
    const Orbit orbit(elements.line1, elements.line2);
    const Site site{30.5129, -97.8187, 0};
    constexpr double c = 299792.458;
    constexpr double peaks[]{1800031720., 1800074765., 1800115950.,
                             1800159000., 1800205740.};
    RelayTracking live;
    for (int pass = 0; pass < 5; ++pass) {
        for (int k = 0; k < 9; ++k) {
            const double t = peaks[pass] - 80 + k * 20;
            const auto kind = k % 2 ? Detection::ft4 : Detection::ft8;
            const double h = RelayTracking::half_interval(kind);
            const Adjustment shift{5, 0, t};
            const auto a = adjusted_position(orbit, t-h, site, shift);
            const auto b = adjusted_position(orbit, t+h, site, shift);
            require(a && b, "Missing fixture geometry");
            const double drift = -mode.downlink_hz * (b->range_rate_km_s-a->range_rate_km_s)/(2*h*c);
            Detection event{kind, t, 900.+120*k, 0};
            event.track = FrequencyTrack{drift + .01*std::sin(t), .06, 20, 4,
                                         static_cast<unsigned>(pass*10+k+1)};
            live.observe(orbit, site, mode, 5, event, 0);
        }
        live.advance(peaks[pass]+3000);
    }
    const double now = peaks[4]+3000;
    require(live.correction(now).has_value(), "Fixture did not validate live");
    Predictions p;
    p.elements.emplace(mode.norad, elements);
    p.site = site;
    const auto key = std::pair{mode.norad, static_cast<std::int64_t>(mode.downlink_hz)};
    p.relay_observations[key] = live.observations();
    const auto file = save_predictions(tmp.path, p, now);
    const auto loaded = load_latest(tmp.path);
    require(loaded.relay_observations.at(key).size() == p.relay_observations.at(key).size() &&
            loaded.adjustments.empty(), "Relay evidence did not round trip independently");
    RelayTracking replay;
    replay.seed(orbit, site, mode, 5, loaded.relay_observations.at(key), now);
    require(replay.correction(now) && replay.correction(now)->shift_seconds == 5,
            "Restored evidence did not pass independent validation");
    replay.seed(orbit, site, mode, 5, loaded.relay_observations.at(key), now + 8*86400.);
    require(!replay.correction(now + 8*86400.), "Expired relay evidence restored");
    auto incomplete = loaded.relay_observations.at(key);
    incomplete.erase(std::remove_if(incomplete.begin(), incomplete.end(),
        [&](const auto& r) { return r.utc > peaks[3]+500; }), incomplete.end());
    replay.seed(orbit, site, mode, 5, incomplete, now);
    require(!replay.correction(now), "Single holdout restored a correction");

    auto invalid = p;
    invalid.relay_observations[key][0].rf_drift_hz_s = std::numeric_limits<double>::quiet_NaN();
    require_error([&] { save_predictions(tmp.path, invalid, now); }, "Nonfinite relay saved");
    invalid = p;
    invalid.relay_observations[key][0].caller = 0;
    require_error([&] { save_predictions(tmp.path, invalid, now); }, "Unknown relay caller saved");
    invalid = p;
    invalid.relay_observations[{mode.norad, 1}] = invalid.relay_observations.at(key);
    require_error([&] { save_predictions(tmp.path, invalid, now); }, "Unknown relay mode saved");
    invalid = p;
    invalid.relay_observations[key].resize(289, invalid.relay_observations[key].back());
    require_error([&] { save_predictions(tmp.path, invalid, now); }, "Excess relay samples saved");

    std::ifstream input(file);
    const std::string original{std::istreambuf_iterator<char>(input), {}};
    const auto ctx = original.find("RELAYCTX ");
    require(ctx != original.npos, "Missing relay context");
    for (const auto& marker : {elements.line1, std::string("SITE "), std::string("RADIUS 5")}) {
        auto corrupt = original;
        const auto pos = corrupt.find(marker, ctx);
        require(pos != corrupt.npos, "Missing bound relay context");
        corrupt[pos] = corrupt[pos] == 'X' ? 'Y' : 'X';
        {
            std::ofstream bad(tmp.path / "2099-01-01-00_00.satpred");
            bad << corrupt;
        }
        const auto fallback = load_latest(tmp.path);
        require(!fallback.warnings.empty() && fallback.relay_observations.contains(key),
                "Changed relay context was not rejected");
    }
}

void receiver_binding() {
    TemporaryDirectory tmp;
    Predictions p;
    p.elements = builtin_elements();
    p.site = Site{40, -78, 123};
    p.adjustments[44909] = {2, 0, 1700000100};
    // Untagged old peaks and slope-only relay observations still belong to
    // the snapshot's receiver once an independent binding is available.
    p.observations[44909] = {{435605000, 1700000000, 435605100}};
    const auto key = std::pair{43803, std::int64_t{145865000}};
    p.relay_observations[key] = {{1700000010, -.5, .1, 123, Detection::ft4, {}, {}}};
    require(!p.bind_receiver(42) && p.receiver_tag == 42, "Initial receiver binding");
    require(!p.bind_receiver(42) && !p.bind_receiver(0) && p.receiver_tag == 42 &&
            !p.adjustments.empty() && !p.observations.empty() && !p.relay_observations.empty(),
            "Same or unknown receiver discarded evidence");
    const auto file = save_predictions(tmp.path, p, 1700000100);
    auto loaded = load_latest(tmp.path);
    require(loaded.receiver_tag == 42 && !loaded.adjustments.empty() &&
            !loaded.observations.empty() && !loaded.relay_observations.empty(),
            "Independent receiver binding did not round trip");
    require(!loaded.bind_receiver(42) && loaded.bind_receiver(43) && loaded.receiver_tag == 43 &&
            loaded.adjustments.empty() && loaded.observations.empty() &&
            loaded.relay_observations.empty() && loaded.site &&
            loaded.elements.at(44909).line1 == p.elements.at(44909).line1,
            "Changed receiver retained learned data or lost the parent");
    require(!loaded.bind_receiver(43), "Repeated binding invalidated empty evidence");
    const auto empty_file = save_predictions(tmp.path, loaded, 1700000160);
    std::ifstream empty_in(empty_file);
    const std::string empty_text{std::istreambuf_iterator<char>(empty_in), {}};
    require(empty_text.find("RECEIVER ") == empty_text.npos, "Empty evidence saved a receiver tag");

    std::ifstream input(file);
    const std::string original{std::istreambuf_iterator<char>(input), {}};
    const auto receiver = original.find("RECEIVER 42\n");
    require(receiver != original.npos, "Missing receiver record");
    auto reject = [&](const std::string& data) {
        std::ofstream out(tmp.path / "2099-01-01-00_00.satpred");
        out << data;
        out.close();
        const auto fallback = load_latest(tmp.path);
        require(!fallback.warnings.empty(), "Malformed receiver binding accepted");
    };
    for (const std::string value : {"0", "-1", "+42", "18446744073709551616", "42 extra",
                                    "42\nRECEIVER 42", ""}) {
        auto bad = original;
        bad.replace(receiver, std::string("RECEIVER 42").size(), "RECEIVER " + value);
        reject(bad);
    }

    // Older tagged snapshots have no independent RECEIVER line.
    p.receiver_tag = 0;
    p.observations[44909][0].receiver_tag = 91;
    const auto tagged_file = save_predictions(tmp.path, p, 1700000220);
    std::ifstream tagged_in(tagged_file);
    std::string legacy{std::istreambuf_iterator<char>(tagged_in), {}};
    const auto binding = legacy.find("RECEIVER 91\n");
    require(binding != legacy.npos, "Tagged evidence did not infer receiver");
    legacy.erase(binding, std::string("RECEIVER 91\n").size());
    {
        std::ofstream out(tmp.path / "2099-01-01-00_00.satpred");
        out << legacy;
    }
    loaded = load_latest(tmp.path);
    require(loaded.receiver_tag == 91 && loaded.bind_receiver(92) && loaded.adjustments.empty() &&
            loaded.relay_observations.empty() && loaded.observations.empty(),
            "Legacy tagged snapshot lost receiver binding");
    auto mixed = p;
    mixed.receiver_tag = 92;
    require_error([&] { save_predictions(tmp.path, mixed, 1700000220); }, "Mixed receiver tags saved");
    auto bad = legacy;
    bad.insert(bad.find("RADIUS "), "RECEIVER 92\n");
    reject(bad);
    mixed.receiver_tag = 0;
    mixed.observations[44909].push_back({435605000, 1700000005, 435605101, 92});
    require_error([&] { save_predictions(tmp.path, mixed, 1700000220); }, "Conflicting peak tags saved");
}

void tagged_observations() {
    TemporaryDirectory tmp;
    Predictions p;
    p.elements = builtin_elements();
    p.site = Site{40, -78, 123};
    p.radius_miles = 25;
    p.observations[44909] = {{435605000, 1700000000, 435605100},
                             {435605000, 1700000005, 435605101, UINT64_MAX}};
    const auto key = std::pair{43803, std::int64_t{145865000}};
    p.relay_observations[key] = {{1700000010, -.5, .1, 123, Detection::ft4, Site{40,-78,0}, 145865123.5},
                                 {1700000020, -.4, .1, 456, Detection::ft8, {}, {}}};
    const auto rs = std::pair{44909, std::int64_t{435640000}};
    const double field_edge=(435610000.-2642.)*(1.-30e-6);
    p.relay_observations[rs]={{1700000010, -.5, .1, 123, Detection::ft4, {}, field_edge}};
    const auto file = save_predictions(tmp.path, p, 1700000100);
    const auto loaded = load_latest(tmp.path);
    require(loaded.relay_observations.at(rs).front().rf_hz==field_edge,
            "Lower RS-44 edge lost in relay observation storage");
    require(loaded.observations.at(44909)[0].receiver_tag == 0 &&
            loaded.observations.at(44909)[1].receiver_tag == UINT64_MAX &&
            loaded.relay_observations.at(key)[0].rf_hz == 145865123.5 &&
            !loaded.relay_observations.at(key)[1].rf_hz, "Tagged observation round trip");
    auto invalid = p;
    invalid.observations[43700] = {{10489500000., 1700000000, 10489500100., 1}};
    require_error([&] { save_predictions(tmp.path, invalid, 1700000100); }, "Ground-fed beacon tagged");
    invalid = p;
    for (double rf : {0., 145900000., std::numeric_limits<double>::quiet_NaN()}) {
        invalid.relay_observations[key][0].rf_hz = rf;
        require_error([&] { save_predictions(tmp.path, invalid, 1700000100); }, "Invalid relay RF saved");
    }
    std::ifstream input(file);
    const std::string original{std::istreambuf_iterator<char>(input), {}};
    const auto obs = original.find("OBSRX ");
    const auto ctx = original.find("OBSCTX 44909");
    const auto relay = original.find("RELAYRF ");
    require(obs != original.npos && ctx != original.npos && relay != original.npos, "Missing tagged rows");
    auto rejected = [&](std::string bad) {
        {
            std::ofstream out(tmp.path / "2099-01-01-00_00.satpred");
            out << bad;
        }
        const auto fallback = load_latest(tmp.path);
        require(!fallback.warnings.empty() && fallback.observations.at(44909)[1].receiver_tag == UINT64_MAX &&
                fallback.relay_observations.at(key)[0].rf_hz == 145865123.5,
                "Malformed tagged snapshot accepted");
    };
    for (const std::string tag : {"0", "-1", "+1", "18446744073709551616", "1 extra", ""}) {
        auto bad = original;
        const auto end = bad.find('\n', obs);
        const auto last = bad.rfind(' ', end);
        require(last != bad.npos && last > obs, "Missing receiver tag");
        bad.replace(last + 1, end - last - 1, tag);
        rejected(bad);
    }
    for (const std::string replacement : {"RADIUS 5", "RADIUS 25 extra", ""}) {
        auto bad = original;
        const auto pos = bad.find("RADIUS 25", ctx);
        require(pos != bad.npos && pos < obs, "Missing beacon radius");
        bad.replace(pos, std::string("RADIUS 25").size() + (replacement.empty() ? 1 : 0), replacement);
        rejected(bad);
    }
    for (const std::string suffix : {"0", "145900000", "NaN", "145865123.5 extra"}) {
        auto bad = original;
        const auto end = bad.find('\n', relay);
        const auto last = bad.rfind(' ', end);
        bad.replace(last + 1, end - last - 1, suffix);
        rejected(bad);
    }
}
} // namespace

int main() {
    try { paths(); mixed_beacons(); radii(); exercise(); relay_persistence(); tagged_observations(); receiver_binding(); }
    catch (const std::exception& e) {
        std::cerr << "Satellite storage test failed: " << e.what() << '\n';
        return 1;
    }
    std::cout << "Satellite storage tests passed\n";
}
