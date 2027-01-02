#include "datapump/satellite/ao73.hpp"
#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/passes.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <stdexcept>

using namespace datapump::satellite;
namespace fs=std::filesystem;
int main(int argc,char** argv) try {
    if(argc<4)throw std::runtime_error("geometry ORBIT_DIR OUT SITE [SITE ...]");
    const fs::path base=argv[1],output=argv[2];
    std::ifstream omm(base/"39444-OMM.kvn");
    const Orbit orbit(parse_gp_kvn(std::string(std::istreambuf_iterator<char>(omm),{})).at(39444));
    const std::map<std::string,Site> sites{
        {"FW",{32.82179606253518,-97.31970057388764,13}},
        {"DAL",{32.67,-96.95,200}},
        {"MB",{49.6012,-96.6971,268}},
        {"LV",{40.42,-105.06,1518}},
        {"Ntx",{33.651711406052094,-97.37675717638865,309}}};
    fs::create_directories(output);
    std::ofstream meta(output/"fresh.csv");
    meta<<std::fixed<<std::setprecision(8)<<"site,set_UTC,uncertainty_s,boundary_UTC\n";
    constexpr double evaluation=1798887086.,frequency=145958000.,c=299792.458;
    for(int arg=3;arg<argc;++arg) {
        const std::string name=argv[arg];
        const Site site=sites.at(name);
        const auto passes=predict_passes(orbit,site,evaluation-1500.,3000.,{},0.);
        const auto pass=std::ranges::find_if(passes,[](const auto& p){
            return p.start_utc<=evaluation&&evaluation<=p.end_utc&&!p.continuous;
        });
        if(pass==passes.end())throw std::runtime_error("missing evaluation pass");
        const auto end=pass_uncertainty(orbit,site,evaluation,*pass,0.,5).end_seconds;
        if(!end||*end<0||*end>180.)throw std::runtime_error("unqualified pass end");
        meta<<name<<','<<pass->end_utc<<','<<*end<<','<<pass->end_utc+*end+3.<<'\n';
        std::ofstream rows(output/(name+".orbit")),acquisition(output/(name+".acquisition"));
        rows<<std::fixed<<std::setprecision(5);
        acquisition<<std::fixed<<std::setprecision(8);
        for(int t=1798886100;t<=1798888800;t++) {
            const auto p=orbit.at(t,site);
            if(!p)throw std::runtime_error("orbit unavailable");
            const double q=1.-p->range_rate_km_s/c;
            const auto uncertainty=pass_uncertainty(orbit,site,t,{},0,5);
            const double allowance=uncertainty.rate_km_s?frequency* *uncertainty.rate_km_s/c:6000.;
            const double thermal=ao73_acquisition_prior_hz(orbit,t);
            rows<<t<<'\t'<<145935000.*q<<'\t'<<frequency*q<<'\t'<<p->elevation_deg<<'\t'<<p->range_rate_km_s<<'\n';
            acquisition<<t<<'\t'<<thermal<<'\t'<<allowance<<'\n';
        }
        if(!rows||!acquisition||!meta)throw std::runtime_error("cannot write geometry");
    }
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
