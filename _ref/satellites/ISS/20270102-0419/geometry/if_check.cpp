#include "datapump/matrix/fm.hpp"
#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/passes.hpp"
#include "gui/matrix/satellite_if_plan.hpp"
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

using namespace datapump;
using namespace datapump::satellite;
using gui::matrix_ui::matrix_if_plan;

int main(int argc,char** argv) {
    if(argc!=2)throw std::runtime_error("usage: if_check individual_25544.kvn");
    std::ifstream in(argv[1]);
    const Orbit orbit(parse_gp_kvn(std::string(std::istreambuf_iterator<char>(in),{})).at(25544));
    const auto find_mode=[](int id) {
        for(const auto& mode:catalog())if(mode.norad==id)return mode;
        throw std::runtime_error("missing catalog entry");
    };
    const auto iss=find_mode(25544);
    const auto so50=find_mode(27607);
    if(!iss.matrix_fm_audio() || matrix::fm::sideband_center_hz!=900. ||
       iss.downlink_hz!=437800000.)throw std::runtime_error("unexpected ISS plan");
    const auto check=[&](double allowance) {
        const auto plan=matrix_if_plan(iss,0.,allowance,false);
        const double radius=std::min(6000.,2500.+std::max(0.,allowance));
        if(plan.band.low!=-radius||plan.band.high!=radius||plan.band.prior!=0.||
           plan.shift_hz!=0.||plan.band.half_span!=500.)throw std::runtime_error("ISS IF range");
        return plan;
    };
    for(double hz:{-10.,0.,120.,3499.,3500.,6000.})check(hz);
    const auto other=matrix_if_plan(so50,0.,0.,false);
    if(other.band.high!=6500.||other.shift_hz!=-1000.)throw std::runtime_error("SO-50 IF control");
    const std::pair<const char*,Site> sites[]={
        {"CP",{30.5129,-97.8187,286.}},
        {"Ntx",{33.651711406052094,-97.37675717638865,309.}},
        {"OR",{44.9967,-122.9743,60.}},
        {"OR2",{45.483178856090866,-122.60469157415571,77.}},
        {"AZ",{33.454386466943106,-112.09375953674315,200.}},
        {"AR",{34.81,-92.21,166.}},
        {"IA",{41.81791988716215,-90.53626338563126,217.}},
        {"WV",{40.27759435984271,-80.54064859181572,400.}}};
    std::cout<<"site,utc,prediction_allowance_Hz,live_model_radius_Hz,base_radius_Hz,"
                 "IF_model_Hz,IF_radio_Hz\n"<<std::fixed<<std::setprecision(6);
    for(const auto& [name,site]:sites)for(int utc:{1798864355,1798864379}) {
        const auto rate=pass_uncertainty(orbit,site,utc,{},0.,5).rate_km_s;
        const double allowance=rate?iss.downlink_hz*(*rate)/299792.458:6000.;
        const auto plan=check(allowance);
        const double rf=iss.downlink_hz*(1.-orbit.at(utc,site).value().range_rate_km_s/299792.458);
        const double center=rf+matrix::fm::sideband_center_hz;
        const auto tune=plan.tune(center,{},{},{});
        if(std::abs(tune.model_hz-center)>1.e-6||
           !IfAcquisition::covers(plan.band,tune.model_hz-tune.radio_hz))
            throw std::runtime_error("ISS IF coverage");
        std::cout<<name<<','<<utc<<','<<allowance<<','<<plan.band.high<<','
                 <<check(0.).band.high<<','<<tune.model_hz<<','<<tune.radio_hz<<'\n';
    }
}
