#include "datapump/satellite/storage.hpp"
#include "datapump/satellite/observation_exchange.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <sstream>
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

std::string contents(const fs::path& file) {
    std::ifstream in(file);
    return {std::istreambuf_iterator<char>(in), {}};
}

void check_updater(const fs::path& file) {
    const auto text = contents(file);
    const auto loaded = load_latest(file.parent_path());
    if (!loaded.warnings.empty()) throw std::runtime_error(loaded.warnings.front());
    for (const int id : {44909, 43803}) {
        const auto& el = loaded.elements.at(id);
        require(text.find(el.line1 + "\n" + el.line2 + "\n")
                != std::string::npos, "Native loader did not use the updater's TLE");
        require(el.precise.has_value(), "Native loader dropped the larger GP precision");
    }
    require(!loaded.site && loaded.observations.empty(), "Updater set a station or observations");
}

void receiver_history() {
    TemporaryDirectory tmp;
    constexpr double now = 1700000000;
    const auto orbits = builtin_elements();
    Predictions rs;
    rs.site = Site{40., -78., 123.5};
    rs.receiver_tag = 888;
    rs.elements.emplace(44909, orbits.at(44909));
    rs.adjustments[44909] = {1, 0, now};
    save_predictions(tmp.path, rs, now);
    auto untagged = rs;
    untagged.receiver_tag = 0;
    untagged.adjustments[44909].shift_seconds = 2;
    save_predictions(tmp.path, untagged, now);
    auto loaded = load_latest(tmp.path);
    require(!loaded.receiver_tag && loaded.adjustments == untagged.adjustments,
            "Untagged replacement inherited the previous receiver");

    untagged.elements.clear();
    untagged.elements.emplace(43803, orbits.at(43803));
    untagged.adjustments.clear();
    untagged.adjustments[43803] = {3, 0, now};
    save_predictions(tmp.path, untagged, now);
    auto baseline = load_latest(tmp.path);
    auto current = baseline;
    current.receiver_tag = 888;
    current.adjustments[44909] = rs.adjustments.at(44909);
    const auto tagged = save_prediction_changes(tmp.path, current, baseline, now);
    loaded = load_latest(tmp.path);
    require(loaded.receiver_tag == 888 && loaded.adjustments == rs.adjustments &&
            !loaded.warnings.empty() && loaded.elements == orbits,
            "A newly tagged fit assigned its receiver to unrelated untagged history");
    save_predictions(tmp.path, untagged, now);
    loaded = load_latest(tmp.path);
    require(loaded.receiver_tag == 888 && loaded.adjustments == rs.adjustments,
            "An untagged partial update displaced unrelated identified evidence");
    fs::remove(tagged);
    loaded = load_latest(tmp.path);
    require(!loaded.receiver_tag && loaded.adjustments.size() == 2,
            "Removing the tagged event did not restore untagged history");
}

void prediction_history() {
    TemporaryDirectory tmp;
    constexpr double now = 1700000000;
    auto initial = load_latest(tmp.path);
    initial.site = Site{40., -78., 123.5};
    initial.radius_miles = 10;
    initial.receiver_tag = 888;
    initial.adjustments[44909] = {3, 0, now};
    initial.adjustments[43803] = {4, 0, now};
    initial.observations[44909] = {{435605000, now, 435605100, 888}};
    const auto first = save_predictions(tmp.path, initial, now);
    Predictions rs;
    rs.elements[44909] = {tle1, tle2};
    require(initial.elements.at(44909) != rs.elements.at(44909), "Choose a distinct fixture orbit");
    const auto orbit = save_predictions(tmp.path, rs, now);
    auto baseline = load_latest(tmp.path);
    require(baseline.site == initial.site && baseline.radius_miles == 10 &&
            baseline.receiver_tag == 888 && baseline.adjustments.at(43803).shift_seconds == 4 &&
            !baseline.adjustments.contains(44909) && baseline.observations.empty(),
            "Single-orbit update lost unrelated state or reused observations");
    // A matching disk publication can arrive while an operator's import is
    // still pending. It must not silently qualify that edit for auto-save.
    {
        auto raw = initial, review = initial;
        review.apply_imports(rs.elements);
        require(!review.observations.contains(44909) && !review.adjustments.contains(44909) &&
                review.adjustments.contains(43803), "Overlay reused stale evidence or erased a sibling");
        review.finish_validation(44909, Adjustment{7, 0, now});
        PredictionWatcher watcher;
        watcher.refresh(tmp.path, review, raw, true, &rs.elements);
        require(raw.elements.at(44909) == initial.elements.at(44909) &&
                review.adjustments.at(44909).shift_seconds == 7 &&
                save_validated_prediction_learning(tmp.path, review, raw, now).empty(),
                "Pending overlay contaminated the publication baseline or automatic learning");
    }
    auto session = initial, refreshed = baseline;
    session.adjustments[43803].shift_seconds = 8;
    session.adjustments[44909].shift_seconds = 7;
    refreshed.retain_session_learning(session, initial);
    require(refreshed.adjustments.at(43803).shift_seconds == 8 &&
            !refreshed.adjustments.contains(44909) && refreshed.observations.empty(),
            "Passive reload lost unrelated work or applied stale learning to a new orbit");
    refreshed.adjustments[43803].shift_seconds = 9;
    refreshed.retain_session_learning(session, initial);
    require(refreshed.adjustments.at(43803).shift_seconds == 9, "Reload undid another panel's saved fit");
    auto current = baseline;
    current.adjustments[44909] = {5, 0, now};
    current.observations[44909] = {{435605000, now, 435605050, 888}};
    const auto learned = save_prediction_changes(tmp.path, current, baseline, now);
    const auto text = contents(learned);
    const auto parent=text.find("PARENT 44909 ");
    require(text.starts_with("DATAPUMP-LEARNING 2\n") && parent!=text.npos &&
            text.find("TLE ") == text.npos && text.find("PARENT 43803") == text.npos &&
            text.find(tle1)==text.npos && text.find(tle2)==text.npos,
            "Learning file published an orbit or copied TLE text");
    // sha256sum of the two historical RS-44 lines above, without separators.
    require(text.find("PARENT 44909 7af36c6b1c512b47325b6d3d3f6dfc5571cad7239d178bef0dca4b5255bc5050\n")==parent,
            "Learning parent did not identify the exact published orbit");
    require(save_prediction_changes(tmp.path, current, baseline, now).empty(), "No-op save wrote history");
    const auto repeat = save_predictions(tmp.path, rs, now);
    auto loaded = load_latest(tmp.path);
    require(loaded.adjustments == current.adjustments && loaded.observations == current.observations,
            "Identical published TLE reset passive work");
    const auto remove_pair = [](const fs::path& path) {
        auto name = path.filename().string();
        require(name.ends_with("-TLE.tle"), "Expected a paired orbital event");
        name.replace(name.size()-8, 8, "-OMM.kvn");
        require(fs::remove(path) && fs::remove(path.parent_path()/name), "Missing orbital companion");
    };
    remove_pair(repeat);
    remove_pair(orbit);
    loaded = load_latest(tmp.path);
    require(loaded.elements == initial.elements && loaded.adjustments == initial.adjustments &&
            loaded.observations == initial.observations && !loaded.warnings.empty(),
            "Orphaned observations reinstalled a deleted orbit");
    const auto next = save_predictions(tmp.path, rs, now);
    require(next.filename() == "2023-11-14-22_13-005-TLE.tle" && fs::exists(first),
            "Deleted suffix was reused ahead of a surviving event");
    loaded = load_latest(tmp.path);
    require(!loaded.adjustments.contains(44909), "Skipped observations applied to a later publication");
    fs::remove(learned);
    baseline = loaded;
    current = baseline;
    current.adjustments.erase(43803);
    const auto reset = save_prediction_changes(tmp.path, current, baseline, now);
    require(load_latest(tmp.path).adjustments.empty(), "Explicit retirement was ignored");
    fs::remove(reset);
    require(load_latest(tmp.path).adjustments.contains(43803), "Retirement was not reversible");
    baseline = load_latest(tmp.path);
    current = baseline;
    current.adjustments[44909] = {6, 0, now};
    remove_pair(next);
    require_error([&] { save_prediction_changes(tmp.path, current, baseline, now); },
                  "Stale panel saved observations for a replaced orbit");
    require(!baseline.adjustments.contains(44909), "Failed save advanced the panel baseline");

    baseline = load_latest(tmp.path);
    current = baseline;
    current.site->latitude_deg += 1;
    current.adjustments.clear();
    current.observations.clear();
    const auto station = save_prediction_changes(tmp.path, current, baseline, now);
    require(contents(station).starts_with("DATAPUMP-STATION 1\n") &&
            load_latest(tmp.path).adjustments.empty(), "Station change retained incompatible fits");
    fs::remove(station);
    require(load_latest(tmp.path).observations == initial.observations,
            "Removing station change did not restore observations");
}

void shared_manual_review() {
    TemporaryDirectory tmp;
    constexpr double now=1800000000.;
    auto disk=load_latest(tmp.path);
    auto a=disk,b=disk;
    auto matrix=disk,legacy=disk;
    PredictionDraft editor{&matrix,&a},other{&legacy,&b};
    ObservationExchange exchange;
    matrix.site=legacy.site=Site{30,-97,150};
    double clock=now;
    const auto plan=[&] {return plan_predictions(disk,editor,other,exchange,clock);};
    const auto save=[&] {
        const bool wrote=commit_predictions(tmp.path,plan(),disk,editor,other,exchange,clock);
        disk=load_latest(tmp.path);
        return wrote;
    };
    require(!save()&&fs::is_empty(tmp.path),"Fallback map wrote a station");
    other.chosen=std::chrono::steady_clock::now();
    legacy.receiver_tag=matrix.receiver_tag=123;
    legacy.observations[44909]={{435605000,now-5000,435605011,123},{435605000,now-10,435605012,123}};
    matrix.observations[44909]={{435605000,now-10,435605012,123},{435605000,now,435605010,123}};
    matrix.relay_observations[{44909,435612000}].push_back(
        {now,-1,.1,123,Detection::ft4,Site{40,-78,0},435612010});
    legacy.finish_validation(44909,Adjustment{.25,.001,now-1});
    exchange.publish_phase(matrix,44909,{.3,.001,now});
    const auto review=plan();
    const auto& row=review.direct.at(44909);
    require(review.station&&row.samples==3&&row.passes==2&&row.pending_samples&&row.pending_phase&&
            row.validated_utc==now&&review.accepted.relay_observations.empty()&&fs::is_empty(tmp.path),
            "Review changed files, counted duplicates or missed the latest validation");
    require(save()&&disk.observations.at(44909).size()==3&&disk.adjustments.at(44909).shift_seconds==.3&&
            disk.relay_observations.empty()&&!matrix.relay_observations.empty()&&!save(),
            "Shared save lost live evidence, leaked traffic or duplicated changes");
    clock+=10;
    matrix.finish_validation(44909,Adjustment{.31,.001,clock});
    for(auto& s:matrix.observations.at(44909))s.receiver_tag=0;
    require(save()&&disk.adjustments.at(44909).reference_utc==clock&&disk.receiver_tag==123&&
            std::ranges::all_of(disk.observations.at(44909),[](const auto& s){return !s.receiver_tag;})&&!save(),
            "Validated samples retained stale centering or conflicted with their original tags");
    matrix.observations[44909].front().received_rf_hz+=15;
    require_error([&]{save();},"Conflicting measurements accepted at a shared UTC");
    matrix.observations[44909]=disk.observations.at(44909);
    matrix.observations[44909].erase(matrix.observations[44909].begin()+1);
    legacy.observations[44909].push_back({435605000,now+1,435605011,123});
    require(save()&&disk.observations.at(44909).size()==3&&disk.observations.at(44909)[1].utc==now&&
            disk.observations.at(44909).back().utc==now+1&&!save(),
            "Partial time correction loss or restoration of a discarded sample");
    exchange.reject_phase(matrix,44909,clock);
    require(plan().direct.at(44909).pending_withdrawal&&save()&&!disk.adjustments.contains(44909)&&!save(),
            "A rejected phase survived shared save");
    legacy.observations[44909].push_back({435605000,now+2,435605011,123});
    editor.chosen=other.chosen+std::chrono::seconds{1}; // Matrix is the more recent station.
    legacy.radius_miles=10;
    require(plan().deferred&&!save(),"Different uncertainty radius crossed receiver scopes");
    legacy.radius_miles=disk.radius_miles;
    legacy.receiver_tag=888;
    for(auto& sample:legacy.observations[44909])sample.receiver_tag=888;
    require(plan().deferred&&!save(),"Receiver histories mixed");
    legacy=disk;
    matrix.observations.clear();
    legacy.observations[44909].push_back({435605000,now+3,435605013,123});
    require(save()&&disk.observations.at(44909).size()==1&&!save(),
            "Reset revived old samples or dropped new ones from the other receiver");
    matrix.observations.clear();
    require(save()&&disk.observations.empty()&&!save(),"Explicit reset revived old samples");

    matrix.apply_imports({{44909,{tle1,tle2}}});
    exchange.publish_imports(matrix,a);
    // A stale Legacy parent cannot be attached to an import. An unrelated
    // publication from another process must still enter the normal watcher.
    legacy.receiver_tag=123;
    legacy.observations[44909]={{435605000,now-10,435605010,123}};
    Predictions external;
    external.elements[43803]={
        "1 43803U 18099AX  26354.41881063  .00007959  00000-0  20451-3 0  9991",
        "2 43803  97.3908  58.4078 0004220 336.2762  23.8289 15.39557772442222"};
    save_predictions(tmp.path,external,now);
    disk=load_latest(tmp.path);
    require(plan().imports&&save()&&disk.elements.at(44909).line1==tle1&&disk.observations.empty()&&
            !exchange.pending_imports(),"Stale history followed an import");
    PredictionWatcher watcher;
    watcher.refresh(tmp.path,matrix,a,true);
    require(matrix.elements.at(43803)==disk.elements.at(43803)&&matrix.elements==a.elements,
            "Save converted an external orbit into a pending import");
    require_error([&]{plan_predictions(disk,editor,other,*exchange.imports_only(),now);},
                  "Simulation crossed the live save boundary");
}

void validated_auto_learning() {
    TemporaryDirectory tmp;
    constexpr double now=1700000000;
    auto baseline=load_latest(tmp.path);
    auto live=baseline;
    live.site=Site{30,-97,150};
    live.receiver_tag=123;
    live.observations[44909]={{435605000,now,435605010,123}};
    live.relay_observations[{44909,435612000}].push_back(
        {now,-1,.1,123,Detection::ft4,Site{40,-78,0},435612010});
    require(save_validated_prediction_learning(tmp.path,live,baseline,now).empty()&&fs::is_empty(tmp.path),
            "Station or observation-only changes triggered automatic saving");
    live.finish_validation(44909,Adjustment{.25,.001,now});
    auto moved=live;
    moved.site->latitude_deg+=1;
    auto edited=live;
    edited.elements[44909]={tle1,tle2};
    require(save_validated_prediction_learning(tmp.path,moved,baseline,now).empty()&&
            save_validated_prediction_learning(tmp.path,edited,baseline,now).empty()&&fs::is_empty(tmp.path),
            "Saving reused a validation under a different station or orbit");

    // Legacy refreshes the local store on entry to Screensaver. Keep the
    // completed validation with the observations across this transition.
    auto refreshed=load_latest(tmp.path);
    refreshed.site=live.site;
    refreshed.retain_session_learning(live,baseline);
    auto other_panel=baseline;
    const auto path=save_validated_prediction_learning(tmp.path,refreshed,baseline,now+60);
    require(!path.empty(),"Opting in missed a fit completed before Screensaver");
    const auto text=contents(path);
    const auto restored=load_latest(tmp.path);
    const auto parent=text.find("PARENT 44909 ");
    require(text.starts_with("DATAPUMP-LEARNING 2\n")&&parent!=text.npos&&
            text.find("RELAY")==text.npos&&text.find("TLE ")==text.npos&&
            text.find(live.elements.at(44909).line1)==text.npos&&
            text.find(live.elements.at(44909).line2)==text.npos&&
            restored.site==live.site&&restored.adjustments==live.adjustments&&
            restored.observations==live.observations&&restored.relay_observations.empty()&&
            restored.validations.empty(),"Automatic publication lost context or saved non-beacon data");
    require(save_validated_prediction_learning(tmp.path,live,baseline,now+61).empty()&&
            save_validated_prediction_learning(tmp.path,live,other_panel,now+62).empty()&&
            other_panel.adjustments==live.adjustments,"A panel duplicated published learning");
    live.observations[44909].push_back({435605000,now+120,435605020,123});
    require(save_validated_prediction_learning(tmp.path,live,baseline,now+120).empty(),
            "New observations reused a previous validation");
    auto different_receiver=live;
    different_receiver.bind_receiver(321);
    require(save_validated_prediction_learning(tmp.path,different_receiver,baseline,now+122).empty()&&
            load_latest(tmp.path).adjustments==live.adjustments,"Changing receivers retired a valid fit");
    live.finish_validation(44909,std::nullopt);
    require(!save_validated_prediction_learning(tmp.path,live,baseline,now+180).empty()&&
            load_latest(tmp.path).adjustments.empty(),"Validated retirement did not survive a restart");
}

void learning_fingerprint_format() {
    TemporaryDirectory tmp;
    constexpr double now=1700000000;
    auto baseline=load_latest(tmp.path);
    auto live=baseline;
    live.site=Site{30,-97,150};
    live.receiver_tag=123;
    live.adjustments[44909]={.25,.001,now};
    live.adjustments[43803]={.5,.001,now};
    live.observations[44909]={{435605000,now,435605010,123}};
    const auto path=save_prediction_changes(tmp.path,live,baseline,now);
    auto contents_text=contents(path);
    const auto& orbit=live.elements.at(44909);
    require(contents_text.find(orbit.line1)==contents_text.npos&&contents_text.find(orbit.line2)==contents_text.npos,
            "A learning event contains original orbit lines");

    // A fingerprint mismatch makes the learning event inapplicable. Preserve
    // the rest of the numeric record and verify a fresh catalog orbit remains.
    const auto parent=contents_text.find("PARENT 44909 ");
    require(parent!=contents_text.npos,"Learning event omitted its parent fingerprint");
    const auto digit=parent+std::string_view("PARENT 44909 ").size();
    contents_text[digit]=contents_text[digit]=='0'?'1':'0';
    std::ofstream(path,std::ios::binary|std::ios::trunc)<<contents_text;
    const auto mismatched=load_latest(tmp.path);
    require(!mismatched.adjustments.contains(44909)&&!mismatched.observations.contains(44909)&&
            mismatched.adjustments.at(43803)==live.adjustments.at(43803)&&!mismatched.warnings.empty(),
            "A stale parent fingerprint was applied or dropped unrelated valid learning");
    contents_text[digit]=';';
    std::ofstream(path,std::ios::binary|std::ios::trunc)<<contents_text;
    const auto malformed=load_latest(tmp.path);
    require(malformed.adjustments.empty()&&!malformed.warnings.empty(),
            "An invalid fingerprint did not reject the entire malformed event");

    // Version 1 remains readable for existing user data. Its TLE association
    // must match the current catalog element before its numeric fit is used.
    std::ostringstream old;
    old<<"DATAPUMP-LEARNING 1\nSITE 30 -97 150\nRADIUS 5\nRECEIVER 123\n"
       <<"PARENT 44909\n"<<orbit.line1<<'\n'<<orbit.line2<<'\n'
       <<"ADJUST 44909 0.25 0.001 "<<now<<"\n"
       <<"OBSCTX 44909\n"<<orbit.line1<<'\n'<<orbit.line2<<'\n'
       <<"SITE 30 -97 150\nRADIUS 5\n"
       <<"OBSRX 435605000 "<<now<<" 435605010 123\nENDOBS\nEND\n";
    std::ofstream(path,std::ios::binary|std::ios::trunc)<<old.str();
    // A v1 file identifies only the TLE. Its fit cannot transfer to a
    // higher-precision GP parent even when both round to the same lines.
    if(orbit.precise) {
        const auto precise=load_latest(tmp.path);
        require(!precise.adjustments.contains(44909)&&!precise.observations.contains(44909)&&
                !precise.warnings.empty(),"Version 1 learning crossed a GP parent change");
    }
    const auto legacy=load_latest(tmp.path,{{44909,{orbit.line1,orbit.line2}}});
    require(legacy.adjustments.contains(44909)&&legacy.observations.contains(44909),
            "Previously saved version 1 learning data is no longer readable");

    TemporaryDirectory invalid_tmp;
    auto invalid_baseline=load_latest(invalid_tmp.path);
    auto invalid_live=invalid_baseline;
    invalid_live.site=Site{30,-97,150};
    invalid_live.observations[44909]={{435605000,now,std::numeric_limits<double>::quiet_NaN(),0}};
    invalid_live.finish_validation(44909,Adjustment{.25,.001,now});
    require_error([&] {
        save_validated_prediction_learning(invalid_tmp.path,invalid_live,invalid_baseline,now);
    },"A nonfinite learned prediction was automatically saved");
    invalid_live.observations.clear();
    invalid_live.finish_validation(44909,Adjustment{.25,.001,253402300800.});
    require_error([&] {
        save_validated_prediction_learning(invalid_tmp.path,invalid_live,invalid_baseline,now);
    },"An out-of-range fit time was automatically saved");
    require(fs::is_empty(invalid_tmp.path),"Rejected numeric prediction created a file");
}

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
    require(contents(latest).find("RADIUS 5\n") != std::string::npos, "Missing station radius");
    const std::string old = "DATAPUMP-SATELLITES 1\nSITE 40 -78 123.5\nTLE 44909\n"
        + el.line1 + "\n" + el.line2 + "\nOBSCTX 44909\n" + el.line1 + "\n" + el.line2
        + "\nSITE 40 -78 123.5\nOBS 435605000 1700000000 435605100\nENDOBS\nEND\n";
    // Older snapshots have no radius record and retain their original site
    // and observation context. Malformed new snapshots must be skipped.
    {
        std::ofstream legacy(tmp.path / "2023-11-15-01_00.satpred");
        legacy << old;
    }
    auto restored = load_latest(tmp.path);
    require(restored.warnings.empty() && restored.radius_miles == 5 && restored.site &&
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
    require(first.filename() == "2023-11-14-22_13-002.satpred", "UTC filename mismatch");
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
    // Keep the JO-97 orbit that produced the five fixed training peaks
    // below. A newer catalog changes their geometry and caller validation.
    const Elements elements{
        "1 43803U 18099AX  26356.43366534  .00007441  00000-0  19115-3 0  9997",
        "2 43803  97.3905  60.4412 0004076 327.3587  32.7406 15.39587930442532"};
    const Orbit orbit(elements);
    require(orbit.norad()==mode.norad,"Wrong relay fixture");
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
    require(!loaded.relay_observations.contains(key) && loaded.adjustments.empty(),
            "Relayed station metadata was written to disk");
    auto baseline=p;
    auto current=p;
    current.relay_observations[key].front().caller+=1;
    require(save_prediction_changes(tmp.path,current,baseline,now+60).empty(),
            "A relayed-signal metadata change caused a prediction file write");

    std::ifstream input(file);
    const std::string original{std::istreambuf_iterator<char>(input), {}};
    require(original.find("RELAY") == original.npos && original.find("QTH") == original.npos,
            "Saved prediction file contains relayed-signal metadata");
    const auto prior_samples=live.observations();
    const auto& prior=prior_samples.front();
    std::ostringstream old_record;
    old_record<<"RELAYCTX "<<mode.norad<<' '<<static_cast<std::int64_t>(mode.downlink_hz)<<'\n'
              <<elements.line1<<'\n'<<elements.line2<<'\n'
              <<"SITE "<<site.latitude_deg<<' '<<site.longitude_deg<<' '<<site.altitude_m<<'\n'
              <<"RADIUS 5\nRELAY "<<prior.utc<<' '<<prior.rf_drift_hz_s<<' '
              <<prior.uncertainty_hz_s<<' '<<prior.caller<<' '
              <<(prior.kind==Detection::ft4?4:8)<<" 0\nENDRELAY\n";
    std::ostringstream legacy;
    legacy << "DATAPUMP-SATELLITES 1\nSITE " << site.latitude_deg << ' ' << site.longitude_deg << ' '
           << site.altitude_m << "\nRADIUS 5\nTLE " << mode.norad << '\n'
           << elements.line1 << '\n' << elements.line2 << '\n' << old_record.str() << "END\n";
    {
        std::ofstream out(tmp.path/"2099-01-01-00_00.satpred");
        out<<legacy.str();
    }
    require(load_latest(tmp.path).relay_observations.contains(key),
            "Older prediction file format with relay observations is no longer readable");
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
            !loaded.observations.empty() && loaded.relay_observations.empty(),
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
    const auto file = save_predictions(tmp.path, p, 1700000100);
    const auto loaded = load_latest(tmp.path);
    require(loaded.relay_observations.empty(), "Relayed-signal metadata was persisted");
    require(loaded.observations.at(44909)[0].receiver_tag == 0 &&
            loaded.observations.at(44909)[1].receiver_tag == UINT64_MAX &&
            loaded.receiver_tag==UINT64_MAX, "Tagged numeric calibration context did not round trip");
    auto invalid = p;
    invalid.observations[43700] = {{10489500000., 1700000000, 10489500100., 1}};
    require_error([&] { save_predictions(tmp.path, invalid, 1700000100); }, "Ground-fed beacon tagged");
    std::ifstream input(file);
    const std::string original{std::istreambuf_iterator<char>(input), {}};
    const auto obs = original.find("OBSRX ");
    const auto ctx = original.find("OBSCTX 44909");
    require(obs != original.npos && ctx != original.npos && original.find("RELAY") == original.npos,
            "Missing numeric observations or found relayed-signal metadata");
    auto rejected = [&](std::string bad) {
        {
            std::ofstream out(tmp.path / "2099-01-01-00_00.satpred");
            out << bad;
        }
        const auto fallback = load_latest(tmp.path);
        require(!fallback.warnings.empty() && fallback.observations.at(44909)[1].receiver_tag == UINT64_MAX &&
                fallback.relay_observations.empty(),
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
}

void published_disagreement() {
    TemporaryDirectory tmp;
    const Orbit original(tle1, tle2);
    const double base_utc = original.epoch_utc();
    auto make_update = [&](double elapsed_days, double phase_deg) {
        auto gp = original.gp();
        gp.epoch_utc = base_utc + elapsed_days * 86400.;
        gp.mean_anomaly_deg = std::fmod(gp.mean_anomaly_deg +
            gp.revs_per_day * elapsed_days * 360. + phase_deg, 360.);
        const auto lines = Orbit(gp).tle(44909);
        Predictions p;
        p.elements.emplace(44909, lines);
        return p;
    };
    constexpr double first_file = 1588291200.; // 2020-05-01 UTC
    save_predictions(tmp.path, make_update(0., 0.), first_file);
    save_predictions(tmp.path, make_update(.2, 2.), first_file + 3600.);
    save_predictions(tmp.path, make_update(.7, 5.), first_file + 7200.);
    auto loaded = load_latest(tmp.path);
    require(loaded.historical_disagreement.contains(44909) &&
            loaded.historical_disagreement.at(44909).km_per_day > 1.,
            "Cumulative sub-half-day publications did not produce a disagreement guard");
    const auto guarded = loaded.tracking_orbit(44909);
    require(guarded.disagreement_km_day() ==
                loaded.historical_disagreement.at(44909).km_per_day,
            "Tracking orbit dropped its publication-history guard");
    TemporaryDirectory fresh;
    save_predictions(fresh.path, loaded, first_file + 9000.);
    require(load_latest(fresh.path).tracking_orbit(44909).disagreement_km_day() == 0,
            "Session-only disagreement was serialized into a prediction file");

    save_predictions(tmp.path, make_update(.8, 5.), first_file + 8100.);
    save_predictions(tmp.path, make_update(.8, 5.), first_file + 8400.);
    require(load_latest(tmp.path).tracking_orbit(44909).disagreement_km_day() ==
                guarded.disagreement_km_day(), "Fast or duplicate updates lost the last comparison");
    save_predictions(tmp.path, make_update(32., 10.), first_file + 9600.);
    require(load_latest(tmp.path).tracking_orbit(44909).disagreement_km_day() == 0,
            "A publication gap longer than four weeks retained an old disagreement");
    save_predictions(tmp.path, make_update(33., 20.), first_file + 9900.);
    require(load_latest(tmp.path).tracking_orbit(44909).disagreement_km_day() > 1.,
            "A comparable publication after a gap did not restore the guard");

    // Replacing the exact element set invalidates the old bound even when a
    // caller keeps the Prediction object instead of replaying the directory.
    const auto before = loaded.historical_disagreement.at(44909).km_per_day;
    const auto replacement = builtin_elements().at(44909);
    require(import_elements(loaded, replacement.line1 + "\n" + replacement.line2) == 1,
            "Changed publication fixture was not imported");
    require(!loaded.historical_disagreement.contains(44909) &&
            loaded.tracking_orbit(44909).disagreement_km_day() == 0 && before > 0,
            "Replaced element set retained a stale disagreement guard");
    // An epoch rollback retires the active pair and its diagnostic.
    save_predictions(tmp.path, make_update(0., 0.), first_file + 10800.);
    loaded = load_latest(tmp.path);
    require(!loaded.historical_disagreement.contains(44909) &&
            loaded.tracking_orbit(44909).disagreement_km_day() == 0,
            "Epoch rollback retained a stale disagreement guard");
    require(!loaded.historical_disagreement.contains(43803),
            "One satellite's history leaked into another satellite");
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 3 && std::string_view(argv[1]) == "--check-updater") check_updater(argv[2]);
        else {
            paths(); mixed_beacons(); radii(); exercise(); prediction_history(); validated_auto_learning();
            learning_fingerprint_format(); receiver_history(); shared_manual_review();
            relay_persistence(); tagged_observations(); receiver_binding(); published_disagreement();
        }
    }
    catch (const std::exception& e) {
        std::cerr << "Satellite storage test failed: " << e.what() << '\n';
        return 1;
    }
    std::cout << "Satellite storage tests passed\n";
}
