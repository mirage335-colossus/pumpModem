#include "datapump/satellite/simulation.hpp"

#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>

using namespace datapump::satellite;
namespace {
constexpr double epoch=1800000000.;
void check(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
std::map<int,Orbit> orbits() {
    std::map<int,Orbit> result;
    for(const auto& [id,tle]:builtin_elements())
        result.emplace(id,Orbit(tle.line1,tle.line2));
    return result;
}
SurveySetup setup() {
    SurveySetup s;
    s.orbits=orbits();
    const auto p=s.orbits.at(43700).at(epoch,{0,0,0});
    check(p.has_value(),"QO-100 position unavailable");
    s.site={p->latitude_deg,p->longitude_deg,0};
    s.enabled.resize(catalog().size());
    s.enabled[2]=true;
    s.operation="listen";
    return s;
}
void selection() {
    const Candidate candidates[]={{0,20,20},{2,50,10}};
    check(!select_window({},0,false,{},0).index,"empty candidates");
    check(select_window(candidates,100,false,{},0).index==2,"oldest use");
    check(select_window(candidates,150,false,0,100).index==0,"active dwell");
    check(select_window(candidates,280,false,0,100).index==2,"dwell expiry");
    check(select_window(candidates,150,false,4,100).index==2,"removed active");
    check(select_window(candidates,0,true,{},0).index==0,"scan first");
    check(select_window(candidates,40,true,{},0).index==2,"scan second");
    const auto first=select_window(candidates,0,true,{},0);
    const auto second=select_window(candidates,80,true,{},0);
    check(first.beacon_tile&&first.tile_time==0,"beacon tile");
    check(!second.beacon_tile&&second.tile_time==0,"passband tile");
    check(select_window(candidates,160,true,{},0).tile_time==40,"next tile");
    check(listening_offset(4000,0)==0&&listening_offset(4000,40)==1800&&
          listening_offset(4000,80)==-1800&&listening_offset(4000,120)==3600&&
          listening_offset(4000,160)==-3600&&listening_offset(4000,200)==0,
          "overlapping listening windows");
    check(listening_offset(1000,40)==0&&
          listening_offset(std::numeric_limits<double>::infinity(),40)==0,"offset bounds");
}
void scene() {
    const auto config=setup();
    SurveyScene a(config,epoch),b(config,epoch);
    // A simulated second consists of eight continuous blocks, independent of
    // the wall time spent advancing them.
    for(int second=0;second<32;++second) {
        for(int i=0;i<8;++i)a.step();
        for(int i=0;i<8;++i)b.step();
    }
    const auto& x=a.state();
    const auto& y=b.state();
    check(x.utc==epoch+32&&y.utc==x.utc,"continuous simulation time");
    check(x.selection.index==2&&x.rx_hz>0,"visible selected satellite");
    check(x.ft4>0&&x.ft8>0,"production detector missed simulated FT4/FT8");
    check(x.ft4==y.ft4&&x.ft8==y.ft8&&x.power==y.power&&x.rows==y.rows,
          "deterministic replay");
    check(x.evidence[2]&&x.evidence[2]->kind!=Detection::power,"decoded evidence");
    check(!x.rows.empty()&&x.rows.size()<=spectrum_history_rows,"bounded spectrum");
}
void horizon() {
    auto s=setup();
    s.site.latitude_deg=-s.site.latitude_deg;
    s.site.longitude_deg=std::remainder(s.site.longitude_deg+180.,360.);
    SurveyScene below(s,epoch);
    for(int i=0;i<16;++i)below.step();
    check(!below.state().selection.index&&below.state().rows.empty(),
          "automatic listen selected below horizon");
    s.operation="scan";
    SurveyScene scan(s,epoch);
    for(int i=0;i<16;++i)scan.step();
    check(scan.state().selection.index==2&&scan.state().rx_hz>0,
          "scan did not search below horizon");
    check(!scan.state().ft4&&!scan.state().ft8&&!scan.state().power,
          "invisible satellite injected evidence");
    s.enabled[2]=false;
    SurveyScene disabled(s,epoch);
    disabled.step();
    check(!disabled.state().selection.index,"disabled satellite selected");
}
void threaded() {
    using namespace std::chrono;
    const auto s=setup();
    {
        SurveySimulation realtime(s,epoch),accelerated(s,epoch);
        const auto deadline=steady_clock::now()+seconds(30);
        SurveyState a,b;
        // Feed equivalent elapsed-time budgets through both decoder-bank
        // boundaries, checking the published results every simulated second.
        for(int second=1;second<=32;++second) {
            realtime.advance(1,1);
            accelerated.advance(.001,1000);
            const double until=epoch+second;
            do {
                a=realtime.advance(0,1);
                b=accelerated.advance(0,1000);
                check(a.error.empty()&&b.error.empty(),"simulation worker failed");
                if(a.utc==until&&b.utc==until)break;
                std::this_thread::sleep_for(milliseconds(5));
            } while(steady_clock::now()<deadline);
            check(a.utc==until&&b.utc==until,"equivalent budgets did not finish");
            check(a.selection.index==b.selection.index&&a.rx_hz==b.rx_hz&&
                  a.ft4==b.ft4&&a.ft8==b.ft8&&a.power==b.power&&a.rows==b.rows,
                  "speed changed simulated observations");
        }
        check(a.ft4&&a.ft8,"equivalent clocks did not deliver both FT modes");
    }
    // The worker is asynchronous. Poll with a deadline, without adding
    // simulated time; 0.04 wall seconds requests 40 simulated seconds.
    SurveySimulation simulation(s,epoch);
    const auto initial=simulation.advance(0,1000);
    check(initial.utc==epoch,"worker advanced without a budget");
    simulation.advance(.04,1000);
    const auto deadline=steady_clock::now()+seconds(30);
    SurveyState state;
    do {
        state=simulation.advance(0,1000);
        check(state.error.empty(),"simulation worker failed");
        if(state.utc>=epoch+40)break;
        std::this_thread::sleep_for(milliseconds(5));
    } while(steady_clock::now()<deadline);
    check(state.utc==epoch+40,"worker did not reach requested budget");
    check(state.ft4>0&&state.ft8>0,"worker skipped decoded traffic");
    // Destructor also cancels a pending accelerated interval.
    {
        SurveySimulation cancelled(s,epoch);
        cancelled.advance(1,1000);
    }
}
}
int main() {
    try {
        selection();
        scene();
        horizon();
        threaded();
        std::cout<<"Satellite simulation checks passed\n";
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
