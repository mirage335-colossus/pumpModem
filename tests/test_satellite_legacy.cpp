#include "../src/gui/legacy/satellite_panel.hpp"
#include "fixture_satellite_radio.hpp"
#include "datapump/satellite/geoid.hpp"
#include "datapump/satellite/illumination.hpp"
#include "datapump/satellite/terrain.hpp"
#include "datapump/satellite/uplink.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <thread>
using namespace datapump;
using namespace datapump::satellite;
using namespace datapump::gui;
using namespace std::chrono_literals;
using F=ui::Field;
namespace {
void check(bool ok,std::string msg) {if(!ok)throw std::runtime_error(msg);}
std::size_t index_of(int id) {
    auto rows=catalog();
    const auto it=std::ranges::find(rows,id,&Mode::norad);
    check(it!=rows.end(),"missing catalog row");
    return it-rows.begin();
}
const Mode& mode(int id){return catalog()[index_of(id)];}
void test_dials() {
    legacy::Config ft{legacy::Mode::ft8,1500},cw{legacy::Mode::morse,700};
    using legacy_ui::radio_plan;
    for(double rate:{-6.,0.,5.}) {
        const Position p{0,0,600,0,20,2200,rate};
        const double q=1-rate/299792.458;
        for(int id:{44909,43803,39444,44881}) {
            const auto& m=mode(id);
            const auto* preset=legacy::satellite_frequency(id,ft.mode);
            auto plan=radio_plan(m,p,"ft8",ft,125,1);
            check(preset&&plan&&plan->tx_lsb&&plan->tx_power_watts&&*plan->tx_power_watts<=1,"FT8 plan");
            const double rf=preset->dial_hz+1500+125;
            check(std::abs((plan->rx_dial_hz+1500)/q-rf)<0.001,"corrected USB receiver dial");
            check(std::abs((plan->tx_dial_hz-1500)*q-(m.uplink_hz+m.downlink_hz-rf))<0.001,"inverted uplink");
            check(plan->profile==RigProfile::data,"FT8 needs USB data modulation");
        }
        for(const auto& m:catalog())if(m.norad==7530||m.norad==24278) {
            for(const auto profile:{legacy::Mode::ft4,legacy::Mode::ft8}) {
                const auto op=profile==legacy::Mode::ft4?"ft4":"ft8";
                const auto plan=radio_plan(m,p,op,{profile,1500},0,40);
                check(plan&&plan->receive_only&&!plan->tx_power_watts&&plan->tx_dial_hz==0&&
                      std::abs((plan->rx_dial_hz+1500)/q-m.downlink_hz+500)<.001,
                      "proposed receive-only search window or Doppler dial "+std::string(m.name));
            }
        }
        const auto& rs=mode(44909);
        for(auto profile:{legacy::Mode::ft4,legacy::Mode::ft8}) {
            const auto op=profile==legacy::Mode::ft4?"ft4":"ft8";
            // The measured 145.991310 MHz uplink should now arrive close to
            // the same audio cursor, with no offset entering Doppler twice.
            for(double audio:{790.,1500.,1690.}) {
                const legacy::Config c{profile,audio};
                const auto automatic=radio_plan(rs,p,op,c,std::nullopt,1);
                const auto manual=radio_plan(rs,p,op,c,-1700,1);
                const auto nominal=radio_plan(rs,p,op,c,0,1);
                check(automatic&&manual&&nominal&&automatic->tx_lsb&&!automatic->receive_only&&
                      std::abs((automatic->rx_dial_hz+audio)/q-(435610300+audio))<.001&&
                      std::abs((automatic->tx_dial_hz-audio)*q-(145992100-audio))<.001&&
                      automatic->rx_dial_hz==manual->rx_dial_hz&&
                      std::abs((manual->tx_dial_hz-audio)*q-(145994700-audio))<.001&&
                      std::abs((nominal->tx_dial_hz-audio)*q-(145993000-audio))<.001,
                      "RS-44 automatic translation or manual FT pairing");
                const auto jo=radio_plan(mode(43803),p,op,c,std::nullopt,1);
                check(jo&&std::abs((jo->rx_dial_hz+audio)/q-(145855800+audio))<.001&&
                      std::abs((jo->tx_dial_hz-audio)*q-(435119200-audio))<.001,
                      "RS-44 offset leaked into JO-97");
            }
        }
        const auto rs_beacon=radio_plan(rs,p,"beacon",cw,std::nullopt,0);
        const auto nominal_beacon=radio_plan(rs,p,"beacon",cw,0,0);
        check(rs_beacon&&nominal_beacon&&rs_beacon->receive_only&&rs_beacon->tx_dial_hz==0&&
              std::abs((rs_beacon->rx_dial_hz+700)/q-435602400)<.001&&
              std::abs((nominal_beacon->rx_dial_hz+700)/q-435605000)<.001,
              "RS-44 beacon correction or manual zero");
        check(!radio_plan(rs,p,"ft4",{legacy::Mode::ft4,58000},std::nullopt,1),
              "translated uplink outside the catalog passband");
        const auto full=radio_plan(rs,p,"ft8",ft,0,40);
        const auto limit=radio_plan(rs,p,"ft8",ft,0,4);
        const auto beam=radio_plan(rs,p,"ft8",ft,0,40,15);
        const auto capped=radio_plan(rs,p,"ft8",ft,0,1,15);
        check(beam&&beam->tx_power_watts&&*beam->tx_power_watts>1&&*beam->tx_power_watts<50&&
              capped&&capped->tx_power_watts==1&&full&&full->tx_dial_hz==beam->tx_dial_hz&&
              full->rx_dial_hz==beam->rx_dial_hz,"net TX gain must adjust station drive only");
        check(full&&full->tx_power_watts==50&&limit&&limit->tx_power_watts==4&&
              full->rx_dial_hz==limit->rx_dial_hz&&full->tx_dial_hz==limit->tx_dial_hz,
              "Auto or the 4 W ceiling changed the RS-44 split");
        const auto original=radio_plan(rs,p,"data",cw,0,1);
        const auto moved=radio_plan(rs,p,"data",{legacy::Mode::morse,1200},0,1);
        check(original&&moved&&std::abs(moved->rx_dial_hz-original->rx_dial_hz)<.02&&
              std::abs((moved->tx_dial_hz-1200)*q-rs.uplink_hz+500)<.001,
              "waterfall click must select the received CW signal without shifting it away");
        Position close=p;close.range_km=100;
        const auto floor=radio_plan(rs,close,"ft8",ft,0,40);
        check(floor&&floor->tx_power_watts==2,"VHF Auto floor must round up to 4%");
        check(!radio_plan(rs,close,"ssb",cw,0,1),"no simplex mic invite below power floor");
        const auto low=radio_plan(rs,close,"ft8",ft,0,.5);
        check(low&&low->receive_only&&!low->tx_power_watts,"minimum RF cannot bypass the drive estimate");
        const auto a=radio_plan(mode(7530),p,"ssb",ft,-300,1);
        check(a&&!a->tx_lsb&&a->profile==RigProfile::ssb_voice&&
              std::abs((a->tx_dial_hz+1500)*q-145899700)<.001,"non-inverting AO-7 A");
        for(int id:{27607,25544}) {
            const auto fm=radio_plan(mode(id),p,"voice",cw,0,1);
            check(fm&&fm->profile==RigProfile::fm_voice&&fm->tone_tenths_hz==670&&
                std::abs(fm->rx_dial_hz/q-mode(id).downlink_hz)<.001&&
                std::abs(fm->tx_dial_hz*q-(id==27607?145850000:145990000))<.001,"FM voice Doppler");
            check(!radio_plan(mode(id),p,"data",cw,0,1)&&mode(id).receive_only(),"no FM data or Matrix change");
        }
        check(!radio_plan(mode(43700),p,"ft8",ft,0,1),"no direct microwave tuning");
        check(!radio_plan(mode(43803),p,"ft8",ft,-5000,1),"outside transponder");
        // The 1% choice evaluates to zero on an RX-only catalog row.
        const auto beacon=radio_plan(mode(62391),p,"beacon",cw,290,0);
        check(beacon&&beacon->receive_only&&std::abs((beacon->rx_dial_hz+700)/q-436925290)<.001,"beacon adjustment");
        const auto fo=radio_plan(mode(24278),p,"data",cw,0,1);
        check(fo&&!fo->receive_only&&radio_plan(mode(24278),p,"data",ft,0,1)->receive_only,"FO-29 CW");
    }
}
void test_search_windows() {
    const auto elements=builtin_elements();
    const auto make_orbit=[&](int id) {
        const auto& e=elements.at(id);
        return Orbit(e.line1,e.line2);
    };
    const auto fo=make_orbit(24278),ao7=make_orbit(7530),ao73=make_orbit(39444);
    for(int norad:{44909,43803,39444,27607}) {
        const auto orbit=make_orbit(norad);
        auto utc=orbit.epoch_utc();
        auto p=orbit.at(utc,{});
        // Use an isolated overhead pass for the FT Auto comparison. Exercise
        // the converse at a fixed, simultaneous RS-44 and FO-29 pass below.
        if(norad==44909||norad==43803) {
            for(int n=0;n<120&&p;++n) {
                const Site under{p->latitude_deg,p->longitude_deg};
                if(norad==44909?(fo.at(utc,under)->elevation_deg< -10&&ao7.at(utc,under)->elevation_deg< -10):
                                ao73.at(utc,under)->elevation_deg< -10)break;
                utc+=60;p=orbit.at(utc,{});
            }
        }
        check(p.has_value(),"test window orbit");
        matrix_ui::SatelliteHardware hw;
        hw.discover=[](auto,auto){return matrix_ui::Ic7100Usb{{},{},{},{},"Offline fixture"};};
        std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields;
        auto field=[&](F f)->auto& {return fields[static_cast<std::size_t>(f)];};
        legacy_ui::SatellitePanel panel(fields,hw);
        panel.show(true);
        check(field(F::legacy_sat_power).selected=="ft-auto"&&field(F::legacy_sat_gain).selected=="0"&&
              !field(F::legacy_sat_gain).visible,"Legacy default FT power or net gain");
        panel.edit(F::legacy_sat_latitude,std::to_string(p->latitude_deg));
        panel.edit(F::legacy_sat_longitude,std::to_string(p->longitude_deg));
        panel.apply();
        const bool fm=mode(norad).fm_only;
        panel.select(F::legacy_sat_operation,fm?"fm":"ft4");
        panel.select(F::legacy_sat_target,std::to_string(index_of(norad)));
        legacy::Config ft{legacy::Mode::ft4,1500};
        panel.poll(utc,ft,false);
        const auto& status=field(F::legacy_sat_status).text;
        const auto& detail=field(F::legacy_sat_detail).text;
        if(fm) {
            check(status.find("1.00 W target")!=status.npos&&detail.find("relay demand")==detail.npos,
                  "Auto leaked a linear setting into FM");
            panel.select(F::legacy_sat_power,"min");
            panel.poll(utc+1,ft,false);
            check(status.find("0.50 W target")!=status.npos,"FM minimum RF");
        } else if(norad==39444) {
            check(detail.find("relay demand")==detail.npos&&status.find("0.70 W target")!=status.npos,
                  "FT Auto did not keep the 1 W ceiling on power-sensitive AO-73");
            panel.select(F::legacy_sat_power,"auto");
            panel.poll(utc+1,ft,false);
            check(detail.find("20% target")!=detail.npos,"explicit Auto lost on AO-73");
        } else {
            const auto trim=norad==44909?"-1700":"-1200";
            check(field(F::legacy_sat_offset).text.empty()&&
                  status.find(std::string("Auto ")+trim+" Hz")!=status.npos,"missing automatic FT window");
            check((status.find("-900 Hz TX")!=status.npos)==(norad==44909),
                  "automatic RS-44 transmit trim visibility");
            check(detail.find("0 dBi tone · est. relay demand")!=detail.npos&&
                  detail.find("20% target")!=detail.npos,"Auto did not describe the modeled tone demand");
            panel.edit(F::legacy_sat_offset,"0");panel.apply();
            panel.poll(utc+1,ft,false);
            check(field(F::legacy_sat_detail).text.find("FT offset 0 Hz")!=status.npos,
                  "explicit zero must recover the preset");
            panel.edit(F::legacy_sat_offset,"");panel.apply();panel.poll(utc+2,ft,false);
            check(status.find(std::string("Auto ")+trim+" Hz")!=status.npos,"clearing offset did not restore Auto");
            if(norad==43803) {
                Site station{std::stod(field(F::legacy_sat_latitude).text),std::stod(field(F::legacy_sat_longitude).text)};
                station.altitude_m=terrain_height_m(station.latitude_deg,station.longitude_deg)+geoid_undulation_m(station);
                panel.toggle_setup();
                panel.select(F::legacy_sat_gain,"6");
                panel.select(F::legacy_sat_operation,"ft8");
                // A rising pass and a window straddling closest approach.
                // Check every quarter-second independently of the bisection.
                for(double lead:{70.,24.}) {
                    const auto when=utc-lead;
                    panel.poll(when,{legacy::Mode::ft8,1500},false);
                    const auto marker=status.find(" W target");
                    check(marker!=status.npos&&status.find("overlap")==status.npos,"isolated FT8 pass unavailable");
                    const auto watts=std::stod(status.substr(status.rfind(' ',marker-1)+1));
                    const auto& m=mode(norad);
                    const auto initial=uplink_watts(m,*orbit.at(when,station),40.,6.);
                    double allowed=initial;
                    for(int n=0;n<=193;++n) {
                        const auto sample=*orbit.at(when+n*.25,station);
                        allowed=std::min(allowed,uplink_watts(m,sample,40.,6.));
                        check(nominal_demand_fraction(m,sample.range_km,6.,watts)<=nominal_output_target+1.e-8,
                              "FT8 wait and burst exceeded modeled target on approach");
                    }
                    check(watts<initial&&std::abs(watts-allowed)<1.e-8,
                          "FT8 used instantaneous drive or lost a usable step");
                }
            }
            if(norad==44909) {
                check(status.find("50.00 W target")!=status.npos,"FT Auto retained the old RS-44 1 W ceiling");
                panel.toggle_setup();
                check(field(F::legacy_sat_gain).visible&&panel.select(F::legacy_sat_gain,"10"),"net TX gain selector");
                panel.select(F::legacy_sat_operation,"ft8");
                panel.poll(utc+3,{legacy::Mode::ft8,1500},false);
                check(status.find("50.00 W target")==status.npos&&status.find("TX gain 10 dBi")!=status.npos&&
                      detail.find("10 dBi tone · est. relay demand")!=detail.npos,"FT8 did not apply net gain");
                panel.select(F::legacy_sat_operation,"ssb");
                panel.poll(utc+4,ft,false);
                check(status.find("1.00 W target")!=status.npos&&detail.find("relay demand")==detail.npos,
                      "FT Auto leaked into voice");
                panel.select(F::legacy_sat_gain,"0");
                panel.select(F::legacy_sat_operation,"ft4");
                panel.edit(F::legacy_sat_latitude,"30.5129");
                panel.edit(F::legacy_sat_longitude,"-97.8187");
                panel.edit(F::legacy_sat_offset,"11500"); // 145.980 MHz uplink
                panel.apply();
                constexpr double overlap=1797902710.;
                panel.poll(overlap,ft,false);
                check(status.find("1.00 W target")!=status.npos&&status.find("FO-29")!=status.npos&&
                      detail.find("1 W max")!=detail.npos,"FT Auto raised RF into a simultaneous FO-29 pass");
                panel.select(F::legacy_sat_power,"auto");
                panel.poll(overlap+1,ft,false);
                check(status.find("50.00 W target")!=status.npos&&detail.find("20% target")!=detail.npos,
                      "explicit power control unavailable in overlapping pass");
            }
        }
    }
}
void test_sky() {
    using legacy_ui::visibility_radius;
    const double horizon=visibility_radius(600,0),high=visibility_radius(600,20);
    check(std::abs(horizon-std::acos(6371./6971))<1e-9&&high<horizon&&high>0&&
          visibility_radius(-1,0)==0&&visibility_radius(600,90)==0,"Legacy visibility footprint limits");
    const auto elevation=std::atan2(6971*std::cos(high)-6371,6971*std::sin(high));
    check(std::abs(elevation*180/std::numbers::pi-20)<1e-8,"minimum elevation on footprint");

    for(int norad:{24278,7530}) {
        const auto e=builtin_elements().at(norad);
        const Orbit orbit(e.line1,e.line2);
        auto utc=orbit.epoch_utc();
        auto subpoint=orbit.at(utc,{});
        for(int n=0;n<120&&subpoint&&sunlight_fraction(*subpoint,utc)<.99;++n) {
            utc+=60;subpoint=orbit.at(utc,{});
        }
        check(subpoint&&sunlight_fraction(*subpoint,utc)>=.99,"illuminated fixture pass");
        matrix_ui::SatelliteHardware hw;
        hw.discover=[](auto,auto){return matrix_ui::Ic7100Usb{{},{},{},{},"Fixture USB is disconnected"};};
        std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields;
        auto field=[&](F f)->auto& {return fields[static_cast<std::size_t>(f)];};
        legacy_ui::SatellitePanel panel(fields,hw);
        panel.show(true);
        check(!panel.setup()&&field(F::legacy_sat_list).visible&&!field(F::legacy_sat_detail).visible,
              "live pass list must be primary");
        panel.toggle_setup();
        check(panel.setup()&&!field(F::legacy_sat_list).visible&&field(F::legacy_sat_detail).visible&&
              field(F::legacy_sat_minimum).visible,"station details behind setup");
        panel.edit(F::legacy_sat_latitude,std::to_string(subpoint->latitude_deg));
        panel.edit(F::legacy_sat_longitude,std::to_string(subpoint->longitude_deg));
        panel.apply();panel.toggle_setup();
        legacy::Config cw{legacy::Mode::morse,700};
        panel.select(F::legacy_sat_operation,"data");
        panel.poll(utc,cw,false);
        const auto& status=field(F::legacy_sat_status).text;
        check(field(F::legacy_sat_target).selected=="auto"&&status.starts_with(mode(norad).name)&&
              status.find("Fixture USB is disconnected")!=std::string::npos&&
              std::ranges::count(status,'\n')<=2,"CW Auto must include illuminated "+std::string(mode(norad).name));
        constexpr unsigned w=720,h=400;
        const auto r=legacy_ui::map_viewport(w,h);
        const unsigned x=std::lround(r.x+(subpoint->longitude_deg+180)*(r.width-1)/360.);
        const unsigned y=std::lround(r.y+(90-subpoint->latitude_deg)*(r.height-1)/180.);
        auto revision=panel.map_revision();
        check(revision&&panel.map_caption().find("5°")!=std::string::npos,"live map while radio is absent");
        panel.poll(utc+.4,cw,false);
        check(panel.map_revision()==revision,"do not invalidate a map click at every CAT poll");
        panel.refresh(false);
        check(!panel.map_click(x,y,w,h,revision)&&!panel.map_click(x,y,w,h,revision,true),
              "no retuning or site edits from map while sending");
        panel.refresh(true);
        check(panel.map_click(x,y,w,h,revision)&&field(F::legacy_sat_target).selected==std::to_string(index_of(norad)),
              "satellite marker did not pin corresponding target");
        check(!panel.map_click(x,y,w,h,revision,true),"new selection invalidates previous snapshot");
        panel.poll(utc+1,cw,false);
        check(!panel.map_click(x,y,w,h,revision)&&!panel.map_click(x,0,w,h,panel.map_revision(),true),
              "stale or letterboxed map click accepted");
        const std::array<legacy_ui::MapPoint,1> reports{{{0,0}}};
        check(panel.map_reports(reports,1)&&!panel.map_reports(reports,1)&&
              panel.map_caption().find("1 Legacy report")!=std::string::npos,"visible Legacy reports overlay");
        const auto snapshot=panel.map_bitmap();
        check(panel.map_reports({},2)&&panel.map_caption().find("0 Legacy reports")!=std::string::npos,
              "clearing stations removes reports");
        BitmapImage image(w,h,PixelFormat::rgb24);
        snapshot.paint({w,h,{0,0,w,h},1,false,true},[&](unsigned px,unsigned py,PixelBlock b){image.blit(px,py,b);});
        const auto& rgb=image.pixels();
        const auto center=((h/2)*w+w/2)*3;
        check(rgb[center+1]>200&&rgb[center]<100&&rgb[center+2]<160,"immutable map must draw a green QTH dot");
        check(panel.map_click(w/2,h/2,w,h,panel.map_revision(),true)&&
              std::abs(std::stod(field(F::legacy_sat_latitude).text))<1&&
              std::abs(std::stod(field(F::legacy_sat_longitude).text))<1,"right click updates observer");
        panel.show(false);
    }
}
void test_globe_scan() {
    const auto* rs=legacy::satellite_frequency(44909,legacy::Mode::ft4);
    const auto* ft8=legacy::satellite_frequency(44909,legacy::Mode::ft8);
    check(rs&&ft8,"Missing RS-44 scan presets");
    const auto e=builtin_elements().at(44909);
    const Orbit orbit(e.line1,e.line2);
    const auto now=orbit.epoch_utc();
    const auto overhead=orbit.at(now,{});
    check(overhead.has_value(),"RS-44 scan orbit");
    const auto radio=std::make_shared<fixture::FakeRadio>();
    const auto monitor=std::make_shared<Monitor>([radio]{return std::make_unique<fixture::LocalRadio>(radio);});
    unsigned probes=0;
    matrix_ui::SatelliteHardware hw{monitor,[&](auto,auto serial) {
        ++probes;check(serial=="station","scanner lost pinned station");
        return matrix_ui::Ic7100Usb{"/dev/ttyUSB7","hw:CARD=SCAN,DEV=0","station","1",{}};
    },[](auto const&){return matrix_ui::Ic7100Playback{"fixture",false};}};
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields;
    auto field=[&](F f)->auto& {return fields[static_cast<std::size_t>(f)];};
    legacy_ui::SatellitePanel panel(fields,hw);
    (void)panel.scan_available(*rs,now);
    check(!probes&&panel.scan_pin("station")&&!panel.scan_pin("replacement")&&panel.scan_serial()=="station",
          "scan lookahead must stay offline and preserve device identity");
    panel.show(true);
    panel.edit(F::legacy_sat_latitude,std::to_string(overhead->latitude_deg));
    panel.edit(F::legacy_sat_longitude,std::to_string(overhead->longitude_deg));
    panel.edit(F::legacy_sat_offset,"123");
    check(!panel.scan_ready()&&!panel.scan_prepare(*rs),"scanner ignored pending station edits");
    panel.apply();
    check(panel.scan_available(*rs,now)&&!panel.scan_available(*rs,now+orbit.period_seconds()/2),
          "scanner selected a satellite below the horizon or skipped an overhead pass");
    check(panel.scan_prepare(*rs)&&!panel.scan_tuned(*rs)&&field(F::legacy_sat_offset).text.empty(),
          "failed to prepare automatic satellite scan dial");
    const auto index=std::to_string(index_of(44909));
    legacy::Config config{legacy::Mode::ft4,1500};
    const auto power=radio->power;
    const auto other=radio->frequency[1];
    for(int i=0;i<100&&!panel.scan_tuned(*rs);++i) {
        panel.poll(now+i*.26,config,false);
        std::this_thread::sleep_for(10ms);
    }
    legacy::Settings rx;
    check(panel.scan_tuned(*rs)&&panel.scan_prepare(*rs)&&panel.scan_tuned(*rs)&&!panel.scan_ptt()&&
          !panel.scan_tuned(*ft8)&&!panel.can_send()&&!panel.configure(rx,true)&&
          panel.configure(rx,false)&&rx.device=="hw:CARD=SCAN,DEV=0"&&field(F::legacy_sat_target).selected==index&&
          field(F::legacy_sat_status).text.find("Auto -1700 Hz")!=std::string::npos,
          "wrong scan mode, device, receive-only discipline or Doppler window");
    {
        std::lock_guard lock(radio->mutex);
        check(!radio->split&&!radio->key_entered&&radio->power==power&&radio->frequency[1]==other,
              "receive scan changed the TX VFO, armed split, set RF power or keyed");
    }
    const auto rev=panel.map_revision();
    panel.refresh(false);
    check(panel.select(F::legacy_sat_projection,"globe")&&panel.map_revision()>rev&&
          field(F::legacy_sat_rotation).enabled&&field(F::legacy_sat_exaggeration).enabled&&
          !panel.select(F::legacy_sat_exaggeration,"1234"),"globe controls while live controls locked");
    constexpr unsigned w=802,h=441;
    const auto snapshot=[&] {
        BitmapImage image(w,h,PixelFormat::rgb24);
        panel.map_bitmap(true).paint({w,h,{0,0,w,h},1,false,true},
            [&](unsigned x,unsigned y,PixelBlock b){image.blit(x,y,b);});
        return image;
    };
    const auto unrotated=snapshot();
    const auto press=panel.map_revision();
    check(!panel.map_drag(400,220,w,h,press,false,true)&&panel.map_drag(500,230,w,h,press,true,true)&&
          panel.map_revision()>press&&panel.scan_tuned(*rs),"drag failed or interrupted a tuned scan");
    const auto rotated=snapshot();
    check(!std::ranges::equal(unrotated.pixels(),rotated.pixels()),"rotation did not move the Earth");
    panel.refresh(true);
    check(!panel.map_click(500,230,w,h,panel.map_revision(),false,true),"globe drag retargeted the radio");
    check(panel.select(F::legacy_sat_rotation,"home")&&panel.select(F::legacy_sat_exaggeration,"10000")&&
          panel.map_caption().find("10000×")!=std::string::npos&&panel.scan_tuned(*rs),
          "display changes must leave the real pass untouched");
    panel.scan_finish();
    check(!panel.scan_tuned(*rs)&&field(F::legacy_sat_target).selected=="auto"&&
          field(F::legacy_sat_operation).selected=="voice"&&field(F::legacy_sat_offset).text=="123",
          "scan failed to restore the original operation and offset");
    panel.toggle_tracking();
    check(!panel.scan_ready()&&!panel.scan_prepare(*rs),"scan restarted explicitly stopped tracking");
    panel.poll(now,config,false);
    const auto pick=panel.map_revision();
    check(!panel.map_click(1,1,w,h,pick,true,true)&&!panel.map_click(601,220,w,h,press,true,true),
          "globe accepted a pick in space or on a stale frame");
    check(!panel.map_drag(601,220,w,h,pick,false,true)&&panel.map_click(601,220,w,h,pick,false,true)&&
          field(F::legacy_sat_target).selected==index,"expanded globe subpoint did not pin RS-44");
    panel.poll(now,config,false);
    check(panel.select(F::legacy_sat_rotation,"east")&&panel.select(F::legacy_sat_rotation,"east")&&
          panel.map_click(601,220,w,h,panel.map_revision(),true,true)&&
          std::abs(std::remainder(std::stod(field(F::legacy_sat_longitude).text)-overhead->longitude_deg-60.,360.))<.01,
          "repeated camera controls or inverse globe projection failed");
    check(panel.select(F::legacy_sat_projection,"flat")&&!field(F::legacy_sat_exaggeration).enabled&&
          !field(F::legacy_sat_rotation).enabled,"2D mode left globe settings active");
    for(const auto& entry:legacy::frequencies())if(entry.satellite_norad==7530) {
        panel.preset(entry);
        const auto& selected=catalog()[std::stoul(field(F::legacy_sat_target).selected)];
        check(selected.norad==7530&&std::abs(double(entry.dial_hz)+2000-selected.downlink_hz)<.001&&
              panel.requested_profile()==entry.profile,"AO-7 A and B presets alias each other");
    }
    panel.show(false);
}
void test_station() {
    auto radio=std::make_shared<fixture::FakeRadio>();
    auto monitor=std::make_shared<Monitor>([radio]{return std::make_unique<fixture::LocalRadio>(radio);});
    auto usb=matrix_ui::Ic7100Usb{"/dev/ttyUSB2","hw:CARD=RIG,DEV=0","paired","1",{}};
    bool muted=false;
    std::string mixer="fake PCM";
    std::string last_serial;
    matrix_ui::SatelliteHardware hw{monitor,[&](auto,auto serial){last_serial=serial;return usb;},
        [&](auto const&){return matrix_ui::Ic7100Playback{mixer,muted};}};
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields;
    auto field=[&](F f)->auto& {return fields[static_cast<std::size_t>(f)];};
    legacy_ui::SatellitePanel panel(fields,hw);
    panel.show(true);
    check(field(F::legacy_sat_operation).selected=="voice"&&panel.tracking(),"passive Auto voice default");
    const auto id=index_of(44909);
    auto e=builtin_elements().at(44909);
    Orbit orbit(e.line1,e.line2);
    const Site site{30.503322,-97.801092,300};
    double utc=orbit.epoch_utc();
    auto seek=[&](auto predicate) {
        for(int i=0;i<14400;++i,utc+=30) {
            auto p=orbit.at(utc,site);
            if(p&&predicate(p->elevation_deg))return;
        }
        throw std::runtime_error("fixture lacks pass");
    };
    legacy::Config cw{legacy::Mode::morse,700};
    auto advance=[&](auto good,bool sending=false) {
        for(int i=0;i<100;++i) {
            panel.poll(utc,cw,sending);utc+=.26;
            if(good())return;
            std::this_thread::sleep_for(10ms);
        }
        throw std::runtime_error("radio transition timed out: "+field(F::legacy_sat_status).text);
    };
    panel.select(F::legacy_sat_target,std::to_string(id));
    seek([](double el){return el< -10;});
    advance([&]{return monitor->tuned(catalog().size());});
    legacy::Settings rx;rx.config=cw;
    check(!panel.configure(rx,false)&&!panel.can_send()&&!radio->key_entered,"parked without playing or capturing");
    seek([](double el){return el>10&&el<25;});
    advance([&]{return monitor->tuned(id)&&panel.configure(rx,false);});
    check(!panel.can_send()&&rx.device==usb.pcm&&rx.exclusive&&!rx.playback_ready,"mic voice with matched capture");
    panel.select(F::legacy_sat_operation,"data");
    advance([&]{return panel.can_send();});
    const auto& detail=field(F::legacy_sat_detail).text;
    const auto& status=field(F::legacy_sat_status).text;
    panel.toggle_setup();
    advance([&]{return detail.find("USB MOD 128/255")!=std::string::npos;});
    check(detail.find("fake PCM")!=std::string::npos&&detail.find("Raw peaks")==std::string::npos&&
          status.find("W target")!=std::string::npos,"paired playback, raw MOD and planned watts before first TX");
    // Wait between GUI polls for the serial worker's readback. A fresh
    // Doppler request can briefly invalidate the last RF observation.
    const auto verify_power=[&](const char* choice,const char* label,unsigned raw) {
        panel.select(F::legacy_sat_power,choice);
        advance([&]{return panel.can_send()&&status.find(label)!=status.npos;});
        for(int i=0;i<100&&monitor->rf_power_level()!=raw;++i)std::this_thread::sleep_for(5ms);
        check(monitor->rf_power_level()==raw&&!radio->key_entered,"wrong transmit VFO power or premature PTT");
    };
    verify_power("auto","50.00 W target",255);
    check(detail.find("below 20% target")!=detail.npos,"Auto did not show the RS-44 demand shortfall");
    verify_power("min","0.50 W target",3);
    check(detail.find("relay demand")==detail.npos,"manual maximum inherited Auto demand");
    verify_power("1","1.00 W target",5);
    panel.toggle_setup();
    legacy::Settings tx;tx.config=cw;
    check(panel.configure(tx,true)&&tx.exclusive&&tx.device==usb.pcm,"data station owns playback");
    muted=true;
    bool rejected=false;
    try {tx.playback_ready({});}catch(const std::runtime_error&){rejected=true;}
    tx.playback_finish();
    check(rejected&&!radio->key_entered,"muted PCM cannot key");
    muted=false;
    check(panel.configure(tx,true),"arm after mixer recovery");
    usb.generation="2";
    check(!tx.playback_ready({})&&!radio->key_entered,"replaced USB rejected before PTT");
    tx.playback_finish();
    utc+=2;
    advance([&]{return panel.can_send();});
    check(panel.configure(tx,true)&&tx.playback_ready({})&&radio->key_entered,"explicit data send");
    panel.poll(utc,cw,true);utc+=.3;
    check(tx.playback_heartbeat(),"Doppler during playback");
    auto finish_after_meters=[&] {
        for(int i=0;i<200&&!monitor->meter_peaks().alc;++i) {
            check(tx.playback_heartbeat(),"meter test lost PTT");
            std::this_thread::sleep_for(10ms);
        }
        check(monitor->meter_peaks().alc==38,"meter poll timed out");
        tx.playback_finish();
        advance([&]{return panel.can_send();});
    };
    finish_after_meters();
    {std::lock_guard lock(radio->mutex);check(!radio->keyed,"PTT removed after drain");}
    check(status.find("last TX PO 0/255")!=std::string::npos&&std::ranges::count(status,'\n')<=2,
          "report sampled PO zero concisely after TX");
    mixer="restored PCM";
    panel.toggle_setup();
    advance([&]{return detail.find("restored PCM")!=std::string::npos;});
    check(detail.find("PO 0/255 · ALC 38/255 · uncalibrated")!=std::string::npos&&
          detail.find("TX USB MOD 128/255 · fake PCM")!=std::string::npos,
          "retain the paired TX levels separately from the restored mixer");
    {
        std::lock_guard lock(radio->mutex);
        radio->unsupported_po=true;
    }
    check(panel.configure(tx,true)&&tx.playback_ready({}),"second explicit send");
    finish_after_meters();
    check(status.find("PO 0/255")==std::string::npos&&detail.find("PO unavailable · ALC 38/255")!=std::string::npos,
          "unavailable PO cannot inherit a zero or imply zero watts");
    panel.toggle_setup();
    check(panel.edit(F::legacy_sat_offset,"+123")&&!panel.can_send(),"pending edits inhibit software send");
    panel.poll(utc,cw,false);utc+=.3;
    check(status.find("click Apply")!=std::string::npos,"pending edits must name the visible Apply button");
    panel.apply();
    advance([&]{return panel.can_send();});
    check(panel.configure(tx,true),"queue UTC slot");
    seek([](double el){return el< -5;});
    advance([&]{return monitor->tuned(catalog().size());},true);
    check(!tx.playback_ready({})&&!panel.can_send(),"no delayed key after loss");
    tx.playback_finish();
    usb={};utc+=2;
    panel.poll(utc,cw,false);
    check(!panel.configure(rx,false)&&!panel.configure(tx,true),"no microphone fallback");
    check(status.find("settings not restored")!=std::string::npos,"USB loss must not imply a successful restore");
    check(detail.find("PO unavailable · ALC 38/255")!=std::string::npos,"preserve last TX after USB disconnect");
    usb={"/dev/ttyUSB9","hw:CARD=OTHER,DEV=0","another","3",{}};
    seek([](double el){return el>10&&el<25;});
    panel.poll(utc,cw,false);
    check(last_serial=="paired"&&!panel.configure(rx,false)&&!panel.can_send(),"do not adopt another station");
    usb={"/dev/ttyUSB8","hw:CARD=REPLUGGED,DEV=0","paired","4",{}};
    utc+=2;
    advance([&]{return panel.configure(rx,false);});
    check(last_serial=="paired"&&rx.device==usb.pcm&&!tx.playback_ready({}),
          "re-pair by serial after device renumbering, never resume old TX");
    check(panel.configure(tx,true),"explicit send on reconnected device");
    const auto plan=legacy_ui::radio_plan(mode(44909),*orbit.at(utc-.26,site),"data",cw,123,1);
    check(plan&&plan->tx_power_watts,"reconnected station still has an uplink");
    radio->key_entered=false;
    monitor->stop(false);
    monitor->tune(id,*plan,0,true,0,usb.port);
    for(int i=0;i<100&&!monitor->tuned(id);++i)std::this_thread::sleep_for(10ms);
    check(monitor->tuned(id)&&!tx.playback_ready({})&&!radio->key_entered,
          "same-port outage between GUI polls must retire a waiting FT slot");
    tx.playback_finish();
    check(!panel.configure(rx,false)&&panel.poll(utc+.6,cw,false),
          "a reconnected station requires new receive timing and Doppler history");
    panel.toggle_tracking();
    panel.poll(utc+1.2,cw,false);
    const auto stopped=field(F::legacy_sat_status).text;
    check(stopped.find("Tracking stopped")!=std::string::npos&&
          stopped.find("Radio settings restored")!=std::string::npos,
          "successful stop must report the completed restore");
    panel.poll(utc+1.8,cw,false);
    check(field(F::legacy_sat_status).text.find("Radio settings restored")!=std::string::npos,
          "refresh must retain the restore outcome");
    panel.toggle_tracking();utc+=3;
    advance([&]{return panel.can_send();});
    // A physical operator change must survive release. The previous success
    // must not be reused for this session.
    const fixture::FakeRadio::Bytes moved{0,0,0,0x35,4};
    {std::lock_guard lock(radio->mutex);radio->frequency[0]=moved;}
    panel.toggle_tracking();
    panel.poll(utc+1,cw,false);
    panel.poll(utc+2,cw,false);
    check(status.find("Radio state unknown")!=std::string::npos&&
          status.find("Radio settings restored")==std::string::npos,"lost restore warning after manual change");
    {std::lock_guard lock(radio->mutex);check(radio->frequency[0]==moved,"restore overrode a manual change");}
    panel.show(false);
}
}
int main() {
    try {
        const auto root=std::filesystem::temp_directory_path()/("dp-legacy-orbit-"+std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
#ifdef _WIN32
        check(!_wputenv_s(L"LOCALAPPDATA",root.c_str()),"fixture home");
#elif defined(__APPLE__)
        check(!setenv("HOME",root.c_str(),1),"fixture home");
#else
        check(!setenv("XDG_DATA_HOME",root.c_str(),1),"fixture home");
#endif
        test_dials();test_search_windows();test_sky();test_globe_scan();test_station();
        std::cout<<"Legacy satellite tracking checks passed\n";
    }catch(const std::exception& ex) {std::cerr<<ex.what()<<'\n';return 1;}
}
