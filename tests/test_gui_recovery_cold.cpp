#include "../src/gui/recovery/run.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

#ifdef DATAPUMP_RECOVERY_WITHOUT_ELEMENTS
namespace datapump::satellite {
// The invented-orbit executable cannot fall back to an embedded TLE,
// even for its channel generator or post-run scoring.
std::map<int,Elements> builtin_elements() {
    throw std::logic_error("Unexpected catalog read in no-elements experiment");
}
}
#endif

namespace {
using namespace datapump;
using namespace gui::recovery_ui;
constexpr double origin=1798070400.;
void check(bool ok,const char* why) {if(!ok)throw std::runtime_error(why);}
void trial(int norad,Scenario scenario,double watts,Antenna antenna,unsigned days) {
    check(days>=1&&days<=7,"invalid experiment duration");
    const auto modes=satellite::catalog();
    const auto mode=std::ranges::find(modes,norad,&satellite::Mode::norad);
    check(mode!=modes.end(),"missing test relay");
    const unsigned id=mode-modes.begin();
    Settings s;
    s.targets={id};
    s.sky.site={30.503322,-97.801092,275};
    s.scenario=scenario;
    s.watts=watts;
    s.antenna=antenna;
    Budget unused;
    std::stop_source stop;
    ColdProgress result;
    unsigned last=0;
    bool checked_display=false;
    double freeze=0,earliest=0;
    std::optional<satellite::Orbit> candidate;
    std::cout<<modes[id].name<<" "<<watts<<" W "<<int(scenario)<<" antenna "<<int(antenna)<<std::endl;
    run(s,{},unused,stop.get_token(),[&](const Report& report) {
        const auto& row=report.rows.front();
        const auto& status=report.cold.at(id);
        check(!report.learned,"simulation attempted to publish into live predictions");
        if(!status.frozen_utc)check(report.recovered.empty(),"simulation leaked a position");
        if(status.passes!=result.passes||row.visits%2880==0||result.frozen_utc!=status.frozen_utc)
            std::cout<<"visit "<<row.visits<<" decoded "<<row.decodes<<" fragments "<<row.partials<<" arcs "
                     <<status.passes<<" readings "<<status.measurements<<" train "<<status.training<<" RMS "
                     <<status.training_rms<<" rejected "<<status.rejected<<std::endl;
        if(row.decodes&&!earliest)earliest=report.simulated_utc;
        if(status.frozen_utc&&status.frozen_utc!=freeze) {
            freeze=status.frozen_utc;candidate=report.recovered.at(norad);
        }
        if(status.checked) {
            check(candidate&&candidate->same_propagator(report.recovered.at(norad)),"holdout refit");
            check(report.checked_orbits.size()==1&&report.checked_orbits[0].orbit.same_propagator(*candidate),
                  "Export did not receive the later-checked fit");
            checked_display=report.progress.find("Later reception verified")!=std::string::npos;
            check(report.progress.find(scenario==Scenario::cold_fixed?"nearby fixed uplink":"compensated uplink")
                  !=std::string::npos,"wrong uplink model");
            std::cout<<report.progress<<std::endl;
        } else check(report.checked_orbits.empty(),"A provisional fit reached TLE export");
        result=status;last=row.visits;
        if(row.visits>=days*5760)stop.request_stop();
    });
    check(checked_display&&result.checked&&result.training>=4&&result.checks>=2&&result.verified_utc>freeze+1200.,
          "no independently recovered future pass before deadline");
    // Consult the withheld reference only after the receiver has stopped.
    ColdChannel channel(id,s.sky.site,scenario,antenna,watts,1);
    const auto predicted=satellite::predict_passes(*candidate,s.sky.site,freeze,86400.,{},3.);
    auto peak_error=[&](const satellite::Pass& p) {
        double peak=-90.,seconds=1.e6;
        for(int i=-1200;i<=1200;++i) {
            const auto pos=channel.truth(p.peak_utc+i*.25);
            if(pos&&pos->elevation_deg>peak) {peak=pos->elevation_deg;seconds=i*.25;}
        }
        return peak>0.?std::abs(seconds):1.e6;
    };
    double delta=1e6;
    for(const auto& p:predicted)
        if(p.start_utc<result.verified_utc&&p.end_utc>result.verified_utc-2400.)
            delta=std::min(delta,peak_error(p));
    std::cout<<"First decode "<<(earliest-origin)/3600<<" h, freeze "<<(freeze-origin)/3600<<" h, checked "
             <<last/240.<<" h, "<<result.checks<<" validation slots, worst "<<result.worst_hz
             <<" Hz, peak difference "<<delta<<" s"<<std::endl;
    check(delta<=120.,"false recovery or inaccurate future pass timing");
    if(result.next) {
        const auto future=peak_error(*result.next);
        std::cout<<"Next forecast peak error "<<future<<" s"<<std::endl;
        check(future<=120.,"post-validation forecast missed a pass");
    }
}
}
int main(int argc,char** argv) try {
#ifdef DATAPUMP_RECOVERY_WITHOUT_ELEMENTS
    const int variant=argc>2?std::stoi(argv[2]):3;
#else
    const int variant=argc>2?std::stoi(argv[2]):0;
#endif
    trial(argc>1?std::stoi(argv[1]):44881,variant==3?Scenario::cold_fixed:
          variant==2?Scenario::cold_moved:variant?Scenario::cold_random:Scenario::cold,
          argc>3?std::stod(argv[3]):150.,argc>4?Antenna(std::stoi(argv[4])):Antenna::omni,
          argc>5?std::stoul(argv[5]):4);
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
