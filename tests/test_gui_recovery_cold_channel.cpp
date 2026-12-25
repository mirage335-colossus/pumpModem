#include "../src/gui/recovery/plan.hpp"
#include "../src/gui/recovery/simulation.hpp"
#include "datapump/satellite/catalog.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace datapump::gui::recovery_ui;
namespace {
void require(bool ok,const char* why) {if(!ok)throw std::runtime_error(why);}
unsigned target(int norad) {
    const auto modes=datapump::satellite::catalog();
    for(unsigned i=0;i<modes.size();++i)if(modes[i].norad==norad)return i;
    throw std::runtime_error("missing cold-channel target");
}

void no_prediction_channel(int norad) {
    using namespace datapump::satellite;
    const auto id=target(norad);
    constexpr double epoch=1800000000.;
    constexpr double radius=6371.0088+600.;
    const double revs=86400./(2*std::acos(-1.)*std::sqrt(radius*radius*radius/398600.4418));
    auto orbit=Orbit::from_mean_elements(norad,epoch,51.6,0.,.001,0.,0.,revs);
    const auto subpoint=orbit.at(epoch,Site{});
    require(bool(subpoint),"synthetic hidden orbit did not propagate");
    const Site site{subpoint->latitude_deg,subpoint->longitude_deg,0};
    ColdChannel channel(id,orbit,site,Scenario::cold,Antenna::omni,150.,71);

    const auto at=channel.truth(epoch);
    const auto later=channel.truth(epoch+45.);
    require(at&&later&&std::abs(at->range_rate_km_s-later->range_rate_km_s)>.01,
            "hidden geometry did not continuously evolve");

    bool heard=false;
    double heard_at=0;
    // The site is at the hidden orbit's subpoint at epoch. Search one local
    // pass only; each visit receives truth solely through ordinary PCM.
    for(double t=epoch-180.;t<=epoch+900.&&!heard;t+=15.) {
        const auto p=channel.truth(t+2.5);
        if(!p||p->elevation_deg<=0)continue;
        const double tone=ft_center(id)*(1.-p->range_rate_km_s/299792.458);
        const auto audio=channel.visit(t,tone-1500.);
        require(audio.pcm.empty()||audio.pcm.size()==15u*8000u,
                "cold visit returned malformed capture length");
        if(audio.signal_seconds>0) {heard=true;heard_at=t;}
    }
    require(heard,"no predicted-orbit-free FT4 audio appeared in a representative pass");

    // The same physical interval with a deliberately remote dial must be
    // quiet; the search path is not given the hidden frequency.
    const auto wrong=channel.visit(heard_at,ft_center(id)+15000.);
    require(wrong.pcm.empty()&&wrong.signal_seconds==0,
            "out-of-band recovery visit carried hidden signal information");

    // One side below the horizon is enough to suppress every carrier. Pick
    // an antipodal local site while retaining the same hidden orbit.
    const Site far{ -site.latitude_deg, std::remainder(site.longitude_deg+180.,360.),0};
    ColdChannel no_path(id,orbit,far,Scenario::cold,Antenna::omni,150.,71);
    const auto quiet=no_path.visit(epoch,ft_center(id)-1500.);
    require(quiet.pcm.empty()&&quiet.signal_seconds==0,
            "below-horizon channel rendered a carrier");
}

void builtin_is_hidden() {
    const auto id=target(44881);
    ColdChannel channel(id,{30.5,-97.8,200},Scenario::cold,Antenna::omni,50.,1);
    require(channel.truth(1800000000.).has_value(),"compiled hidden orbit unavailable");
}
}

int main() {
    try {
        no_prediction_channel(44881);
        no_prediction_channel(44909);
        builtin_is_hidden();
        std::cout<<"Cold satellite recovery channel checks passed\n";
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';return 1;
    }
}
