#include "../src/gui/matrix/satellite_transfer.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace datapump;
using namespace datapump::satellite;
using namespace datapump::gui::matrix_ui;
namespace {
void require(bool ok,const char* msg) {if(!ok)throw std::runtime_error(msg);}
void test() {
    const auto elements=builtin_elements().at(44909);
    Orbit orbit(elements.line1,elements.line2);
    const double t=orbit.epoch_utc();
    const Site station{30.2672,-97.7431},peer{33,-97.7};
    const auto passes=predict_common_passes(orbit,station,peer,t);
    const auto high=next_excellent_pass(passes,t,45);
    require(high&&high->peak_utc>t,"missing Texas forecast");
    const SatelliteOpportunity window{0,*high,0,{}};
    const SatelliteSettings settings{40,12,8};
    auto attempt=plan_transfer(orbit,window,station,peer,settings,t,6,2);
    require(attempt&&attempt->start_utc>t&&attempt->end_utc<=high->end_utc,"missing scheduled train");
    require(attempt->end_utc-attempt->start_utc>=attempt->link.ten_seconds,"missing payload duration");
    auto regional=window;
    regional.radius_miles=25;
    auto displaced=plan_transfer(orbit,regional,station,peer,settings,t,6,2);
    require(displaced&&displaced->start_utc==attempt->start_utc&&displaced->end_utc==attempt->end_utc&&
            std::abs(displaced->residual_hz-attempt->residual_hz)>1,
            "regional displacement did not affect physical tuning or leaked into planning");
    require(attempt->opening==matrix::utc_data_start_at_or_after(attempt->opening,attempt->link.plan.profile),
        "start not on waveform calendar");
    require(!plan_transfer(orbit,window,station,peer,settings,high->end_utc-.01,6,2),"crossed loss of signal");
    require(!plan_transfer(orbit,window,station,peer,settings,t,10000,2),"very long payload fitted");
    require(!plan_transfer(orbit,window,station,{-30,82},settings,t,6,2),"ignored remote horizon");
    require(!plan_transfer(orbit,window,station,peer,{.000001,-12,30},t,6,2),"ignored weak link");
    auto off_band=window;
    off_band.offset=50000;
    require(!plan_transfer(orbit,off_band,station,peer,settings,t,6,2),"outside relay passband");
    matrix::Simulation sim;
    apply_transfer(sim,*attempt);
    require(sim.scheduled_data_utc==attempt->opening&&sim.path_gains_from_data&&!sim.path_gains.empty()&&
        sim.path_gains.size()<=64&&std::isfinite(sim.block_en0_db),"missing physical settings");
    double end=0;
    for(const auto& g:sim.path_gains) {
        require(std::abs(g.interval.start_seconds-end)<1e-8&&g.gain_db&&std::isfinite(*g.gain_db),"bad path levels");
        end+=g.interval.duration_seconds;
    }
    require(std::abs(end-(attempt->end_utc-attempt->start_utc))<1e-5,"missing path history");
    // Move the predicted pass two thousand seconds early. The forecast
    // still places both stations in view, but the independent scene cannot.
    auto wrong=window;
    constexpr double shift=2000;
    wrong.correction={shift,0,t};
    wrong.window.start_utc-=shift;wrong.window.peak_utc-=shift;wrong.window.end_utc-=shift;
    auto stale=plan_transfer(orbit,wrong,station,peer,settings,t-shift,6,2);
    require(bool(stale),"incorrect forecast could not be tested");
    for(const auto& g:stale->gains)require(!g.gain_db,"prediction supplied its own physical truth");

    // Exercise an actual common window, not just the instantaneous peak.
    const Site cedar{30.5129,-97.8187,0},nearby{27.5129,-97.8187,0};
    constexpr double now=1797778980.-1200;
    const auto windows=predict_common_passes(orbit,cedar,nearby,now,2400.);
    require(windows.size()==1,"missing Cedar Park common window");
    const SatelliteOpportunity rs{0,windows.front(),0,{},5};
    const auto dense=plan_transfer(orbit,rs,cedar,nearby,{40,3,13},now,1,1);
    require(dense&&dense->link.plan.profile.position_count()==64&&
            dense->link.plan.profile.mfsk_looks==5&&dense->link.plan.margin_db>=13&&
            std::abs(dense->end_utc-dense->start_utc-40.96)<1.e-5,
            "dense one-word calendar missing from satellite transfer");
    matrix::Simulation signal;
    apply_transfer(signal,*dense);
    require(signal.scheduled_data_utc==dense->opening&&signal.path_gains.size()==9&&
            std::abs(signal.common_doppler_hz-7.56)<.02,
            "dense calendar lost path levels or independent Doppler residual");
}
}
int main() try {test();std::cout<<"Satellite transfer checks passed\n";}
catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
