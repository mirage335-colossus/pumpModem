// Theoretical two-leg opportunity screen. No receiver decisions or route fitting.
#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/path_loss.hpp"
#include "datapump/tunnel/sonate.hpp"

#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <numeric>
#include <optional>
#include <stdexcept>

using namespace datapump;
namespace {
constexpr satellite::Site site{30.5052,-97.8203,240};
constexpr double first=1798584738., cadence=4.;
using Track=std::array<tunnel::SonateGeometry,96>;
struct Margins { double up,down; };
using Pass=std::array<Margins,96>;

// Keep the signed vertical projection. Replace the generic low-angle allowance.
double correction(const satellite::Position& p) {
    constexpr double hz=tunnel::sonate_frequency_hz;
    return satellite::path_loss_db(hz,p.range_km,p.elevation_deg)-
           satellite::free_space_loss_db(hz,p.range_km)-satellite::polarization_allowance_db;
}
Pass evaluate(const Track& track,int seed,int tecu) {
    Pass pass;
    tunnel::SonateScenario sc;
    sc.net_vertical_reference=true; // Gain below corrects low-angle loss for the original net vertical.
    sc.seed=seed;
    sc.vertical_tecu=tecu;
    sc.greeting_seconds=sc.busy_fraction=0;
    tunnel::DownlinkConfig base;
    base.margin_db=0;
    for(std::size_t i=0;i<pass.size();++i) {
        const auto& g=track[i];
        sc.tx_gain_dbi=correction(g.up[1]);
        base.antenna_gain_db=correction(g.down[1]);
        const auto x=tunnel::sonate_exchange(g,sc,base);
        if(!std::isfinite(x.uplink_dbm)||!std::isfinite(x.cn0_db_hz)||
           x.status==tunnel::SonateStatus::horizon)throw std::runtime_error("invalid link");
        // Evaluate each boundary even when there would be no regenerated reply.
        pass[i]={x.uplink_dbm-sc.uplink_midpoint_dbm,x.cn0_db_hz-base.fm_cliff_cn0_db_hz};
    }
    return pass;
}
struct Layout {
    int az=105,width=25,high=15,low=0;
    double shadow(const satellite::Position& p) const {
        const double angle=std::abs(std::remainder(p.azimuth_deg-az,360.));
        const double sector=std::clamp((width-angle)/3.,0.,1.);
        const double ridge=high*sector*std::clamp((19.-p.elevation_deg)/2.,0.,1.);
        const double roof=low*std::clamp((11.-p.elevation_deg)/2.,0.,1.);
        return std::max(ridge,roof);
    }
};
// At this resolution a local gain is constant during each individual leg.
// A regenerated downlink cannot inherit the uplink attenuation.
Pass shade(Pass pass,const Track& track,Layout layout,bool tx=true,bool rx=true) {
    for(std::size_t i=0;i<pass.size();++i) {
        if(tx)pass[i].up-=layout.shadow(track[i].up[1]);
        if(rx)pass[i].down-=layout.shadow(track[i].down[1]);
    }
    return pass;
}
struct Stats {
    double mean=0;
    int up=0,down=0,either=0,start=-1,longest=0;
};
Stats measure(const Pass& pass,double loss) {
    Stats s;
    int run=0;
    for(int i=0;i<int(pass.size());++i) {
        auto [up,down]=pass[i];
        down-=loss;
        s.mean+=std::min(up,down)/pass.size();
        s.up+=up<0;
        s.down+=down<0;
        if(std::min(up,down)<0) {
            ++s.either;
            ++run;
        } else {
            if(run>s.longest&&i>run) {
                s.start=i-run;
                s.longest=run;
            }
            run=0;
        }
    }
    return s;
}
std::optional<double> calibrate(const Pass& pass,double target) {
    double lo=0,hi=60;
    if(measure(pass,lo).mean<target||measure(pass,hi).mean>target)return {};
    for(int k=0;k<32;++k) {
        const double mid=std::midpoint(lo,hi);
        if(measure(pass,mid).mean>target)lo=mid;
        else hi=mid;
    }
    return hi;
}
void trace(const Pass& clear,const Pass& shadow,double loss) {
    std::cout<<"slot,clear_up_db,clear_down_db,shadow_up_db,shadow_down_db\n";
    for(std::size_t i=0;i<clear.size();++i)
        std::cout<<i<<','<<clear[i].up<<','<<clear[i].down-loss
                 <<','<<shadow[i].up<<','<<shadow[i].down-loss<<'\n';
}
void report(const Track& track,int seed,int tecu,Layout layout,bool controls,bool dump) {
    const auto clear=evaluate(track,seed,tecu);
    const auto shadow=shade(clear,track,layout);
    const auto loss=calibrate(shadow,2.);
    if(dump)return trace(clear,shadow,loss.value());
    for(auto [tx,rx]:{std::pair{0,0},{1,0},{0,1},{1,1}}) {
        if(!controls&&!(tx&&rx))continue;
        const auto s=measure(shade(clear,track,layout,tx,rx),loss.value_or(0));
        std::cout<<seed<<','<<tecu<<','<<layout.az<<','<<layout.width<<','<<layout.high<<','
                 <<layout.low<<','<<tx<<','<<rx<<','<<loss.value_or(0)<<','<<s.mean<<','<<s.up<<','
                 <<s.down<<','<<s.either<<','<<s.start<<','<<s.longest<<'\n';
    }
}
void survey(const Track& track) {
    std::cout<<"target_db,tecu,candidates,feasible,joint_guard,best_total,seed,az,half_width,high_db,low_db,start,length\n";
    for(double target:{2.,1.,.5})for(int tecu:{0,5,20}) {
        int feasible=0,count=0,best_seed=0;
        Layout best{0,0,0,0};
        Stats winner;
        for(int seed=1;seed<=64;++seed) {
            const auto clear=evaluate(track,seed,tecu);
            if(measure(clear,0).mean<target)continue;
            for(int az=75;az<=120;az+=5)for(int width:{22,25,28,31})
            for(int high:{9,12,15})for(int low:{3,6,9,12,15}) {
                const Layout layout{az,width,high,low};
                const auto path=shade(clear,track,layout);
                const auto loss=calibrate(path,target);
                if(!loss)continue;
                ++feasible;
                const auto s=measure(path,*loss);
                if(s.longest<26)continue;
                if(s.either>=68)++count;
                if(s.either>winner.either) {
                    winner=s;
                    best_seed=seed;
                    best=layout;
                }
            }
        }
        std::cout<<target<<','<<tecu<<",38400,"<<feasible<<','<<count<<','<<winner.either<<','
                 <<best_seed<<','<<best.az<<','<<best.width<<','<<best.high<<','<<best.low
                 <<','<<winner.start<<','<<winner.longest<<'\n';
    }
}
}

int main(int argc,char** argv) {
    if(argc<2||argc>3)return 2;
    std::ifstream in(argv[1]);
    if(!in)return 2;
    const std::string file{std::istreambuf_iterator<char>(in),{}};
    const satellite::Orbit orbit(satellite::parse_gp_kvn(file).at(59112));
    Track track;
    for(std::size_t i=0;i<track.size();++i)
        track[i]=tunnel::sonate_geometry(orbit,{},site,site,first+i*cadence,1.13,1.13,.35);
    std::cout<<std::fixed<<std::setprecision(4);
    constexpr Layout adverse{80,28,15,12};
    if(argc==3) {
        const std::string_view arg=argv[2];
        if(arg=="--survey")survey(track);
        else if(arg=="--trace")report(track,1,5,{},false,true);
        else if(arg=="--adverse")report(track,26,0,adverse,false,true);
        else return 2;
    } else {
        std::cout<<"seed,tecu,az,half_width,high_db,low_db,tx_shadow,rx_shadow,rx_loss_db,mean_db,up_below,down_below,either_below,interior_start,length\n";
        for(int seed=1;seed<=4;++seed)report(track,seed,5,{},seed==1,false);
        for(int tecu:{0,5,20})report(track,26,tecu,adverse,tecu==0,false);
    }
}
