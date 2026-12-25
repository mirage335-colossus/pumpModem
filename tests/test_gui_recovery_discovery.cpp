#include "../src/gui/recovery/discovery.hpp"
#include "../src/gui/recovery/run.hpp"
#include "../src/gui/recovery/discovery_fit.hpp"
#include "datapump/satellite/gp.hpp"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <cmath>
#include <numbers>
#include <sstream>

namespace {
using namespace datapump;
using namespace gui::recovery_ui;
constexpr double center=145825000.;
void check(bool b,const char* message) {if(!b)throw std::runtime_error(message);}
void controls() {
    const auto w=discovery_window(center,10000,Bands::amateur);
    check(w&&w->tiles==7&&!eligible(discovery_target,Bands::microwave)&&
          !probe_allowed(discovery_target,Bands::microwave),"unidentified target acquired an uplink");
    check(!discovery_window(150.e6,2000,Bands::amateur)&&discovery_window(150.e6,2000,Bands::extended)&&
          !discovery_window(5.4e6,2.e6,Bands::amateur)&&!discovery_window(145.e6,NAN,Bands::extended)&&
          !discovery_window(center,3.e6,Bands::amateur),"invalid RF interval accepted");
    Discovery d(*w);
    const double start=1798070400.;
    for(int n=0;n<10;++n) {
        legacy::Ft4Evidence h{start+n*15.,center,0,87,1,"CQ K1ABC EM10"};
        auto wrong=h;wrong.path_consistent=false;wrong.rf_hz+=100*n;wrong.drift_hz_s=7.;
        d.observe(std::array{wrong,h,h});
    }
    check(!d.candidates(),"direct or disjoint RF sources confirmed a moving candidate");
    d.discontinuity();
    for(int n=0;n<8;++n) {
        legacy::Ft4Evidence h{start+n*7.5,center+24.*n,.01,87,1,"CQ K1ABC EM10"};
        d.observe({&h,1});
    }
    check(!d.candidates(),"retuning between stationary bursts mimicked motion");
    d.discontinuity();
    for(int n=0;n<6;++n) {
        legacy::Ft4Evidence h{start+15.*n,center+105.*n,7.,87,1,"CQ K1ABC EM10"};
        if(n>=2) {
            h.observations=2;h.first_utc=start;h.first_rf_hz=center;h.first_drift_hz_s=7.;
        }
        d.observe({&h,1});
    }
    check(!d.candidates(),"a reused first burst validated its own forecast");
    d.discontinuity();
    // Same message with two actual trajectories and different slot structures.
    for(int n=0;n<7;++n) {
        legacy::Ft4Evidence a{start+200.+15.*n,center+600.-15.*n*6.,-6.,87,1,"CQ K1ABC EM10"};
        auto b=a;b.rf_hz=center-900.+15.*n*9.;b.ft8=true;b.symbols=58;b.drift_hz_s=9.;
        auto other=a;other.rf_hz=center+1800.+15.*n*8.;other.drift_hz_s=8.;
        d.observe(std::array{a,b,b,other,a});
    }
    check(d.candidates()==3&&d.follow(start+300.)&&!d.follow(start+600.),"moving targets merged or stale steering");
    d.discontinuity();
    check(!d.candidates()&&!d.follow(start+300.),"different receiver inherited paths");
}
void rival() {
    constexpr double t=1798070400.;
    satellite::Site site{30.503322,-97.801092,275};
    auto orbit=satellite::Orbit::from_mean_elements(99999,t,89.1,219.3,.0012,77.1,143.7,15.18);
    const DiscoveryOrbit saved{99999,orbit,site,center,t,1,2,4,6,false};
    DiscoveryFit f(site,*discovery_window(center,10000,Bands::amateur),{&saved,1});
    unsigned n=0,present=0;
    for(auto pass:satellite::predict_passes(orbit,site,t,4*86400.,{},12.)) {
        if(n>=5)break;
        ++n;
        const bool heard=n!=2&&n!=3;
        if(heard)++present;
        const double mid=std::round(pass.peak_utc/7.5)*7.5+.452;
        auto rf=[&](double x){return center*(1.-orbit.at(x,site)->range_rate_km_s/299792.458);};
        for(int j=-9;j<=9;++j) {
            const double x=mid+j*7.5;
            legacy::Ft4Evidence a{x,rf(x),rf(x+.5)-rf(x-.5),87,1,"CQ K1ABC EM10"};
            auto b=a;b.rf_hz+=250.;
            f.observe({&b,1});
            if(j%2==0) {
                if(heard)f.observe({&a,1});
                auto c=a;c.rf_hz-=1000.;c.ft8=true;c.symbols=58;
                f.observe({&c,1});
            }
        }
        f.advance(mid+1400.);
        const auto fits=f.predictions();
        check(!fits.empty()&&fits.front().id==99999&&fits.front().checks==6+9*present,
              "Longer off-track rival displaced the checked orbit");
    }
    DiscoverySession session{site,*discovery_window(center,10000,Bands::amateur),73,t+300.,f};
    check(session.matches(site,session.window,73,t+320.)&&
          !session.matches(site,session.window,72,t+320.)&&!session.matches({},session.window,73,t+320.)&&
          !session.matches(site,session.window,73,t+100.)&&!session.matches(site,{},73,t+320.),
          "Discovery resumed across a different site, clock, device or RF window");
    check(n==5&&f.predictions().size()>=3&&f.predictions()[1].id!=99999,
          "A high saved ID blocked new fitted signals");
}
void simulated_probes() {
    Settings s;s.sky.site={30.503322,-97.801092,275};s.discovery_center_hz=center;
    s.cq="CQ AB3PI EM10";s.discovery_tx=ProbeWindow{435105000,10000,Bands::amateur,true};
    Budget live{178.};std::stop_source stop;
    unsigned probes=0;double prior=0,start=0;
    run(s,{},live,stop.get_token(),[&](const Report& r) {
        if(!start)start=r.simulated_utc;
        if(r.probes_sent==probes)return;
        check(r.probes_sent==++probes&&r.simulated_utc-prior>=504.&&r.rows.front().visits>0,
              "Simulation missed the shared probe cooldown or initial receive visit");
        check(r.simulated_utc>=start+15.*(r.rows.front().visits+probes),"Half-duplex RX overlapped TX");
        prior=r.simulated_utc;
        if(probes==2)stop.request_stop();
    });
    check(probes==2&&live.next==178.,"Simulation touched the real budget or failed to probe");
}
void trial() {
    Settings s;s.sky.site={30.503322,-97.801092,275};
    s.discovery_center_hz=center;
    s.cq="CQ AB3PI EM10"; // Stale operator draft must not enable transmission.
    Budget budget{999.};
    unsigned visits=0;
    bool candidate=false,checked4=false,checked8=false;
    bool moving=false,ft4=false,ft8=false,check4=false,check8=false;
    run(s,{},budget,{},[&](const Report& r){
        const auto& row=r.rows.at(0);
        check(r.rows.size()==1&&row.target==discovery_target&&!r.learned&&!r.probes_sent&&
              r.cold.empty()&&(r.status.find("RX only")!=std::string::npos||r.status.starts_with("Simulation complete")),"invented orbit or armed probe");
        visits=row.visits;
        check(visits<=640&&row.coverage.cycles*row.window.tiles+row.coverage.visited>=visits/2,"sweep starved");
        std::istringstream events(r.events),paths(r.progress);
        std::string line;
        while(std::getline(events,line))if(line.ends_with("  CQ K1ABC EM10")&&
             line.find("content only")==std::string::npos) {
            ft4|=line.find("  FT4  ")!=std::string::npos;
            ft8|=line.find("  FT8  ")!=std::string::npos;
        }
        while(std::getline(paths,line))if(line.starts_with('#')) {
            check4|=line.find(" FT4  ")!=std::string::npos;
            check8|=line.find(" FT8  ")!=std::string::npos;
        }
        moving|=r.progress.find("#")!=std::string::npos&&r.progress.find(" · next RX ")!=std::string::npos&&
            r.progress.find("0 tracks with later checks")==std::string::npos;
        if(!r.discoveries.empty()&&!candidate) {
            check(r.simulated_utc>1798080330.+21600.,"an orbit was fitted within a single short passage");
            candidate=true;
            std::cout<<r.progress<<std::endl;
        }
        if(r.status.starts_with("Simulation complete")) {
            // Truth stays in the test and waveform generator. Never supply
            // elements, nominal RF or a known satellite ID to the receiver.
            const auto truth=satellite::Orbit::from_mean_elements(99001,1798070400.,89.1,219.3,.0012,77.1,143.7,15.18);
            const auto now=r.simulated_utc;
            const auto choices=export_choices(r.discoveries,{},true,now);
            for(auto& f:r.discoveries) {
                std::cout<<discovery_forecast(f,s.sky.site,now);
                check(r.recovered.contains(f.id)&&f.id!=99001,"missing anonymous map orbit");
                if(!f.checks)continue;
                check(f.reversed==f.ft8&&f.arcs>=4&&f.checks>=4&&std::abs(f.reference_hz-center-(f.ft8?700.:1550.))<25.,
                      "uncompensated or direct copy passed the orbital check");
                const auto passes=satellite::predict_passes(truth,s.sky.site,now,86400.,{},10.);
                auto future=satellite::predict_passes(f.orbit,s.sky.site,now,86400.,{},10.);
                check(!passes.empty()&&!future.empty(),"no future pass in independently checked prediction");
                auto choice=std::ranges::find(choices,"unknown-"+std::to_string(f.id),&ExportChoice::key);
                check(choice!=choices.end(),"checked anonymous orbit missing from TLE export");
                TleFile file(choice->orbit,choice->suggested_number,true,choice->label);
                const auto precise=satellite::parse_gp_kvn(file.precise_text());
                check(precise.size()==1&&precise.begin()->first==choice->suggested_number&&
                      precise.begin()->second.precise&&
                      precise.begin()->second.precise->mean_anomaly_deg==f.orbit.mean_elements().mean_anomaly_deg&&
                      file.precise_text().find("SIM") == std::string::npos,
                      "simulated full precision companion contains incorrect or third-party metadata");
                std::istringstream data(file.text());
                std::string title,line1,line2;
                std::getline(data,title);std::getline(data,line1);std::getline(data,line2);
                check(title.starts_with("SIM UNKNOWN ")&&title.size()<=24,"unmarked simulated TLE");
                const satellite::Orbit parsed(line1,line2);
                const auto rounded=satellite::predict_passes(parsed,s.sky.site,now,86400.,{},10.);
                check(rounded.size()==future.size(),"rounding changed pass count");
                double seconds=0,hz=0;
                for(unsigned i=0;i<future.size();++i) {
                    const auto& x=future[i];const auto& y=rounded[i];
                    seconds=std::max({seconds,std::abs(x.start_utc-y.start_utc),std::abs(x.peak_utc-y.peak_utc),
                                       std::abs(x.end_utc-y.end_utc)});
                    for(double t=x.start_utc;t<x.end_utc;t+=5.) {
                        auto a=parsed.at(t,s.sky.site),b=f.orbit.at(t,s.sky.site);
                        check(a&&b,"TLE failed during a forecast pass");
                        hz=std::max(hz,std::abs(a->range_rate_km_s-b->range_rate_km_s)*435.e6/299792.458);
                    }
                }
                std::cout<<file.text()<<"24 h TLE rounding · "<<future.size()<<" passes · "<<seconds
                         <<" s max · "<<hz<<" Hz max at 435 MHz"<<std::endl;
                check(seconds<.10&&hz<1.,"TLE quantization degraded pass scheduling or Doppler");
                const double err=std::abs(passes[0].peak_utc-future[0].peak_utc);
                std::cout<<"Future peak error "<<err<<" s"<<std::endl;
                check(err<10.,"later geometry failed independent forecast");
                // A matching peak time alone does not locate the ground
                // track. Check the actual orbit handed to both projections
                // over a full future revolution, including the far side.
                const auto& mapped=r.recovered.at(f.id);
                double worst=0.;
                for(int i=0;i<24;++i) {
                    const auto utc=passes[0].peak_utc+i*truth.period_seconds()/24.;
                    const auto a=mapped.at(utc,s.sky.site),b=truth.at(utc,s.sky.site);
                    check(a&&b,"mapped orbit failed to propagate");
                    constexpr double rad=std::numbers::pi/180.;
                    const auto hav=[](double x){return std::pow(std::sin(.5*x*rad),2);};
                    const double h=hav(a->latitude_deg-b->latitude_deg)+
                        std::cos(a->latitude_deg*rad)*std::cos(b->latitude_deg*rad)*
                        hav(a->longitude_deg-b->longitude_deg);
                    const double d=2.*6371.*std::asin(std::sqrt(std::clamp(h,0.,1.)));
                    worst=std::max(worst,d);
                    check(d<100.&&std::abs(a->altitude_km-b->altitude_km)<50.,
                          "future ground track or altitude inconsistent with hidden orbit");
                }
                std::cout<<"Worst future ground-track error "<<worst<<" km"<<std::endl;
                auto path=std::filesystem::temp_directory_path()/("datapump-unknown-roundtrip-"+
                    std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
                save_discovery(path,f,now);
                auto loaded=load_discoveries(path,now);
                std::filesystem::remove_all(path);
                check(loaded.size()==1&&loaded.front().reversed==f.reversed,"orbit or tone order not reloadable");
                auto replay=satellite::predict_passes(loaded.front().orbit,s.sky.site,now,86400.,{},10.);
                check(!replay.empty()&&std::abs(replay[0].peak_utc-future[0].peak_utc)<.01,
                      "saved prediction changed next pass");
                (f.ft8?checked8:checked4)=true;
            }
        }
        if(r.status.starts_with("Simulation complete"))std::cout<<r.survey()<<'\n'<<r.progress<<std::endl;
    });
    check(budget.next==999.&&candidate&&checked4&&checked8&&ft4&&ft8&&moving&&check4&&check8,
          "catalog-free simulated receiver failed to decode and later check both modes");
}
}
int main() try {controls();rival();simulated_probes();trial();}
catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
