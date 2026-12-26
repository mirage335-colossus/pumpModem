#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/observed.hpp"
#include "datapump/satellite/observation_exchange.hpp"
#include "datapump/satellite/orbital_files.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>

namespace {
using namespace datapump::satellite;
namespace fs=std::filesystem;

void require(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
struct Temp {
    fs::path path=fs::temp_directory_path()/("datapump-observed-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Temp() {require(fs::create_directory(path),"Cannot create fixture directory");}
    ~Temp() {std::error_code ec;fs::remove_all(path,ec);}
};
std::string read(const fs::path& path) {
    std::ifstream input(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(input),{}};
}
ObservedOrbit fit(const Predictions& p,int id,double when,double hz,double bias) {
    Orbit base(p.elements.at(id));
    auto m=base.mean_elements();
    m.revs_per_day+=.000123456789;
    return {Orbit::from_observed_elements(id,base.epoch_utc(),m,1.230015e-5),when,hz,bias};
}
template<class F> void refuses(F attempt) {
    try {attempt();}catch(const std::invalid_argument&) {return;}
    throw std::runtime_error("Invalid observation could be saved");
}
}

int main() {
    constexpr int slow=44909,fast=43803;
    constexpr double day=86400.;
    Temp tmp;
    Predictions data;
    data.elements=builtin_elements();
    data.site=Site{30.5,-97.8,255.5};
    data.receiver_tag=12345;
    const double now=std::floor(Orbit(data.elements.at(slow)).epoch_utc())+day;
    const auto a=fit(data,slow,now,435605000.,-2600.04),b=fit(data,fast,now,145840000.,-3.9);
    ObservedStore writer,reader;
    const auto root=tmp.path;
    require(reader.read(root,data,now).empty()&&!fs::exists(root/"observed"),"Read created files");
    {
        // A demonstrated check span travels only in the strictly numeric
        // local context. Exchanging the standard files alone confers no
        // extra lifetime. Old records still end at the final GP field.
        Temp legacy,extended;
        constexpr int sonate=59112;
        auto model=fit(data,sonate,now,145825000.,12.5);
        ObservedStore store;
        const auto original=store.save(legacy.path,data,{{sonate,model}},now);
        const auto companion=[](const fs::path& file,const char* suffix) {
            return file.parent_path()/(file.parent_path().filename().string()+suffix);
        };
        const auto row=read(companion(original,"-context.txt"));
        require(std::count(row.begin(),row.end(),' ')==28&&row.ends_with('\n'),
                "Legacy numeric observation format changed");
        model.tested_span_seconds=8.*day;
        model.tested_error_hz=2.;
        const double later=now+2.*day,expiry=observed_expiry(sonate,model);
        require(expiry>later,"A stable series provided no forecast improvement");
        const auto saved=store.save(extended.path,data,{{sonate,model}},later);
        const auto sidecar=companion(saved,"-context.txt");
        const auto prefix=row.substr(0,row.size()-1);
        require(read(sidecar)==prefix+" 691200 2\n"&&read(original)==read(saved)&&
                read(companion(original,"-OMM.kvn"))==read(companion(saved,"-OMM.kvn")),
                "Local confidence changed the standard orbit exchange");
        ObservedStore fresh;
        const auto restored=fresh.read(extended.path,data,later).at(sonate);
        require(restored.orbit.gp()==model.orbit.gp()&&restored.verified==now&&
                restored.tested_span_seconds==model.tested_span_seconds&&
                restored.tested_error_hz==model.tested_error_hz&&
                observed_expiry(sonate,restored)==expiry&&fresh.read(extended.path,data,expiry).empty(),
                "Confidence was lost on restart or outlived its evidence");
        ObservationExchange session;
        session.publish(data,sonate,model);
        std::map<int,ObservedOrbit> active,seeds;
        session.overlay(data,later,active,seeds);
        require(active.contains(sonate)&&seeds.contains(sonate)&&
                observed_expiry(sonate,active.at(sonate))==expiry,
                "The live exchange disagreed with the saved evidence");
        active.clear();
        session.overlay(data,expiry,active,seeds);
        require(active.empty(),"The live exchange extended expired evidence");
        for(const auto* bad:{" 691200"," 691200 2 3"," 691200 -1"," 691200 31"," 0 2",
                             " 0 0"," 9 1"," 691200 1e999"," 691200 2;"}) {
            std::ofstream(sidecar,std::ios::binary)<<prefix<<bad<<'\n';
            require(fresh.read(extended.path,data,later,true).empty()&&fresh.seeds().empty(),
                    "Malformed confidence metadata survived restart");
        }
        for(const auto span:{-1.,0.,now+1.,std::numeric_limits<double>::quiet_NaN()}) {
            model.tested_span_seconds=span;
            refuses([&]{store.save(extended.path,data,{{sonate,model}},now);});
            ObservationExchange invalid;
            invalid.publish(data,sonate,model);
            require(!invalid.last_receiver(),"Malformed evidence entered the live exchange");
        }
    }
    {
        Temp other;
        ObservedStore store;
        auto iss=fit(data,25544,now,145800000.,15.);
        for(double hz:{145800000.,145825000.,437550000.,437800000.,437825000.}) {
            iss.reference_hz=hz;
            store.save(other.path,data,{{25544,iss}},iss.verified);
            require(store.read(other.path,data,iss.verified,true).at(25544).reference_hz==hz,
                    "lost a surveyed ISS reference on restart");
            iss.verified+=60.;
        }
        iss.reference_hz=145990000.;
        refuses([&]{store.save(other.path,data,{{25544,iss}},iss.verified);});
    }
    auto unbound=data;
    unbound.receiver_tag=0;
    refuses([&]{writer.save(root,unbound,{{slow,a}},now);});
    auto invalid=a;
    invalid.reference_hz=145840000.;
    refuses([&]{writer.save(root,data,{{slow,invalid}},now);});
    invalid=a;invalid.bias_hz=std::numeric_limits<double>::quiet_NaN();
    refuses([&]{writer.save(root,data,{{slow,invalid}},now);});
    invalid=a;invalid.orbit=Orbit(data.elements.at(slow));
    refuses([&]{writer.save(root,data,{{slow,invalid}},now);});
    // Even a short-term hypothesis numerically inside the ordinary drag
    // bounds must never be published to the shared predictions directory.
    invalid.orbit=Orbit::receive_curve(slow,a.orbit.epoch_utc(),a.orbit.mean_elements(),a.orbit.gp().bstar);
    refuses([&]{writer.save(root,data,{{slow,invalid}},now);});
    refuses([&]{writer.save(root,data,{{fast,b}},now+2.*day);});
    require(!fs::exists(root/"observed"),"Rejected input left files");
    const auto tle=writer.save(root,data,{{slow,a},{fast,b}},now);
    const auto stem=tle.parent_path()/tle.parent_path().filename();
    const fs::path precise=stem.string()+"-OMM.kvn",scope=stem.string()+"-context.txt";
    require(tle.parent_path().parent_path()==root/"observed"&&tle==stem.string()+"-TLE.tle"&&
            parse_tle_file(read(tle)).size()==2&&parse_gp_kvn(read(precise)).at(slow).precise==a.orbit.gp(),
            "Standard and precise orbit exports disagree");
    const auto exported=load_latest(tle.parent_path());
    require(exported.warnings.empty()&&!exported.site&&exported.elements.at(slow).precise==a.orbit.gp()&&
            exported.elements.at(fast).precise==b.orbit.gp(),
            "The normal prediction loader did not recognize the exported pair");
    const auto text=read(scope);
    require(!text.empty()&&text.find_first_not_of("0123456789.e+- \n")==text.npos,
            "Observation metadata outside numeric alphabet");
    require(load_latest(root).elements==data.elements,"Scoped fit replaced a published orbit");
    auto saved=reader.read(root,data,now,true);
    require(saved.size()==2&&saved.at(slow).orbit.gp()==a.orbit.gp()&&
            !saved.at(slow).orbit.published()&&saved.at(slow).bias_hz==a.bias_hz&&
            saved.at(slow).reference_hz==a.reference_hz&&saved.at(slow).verified==a.verified,
            "Observation lost precision, reference or provenance");
    const auto original=saved.at(slow).orbit;
    require(reader.read(root,data,now+.1).at(slow).orbit.same_propagator(original),
            "Polling recreated an unchanged orbit");
    require(reader.read(root,data,now+2.*day).size()==1&&reader.read(root,data,now+7.*day).empty(),
            "A cached observation did not expire on schedule");
    require(reader.seeds().size()==2&&reader.seeds().at(slow).orbit.same_propagator(original)&&
            reader.rejected().empty(),"Operational expiry lost a seed or created a spurious rejection");
    require(reader.read(root,data,now+14.*day,true).empty()&&reader.seeds().size()==2&&
            reader.seeds().at(fast).orbit.gp()==b.orbit.gp()&&reader.seeds().at(fast).verified==now,
            "Restart lost a checked receive hint, rounded its orbit or prolonged its verification");
    require(reader.read(root,data,now+seed_horizon(fast)+.01).empty()&&reader.seeds().size()==1&&
            reader.seeds().contains(slow),"Different receive-only drag scenarios shared a cutoff");
    require(reader.read(root,data,now+seed_horizon(slow)+.01).empty()&&reader.seeds().empty(),
            "Receive-only seed exceeded its search horizon");
    require(reader.read(root,data,now-1.,true).empty()&&reader.seeds().empty(),"Replayed a future observation");
    require(reader.read(root,data,now).size()==2,
            "Clock recovery stranded observations until the next disk update");
    require(reader.read(root,unbound,now,true).empty()&&reader.seeds().empty(),
            "Reused observations on an unbound receiver");
    auto moved=data;
    ++moved.receiver_tag;
    require(reader.read(root,moved,now,true).empty(),"Receiver binding ignored");
    moved=data;moved.site->latitude_deg+=1.e-10;
    require(reader.read(root,moved,now).empty(),"Station change ignored");
    moved=data;moved.radius_miles=0;
    require(reader.read(root,moved,now).empty(),"Station radius change ignored");
    auto gp=Orbit(data.elements.at(slow)).gp();
    gp.node_deg=std::nextafter(gp.node_deg,360.);
    moved=data;
    moved.elements.at(slow).precise=gp;
    require(Orbit(moved.elements.at(slow)).gp()==gp,"Sub-TLE mutation fixture failed");
    saved=reader.read(root,moved,now);
    require(saved.size()==1&&saved.contains(fast)&&reader.seeds().size()==1&&reader.seeds().contains(fast),
            "Sub-TLE parent change lost a sibling or retained old fit");
    const auto kvn=read(precise);
    std::ofstream(precise,std::ios::app)<<'!';
    require(reader.read(root,data,now,true).empty()&&reader.seeds().empty(),"Corrupt KVN restored");
    std::ofstream(precise,std::ios::binary)<<kvn;
    std::ofstream(scope,std::ios::app)<<"1 ;\n";
    require(reader.read(root,data,now,true).empty(),"Corrupt sidecar restored");
    std::ofstream(scope,std::ios::binary)<<text;
    const auto unchanged=writer.read(root,data,now,true).at(fast).orbit;
    writer.reject(root,data,slow,now,now);
    const auto fresh=writer.read(root,data,now);
    require(!fresh.contains(slow)&&fresh.at(fast).orbit.same_propagator(unchanged),
            "Immediate rejection left stale data or changed an unrelated propagator");
    saved=ObservedStore{}.read(root,data,now);
    require(saved.size()==1&&saved.contains(fast),"A rejected local trajectory reappeared on restart");
    {
        ObservedStore archive;
        require(archive.read(root,data,now+10.*day).empty()&&archive.seeds().size()==1&&
                archive.seeds().contains(fast)&&archive.rejected().size()==1&&archive.rejected().at(slow)==now,
                "Restart resurrected an expired rejected seed or lost its sibling");
        require(archive.read(root,data,now+seed_horizon(slow)+1.).empty()&&archive.seeds().empty()&&archive.rejected().empty(),
                "Stale retirement outlived seed eligibility");
        require(archive.read(root,data,now+8.*day).empty()&&archive.rejected().contains(slow),
                "Backward clock did not restore a valid veto");
        auto exact=data;exact.radius_miles=0;
        require(archive.read(root,exact,now+8.*day).empty()&&archive.seeds().empty()&&archive.rejected().empty(),
                "Radius change leaked receive hints or retirement records");
        require(archive.read(root,data,now+8.*day).empty()&&archive.seeds().contains(fast)&&
                archive.read(root,data,std::numeric_limits<double>::quiet_NaN()).empty()&&
                archive.seeds().empty()&&archive.rejected().empty(),
                "Invalid UTC retained stale receive hints or retirement records");
    }
    const auto later=fit(data,slow,now+.1,435605000.,-2599.);
    const auto next=writer.save(root,data,{{slow,later}},now+.1);
    require(next!=tle&&fs::exists(tle)&&writer.read(root,data,now+.1).at(slow).verified==later.verified,
            "A same-minute save replaced a previous event or left stale data");
    saved=reader.read(root,data,now+.1,true);
    require(saved.size()==2&&saved.at(slow).verified==later.verified,
            "A new check could not supersede rejection");
    // Another instance can withdraw just one companion, leaving the
    // observed directory untouched. Exercise ordinary receive polls.
    using namespace std::chrono_literals;
    auto poll=ObservedStore::Clock::now();
    const auto sibling=saved.at(fast).orbit;
    auto latest=fit(data,slow,now+1.,435605000.,-2598.);
    const auto newest=writer.save(root,data,{{slow,latest}},now+1.);
    const auto refresh=[&] {
        saved=reader.read(root,data,now+1.,false,poll+=2s);
        require(saved.at(fast).orbit.same_propagator(sibling),"Editing another event changed a sibling");
        return saved.at(slow).verified;
    };
    require(refresh()==latest.verified,"Ordinary polling missed a new fit");
    const auto bytes=read(newest);
    fs::remove(newest);
    require(refresh()==later.verified,"A missing companion did not restore the preceding fit");
    std::ofstream(newest,std::ios::binary)<<bytes;
    require(refresh()==latest.verified,"Restoring a companion did not restore its fit");
    const auto modified=fs::last_write_time(newest);
    std::ofstream(newest,std::ios::binary)<<"!"<<bytes.substr(1);
    fs::last_write_time(newest,modified+4s);
    require(refresh()==later.verified,"A same-size companion edit left a corrupt fit active");
    fs::remove(next);
    require(reader.read(root,data,now+1.,false,poll+2s).size()==1&&!reader.seeds().contains(slow),
            "A missing TLE did not invalidate its scoped event");
    require(reader.read(root,data,now+8.*day,false,poll+4s).empty()&&reader.seeds().contains(fast),
            "Unrelated expired seed was withdrawn");
    fs::remove(precise);
    require(reader.read(root,data,now+8.*day,false,poll+6s).empty()&&reader.seeds().empty(),
            "An expired seed survived withdrawal of its KVN companion");
#ifndef _WIN32
    Temp other;
    fs::create_directory_symlink(root/"observed",other.path/"observed");
    refuses([&]{writer.save(other.path,data,{{slow,a}},now);});
    require(reader.read(other.path,data,now).empty(),"Followed a linked observed directory");
#endif
}
