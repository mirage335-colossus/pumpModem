#include "datapump/satellite/health.hpp"
#include "datapump/satellite/noise.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace datapump::satellite;
using enum SpacecraftScenario;
void check(bool ok,const char* msg) {if(!ok)throw std::runtime_error(msg);}
Orbit elements(int id) {
    const auto tle=builtin_elements().at(id);
    return Orbit(tle.line1,tle.line2);
}
constexpr double epoch=1797724800.; // UTC midnight
void scenarios() {
    for(const auto& m:catalog()) {
        auto o=elements(m.norad);
        bool active=false,impairment=false,trip=false,restart=false,shadow=false;
        for(int i=0;i<2*1440;i+=2) {
            const double t=epoch+i*60;
            const auto a=spacecraft_state(o,m,t,typical);
            check(a.sunlight>=0&&a.sunlight<=1&&a.warmth>=0&&a.warmth<=1&&
                  std::isfinite(a.frequency_hz)&&a.charge<=1&&a.available>=0,"invalid hardware state");
            if(m.beacon_only) {
                check(a.beacon&&!a.relay&&a.service==Service::telemetry&&!a.dynamic,
                      "direct beacon was modeled as a relay");
                continue;
            }
            if(m.fm_only) {
                check(!a.beacon&&!a.relay&&a.service==Service::intermittent&&!a.dynamic,
                      "FM repeater was modeled as a beacon or linear relay");
                continue;
            }
            if(m.norad==43803)check(!a.beacon,"JO-97 advisory confused with a working beacon");
            if(a.relay)active=true;
            if(m.norad==7530) {
                const auto other=spacecraft_state(o,catalog()[m.inverting?3:4],t,typical);
                check(int(a.relay)+int(other.relay)==int(a.sunlight>=.15)&&a.charge<0&&
                      a.sunlight==other.sunlight,"AO-7 bus or mode disagreement");
            }
            if(a.sunlight==0)shadow=true;
        }
        for(int i=0;i<1440;++i) {
            const auto b=spacecraft_state(o,m,epoch+i*60,stressed);
            if(b.service==Service::undervoltage)
                check(!spacecraft_covers(o,m,epoch+i*60,1,stressed,RelayView::powered),
                      "Cycle-tolerant planning ignored a power outage");
            if(b.service==Service::undervoltage)trip=true;
            if(trip&&b.relay)restart=true;
            if(!b.relay||b.gain_db!=0||b.available<1)impairment=true;
            if(m.norad==39444&&b.service==Service::telemetry)
                check(b.beacon&&!b.relay,"AO-73 telemetry lost during maintenance");
        }
        std::cout<<m.name<<" active "<<active<<" stress "<<impairment<<" shadow "<<shadow
                 <<" cutoff "<<trip<<" resumed "<<restart<<'\n';
        if(!m.receive_only())check(active&&impairment,"missing mode or challenge");
        if(shadow&&(m.norad==43803||m.norad==39444||m.norad==44881))
            check(trip&&restart,"depleted spacecraft did not trip and restart");
        const auto x=spacecraft_state(o,m,epoch+4321.25,typical);
        (void)spacecraft_state(o,m,epoch+90000,stressed);
        const auto y=spacecraft_state(o,m,epoch+4321.25,typical);
        check(x.frequency_hz==y.frequency_hz&&x.charge==y.charge&&x.relay==y.relay&&
              x.warmth==y.warmth,"hardware state depends on execution order");
    }
}
void service() {
    const auto modes=catalog();
    auto ao=elements(7530);
    const auto& a=modes[3];const auto& b=modes[4];
    check(!spacecraft_covers(ao,a,epoch+86399,2,typical)&&
          !spacecraft_covers(ao,b,epoch+86399,2,typical),"timer transition crossed");
    const auto cas=elements(44881);
    const double on=7*std::ceil(epoch/7);
    check(spacecraft_covers(cas,modes[7],on,2,reference)&&
          !spacecraft_covers(cas,modes[7],on+1.5,1,reference)&&
          !spacecraft_covers(cas,modes[7],on,448,reference)&&
          spacecraft_covers(cas,modes[7],on+3,448,reference,RelayView::powered),"TO-108 duty alias");
    check(!spacecraft_covers(ao,a,NAN,2,reference)&&
          !spacecraft_covers(ao,a,epoch,0,reference)&&
          !spacecraft_state(ao,modes[1],epoch,reference).relay,"invalid service accepted");
}
void contrasts() {
    const auto modes=catalog();
    auto ao=elements(7530),geo=elements(43700),fo=elements(24278),fc=elements(39444);
    // Tests of geometry with the bundled TLE extrapolated to another
    // season. No claim about an actual spacecraft at this historical time.
    for(int i:{3,4}) {
        const auto shadow=spacecraft_state(ao,modes[i],1720660200.,typical);
        check(shadow.service==Service::eclipse&&!shadow.beacon&&shadow.sunlight>0&&shadow.sunlight<.15,"solar-only eclipse");
    }
    const auto buffered=spacecraft_state(geo,modes[2],1791927600.,stressed);
    check(buffered.sunlight==0&&buffered.relay&&buffered.charge>0,"GEO battery did not carry eclipse");
    // Hold the independent 18 minute oscillator disturbance at equal phase.
    const auto hot=spacecraft_state(geo,modes[2],1791927600.-7*1080,stressed);
    check(hot.sunlight==1&&hot.warmth>buffered.warmth&&hot.frequency_hz>buffered.frequency_hz,
          "cooling increased QO-100's modeled oscillator residual");
    bool cut=false,recovered=false;
    for(int i=0;i<120;++i) {
        const auto h=spacecraft_state(fo,modes[6],epoch+18000+i*30,stressed);
        if(h.sunlight==1&&h.service==Service::undervoltage)cut=true;
        if(cut&&h.relay)recovered=true;
    }
    check(cut&&recovered,"FO-29 lacked a sunlit undervoltage trip and restart");
    const auto survey=spacecraft_state(fc,modes[5],epoch+1200,typical);
    const auto telemetry=spacecraft_state(fc,modes[5],epoch+1200,stressed);
    check(survey.relay&&telemetry.beacon&&!telemetry.relay&&telemetry.service==Service::telemetry,
          "AO-73 telemetry and relay duty were tied together");
    const auto cold=spacecraft_state(fc,modes[5],epoch+1800,typical);
    check(cold.frequency_hz>survey.frequency_hz&&survey.frequency_hz>0&&
          !spacecraft_state(fc,modes[5],epoch+1800,reference).frequency_hz,
          "temperature history did not move AO-73's translated frequency");
    // The historical 5 dB observation does not define a fixed correction.
    const Position p{0,0,1450,0,60,1700,0};
    auto leg=[&](int i,double w) {
        return relay_budget(modes[i],p,p,{10*std::log10(w),transponder(modes[i])});
    };
    const auto a=leg(3,.05),b=leg(4,.05);
    check(std::abs(b.downlink_cn0_db_hz-a.downlink_cn0_db_hz-3.843)<.01&&
          std::abs(b.cn0_db_hz-a.cn0_db_hz-1.191)<.01&&leg(3,4).cn0_db_hz<leg(4,4).cn0_db_hz&&
          leg(4,4).compression_db==0&&leg(4,100).compression_db>0&&
          leg(4,100).cn0_db_hz<leg(3,100).cn0_db_hz,
          "AO-7 mode comparison lost its operating-point dependence");
    const auto variable=spacecraft_state(ao,modes[4],epoch+200,typical);
    const auto worse=spacecraft_state(ao,modes[4],epoch+200,stressed);
    check(variable.relay&&worse.relay&&worse.gain_db>variable.gain_db&&
          worse.available<variable.available&&std::abs(worse.frequency_hz)>std::abs(variable.frequency_hz),
          "AO-7 amplifier gain was tied to available output");
    const auto pulling=[&](double watts) {
        return relay_budget(modes[4],p,p,{10*std::log10(watts),transponder(modes[4])},0,
                            NoiseEnvironment::typical,worse);
    };
    const auto soft=pulling(.01),hard=pulling(4);
    check(hard.pulling_hz>soft.pulling_hz&&hard.compression_db>soft.compression_db&&
          hard.pulling_hz<=worse.load_response_hz,"AO-7 ignored or double-counted wanted drive");
}
void loading() {
    const auto& m=catalog()[0];
    const Position p{0,0,1300,0,60,1300,0};
    SpacecraftState state;
    state.dynamic=true;state.available=.4;
    const RelaySignal carrier{0,transponder(m)};
    auto quote=[&]{return relay_budget(m,p,p,carrier,0,NoiseEnvironment::typical,state);};
    const auto free=quote();
    state.background=.8;
    const auto crowded=quote();
    check(crowded.compression_db>3&&crowded.uplink_cn0_db_hz==free.uplink_cn0_db_hz&&
          crowded.cn0_db_hz<free.cn0_db_hz-3&&
          std::abs(crowded.ground_input_dbm+crowded.compression_db-free.ground_input_dbm)<1e-8,
          "crowding did not reduce shared gain exactly once");
    state.relay=false;
    check(!std::isfinite(quote().cn0_db_hz),"failed relay has usable output");
}
void matrix_fm_envelopes() {
    for(const auto& m:catalog())if(m.matrix_fm()) {
        auto orbit=elements(m.norad);
        const auto base=matrix_spacecraft_state(orbit,m,epoch,reference,RelayView::instantaneous);
        check(base.relay&&base.service==Service::active&&!base.beacon&&!base.dynamic&&base.fade_db==0,
              "conditional FM reference is not available for an observed pass");
        check(spacecraft_state(orbit,m,epoch,reference).service==Service::intermittent&&
              !spacecraft_state(orbit,m,epoch,reference).relay,
              "shared satellite model changed FM receive-only behavior");
        check(matrix_spacecraft_covers(orbit,m,epoch,120,reference,RelayView::powered),
              "conditional FM reservation rejected a visible reference pass");
        unsigned busy=0,telemetry=0,typical_fades=0,stress_fades=0;
        for(int i=0;i<360;++i) {
            const double t=epoch+i*10.;
            const auto ordinary=matrix_spacecraft_state(orbit,m,t,typical,RelayView::instantaneous);
            const auto severe=matrix_spacecraft_state(orbit,m,t,stressed,RelayView::instantaneous);
            check(std::isfinite(ordinary.fade_db)&&ordinary.fade_db<=0&&ordinary.fade_db>=-8&&
                  std::isfinite(severe.fade_db)&&severe.fade_db<=0&&severe.fade_db>=-20,
                  "FM fade left its declared stress envelope");
            typical_fades+=ordinary.fade_db<-.01;
            stress_fades+=severe.fade_db<ordinary.fade_db-.01;
            busy+=!ordinary.relay;
            // Probe within the 30-second telemetry opportunities rather
            // than aliasing a two-second packet with a ten-second grid.
            telemetry+=matrix_spacecraft_state(orbit,m,std::floor(t/10.)*10.+5.,stressed,
                RelayView::instantaneous).service==Service::telemetry;
            check(matrix_spacecraft_state(orbit,m,t,stressed,RelayView::powered).relay,
                  "reservation included synthetic FM competition");
        }
        check(busy>0&&busy<340,"FM engineering scenarios lost single-channel occupancy");
        if(m.norad==27607||m.norad==101101)
            check(!typical_fades&&!stress_fades,"Duplicate fade on top of sampled antenna pattern");
        else check(typical_fades>0&&stress_fades>0,"FM engineering scenarios lost smooth fades");
        check((telemetry>0)==(m.norad==101101),
              "FM telemetry interruptions should apply only to SO-131");
        if(m.norad==101101) {
            const double start=std::floor(epoch/180.)*180.+15.;
            for(auto scenario:{typical,stressed}) {
                const auto packet=[&](double t) {
                    return matrix_spacecraft_state(orbit,m,t,scenario,
                        RelayView::instantaneous).service==Service::telemetry;
                };
                const double length=scenario==typical?3.28:2.24;
                check(!packet(start-.01)&&packet(start)&&packet(start+length-.01)&&
                      !packet(start+length+.01)&&packet(start+180.)&&
                      packet(start+30.)==(scenario==stressed)&&packet(start+61.95)&&
                      packet(start+61.97)==(scenario==stressed),"SO-131 telemetry timing changed");
                bool isolated=false;
                for(int j=0;j<16;++j) {
                    const double t=start+j*180.;
                    const auto on=[&](double at) {
                        return matrix_spacecraft_state(orbit,m,at,scenario,RelayView::instantaneous).relay;
                    };
                    if(!on(t-1.)||!on(t+4.))continue;
                    check(!matrix_spacecraft_covers(orbit,m,t-1.,5.,scenario,RelayView::instantaneous)&&
                          matrix_spacecraft_covers(orbit,m,t-1.,5.,scenario,RelayView::powered),
                          "SO-131 missed a short interior interruption");
                    isolated=true;
                    break;
                }
                check(isolated,"Missing isolated SO-131 packet");
            }
        }
        check(matrix_spacecraft_covers(orbit,m,epoch+1,15,typical,RelayView::powered),
              "powered FM reservation followed the transient competition schedule");
    }
}
}
int main() try {
    scenarios();service();contrasts();loading();matrix_fm_envelopes();
    std::cout<<"Satellite health checks passed\n";
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
