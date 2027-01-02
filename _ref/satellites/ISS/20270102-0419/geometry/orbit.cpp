#include "datapump/satellite/gp.hpp"
#include <algorithm>
#include <optional>
#include <stdexcept>
#include "datapump/satellite/orbit.hpp"
#include "datapump/satellite/passes.hpp"
#include "datapump/satellite/region.hpp"
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>
#include <filesystem>

using namespace datapump::satellite;

int main(int argc,char** argv) try {
    if(argc!=3&&argc!=4)throw std::runtime_error("usage: orbit fresh_OMM.kvn older_OMM.kvn [output-dir]");
    const std::filesystem::path output_dir=argc==4?argv[3]:".";
    std::filesystem::create_directories(output_dir);
    std::ifstream input(argv[1]);
    if(!input)throw std::runtime_error("could not open OMM");
    const auto elements=parse_gp_kvn(std::string(std::istreambuf_iterator<char>(input),{})).at(25544);
    Orbit orbit(elements);
    std::ifstream old_input(argv[2]);
    if(!old_input)throw std::runtime_error("could not open older OMM");
    const auto old_elements=parse_gp_kvn(std::string(std::istreambuf_iterator<char>(old_input),{})).at(25544);
    Orbit old_orbit(old_elements);
    const std::vector<std::pair<std::string,Site>> sites{
        {"CP",{30.5129,-97.8187,286.}},
        {"LV",{40.42,-105.06,1518.}},
        {"NM2",{32.74884,-105.9776,1234.}},
        {"NM",{32.74884,-105.9776,1234.}},
        {"NY",{41.74308783474001,-74.02872667382042,200.}},
        {"WV",{40.27759435984271,-80.54064859181572,400.}},
        {"NG5P",{34.81,-92.21,166.}},
        {"AR",{34.81,-92.21,166.}},  // NG5P monitor name
        {"WI",{43.0004,-88.025,200.}},
        {"FL",{26.142,-81.795,200.}},
        {"VA",{37.39837482690734,-79.18129126969339,630.}},
        {"IN",{38.655085,-87.167389,152.}},
        {"FW",{32.82179606253518,-97.31970057388764,13.}},
        {"Ntx",{33.651711406052094,-97.37675717638865,309.}},
        {"CA",{33.861090595913474,-117.88901509985612,68.}},
        {"AZ",{33.454386466943106,-112.09375953674315,200.}},
        {"OR",{44.9967,-122.9743,60.}},
        {"OR2",{45.483178856090866,-122.60469157415571,77.}},
        {"UT",{40.17169881641947,-111.62630783081055,1402.}},
        {"BUF",{42.97318,-78.76595,200.}},
        {"CH",{36.7,-76.23,5.}},
        {"IA",{41.81791988716215,-90.53626338563126,217.}},
        {"NI5F",{30.859234,-85.520026,17.}},
        {"PA",{40.86171586722456,-80.2825178598314,300.}},
        {"WM9D",{40.47,-86.142,180.}},
        {"WVD",{38.868278558891454,-82.12183627908131,200.}},
        {"CO",{38.943781769843426,-104.74556,2040.}}
    };
    std::cout<<"site,utc,range_rate_km_s,elevation_deg,range_km,azimuth_deg,rf_Hz,rx_search_center_Hz,boundary_UTC,boundary_uncertainty_s\n";
    std::cout<<std::fixed<<std::setprecision(8);
    for(const auto& [name,site]:sites) {
        const auto passes=predict_passes(orbit,site,1798864355.-2400.,4800.,{},0.);
        std::optional<double> end;
        std::optional<double> end_unc;
        for(const auto& pass:passes)if(!pass.continuous && pass.start_utc<=1798864379. &&
                                         pass.end_utc>=1798864355.) {
            // For sites rising during the transmission, a boundary evaluated
            // after rise is valid for the visible tail only, never the missing prefix.
            const double evaluation=pass.start_utc<=1798864355.?1798864355.:
                                    std::min(1798864379.,pass.peak_utc);
            const auto uncertainty=pass_uncertainty(orbit,site,evaluation,pass,0.,5);
            if(uncertainty.end_seconds&&*uncertainty.end_seconds<=180.) {
                end=pass.end_utc+*uncertainty.end_seconds+3.;
                end_unc=uncertainty.end_seconds;
            }
            break;
        }
        for(const auto& pass:predict_passes(orbit,site,1798864355.-2400.,4800.,{},5.)) {
            if(!pass.continuous && pass.start_utc<=1798864379. && pass.end_utc>=1798864355.)
                std::cerr<<name<<" 5deg planning pass "<<std::fixed<<std::setprecision(3)
                         <<pass.start_utc<<".."<<pass.end_utc<<'\n';
        }
        std::ofstream orbit_file(output_dir/(name+".orbit"));
        if(!orbit_file)throw std::runtime_error("could not open "+name+".orbit");
        orbit_file<<std::fixed<<std::setprecision(5);
        double max_doppler_delta=0.,min_center=90.,min_bound=90.;
        double start_fresh=0.,end_fresh=0.,start_old=0.,end_old=0.;
        for(std::time_t t=1798863600;t<=1798865280;++t) {
            const auto position=orbit.at(double(t),site);
            if(!position)continue;
            // Match satellite_dials(): first Doppler the relay carrier,
            // then add the USB dial translation (-750 Hz) and audio center
            // (1650 Hz) to predict the demodulated upper sideband center.
            constexpr double nominal=437800000.;
            constexpr double frequency_correction=0.;
            const double q=1.-position->range_rate_km_s/299792.458;
            const double rf=(nominal+frequency_correction)*q;
            const double data_center=rf+900.;
            if(t>=1798864355&&t<=1798864379) {
                const auto bound=reception_bound(*position,site,5);
                if(!bound)throw std::runtime_error("no reception bound for "+name);
                min_bound=std::min(min_bound,bound->elevation_deg);
                min_center=std::min(min_center,position->elevation_deg);
                const auto old_position=old_orbit.at(double(t),site);
                if(old_position) {
                    const double old_rf=(nominal+frequency_correction)*
                        (1.-old_position->range_rate_km_s/299792.458);
                    if(t==1798864355){start_fresh=rf;start_old=old_rf;}
                    if(t==1798864379){end_fresh=rf;end_old=old_rf;}
                    max_doppler_delta=std::max(max_doppler_delta,std::abs(rf-old_rf));
                }
            }
            std::cout<<name<<','<<t<<','<<position->range_rate_km_s<<','
                     <<position->elevation_deg<<','<<position->range_km<<','
                     <<position->azimuth_deg<<','<<rf<<','<<data_center<<',';
            if(end)std::cout<<*end<<','<<*end_unc;
            else std::cout<<',';
            std::cout<<'\n';
            orbit_file<<t<<'\t'<<rf<<'\t'<<data_center<<'\t'
                      <<position->elevation_deg<<'\t'<<position->range_rate_km_s<<'\n';
        }
        const auto peak=std::max_element(passes.begin(),passes.end(),
            [](const Pass& a,const Pass& b){return a.peak_elevation_deg<b.peak_elevation_deg;});
        if(peak!=passes.end())std::cerr<<name<<" visible pass "
            <<std::fixed<<std::setprecision(3)<<peak->start_utc<<".."<<peak->end_utc
            <<" peak="<<peak->peak_utc<<" elevation="<<peak->peak_elevation_deg
            <<" local qualified end="<<(end?*end:0.)<<" uncertainty="<<(end_unc?*end_unc:0.)<<'\n';
        std::cerr<<name<<" receiver minimum deg, 1 s grid, point="<<min_center
                 <<" 5-mile bound="<<min_bound<<'\n';
        std::cerr<<name<<" 04:32:35-04:32:59 fresh-vs-older maximum RX Doppler-center delta="
            <<std::fixed<<std::setprecision(3)<<max_doppler_delta<<" Hz; start fresh/old="
            <<start_fresh<<"/"<<start_old<<" end fresh/old="<<end_fresh<<"/"<<end_old<<" Hz\n";
    }
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';return 1;
}
