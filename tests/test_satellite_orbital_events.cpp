#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/storage.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
using namespace datapump::satellite;
namespace fs = std::filesystem;

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

struct TemporaryDirectory {
    fs::path path;
    TemporaryDirectory() {
        const auto seed=std::chrono::steady_clock::now().time_since_epoch().count();
        path=fs::temp_directory_path()/ ("datapump-orbital-events-"+std::to_string(seed));
        if(!fs::create_directory(path))throw std::runtime_error("Cannot create test directory");
    }
    ~TemporaryDirectory(){std::error_code ec;fs::remove_all(path,ec);}
};

std::string read(const fs::path& p) {
    std::ifstream in(p,std::ios::binary);
    return {std::istreambuf_iterator<char>(in),{}};
}

fs::path named(const fs::path& dir,std::string_view name) {
    const auto path=dir/name;
    require(fs::is_regular_file(path),"Expected prediction companion is missing");
    return path;
}

std::string record(const GeneralPerturbations& e) { return gp_kvn(e); }

void check_pair(const fs::path& dir,std::string_view stem) {
    const auto tle_text=read(named(dir,std::string(stem)+"-TLE.tle"));
    const auto omm_text=read(named(dir,std::string(stem)+"-OMM.kvn"));
    require(tle_text.find("1 44909")!=std::string::npos&&tle_text.find("\n2 44909")!=std::string::npos,
            "Paired event did not carry a standard TLE");
    require(omm_text.find("ECCENTRICITY = ")!=std::string::npos&&
            omm_text.find("BSTAR = ")!=std::string::npos&&
            omm_text.find("AMSAT_NAME")==std::string::npos&&
            omm_text.find("OBJECT_NAME")==std::string::npos,
            "Paired event did not carry sanitized high precision numeric data");
}

GeneralPerturbations precise_rs44() {
    auto gp=Orbit(builtin_elements().at(44909)).gp();
    // Both changes are below the field resolution of ordinary TLE records.
    // The first changes the eighth eccentricity decimal, the second preserves
    // more of the linear drag value than the compact TLE field can carry.
    gp.eccentricity+=1e-8;
    gp.bstar=0.000012345678901;
    return gp;
}

void parse_and_save_round_trip() {
    TemporaryDirectory tmp;
    const double event_utc=1700000000.;
    auto current=load_latest(tmp.path);
    auto baseline=current;
    const auto gp=precise_rs44();
    const auto incoming=parse_gp_kvn(record(gp));
    require(incoming.size()==1&&incoming.at(44909).precise&&
            incoming.at(44909).precise->eccentricity==gp.eccentricity&&
            incoming.at(44909).precise->bstar==gp.bstar,
            "GP KVN input discarded higher precision numeric data");
    require(import_elements(current,record(gp))==1&&current.elements.at(44909).precise,
            "GP KVN import did not replace the ordinary prediction");
    const auto saved=save_prediction_changes(tmp.path,current,baseline,event_utc);
    require(!saved.empty(),"Prediction save did not return its event path");
    const std::string stem="2023-11-14-22_13";
    check_pair(tmp.path,stem);
    const auto restored=load_latest(tmp.path);
    require(restored.elements.at(44909).precise==incoming.at(44909).precise,
            "Saved higher precision orbit did not survive replay");
    const auto before=Orbit(restored.elements.at(44909)).gp();
    require(before.eccentricity==gp.eccentricity&&before.bstar==gp.bstar,
            "Propagator did not receive the retained GP values");

    TemporaryDirectory full;
    const auto full_saved=save_predictions(full.path,restored,event_utc);
    require(!full_saved.empty(),"Full prediction save did not return its event path");
    check_pair(full.path,stem);
}

void per_satellite_chronology_and_removal() {
    TemporaryDirectory tmp;
    auto p=load_latest(tmp.path);
    auto base=p;
    auto rs=precise_rs44();
    auto jo=Orbit(p.elements.at(43803)).gp();
    jo.eccentricity+=1e-8;
    require(import_elements(p,record(rs)+record(jo))==2,"Two-object GP input did not import");
    const auto first=save_prediction_changes(tmp.path,p,base,1700000000.);
    const auto stem=first.filename().string().substr(0,16);
    const auto original_tle=named(tmp.path,stem+"-TLE.tle");
    const auto original_omm=named(tmp.path,stem+"-OMM.kvn");
    auto state=load_latest(tmp.path);
    require(state.elements.at(44909).precise&&state.elements.at(43803).precise,
            "A multi-satellite GP event lost one precise orbit");

    // A later HF-distributable TLE-only event replaces only its own object.
    auto update=state;
    const auto ordinary=Orbit(builtin_elements().at(44909)).tle(44909);
    require(import_elements(update,ordinary.line1+"\n"+ordinary.line2+"\n")==1,
            "A later ordinary TLE did not import");
    std::ofstream(tmp.path/"2023-11-14-22_14-TLE.tle") << ordinary.line1 << '\n' << ordinary.line2 << '\n';
    state=load_latest(tmp.path);
    require(!state.elements.at(44909).precise&&state.elements.at(43803).precise,
            "Later TLE-only update did not replace one satellite independently");

    // Removing that one update restores the previous precise revision. A
    // missing companion also falls back safely to its remaining TLE.
    for(const auto& entry:fs::directory_iterator(tmp.path))
        if(entry.path().filename().string().starts_with("2023-11-14-22_14-")) fs::remove(entry.path());
    state=load_latest(tmp.path);
    require(state.elements.at(44909).precise&&state.elements.at(43803).precise,
            "Removing a later single-satellite event did not reveal the earlier GP pair");
    const auto lines=read(original_tle);
    fs::remove(original_tle);
    state=load_latest(tmp.path);
    require(state.warnings.empty()&&state.elements.at(44909).precise==rs&&
            state.elements.at(43803).precise==jo,"Standalone KVN prediction failed");
    std::ofstream(original_tle)<<"1 bad TLE\n";
    state=load_latest(tmp.path);
    require(!state.warnings.empty()&&state.elements.at(44909).precise==rs,
            "A malformed TLE prevented fallback to KVN");
    std::ofstream(original_tle)<<lines;
    std::ofstream(original_omm)<<"CCSDS_OMM_VERS = 2.0\nEPOCH = None\n";
    state=load_latest(tmp.path);
    require(!state.warnings.empty()&&state.elements.at(44909)==Orbit(rs).tle(44909),
            "A malformed KVN prevented fallback to TLE");
    fs::remove(original_omm);
    state=load_latest(tmp.path);
    require(!state.elements.at(44909).precise&&!state.elements.at(43803).precise,
            "Removing one companion did not leave a usable TLE fallback");
}

void learning_is_bound_to_precise_parent() {
    TemporaryDirectory tmp;
    auto current=load_latest(tmp.path);
    auto baseline=current;
    auto gp=precise_rs44();
    require(import_elements(current,record(gp))==1,"Initial precise orbit import failed");
    save_prediction_changes(tmp.path,current,baseline,1700000000.);
    baseline=load_latest(tmp.path);
    current=baseline;
    current.site=Site{30,-97,150};
    const double when=1700000200.;
    current.finish_validation(44909,Adjustment{.25,.001,when});
    const auto learning=save_validated_prediction_learning(tmp.path,current,baseline,when);
    require(!learning.empty()&&read(learning).find("CCSDS_OMM_VERS")==std::string::npos&&
            read(learning).find(current.elements.at(44909).line1)==std::string::npos,
            "Automatic saving published orbital records with local adjustments");
    const auto reference=tmp.path/"references";
    check_pair(reference,learning.stem().string());
    const auto saved_gp=parse_gp_kvn(read(reference/(learning.stem().string()+"-OMM.kvn")));
    require(saved_gp.size()==1&&saved_gp.at(44909).precise==gp,
            "Local validation did not archive its own precise parent alongside the timing event");
    auto with_fit=load_latest(tmp.path);
    require(with_fit.adjustments.contains(44909),"Numeric local learning was not saved");

    auto changed=with_fit;
    auto changed_base=with_fit;
    gp.eccentricity+=1e-8;
    require(Orbit(changed.elements.at(44909)).tle(44909)==Orbit(gp).tle(44909),
            "Fixture GP orbits no longer round to the same TLE");
    // Replace the parent *in place*, so only the stored fingerprint can
    // distinguish the old fit from one for the revised high-precision orbit.
    const auto file=named(tmp.path,"2023-11-14-22_13-OMM.kvn");
    const auto original=read(file);
    std::ofstream(file)<<record(gp);
    const auto mismatched=load_latest(tmp.path);
    require(mismatched.elements.at(44909).precise==gp&&
            !mismatched.adjustments.contains(44909)&&!mismatched.warnings.empty(),
            "Learning digest did not distinguish equal TLEs with different precision");
    std::ofstream(file)<<original;
    require(import_elements(changed,record(gp))==1,"More precise revised parent was ignored");
    save_prediction_changes(tmp.path,changed,changed_base,when+60);
    const auto refreshed=load_latest(tmp.path);
    require(refreshed.elements.at(44909).precise&&
            refreshed.elements.at(44909).precise->eccentricity==gp.eccentricity&&
            !refreshed.adjustments.contains(44909),
            "A fit bound to a distinct precise orbit was reused because its TLE rounded the same");
}

void running_predictions_follow_independent_updates() {
    TemporaryDirectory tmp;
    PredictionWatcher watch;
    auto current=load_latest(tmp.path);
    auto base=current;
    current.site=Site{30,-97,150};
    current.bind_receiver(42);
    current.finish_validation(43803,Adjustment{.125,0,1700000100.});
    require(watch.refresh(tmp.path,current,base).empty(),"Initial poll changed active observations");

    auto rs=precise_rs44();
    const auto path=tmp.path/"2023-11-14-22_13-OMM.kvn";
    std::ofstream(path)<<record(rs);
    require(watch.refresh(tmp.path,current,base,true)==std::vector<int>{44909}&&
            current.elements.at(44909).precise==rs&&base.elements.at(44909).precise==rs&&
            current.validations.contains(43803)&&current.site==Site{30,-97,150}&&!base.site,
            "New orbit disturbed another object's live evidence or an unsaved site");
    current.finish_validation(44909,Adjustment{.25,0,1700000200.});
    const auto stamp=fs::last_write_time(path);
    const auto previous=rs;
    rs.eccentricity+=1.e-8;
    require(Orbit(previous).tle(44909)==Orbit(rs).tle(44909),"Test needs identical rounded TLEs");
    std::ofstream(path)<<record(rs);
    fs::last_write_time(path,stamp);
    require(watch.refresh(tmp.path,current,base,true)==std::vector<int>{44909}&&
            current.elements.at(44909).precise==rs&&!current.adjustments.contains(44909)&&
            !current.validations.contains(44909)&&current.adjustments.contains(43803),
            "A same-name, same-epoch GP revision kept obsolete evidence");
    save_predictions(tmp.path/"exports",current,1700000300.);
    fs::remove(path);
    require(watch.refresh(tmp.path,current,base,true)==std::vector<int>{44909}&&
            current.elements.at(44909)==builtin_elements().at(44909),
            "Manual export entered the active catalog or the removed revision remained active");

    require(import_elements(current,record(previous))==1,"Could not stage a local orbit edit");
    std::ofstream(path)<<record(rs);
    require(watch.refresh(tmp.path,current,base,true).empty()&&
            current.elements.at(44909).precise==previous&&base.elements.at(44909)==builtin_elements().at(44909),
            "Refresh erased a local import or advanced the conflicting baseline");
    bool refused=false;
    try {save_prediction_changes(tmp.path,current,base,1700000400.);}
    catch(const std::invalid_argument&) {refused=true;}
    require(refused,"Concurrent orbit edit was overwritten after refresh");
}

void learning_monitor_and_companion_collisions() {
    TemporaryDirectory tmp;
    auto current=load_latest(tmp.path);
    auto base=current;
    current.site=Site{30,-97,150};
    current.bind_receiver(41);
    auto writer=current;
    writer.bind_receiver(42);
    auto writer_base=base;
    const double utc=1700000000.;
    const Adjustment first{.125,0,utc};
    writer.finish_validation(44909,first);
    const auto folder=tmp.path/"references";
    fs::create_directory(folder);
    // The station gets the first stem. A preexisting second companion
    // must roll back only our first link and leave the old file untouched.
    const auto conflict=folder/"2023-11-14-22_13-001-OMM.kvn";
    std::ofstream(conflict)<<"prior";
    const auto saved=save_validated_prediction_learning(tmp.path,writer,writer_base,utc);
    require(read(conflict)=="prior"&&!fs::exists(folder/"2023-11-14-22_13-001-TLE.tle")&&
            saved.stem()=="2023-11-14-22_13-002","Partial parent pair leaked after publication conflict");
    check_pair(folder,saved.stem().string());
    PredictionWatcher watch;
    require(watch.refresh(tmp.path,current,base).empty()&&!current.adjustments.contains(44909),
            "Another receiver's fit was installed");
    current.bind_receiver(42);
    current.radius_miles=0;
    require(watch.refresh(tmp.path,current,base,true).empty(),"Mismatched station radius used for a fit");
    current.radius_miles=5;
    require(watch.refresh(tmp.path,current,base)==std::vector<int>{44909}&&
            current.adjustments.at(44909)==first&&base.adjustments.at(44909)==first&&base.site==current.site,
            "A newly matching receiver or station did not pick up a validated correction");
    require(watch.refresh(tmp.path,current,base,true).empty(),"A no-op poll reported a change");
    writer.finish_validation(44909,std::nullopt);
    save_validated_prediction_learning(tmp.path,writer,writer_base,utc+60.);
    require(watch.refresh(tmp.path,current,base,true)==std::vector<int>{44909}&&
            !current.adjustments.contains(44909)&&!base.adjustments.contains(44909)&&current.receiver_tag==42,
            "Retiring the last fit failed to reach the active scheduler");
    current.finish_validation(44909,Adjustment{.75,0,utc+300.});
    writer.finish_validation(44909,Adjustment{.33,0,utc+120.});
    save_validated_prediction_learning(tmp.path,writer,writer_base,utc+120.);
    require(watch.refresh(tmp.path,current,base,true).empty()&&
            current.adjustments.at(44909).shift_seconds==.75&&current.validations.contains(44909),
            "An older accepted result displaced a newer unsaved validation");
}

void invalid_and_conflicting_companions() {
    TemporaryDirectory tmp;
    auto p=load_latest(tmp.path);
    const auto valid=precise_rs44();
    auto first=p;
    require(import_elements(first,record(valid))==1,"Valid companion fixture did not import");
    save_prediction_changes(tmp.path,first,p,1700000000.);
    const auto expected=load_latest(tmp.path);

    auto invalid=valid;
    invalid.eccentricity+=1e-6;
    const auto tle=Orbit(valid).tle(44909);
    // Same logical filename with an OMM that does not round to the paired TLE.
    std::ofstream(tmp.path/"2023-11-14-22_14-TLE.tle")<<tle.line1<<'\n'<<tle.line2<<'\n';
    auto jo=Orbit(expected.elements.at(43803)).gp();
    jo.bstar+=1e-11;
    std::ofstream(tmp.path/"2023-11-14-22_14-OMM.kvn")<<record(invalid)<<record(jo);
    const auto conflict=load_latest(tmp.path);
    require(!conflict.warnings.empty()&&
            conflict.elements.at(44909)==expected.elements.at(44909)&&
            conflict.elements.at(43803).precise==jo,
            "Conflicting precision companion changed the active orbit");
    fs::remove(tmp.path/"2023-11-14-22_14-OMM.kvn");
    fs::remove(tmp.path/"2023-11-14-22_14-TLE.tle");
    require(load_latest(tmp.path).warnings.empty(),"Conflicting fixture not cleared");

    // The .satpred numeric learning format does not become a route for raw
    // OMM descriptions. Any such event is rejected as a whole.
    std::ofstream(tmp.path/"2023-11-14-22_15.satpred")
        <<"DATAPUMP-LEARNING 2\n"<<"PARENT 44909 "<<std::string(64,'0')<<'\n'
        <<"SITE 30 -97 150\nRADIUS 5\nNAME operator-controlled text\nEND\n";
    const auto rejected=load_latest(tmp.path);
    require(!rejected.warnings.empty()&&
            rejected.elements.at(44909)==expected.elements.at(44909),
            "Unrecognized prediction text was accepted into numeric learning");
}

} // namespace

int main() {
    parse_and_save_round_trip();
    per_satellite_chronology_and_removal();
    learning_is_bound_to_precise_parent();
    running_predictions_follow_independent_updates();
    learning_monitor_and_companion_collisions();
    invalid_and_conflicting_companions();
}
