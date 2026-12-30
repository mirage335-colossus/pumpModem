// Theoretical envelope experiment. See virtual-pass.md for scope and reproduction.
#include "datapump/satellite/noise.hpp"

#include <array>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <tuple>
#include <vector>

namespace {
using namespace datapump::satellite;
constexpr double start=1798292030., duration=740., rad=std::numbers::pi/180;
constexpr Site tx{30.5052,-97.8203,240}, rx{32.74884,-105.9776,1234};
constexpr double eirp_dbw=10., required_db_hz=17., target_db=2.;
struct Point { Position up,down; double spin_db; };

// Fixed angular crowns, including one overhead. Vary only the vehicle heading.
double crown(Position p,double az,double el,double sigma) {
    const double dot=std::sin(p.elevation_deg*rad)*std::sin(el*rad)+
        std::cos(p.elevation_deg*rad)*std::cos(el*rad)*std::cos((p.azimuth_deg-az)*rad);
    const double r=std::acos(std::clamp(dot,-1.,1.))/(rad*sigma);
    return std::exp(-.5*r*r);
}
double site_db(Position p,int heading,bool uplink) {
    const double az=p.azimuth_deg,el=p.elevation_deg;
    const double vertical=std::max(.01,std::pow(std::cos(el*rad),2));
    const double corner=std::pow(.5+.5*std::cos((az-heading)*rad),12);
    const double trees=uplink ? crown(p,116,28,1.8)+crown(p,52,25,1.2) :
                                crown(p,97,17,1.3)+crown(p,69,16,2.1);
    const double offset=std::abs(std::remainder(az-(uplink?27:129),360.));
    const double roof=std::clamp((11.-el)/2.,0.,1.)*std::clamp((9.-offset)/2.,0.,1.);
    return 10*std::log10(vertical)-7*corner-(uplink?7:10)*(trees+crown(p,0,90,7))-9*roof;
}
double replace_low_angle(double hz,Position p) {
    return path_loss_db(hz,p.range_km,p.elevation_deg)-
           free_space_loss_db(hz,p.range_km)-polarization_allowance_db;
}
// A narrow, independent site null. Half the peak loss at +/- 0.5 degrees.
double notch_db(Position p) {
    const double r=std::abs(std::remainder(p.azimuth_deg-85.,360.));
    return r<1 ? -12.5*(1+std::cos(std::numbers::pi*r)) : 0.;
}
enum Effect { ground_tx=1,ground_rx=2,spacecraft=4,all=7,tx_null=8,rx_null=16 };
struct Link { double up,down; };
using Path=std::vector<Link>;
Path path(const Mode& mode,const std::vector<Point>& grid,int a,int b,int effects) {
    Path result;
    for(const auto& [u,d,spin]:grid) {
        const double tx_gain=(effects&ground_tx)?site_db(u,a,true):(effects&tx_null)?notch_db(u):0;
        const double rx_gain=(effects&ground_rx)?site_db(d,b,false):(effects&rx_null)?notch_db(d):0;
        SpacecraftState h;
        if(effects&spacecraft)h.fade_db=spin;
        const auto link=relay_budget(mode,u,d,
            {eirp_dbw+replace_low_angle(mode.uplink_hz,u)+tx_gain,transponder(mode)},
            replace_low_angle(mode.downlink_hz,d)+rx_gain,NoiseEnvironment::typical,h);
        if(!std::isfinite(link.cn0_db_hz))throw std::runtime_error("invalid link");
        result.push_back({link.uplink_cn0_db_hz,link.downlink_cn0_db_hz});
    }
    return result;
}
double margin(Link p,double loss) {
    return combine_cn0_db_hz(p.up,p.down-loss)-required_db_hz;
}
double mean_db(const Path& path,double loss) {
    double sum=0;
    for(auto p:path)sum+=margin(p,loss);
    return sum/path.size();
}
struct Stats {
    int complete=0;
    double longest=0,below=0,minimum=0;
    auto rank() const {return std::tie(complete,longest);}
};
Stats measure(const Path& path,double loss,double dt) {
    Stats s;
    s.minimum=margin(path.front(),loss);
    double before=0,run=0;
    for(std::size_t i=0;i<path.size();++i) {
        const double m=margin(path[i],loss);
        s.minimum=std::min(m,s.minimum);
        run+=dt;
        if(m<0)s.below+=dt;
        if(i+1<path.size()&&(margin(path[i+1],loss)<0)==(m<0))continue;
        if(m<0) {
            s.longest=std::max(s.longest,run);
            // Require >=0.5 s on each side as well as inside a complete fade.
            const auto half=std::size_t(.5/dt);
            if(before>=.5&&run>=.5&&i+half<path.size()&&
               std::all_of(path.begin()+i+1,path.begin()+i+1+half,
                           [=](Link p){return margin(p,loss)>=0;}))++s.complete;
        }
        before=run;
        run=0;
    }
    return s;
}
}

int main(int argc,char** argv) {
    if(argc<2||argc>3||(argc==3&&std::string_view(argv[2])!="--trace"))return 2;
    std::ifstream in(argv[1]);
    std::string a,b;
    if(!std::getline(in,a)||!std::getline(in,b))return 2;
    const Orbit orbit(a,b);
    const auto modes=catalog();
    const auto mode=std::ranges::find(modes,44909,&Mode::norad);
    if(orbit.norad()!=44909||mode==modes.end())return 2;
    constexpr std::array headings{0,90,180,270};
    std::cout<<std::fixed<<std::setprecision(4);
    for(double dt:{.125,.0625}) {
        std::vector<Point> grid;
        for(int i=0;i<duration/dt;++i) {
            const double utc=start+(i+.5)*dt;
            const auto h=spacecraft_state(orbit,*mode,utc,SpacecraftScenario::typical);
            const auto u=orbit.at(utc,tx).value(),d=orbit.at(utc,rx).value();
            if(!h.relay||std::min(u.elevation_deg,d.elevation_deg)<5)
                throw std::runtime_error("reference window unavailable");
            grid.push_back({u,d,h.fade_db});
        }
        int tx_heading=-1,rx_heading=-1,feasible=0;
        double loss=0;
        Stats best;
        for(int x:headings)for(int y:headings) {
            const auto p=path(*mode,grid,x,y,all);
            double lo=0,hi=60;
            if(mean_db(p,lo)<target_db||mean_db(p,hi)>target_db)continue;
            ++feasible;
            for(int i=0;i<32;++i) {
                const double mid=std::midpoint(lo,hi);
                if(mean_db(p,mid)>target_db)lo=mid;
                else hi=mid;
            }
            const auto s=measure(p,hi,dt);
            if(tx_heading<0||s.rank()>best.rank()) {
                tx_heading=x; rx_heading=y; loss=hi; best=s;
            }
        }
        if(!feasible||std::abs(mean_db(path(*mode,grid,tx_heading,rx_heading,all),loss)-target_db)>1e-6)
            throw std::runtime_error("unattainable target");
        if(argc==3) {
            std::cout<<"midpoint_s,range_db,ground_db,spin_db,combined_db\n";
            std::vector<Path> controls;
            for(int mask:{0,ground_tx|ground_rx,int(spacecraft),int(all)})
                controls.push_back(path(*mode,grid,tx_heading,rx_heading,mask));
            for(std::size_t i=0;i<grid.size();++i) {
                std::cout<<(i+.5)*dt;
                for(const auto& p:controls)std::cout<<','<<margin(p[i],loss);
                std::cout<<'\n';
            }
            return 0;
        }
        std::cout<<"dt_s="<<dt<<" feasible="<<feasible<<"/16 tx_deg="<<tx_heading
                 <<" rx_deg="<<rx_heading<<" fixed_rx_loss_db="<<loss<<'\n'
                 <<"effects,mean_db,min_db,below_s,longest_s,complete\n";
        for(auto [name,mask]:{std::pair{"range",0},{"tx-site",ground_tx},{"rx-site",ground_rx},
                             {"both-sites",ground_tx|ground_rx},{"spin",spacecraft},{"combined",all},
                             {"tx-notch",tx_null},{"rx-notch",rx_null}}) {
            const auto p=path(*mode,grid,tx_heading,rx_heading,mask);
            const auto s=measure(p,loss,dt);
            std::cout<<name<<','<<mean_db(p,loss)<<','<<s.minimum<<','<<s.below
                     <<','<<s.longest<<','<<s.complete<<'\n';
        }
    }
}
