#include "datapump/tunnel/mission.hpp"
#include "datapump/tunnel/symbols.hpp"
#include "gui/tunnel/session.hpp"
#include "tunnel_sonate_wave.hpp"

#include <string>
#include <cmath>

namespace {
using namespace datapump;
using namespace datapump::tunnel;
namespace ui=datapump::gui::tunnel_ui;
constexpr satellite::Site cedar{30.5052,-97.8203,240};
struct Trial {
    satellite::Site station;
    satellite::Pass pass;
    ui::Window window;
};
ui::Window fit(const satellite::Pass& p,unsigned divider) {
    ui::Settings s;
    s.divider=divider;
    const auto train=ui::train_for(s,divider,2,false);
    return ui::complete_window(std::span(&p,1),p.start_utc,0,train);
}
auto week(const satellite::Orbit& orbit,double mask) {
    return satellite::predict_passes(orbit,cedar,orbit.epoch_utc(),7*86400,{},mask);
}
// Keep a propagated track and slide a colocated TX/RX test station across
// it to find the shortest complete pass. Do not stretch or replay a pass.
Trial edge(const satellite::Orbit& orbit,double mask,unsigned divider,int side=1) {
    const auto passes=week(orbit,mask);
    if(passes.empty())return {};
    const auto p=*std::ranges::max_element(passes,{},&satellite::Pass::peak_elevation_deg);
    Trial best{cedar,p,fit(p,divider)};
    if(!best.window.page_exchanges)return {};
    double near=0,far=30;
    for(unsigned i=0;i<26;++i) {
        auto site=cedar;
        const auto shift=.5*(near+far);
        site.longitude_deg+=side*shift;
        const auto v=satellite::predict_passes(orbit,site,p.peak_utc-600,1200,{},mask);
        if(!v.empty()) {
            const auto w=fit(v.front(),divider);
            if(w.page_exchanges) {
                best={site,v.front(),w};
                near=shift;
                continue;
            }
        }
        far=shift;
    }
    return best;
}
void configure(std::string_view name,SonateScenario& s,DownlinkConfig& c) {
    // The December 28 study's 0 dBi already includes installation losses.
    s.net_vertical_reference=true;
    c.spread=Spread::none;
    if(name=="spin")s.spin_deg_s=5;
    else if(name=="indoor")c.indoor_loss_db=13;
    else if(name=="hf")c.spread=Spread::hf_best;
    else if(name=="no-rotation")s.vertical_tecu=0;
    else if(name=="high-tec")s.vertical_tecu=20;
    else if(name=="low-power")s.tx_watts=5;
    else if(name=="stress") {
        s.spin_deg_s=5;s.spacecraft_loss_db=5;
        s.uplink_midpoint_dbm=-108;s.busy_fraction=.10;
    } else if(name=="inactive")s.active=false;
    else if(name!="steady")throw std::invalid_argument("Unknown scenario");
}
bool page(const satellite::Orbit& orbit,Trial t,unsigned divider,unsigned bits,
          unsigned seed,std::string_view name) {
    if(!t.window.page_exchanges)throw std::invalid_argument("Page does not fit this pass");
    SonateScenario s;
    s.seed=seed;
    DownlinkConfig c;
    configure(name,s,c);
    std::cout<<name<<" seed "<<seed<<" longitude "<<t.station.longitude_deg
             <<" peak "<<t.pass.peak_elevation_deg<<" duration "<<t.pass.end_utc-t.pass.start_utc<<" s · ";
    return sonate_test::waveform(orbit,t.station,t.window.open,divider,t.window.page_exchanges,bits,s,c);
}
// Get representative durations directly from a printable page frame.
// Complete waveform trials use each actual packet including its own FCS.
struct Frames {
    double up,down;
    explicit Frames(unsigned divider) {
        const std::vector<std::uint8_t> filler(payload_bytes(divider,true),'@');
        up=transmit("AB3PI","DP0SNX",filler).size()/double(sample_rate);
        down=transmit("AB3PI","DP0SNX",filler,{true,18,4}).size()/double(sample_rate);
    }
};
// Isolate instantaneous RF coverage from the page airtime requirement.
// Pool both sides of every pass crossing each elevation, including near zenith.
void angles(const satellite::Orbit& orbit) {
    const auto passes=week(orbit,0);
    if(passes.empty())throw std::logic_error("Missing study pass");
    constexpr unsigned n=512;
    const Frames frame(50);
    std::cout<<"Packet durations "<<frame.up<<" + "<<frame.down<<" s\n";
    std::cout<<"elevation_deg trials median_cn0 median_eirp_dbm down24 repeated both24 both37 spin24 stress24\n";
    for(int el=1;el<=89;++el) {
        std::vector<double> cn0,eirp;
        unsigned down=0,repeated=0,both=0,reserve=0,spin=0,stress=0;
        for(const auto& p:passes)for(const auto end:{p.start_utc,p.end_utc}) {
            if(p.peak_elevation_deg<el||satellite::adjusted_position(orbit,end,cedar,{}).value().elevation_deg>=el)
                continue;
            double low=end,high=p.peak_utc;
            for(int i=0;i<28;++i) {
                const auto t=.5*(low+high);
                if(satellite::adjusted_position(orbit,t,cedar,{}).value().elevation_deg<el)low=t;
                else high=t;
            }
            // Elevation at the midpoint of the regenerated reply.
            const auto g=sonate_geometry(orbit,{},cedar,cedar,high-frame.up-.35-.5*frame.down,
                                         frame.up,frame.down);
            DownlinkConfig c;
            SonateScenario s;
            s.net_vertical_reference=true;
            for(unsigned seed=1;seed<=n;++seed) {
                s.seed=seed;
                const auto x=sonate_exchange(g,s,c);
                cn0.push_back(x.cn0_db_hz);eirp.push_back(x.eirp_dbm);
                down+=x.cn0_db_hz>=24;
                const bool ok=x.status==SonateStatus::repeated;
                repeated+=ok;both+=ok&&x.cn0_db_hz>=24;reserve+=ok&&x.cn0_db_hz>=37;
                for(auto name:{"spin","stress"}) {
                    auto variant=s;configure(name,variant,c);
                    const auto y=sonate_exchange(g,variant,c);
                    (std::string_view(name)=="spin"?spin:stress)+=
                        y.status==SonateStatus::repeated&&y.cn0_db_hz>=24;
                }
            }
        }
        if(cn0.empty())continue;
        std::ranges::sort(cn0);std::ranges::sort(eirp);
        const auto middle=cn0.size()/2;
        std::cout<<el<<' '<<cn0.size()<<' '<<cn0[middle]<<' '<<eirp[middle];
        for(auto count:{down,repeated,both,reserve,spin,stress})std::cout<<' '<<count*100./cn0.size();
        std::cout<<'\n';
    }
}
// Screening only. Assumes an error-free stripe at the nominated C/N0.
// Check actual complete waveform cases separately, including misses.
void screen(const satellite::Orbit& orbit,Trial trial,unsigned divider,std::string_view name) {
    const auto w=trial.window;
    const auto seconds=exchange_seconds(divider,.35,true);
    const Frames frame(divider);
    std::vector<SonateGeometry> geometry;
    for(unsigned i=0;i<w.page_exchanges;++i) {
        geometry.push_back(sonate_geometry(orbit,{},trial.station,trial.station,w.open+1+i*seconds,
                                           frame.up,frame.down));
    }
    SonateScenario s;
    DownlinkConfig c;
    configure(name,s,c);
    constexpr unsigned runs=256;
    std::array<unsigned,3> ten{},fifty{};
    constexpr std::array thresholds{24.,27.,37.};
    std::vector<std::uint8_t> good(w.page_exchanges);
    std::vector<double> cn0;
    for(s.seed=1;s.seed<=runs;++s.seed) {
        cn0.clear();
        for(const auto& g:geometry) {
            const auto x=sonate_exchange(g,s,c);
            cn0.push_back(x.status==SonateStatus::repeated?x.cn0_db_hz:-1e6);
        }
        for(unsigned k=0;k<thresholds.size();++k) {
            for(std::size_t i=0;i<cn0.size();++i)good[i]=cn0[i]>=thresholds[k];
            const auto result=project_record_erasures(divider,good,true);
            ten[k]+=result.nano_page_feasible;
            fifty[k]+=result.compact_page_feasible;
        }
    }
    std::cout<<"  "<<name<<", 10/50 bits in "<<runs<<" trials";
    for(unsigned k=0;k<thresholds.size();++k)std::cout<<" at "<<thresholds[k]<<": "<<ten[k]<<'/'<<fifty[k];
    std::cout<<'\n';
}
void survey(const satellite::Orbit& orbit) {
    std::cout<<std::fixed<<std::setprecision(3)<<"Epoch "<<orbit.epoch_utc()<<'\n';
    angles(orbit);
    for(double mask:{0.,5.,10.,15.}) {
        const auto passes=week(orbit,mask);
        for(unsigned divider:{50u,100u}) {
            double peak=91,maximum=0;
            unsigned fits=0,at=0;
            for(unsigned i=0;i<passes.size();++i) {
                const auto& p=passes[i];
                maximum=std::max(maximum,p.end_utc-p.start_utc);
                if(!fit(p,divider).page_exchanges)continue;
                ++fits;
                if(p.peak_elevation_deg<peak){peak=p.peak_elevation_deg;at=i;}
            }
            std::cout<<"mask "<<mask<<" divider "<<divider<<" longest "<<maximum
                     <<" fits "<<fits<<'/'<<passes.size();
            if(fits)std::cout<<" lowest "<<peak<<" pass "<<at;
            std::cout<<'\n';
            for(int side:{1,-1}) {
                const auto t=edge(orbit,mask,divider,side);
                if(!t.window.page_exchanges)continue;
                std::cout<<"edge longitude "<<t.station.longitude_deg<<" peak "<<t.pass.peak_elevation_deg
                         <<" seconds "<<t.pass.end_utc-t.pass.start_utc<<" count "<<t.window.page_exchanges<<'\n';
                for(auto name:{"steady","spin","stress","no-rotation","high-tec","low-power"})screen(orbit,t,divider,name);
            }
        }
    }
}
// Exercise the production worker with an offline clock and no radio.
void simulated_session(const satellite::Orbit& orbit,unsigned divider) {
    ui::Job job;
    job.settings.site=cedar;
    job.settings.callsign="AB3PI";
    job.settings.target="sonate-2";
    job.settings.simulation_clear_horizon=true;
    job.settings.simulation_sonate_tumble=true;
    job.settings.divider=divider;
    job.settings.downlink.spread=Spread::none;
    job.settings.downlink.antenna_gain_db=6;
    job.action=ui::Action::send;
    job.data={'a','b','3','p','i'};
    const auto expected=job.data;
    ui::Events events;
    std::string status;
    unsigned decoded=0,windows=0;
    events.status=[&](std::string text){status=std::move(text);};
    events.samples=[&](auto samples,bool sideband) {
        if(!sideband||samples.empty())throw std::logic_error("Expected a regenerated SSB capture");
        ++windows;
    };
    events.received=[&](const auto& m) {
        if(m.bytes!=expected||m.save_allowed())throw std::logic_error("Unexpected recovered page");
        ++decoded;
    };
    ui::Memory memory;
    gui::matrix_ui::SatelliteHardware hw;
    hw.satellite_clock=[&]{return orbit.epoch_utc();};
    ui::run(std::move(job),memory,std::move(hw),events,{});
    std::cout<<status<<'\n';
    if(!divider&&status.find("scheduled 96-character fields")==std::string::npos)
        throw std::logic_error("Predicted Auto simulation bypassed the scheduled analog path");
    if(decoded!=1||!windows||status.find("SONATE-2 losses")==std::string::npos||
       status.find("reply C/N₀")==std::string::npos)
        throw std::logic_error("Predicted SONATE-2 session failed");
}
void tiny_station_powers(const satellite::Orbit& orbit) {
    const auto passes=week(orbit,0);
    if(passes.empty())throw std::logic_error("Missing SONATE-2 test pass");
    const auto& pass=passes.front();
    const auto geometry=sonate_geometry(orbit,{},cedar,cedar,pass.start_utc,1.,1.);
    DownlinkConfig config;
    for(const double watts:{1e-6,30e-6}) {
        SonateScenario scenario;
        scenario.tx_watts=watts;
        const auto exchange=sonate_exchange(geometry,scenario,config);
        if(!std::isfinite(exchange.eirp_dbm)||!std::isfinite(exchange.cn0_db_hz))
            throw std::logic_error("SONATE-2 rejected or mishandled a shared minimum station power");
    }
}
} // namespace
int main(int argc,char** argv) try {
    const auto orbit=datapump::tunnel::Mission{}.orbit(59112).value();
    if(argc==2&&std::string_view(argv[1])=="--survey"){survey(orbit);return 0;}
    if(argc==8&&std::string_view(argv[1])=="--page") {
        const auto mask=std::stod(argv[2]);
        const unsigned divider=std::stoul(argv[4]);
        Trial t;
        if(std::string_view(argv[3])=="edge")t=edge(orbit,mask,divider);
        else {
            const auto p=week(orbit,mask).at(std::stoul(argv[3]));
            t={cedar,p,fit(p,divider)};
        }
        return page(orbit,t,divider,std::stoul(argv[5]),std::stoul(argv[6]),argv[7])?0:1;
    }
    if(argc!=1)throw std::invalid_argument("--page MASK INDEX|edge 50|100 10|18|50 SEED steady|spin|indoor|stress|hf|inactive|no-rotation|high-tec|low-power");
    const auto t=edge(orbit,5,50);
    if(t.window.page_exchanges!=40||page(orbit,t,50,10,1,"inactive"))
        throw std::logic_error("Invalid geometry or decoded inactive relay");
    tiny_station_powers(orbit);
    simulated_session(orbit,50);
    simulated_session(orbit,0);
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 2;
}
