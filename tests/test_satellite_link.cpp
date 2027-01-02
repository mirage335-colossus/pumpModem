#include "../src/gui/matrix/satellite_link.hpp"
#include "../src/gui/matrix/satellite_acquisition.hpp"
#include "../src/gui/matrix/satellite_transfer.hpp"
#include "../src/matrix/playback_tuning.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/matrix/fm.hpp"
#include "datapump/satellite/path_loss.hpp"
#include "datapump/satellite/station_loss.hpp"
#include "datapump/satellite/uplink.hpp"
#include "datapump/satellite/frequency_reference.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <iterator>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace {
using namespace datapump;
using namespace datapump::gui::matrix_ui;
void check(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
const satellite::Mode& mode(int id) {
    const auto modes=satellite::catalog();
    const auto it=std::ranges::find(modes,id,&satellite::Mode::norad);
    if(it==modes.end())throw std::runtime_error("Missing mode");
    return *it;
}
// Existing power, tuning and coverage comparisons use an uninterrupted
// relay. Gap-aware planning is checked separately below.
SatelliteLink continuous_link(const satellite::Mode& mode,const satellite::Position& up,
                              const satellite::Position& down,SatelliteSettings settings={},double offset=0) {
    settings.gap_seconds=0.;
    return satellite_link(mode,up,down,settings,offset);
}
satellite::Position path(double range,double elevation) {
    return {0,0,0,0,elevation,range,0};
}
void receive_windows() {
    constexpr satellite::Pass typical{1000,1900,1450,50};
    // No signal or DATA receipt is required to keep the first word intact.
    // The remote sender's central window can occupy either local shoulder.
    for(int norad:{27607,25544,101101,39444,44909,43803,7530,24278,44881}) {
        const auto& relay=mode(norad);
        for(double uncertainty:{0.,5.,20.}) {
            const double first=typical.start_utc-15.-uncertainty;
            const double last=typical.end_utc+15.+uncertainty;
            check(!matrix_receive_window(typical,relay,first-.001,uncertainty)&&
                  matrix_receive_window(typical,relay,first,uncertainty)&&
                  matrix_receive_window(typical,relay,last,uncertainty)&&
                  !matrix_receive_window(typical,relay,last+.001,uncertainty),
                  "Matrix receive protection lost its visibility or uncertainty boundaries");
            for(double utc:{1000.,1050.,1450.,1850.,1900.})
                check(matrix_receive_window(typical,relay,utc,uncertainty),
                      "Matrix survey interrupted a possible first DATA word");
        }
    }
    const auto& rs=mode(44909);
    const auto& jo=mode(43803);
    const auto elements=satellite::builtin_elements();
    const satellite::Orbit high(elements.at(rs.norad)),low(elements.at(jo.norad));
    const double high_guard=matrix_peer_guard_seconds(high,1200.);
    const double low_guard=matrix_peer_guard_seconds(low,500.);
    check(high_guard>=1.&&high_guard<=2.&&low_guard>=11.&&low_guard<=13.&&
          matrix_peer_guard_seconds(high.with_disagreement(20.),1200.)>low_guard,
          "week-old peer timing missed orbit-specific aging or publication disagreement");
    check(matrix_receive_window(typical,jo,985.-low_guard-3.,low_guard+3.)&&
          matrix_receive_window(typical,jo,1915.+low_guard+3.,low_guard+3.)&&
          !matrix_receive_window(typical,jo,985.-low_guard-3.001,low_guard+3.)&&
          !matrix_receive_window(typical,jo,1915.+low_guard+3.001,low_guard+3.),
          "peer and local guard combination lost its finite receive boundaries");
    constexpr satellite::Pass short_pass{1000,1300,1210,12};
    for(const auto& relay:{rs,jo})
        check(matrix_receive_window(short_pass,relay,1000,0)&&
              matrix_receive_window(short_pass,relay,1300,0)&&
              !matrix_receive_window(short_pass,relay,984.,0)&&
              !matrix_receive_window(short_pass,relay,1316.,0),
              "short asymmetric pass lost DATA or prevented inter-pass observation");
    check(matrix_receive_window(typical,mode(43700),1000,0)&&
          matrix_receive_window({1000,1900,1450,50,true},rs,1000,0)&&
          matrix_receive_window(typical,rs,1000,std::numeric_limits<double>::quiet_NaN())&&
          matrix_receive_window({1000,1900,991,50},rs,1000,0),
          "GEO, continuous or unresolved geometry allowed a shoulder survey");
}
void rs44_off_center_receive_window() {
    using namespace satellite;
    // Published elements from the 1 Jan 2027 archive. Cedar Park sent one
    // 491.52 s word. Loveland's local culmination preceded its midpoint.
    const GeneralPerturbations gp{44909,1798724104.507296,82.5193,208.5442,.021816,
        43.0585,318.7355,12.79751122,.0000077568,.00000014,0.};
    const Orbit orbit(gp);
    const Site site{40.42,-105.06,1520.};
    constexpr double first=1798767108.096,last=first+491.52;
    const auto passes=predict_passes(orbit,site,first-1200.,2400.,{},5.);
    check(passes.size()==1,"missing recorded Loveland RS-44 pass");
    const auto& pass=passes.front();
    check(first>pass.start_utc&&last<pass.end_utc&&
          first+.5*(last-first)>pass.peak_utc+120.,
          "Loveland regression lost its visible off-center RS-44 word");
    const auto bounds=pass_uncertainty(orbit,site,first,pass,5.,5,{});
    const auto position=orbit.at(first,site);
    check(bounds.start_seconds&&position,"missing RS-44 receive uncertainty");
    const double uncertainty=*bounds.start_seconds+matrix_peer_guard_seconds(orbit,position->altitude_km);
    check(pass_data_target(mode(44909))==480.,"RS-44 reception changed its public waveform target");
    for(double utc:{first,1798767483.,last,last+1.})
        check(matrix_receive_window(pass,mode(44909),utc,uncertainty),
              "Loveland survey displaced an integrating RS-44 DATA word");
    check(!matrix_receive_window(pass,mode(44909),pass.start_utc-uncertainty-15.001,uncertainty)&&
          !matrix_receive_window(pass,mode(44909),pass.end_utc+uncertainty+15.001,uncertainty),
          "RS-44 receive protection did not release outside the guarded pass");
}
void ao73_off_center_receive_window() {
    using namespace satellite;
    // AO-73's published GP record imported at 11:07 UTC on 31 Dec 2026.
    // Fort Worth's recorded first word began at 11:12:07.163 UTC, later
    // relative to this receiver's culmination than the sender's local peak.
    const GeneralPerturbations gp{39444,1798627531.182912111,97.852,340.6277,.00326901,
        254.622,105.1397,15.118705,.0003204403,.00005481,0.};
    const Orbit orbit(gp);
    const Site site{32.821796,-97.319701,200.};
    constexpr double first=1798715527.163,duration=286.72,last=first+duration;
    const auto passes=predict_passes(orbit,site,first-1200.,2400.,{},5.);
    check(passes.size()==1,"missing recorded Fort Worth AO-73 pass");
    const auto& pass=passes.front();
    check(std::abs(pass.peak_utc-1798715635.)<1.&&
          pass.peak_elevation_deg>50.&&pass.peak_elevation_deg<51.&&
          first>pass.start_utc&&last<pass.end_utc&&
          first+.5*duration>pass.peak_utc+30.,
          "Fort Worth regression lost its visible off-center AO-73 word");
    const auto bounds=pass_uncertainty(orbit,site,first,pass,5.,5,{});
    const auto position=orbit.at(first,site);
    check(bounds.start_seconds&&position,"missing AO-73 receive uncertainty");
    const double uncertainty=*bounds.start_seconds+matrix_peer_guard_seconds(orbit,position->altitude_km);
    check(pass_data_target(mode(39444))==270.,"AO-73 receive guard changed its public DATA target");
    for(double utc:{first,1798715805.,last,last+1.})
        check(matrix_receive_window(pass,mode(39444),utc,uncertainty),
              "Fort Worth AO-73 survey displaced an integrating first DATA word");
}
void acquisition() {
    const auto modes=satellite::catalog();
    SatelliteAcquisition state;
    const auto& rs=mode(44909);
    satellite::BeaconTrack beacon(rs.norad,rs.beacon_hz);
    MatrixReceiveReference reference;
    for(int i=0;i<20;++i) {
        const double predicted=rs.beacon_hz-40*i;
        beacon.observe(10000.+i,predicted-2200.,predicted);
    }
    for(int i=20;i<515;++i)
        check(reference.center(beacon,rs,10000.+i)==-2200.,
              "current-pass RX reference expired during four long Matrix words");
    check(!reference.center(beacon,rs,10525.),"a new allocation reused expired local evidence");
    check(!reference.center(beacon,mode(43803),10020.),"reference leaked onto another spacecraft");
    satellite::BeaconTrack other(rs.norad,rs.beacon_hz);
    check(reference.center(beacon,rs,10020.,&other)==-2200.,
          "empty passive survey masked a current direct reference");
    reference.reset();
    check(reference.center(other,rs,10020.,&beacon)==-2200.&&!reference.center(other,rs,10021.),
          "a withdrawn passive model retained a receiver lock");
    for(int i=0;i<20;++i) {
        const double predicted=rs.beacon_hz-40*i;
        other.observe(10000.+i,predicted-2600.,predicted);
    }
    const auto measured=reference.center(other,rs,10022.);
    check(measured==-2600.&&!reference.center(other,rs,10023.,&beacon)&&
          !reference.center(other,rs,10024.,&beacon),"conflict did not retire an active reference");
    unsigned calls=0;
    const auto local=[&](std::string_view serial,double dial) {
        check(serial=="test-usb","LO correction used another receiver");
        ++calls;
        return dial>400e6?200.25:-70.25;
    };
    const auto from_beacon=MatrixReceiveReference::tune(435620000.1,measured,true,local,"test-usb");
    const auto manual=MatrixReceiveReference::tune(435620000.1,{},false,local,"test-usb");
    check(!calls&&from_beacon.continuous==435620000.1&&from_beacon.radio==435620000.&&
          manual.continuous==from_beacon.continuous,"measured or Manual reference corrected twice");
    const auto high=MatrixReceiveReference::tune(435620000.,{},true,local,"test-usb");
    const auto low=MatrixReceiveReference::tune(145870000.,{},true,local,"test-usb");
    check(calls==2&&high.continuous==435619799.75&&high.radio==435619800.&&
          low.continuous==145870070.25&&low.radio==145870070.,
          "physical dial and continuous receiver trajectory disagreed");
    for(std::size_t i=0;i<modes.size();++i) {
        const auto& m=modes[i];
        const double base=matrix_rx_trim_hz(m,{});
        const auto at=[&](double t,double excess=900.) {
            return state.window(i,m.uplink_hz,base,false,291.,4.,excess,10000.+t);
        };
        const auto initial=at(0);
        if(m.matrix_receive_only()||m.geostationary()) {
            check(!initial.count,"Matrix searched an RX-only row or unqualified converter");
            continue;
        }
        check(initial.offset_hz==0&&initial.count>1&&!initial.holding,
              "active LEO did not start on its own calibrated center");
        std::vector<double> windows;
        for(int t=0;t<=int(initial.count)*60;t+=10) {
            const auto w=at(t);
            if(std::ranges::find(windows,w.offset_hz)==windows.end())windows.push_back(w.offset_hz);
            if(t==40) {
                state.data(10040.);
                check(at(50).holding&&at(50).offset_hz==w.offset_hz,
                      "new DATA lost its physical receive window");
            }
        }
        std::ranges::sort(windows);
        check(windows.size()==initial.count&&windows.front()<=-900&&windows.back()>=900,
              "wide site uncertainty lost a receive hypothesis");
        if(m.norad==44909) {
            for(double hypothesis:{-2600.,-1900.,0.})
                check(std::ranges::find(windows,hypothesis-base)!=windows.end(),
                      "RS-44 lost a field or nominal hypothesis");
        } else if(m.norad==39444) {
            check(std::ranges::find(windows,8000.)!=windows.end()&&windows.back()<=10000.&&
                  windows.front()>-2000.,"cold AO-73 search ignored inversion or input admission");
            check(state.window(i,m.uplink_hz-10000,0,false,291.,4.,0.,10000).count==1,
                  "searched a cold return for an input already at the lower edge");
        } else {
            check(std::abs(windows.front()+windows.back())<1.,
                  "RS-44 or a one-sided uplink correction leaked to a different downlink");
            check(at(0,0).count==1,"ordinary fresh predictions caused unnecessary radio sweeps");
        }
        check(!at(0).holding&&at(0).offset_hz==0,"clock regression retained a stale lock");
        const auto cmd=satellite_dials(m,0,{},-4.2);
        check(std::abs(cmd.continuous_rx_hz-((m.downlink_hz+base)*(1.+4.2/299792.458)+
                   (m.matrix_fm_audio()?matrix::fm::translation_hz:-satellite_audio_hz(m.uplink_hz))))<1e-5&&std::round(cmd.continuous_rx_hz)==cmd.rx_hz,
              "PCM trajectory and physical RX dial disagree");
    }
    const auto tile=[&](double t,bool learned=false,double length=4.) {
        return state.window(0,modes[0].uplink_hz,learned?-2640.:-2600.,learned,291.,length,0.,t);
    };
    state.reset();
    for(int i=0;i<=40;++i)tile(i);
    check(tile(58).offset_hz==700.,"RS-44 did not examine the earlier cluster");
    state.data(58.);
    check(tile(61).holding&&tile(61).offset_hz==700.,"DATA failed to postpone a retune");
    check(!tile(78).holding&&tile(78).offset_hz==0.,"lost DATA did not release the window");
    for(int i=79;i<=155;++i)check(tile(i,true).offset_hz==0.,"validated RS-44 bias was abandoned too early");
    for(int i=156;i<=300;++i)check(tile(i,false,30.).offset_hz==0.,"short survey interrupted a long word");
}
void budget() {
    const auto& rs=mode(44909);
    const auto reference=path(1000,45),distant=path(2000,45),horizon=path(2000,0);
    const auto x=satellite_cn0(rs,reference,reference,{});
    check(std::abs(x-51.140125)<.0001,"LEO thermal budget or RF units changed");
    const auto uncapped=satellite_cn0(rs,reference,reference,{1});
    for(auto level:{matrix::AveragePower::tenth,matrix::AveragePower::voice,
                    matrix::AveragePower::half,matrix::AveragePower::full}) {
        SatelliteSettings cfg{1,0,3};
        cfg.courtesy=level;
        const auto reduced=satellite_link(rs,reference,reference,cfg);
        const double fraction=matrix::average_fraction(level);
        check(reduced.effective_watts==1&&reduced.mean_watts()==fraction&&
              reduced.inputs.transmit_dbm==30&&std::abs(reduced.cn0_db_hz-uncapped-10*std::log10(fraction))<1e-7,
              "mean-power loss charged twice or compensated by higher drive");
        cfg.watts=40;
        const auto driven=satellite_link(rs,reference,reference,cfg);
        check(std::abs(driven.cn0_db_hz-satellite_cn0(rs,reference,reference,{40*fraction}))<1e-8,
              "courtesy not applied at the transmitter");
    }
    SatelliteSettings automatic{0};
    automatic.automatic_power=true;
    automatic.automatic_courtesy=true;
    const auto ao=path(1450,60);
    const auto& a=satellite::catalog()[3];
    const auto voice=satellite_link(a,ao,ao,automatic);
    check(voice.courtesy==matrix::AveragePower::voice&&voice.effective_watts==35&&
          std::abs(voice.mean_watts()-7.)<1e-12&&std::abs(voice.peak_watts()-7.14)<1e-12&&
          voice.cn0_db_hz==satellite_cn0(a,ao,ao,automatic)&&
          std::abs(voice.cn0_db_hz-satellite_cn0(a,ao,ao,{7.}))<1e-8,
          "Auto courtesy did not apply the envelope at the elevation-based PEP");
    automatic.courtesy=matrix::AveragePower::voice;
    const auto mixed=satellite_link(rs,reference,reference,automatic);
    check(mixed.effective_watts==35&&mixed.mean_watts()==7,
          "a transient courtesy overlap changed the PEP");
    automatic.automatic_courtesy=false;
    const auto steady=satellite_link(rs,reference,reference,automatic);
    check(steady.effective_watts==35&&steady.mean_watts()==7,
          "fixed courtesy raised the radio drive to recover mean power");
    automatic.avoid_fragile=true;
    for(const int id:{44909,43803,39444,24278,44881}) {
        const auto& target=mode(id);
        const auto link=satellite_link(target,reference,distant,automatic);
        const auto level=id==24278?matrix::AveragePower::voice:matrix::AveragePower::full;
        auto fixed=automatic;
        fixed.avoid_fragile=false;
        fixed.courtesy=level;
        check(link.courtesy==level&&link.cn0_db_hz==satellite_cn0(target,reference,distant,fixed)&&
              link.cn0_db_hz==satellite_cn0(target,reference,distant,automatic),
              "Avoid Fragile used a reduced envelope outside a directed FO-29 link or missed FO-29");
    }
    const auto weak=satellite_cn0(rs,distant,reference,{1});
    check(std::abs((uncapped-weak)-6.0206)<.001,"unsaturated uplink failed to track inverse-square power");
    check(std::abs(satellite_cn0(rs,reference,reference,{.25})-weak)<1.e-9,
          "a fourfold power reduction should match doubling the unsaturated uplink range");
    const auto near_leg=satellite_budget(rs,reference,reference,{});
    const auto far_leg=satellite_budget(rs,reference,distant,{});
    check(std::abs(near_leg.downlink_cn0_db_hz-far_leg.downlink_cn0_db_hz-6.0206)<.001&&
          near_leg.uplink_cn0_db_hz==far_leg.uplink_cn0_db_hz&&
          std::abs(x-far_leg.cn0_db_hz-6.01149)<.001,
          "downlink range or uplink noise not charged");
    const auto strong=satellite_cn0(rs,path(500,45),reference,{});
    check(std::abs(strong-x-6.0206)<.001,"idle amplifier was capped below its available power");
    check(satellite_cn0(rs,reference,reference,{40,3})>x+2.99,"antenna gain missing");
    check(satellite_cn0(rs,reference,path(1000,5),{})<x-4,"low angle allowance missing");
    check(satellite_cn0(rs,horizon,reference,{})< -1.e6&&
          satellite_cn0(rs,reference,horizon,{})< -1.e6,"path through the Earth");
    const auto unavailable=satellite_link(rs,reference,horizon,{});
    check(!unavailable.plan.fits&&!unavailable.ten_seconds,"unavailable path quoted as usable");
    const auto geo=path(38000,30);
    check(std::abs(satellite_cn0(mode(43700),geo,geo,{})+5.27852)<.03,"microwave transfer reference");
}
void elevation_power() {
    const auto& vhf=mode(44909);
    const auto& uhf=mode(39444);
    SatelliteSettings settings{0};
    struct Sample {double elevation,uhf,vhf;};
    for(auto row:{Sample{-5,35,50},Sample{5,35,50},Sample{7.5,30,42.5},Sample{10,25,35},
                  Sample{12.5,22.5,32.5},Sample{15,20,30},Sample{30,20,30},Sample{32.5,22.5,32.5},
                  Sample{35,25,35},Sample{60,25,35},Sample{62.5,30,42.5},Sample{65,35,50},Sample{90,35,50}}) {
        const auto up=path(1600,row.elevation);
        check(satellite_drive_watts(uhf,up,settings)==row.uhf&&
              satellite_drive_watts(vhf,up,settings)==row.vhf,
              "Matrix did not ramp on the higher-power side of the elevation boundary");
    }
    const auto up=path(1800,20),down=path(1100,80);
    settings.auto_scale=1.5;
    settings.gain_db=9.;
    const auto scaled=satellite_link(uhf,up,down,settings);
    check(scaled.effective_watts==30&&satellite_drive_watts(uhf,path(900,20),settings)==30&&
          satellite_drive_watts(vhf,up,settings)==45,
          "Auto ignored scaling or used distance, antenna gain or receiver elevation");
    settings.automatic_power=true;
    check(satellite_drive_watts(uhf,up,settings)==30.1&&
          satellite_drive_watts(uhf,down,settings)==35&&satellite_drive_watts(vhf,down,settings)==50,
          "USB did not round scaled Auto up or respect the hardware limit");
    settings.watts=40;
    check(satellite_drive_watts(vhf,up,settings)==40&&satellite_drive_watts(uhf,up,settings)==35,
          "manual PEP inherited an Auto multiplier or missed the USB limit");
    settings.watts=0;
    settings.auto_scale=1.;
    check(satellite_drive_watts(uhf,up,settings)==20.3&&
          satellite_drive_watts(uhf,path(500,90),settings)==35,
          "AO-73 gained an additional gain-based or modeled demand reduction");
}
void microwave_chain() {
    using namespace satellite;
    const auto& geo=mode(43700);
    const auto p=path(38948,26),q=path(38874,27);
    SatelliteSettings s;
    s.margin_db=6.; // Keep the calibrated dish comparison below the geometric coverage cap.
    s.automatic_power=true;
    s.qo100=Qo100Station{Qo100Reference::stable};
    check(!satellite_dials(geo,-150000,s).supported&&!satellite_drive_watts(geo,p,s)&&
          !satellite_coverage_rad(geo,35786,s,-150000),"bare IC-7100 acquired a microwave footprint");
    s.qo100->rx_lo_hz=10345e6;
    check(satellite_dials(geo,-150000,s).supported&&satellite_dials(geo,-150000,s).tx_hz==2400098450.,
          "representable direct exciter required an LO");
    s.qo100->tx_lo_hz=2256e6;
    const auto dials=satellite_dials(geo,-150000,s);
    check(dials.supported&&dials.rx_hz==144598450&&dials.tx_hz==144098450,"incorrect converted USB dials");
    const auto edge=satellite_dials(geo,-249000,s);
    check(edge.supported&&edge.tx_hz==143999450,"USB dial below the nominal 144 MHz edge was rejected");
    check(!satellite_coverage_rad(geo,35786,s,-150000),"converter silently expanded satellite RF range");
    s.bands=SatelliteBands::microwave;
    check(!satellite_drive_watts(geo,p,s,-150000)&&!satellite_coverage_rad(geo,35786,s,-150000),
          "a QO-100 converter enabled IC-7100 TX");
    s.watts=0.;
    check(!satellite_link(geo,p,q,s,-150000.).plan.fits,"IC-7100 Auto allowed QO-100 transmission");
    s.automatic_power=false;
    s.auto_scale=4.;
    check(satellite_drive_watts(geo,p,s,-150000)==.1&&satellite_drive_watts(geo,path(35500,80),s)==.1,
          "GEO inherited an elevation profile or an Auto percentage");
    s.watts=3.;
    const auto nominal=satellite_link(geo,p,q,s,-150000.);
    const double radius=satellite_coverage_rad(geo,35786,s,-150000.);
    check(nominal.plan.fits&&nominal.inputs.receive_tuned_rf_error_hz==100.&&
          nominal.inputs.carrier_slew_hz_per_second==.5&&nominal.effective_watts==3&&
          !nominal.plan.requires_automatic_tuning&&radius>1.2&&radius<1.4,
          "QO-100 dish did not fit the ordinary calibrated search and footprint");
    auto leo_defaults=s;
    leo_defaults.automatic_tx_antenna=leo_defaults.automatic_rx_antenna=true;
    const auto dish=satellite_link(geo,p,q,leo_defaults,-150000.);
    check(dish.cn0_db_hz==nominal.cn0_db_hz&&dish.relay.uplink_station_loss_db==0.&&
          dish.relay.downlink_station_loss_db==0.&&satellite_coverage_rad(geo,35786,leo_defaults,-150000.)==radius,
          "LEO installation allowances overwrote the calibrated microwave chain");
    s.qo100->reference=Qo100Reference::tracked;
    auto wider=satellite_link(geo,p,q,s,-150000.);
    check(wider.plan.fits&&wider.plan.carrier_error_hz>250&&wider.plan.carrier_error_hz<251&&
          wider.plan.declared_oscillators.carrier_slew_hz_per_second==1.5&&
          wider.cn0_db_hz==nominal.cn0_db_hz&&satellite_coverage_rad(geo,35786,s,-150000.)<radius,
          "wider QO-100 reference reused the tight search or changed the RF level");
    s.qo100->reference=Qo100Reference::unverified;
    check(!satellite_link(geo,p,q,s,-150000.).plan.fits&&satellite_coverage_rad(geo,35786,s,-150000.)==0,
          "unverified QO-100 frequency assumed a steady LNB");
    s.qo100->reference=Qo100Reference::stable;
    s.qo100->rx_gain_db=0;
    const auto weak=satellite_link(geo,p,q,s,-150000.);
    check(weak.effective_watts==nominal.effective_watts&&
          weak.relay.spacecraft_input_dbm==nominal.relay.spacecraft_input_dbm&&
          weak.cn0_db_hz<nominal.cn0_db_hz-30&&satellite_coverage_rad(geo,35786,s,-150000.)==0,
          "QO-100 receiver gain changed the uplink or invented a reference fit");
    s.qo100->rx_gain_db=35;
    s.qo100->tx_gain_db=24;
    check(satellite_drive_watts(geo,p,s)==3.,"QO-100 antenna gain changed fixed station PEP");
    s.qo100->tx_gain_db=12;
    s.qo100->tx_lo_hz=2230e6;
    const auto extended=satellite_dials(geo,-150000,s);
    check(extended.supported&&extended.tx_hz==170098450&&satellite_drive_watts(geo,p,s,-150000)==3.,
          "extended exciter changed the selected PEP");
    s.watts=1.25;
    check(satellite_drive_watts(geo,p,s,-150000)==1.25,"manual exciter rounded a fixed power level");
    s.bands=SatelliteBands::amateur;
    s.automatic_power=true;
    s.watts=150;
    check(satellite_dials(geo,-150000,s).supported&&!satellite_drive_watts(geo,p,s,-150000),
          "nominal RF filter was confused with CI-V encoding");
    auto custom=mode(44909);
    for(double hz:{12345000.,143999000.,220e6,399999900.,475e6}) {
        custom.uplink_hz=hz;
        check(!satellite_in_bands(custom,s.bands)&&satellite_dials(custom,0,s).supported,
              "nominal amateur filter disabled the general-coverage dial");
        auto general=s;
        general.bands=SatelliteBands::extended;
        const auto output=satellite_drive_watts(custom,p,general);
        check(satellite_in_bands(custom,general.bands)&&output==ic7100_power_scale_watts(satellite_dials(custom,0,general).tx_hz)&&
              !satellite_in_bands(geo,general.bands),"general-coverage planning");
    }
    // Either side of the signal can cross the edge. The selected satellite
    // remains in the nominal RF profile throughout the pass.
    for(double hz:{144e6,430e6})for(bool inverting:{false,true}) {
        custom.uplink_hz=custom.downlink_hz=hz;
        custom.inverting=inverting;
        for(double velocity:{-7.,0.,7.}) {
            const auto d=satellite_dials(custom,0,s,velocity);
            auto pos=p;pos.range_rate_km_s=velocity;
            check(d.supported&&satellite_drive_watts(custom,pos,s)>0&&
                  satellite_drive_watts(custom,pos,s,-1000)>0&&satellite_drive_watts(custom,pos,s,1000)>0,
                  "Doppler or SSB offset turned a selected RF pair into a no-fit");
        }
    }
    s.bands=SatelliteBands::amateur;
    s.watts=.002;
    const auto& rs=mode(44909);
    const auto leo=path(1600,40);
    const auto declared=satellite_link(rs,leo,leo,s);
    auto manual=s;manual.automatic_power=false;
    check(declared.effective_watts==.002&&
          declared.cn0_db_hz==satellite_link(rs,leo,leo,manual).cn0_db_hz&&
          std::abs(declared.inputs.transmit_dbm-10*std::log10(2.))<1.e-10,
          "minimum USB control inflated the declared 2 mW link budget");
    s.watts=40;
    const auto a=satellite_link(rs,leo,leo,s);
    s.qo100.reset();
    const auto b=satellite_link(rs,leo,leo,s);
    check(a.cn0_db_hz==b.cn0_db_hz&&a.effective_watts==b.effective_watts&&
          a.plan.carrier_error_hz==b.plan.carrier_error_hz&&!a.inputs.receive_tuned_rf_error_hz,
          "QO-100 settings changed LEO planning");
}
void placement() {
    using K=SatellitePlacementKind;
    SatelliteSettings s;
    matrix::Profile narrow;
    narrow.waveform=matrix::Waveform::wide_125;
    narrow.position_pool=matrix::PositionPool::hf_wide_offset;
    const auto& qo=mode(43700);
    const auto a=satellite_placement(qo,-190000,s,narrow);
    check(a.kind==K::qo100_narrow&&a.low_hz>=2400040000.&&a.high_hz<=2400080000.&&
          a.high_hz-a.low_hz<=500.,"QO narrow digital allocation");
    matrix::Profile wide;
    check(satellite_placement(qo,-190000,s,wide).kind==K::qo100_outside,
          "wide DATA accepted in 500 Hz segment");
    check(satellite_placement(qo,-150000,s,wide).kind==K::qo100_wide&&
          satellite_placement(qo,200000,s,wide).kind==K::qo100_wide,
          "QO wide digital and mixed allocation");
    check(satellite_placement(qo,0,s,narrow).kind==K::qo100_outside&&
          satellite_placement(qo,110000,s,narrow).kind==K::qo100_outside,
          "QO beacon or voice-only segment accepted");
    s.trims.set(qo,{{},20000});
    check(satellite_placement(qo,-190000,s,narrow).kind==K::qo100_outside,
          "TX trim across digital boundary ignored");
    s.trims.set(qo,{});

    const auto& ao=mode(39444);
    check(satellite_placement(ao,0,s,wide).kind==K::inside&&
          satellite_placement(ao,14000,s,wide).kind==K::thermal_only&&
          satellite_placement(ao,25000,s,wide).kind==K::relay_edge&&
          satellite_placement(ao,-14000,s,wide).kind==K::relay_edge,
          "FUNcube thermal passband bounds");
    s.trims.set(ao,{{},12000});
    check(satellite_placement(ao,14000,s,wide).kind==K::relay_edge,
          "thermal shift ignored TX trim");
    const auto& rs=mode(44909);
    const auto inverted=satellite_placement(rs,100,s,wide);
    const double audio_delta=wide.transmit_audio_center_hz()-satellite_audio_hz(rs.uplink_hz+100);
    const double skirt=std::max(wide.tone_spacing_hz()/2,wide.fsk_rate_hz());
    check(inverted.kind==K::inside&&
          std::abs(inverted.low_hz-(rs.uplink_hz+100-audio_delta-
               wide.position_hz(wide.position_begin()+wide.position_extent()-1)-skirt))<1e-5,
          "inverting uplink orientation");
    wide.hopping=true;
    const auto hopped=satellite_placement(rs,100,s,wide);
    check(std::abs(inverted.low_hz-hopped.low_hz-6*wide.bin_spacing_hz())<1e-5&&
          std::abs(hopped.high_hz-inverted.high_hz-6*wide.bin_spacing_hz())<1e-5,
          "hopping range omitted");
    wide.hopping=false;
    const double dial=rs.uplink_hz+100+satellite_audio_hz(rs.uplink_hz+100);
    wide.fhss={matrix::FhssMode::list,400,{dial-1000,dial+2000}};
    const auto spread=satellite_placement(rs,100,s,wide);
    check(std::abs(spread.low_hz-inverted.low_hz+1000)<1e-5&&
          std::abs(spread.high_hz-inverted.high_hz-2000)<1e-5,
          "absolute FHSS dial allocation");
    check(satellite_placement(mode(27607),0,s,wide).kind==K::invalid,
          "FM repeater treated as linear");
}
void matrix_channels() {
    using K=SatellitePlacementKind;
    // Nominal spacecraft RF, independent of local calibration and Doppler.
    // FT dials include the Legacy receive-only probes and imply no reservation.
    struct Pair {double midpoint,up,down,ft_dial;};
    constexpr Pair expected[]{
        {145965000, 145969000, 435636000, 435612000}, // RS-44
        {435110000, 435104000, 145871000, 145857000}, // JO-97
        {2400250000., 2400100000., 10489600000., 10489540000.}, // QO-100
        {145900000, 145887000,  29437000,  29448000}, // AO-7 A
        {432150000, 432135000, 145965000, 145948000}, // AO-7 B
        {435140000, 435142000, 145958000, 145952000}, // AO-73
        {145950000, 145928000, 435872000, 435848000}, // FO-29 reference only
        {435280000, 435275000, 145930000, 145917000}, // TO-108
    };
    std::size_t linear=0;
    for(const auto& m:satellite::catalog()) {
        const auto manual_address=matrix::SatelliteChannel::console(m.norad);
        const auto scheduled_address=matrix::SatelliteChannel::scheduled(m.norad);
        check(manual_address.text().ends_with("/console")&&scheduled_address.text().ends_with("/scheduled")&&
              manual_address.text().substr(0,manual_address.text().find('/'))==
              scheduled_address.text().substr(0,scheduled_address.text().find('/')),
              "Matrix satellite contexts disagree on the canonical spacecraft name");
        check(manual_address.so131()==(m.norad==101101)&&scheduled_address.so131()==(m.norad==101101),
              "SO-131 compact identity leaked to another Matrix satellite");
        for(const auto& other:satellite::catalog()) {
            check((scheduled_address==matrix::SatelliteChannel::scheduled(other.norad))==(m.norad==other.norad),
                  "Matrix spacecraft channel collision or transponder split");
        }
        const auto channel=matrix_channel(m);
        const auto x=channel.offset_hz;
        if(m.matrix_fm()) {
            check(x==0.&&!channel.reason.empty()&&satellite_channel_in_passband(m,0.,{})&&
                  !satellite_channel_in_passband(m,1.,{}),"FM relay moved off its single carrier");
            const auto profile=shared_satellite_plan(scheduled_address,m.uplink_hz,55,13,{},satellite_page_depth,
                                                     m.matrix_fm_audio()).profile;
            check(profile.so131_narrow==(m.norad==101101)&&
                  (!profile.so131_narrow||(!profile.fm_compact&&profile.coded_mfsk&&
                   profile.waveform==matrix::Waveform::mid_15_62&&profile.position_count()==16&&
                   profile.tone_spacing_hz()==62.5&&profile.position_hz(profile.position_begin())==-500.&&
                   profile.position_hz(profile.position_begin()+profile.position_extent()-1)==437.5&&
                   profile.mfsk_base_look_samples()==128&&
                   profile.tone_samples()==profile.mfsk_looks*profile.mfsk_base_look_samples()&&
                   std::abs(profile.fsk_rate_hz()-profile.tone_spacing_hz()/profile.mfsk_looks)<1e-9&&
                   profile.mfsk_interleave_depth()>=satellite_page_depth)),
                  "SO-131 Auto plan did not select the dedicated narrow USB-D alphabet");
            if(m.matrix_fm_audio()) {
                const auto ordinary=shared_satellite_plan(scheduled_address,m.uplink_hz,55,13,{},satellite_page_depth);
                const auto again=shared_satellite_plan(scheduled_address,m.uplink_hz,55,13,{},satellite_page_depth,true);
                check(ordinary.fits&&!ordinary.profile.fm_compact&&again.fits&&again.profile.fm_compact&&
                      satellite_placement(m,0.,{},ordinary.profile).kind==K::invalid,
                      "Compact FM-D and ordinary plans at the same RF collided or allowed the wrong alphabet");
            }
            const auto tones=satellite_placement(m,0.,{},profile);
            const auto center=m.downlink_hz+(m.matrix_fm_audio()?
                satellite_audio_hz(m.uplink_hz)+matrix::fm::translation_hz:0.);
            check(tones.kind==K::inside&&tones.high_hz>tones.low_hz&&
                  tones.low_hz>center-1200&&tones.high_hz<center+1200,
                  "FM one-sided receive projection missed its Matrix frequency");
            continue;
        }
        if(m.matrix_receive_only()) {
            check(!x&&channel.reason.empty(),"receive-only target received a Matrix channel");
            continue;
        }
        ++linear;
        const auto pair=std::ranges::find(expected,m.uplink_hz,&Pair::midpoint);
        check(pair!=std::end(expected)&&!channel.reason.empty()&&m.uplink_hz+x==pair->up&&
              m.downlink_hz+(m.inverting?-x:x)==pair->down,"missing or changed shared Matrix channel");

        // Exercise the full 352-position allocation with the actual satellite IF.
        // A center in range is insufficient if an outer DATA tone lands off-band.
        constexpr double guard=1200;
        matrix::Profile wide;
        wide.audio_carrier_hz=satellite_audio_hz(pair->up);
        const auto band=satellite_placement(m,x,{},wide);
        check(band.kind==(m.geostationary()?K::qo100_wide:K::inside)&&
              band.high_hz-band.low_hz>=2200&&
              std::abs(x)+guard<m.bandwidth_hz/2&&!overlaps_ft_window(m,band,0),
              "Auto channel lost the wide DATA guard");
        if(m.norad==44909||m.norad==43803||m.norad==39444||m.norad==44881) {
            // The inverting low-downlink guard must also see a carrier
            // outside it whose outer DATA tones or TX trim enter it.
            const double edge=m.bandwidth_hz/2-channel.ft_guard_hz;
            const auto near=satellite_placement(m,edge-500,{},wide);
            check(overlaps_ft_window(m,near,0)&&
                  overlaps_ft_window(m,band,x-edge),"missed a partial or calibrated FT overlap");
        }
        if(m.geostationary())
            check(pair->up-guard>=2400080000.&&pair->up+guard<=2400150000.,
                  "QO-100 Auto moved out of the wide digital segment");
        check((pair->down+guard<pair->ft_dial||pair->down-guard>pair->ft_dial+3000)&&
              std::abs(pair->down-m.beacon_hz)>guard&&std::abs(pair->down-m.auxiliary_beacon_hz)>guard,
              "Auto guard overlaps a beacon or Legacy FT search window");

        SatelliteSettings s;
        s.trims.set(m,{-350.,125.});
        const double tx_lo=m.geostationary()?2256e6:0.,rx_lo=m.geostationary()?10345e6:0.;
        if(m.geostationary())s.qo100=Qo100Station{Qo100Reference::stable,12,35,tx_lo,rx_lo};
        const auto p=path(m.geostationary()?38000:1200,45);
        const auto quote=satellite_link(m,p,p,s,x);
        check(quote.inputs.carrier_hz==pair->up&&
              (!quote.plan.fits||quote.plan.profile.absolute_carrier_hz==pair->up),
              "physical tuning changed the public Auto carrier");
        if(quote.plan.fits)
            check(quote.plan.profile.satellite_channel==matrix::SatelliteChannel::scheduled(m.norad)&&
                  quote.plan.profile.channel_address().satellite_channel==
                      matrix::SatelliteChannel::scheduled(m.norad),
                  "scheduled satellite link retained a frequency-derived Matrix address");
        for(const double rate:{-4.,4.}) {
            const auto d=satellite_dials(m,x,s,rate);
            const double q=1.-rate/299792.458,audio=*wide.audio_carrier_hz;
            check(d.supported&&d.rx_hz==std::round((pair->down-350.)*q-rx_lo-audio)&&
                  d.tx_hz==std::round((pair->up+125.)/q-tx_lo+(m.inverting?audio:-audio)),
                  "split dials did not track the same Auto channel");
        }
    }
    check(linear==std::size(expected),"Matrix channel table lost a linear mode");
}
void fm_repeater_budget() {
    const auto reference=path(1000,45);
    SatelliteSettings default_auto{0};
    default_auto.automatic_power=true;
    check(satellite_drive_watts(mode(25544),reference,default_auto)==50.,
          "FM Auto default did not use the 50 W station ceiling");
    for(const int id:{25544,27607,101101}) {
        const auto& relay=mode(id);
        check(relay.matrix_fm()&&relay.receive_only()&&!relay.matrix_receive_only()&&
              relay.uplink_hz>0&&relay.downlink_hz>0&&relay.bandwidth_hz==0,
              "FM relay lost its separate Matrix classification");
        const auto audio=satellite_audio_hz(relay.uplink_hz);
        check(audio==1650.&&matrix::fm::sideband_center_hz==900.&&matrix::fm::translation_hz==-750.&&satellite_dials(relay,0.,{},7.7).supported,
              "FM relay audio IF or station tuning unavailable");
        const auto d=satellite_dials(relay,0.,{},7.7);
        const double q=1.-7.7/299792.458;
        check(d.rx_hz==std::round(relay.downlink_hz*q+(relay.matrix_fm_audio()?matrix::fm::translation_hz:-audio))&&
              d.tx_hz==std::round(relay.uplink_hz/q-(relay.matrix_fm_audio()?0.:audio)),
              "FM-D receive dial missed the translated sideband or moved the fixed uplink carrier");
        SatelliteSettings s{40.,0.,13.};
        const auto ordinary=satellite_link(relay,reference,reference,s);
        check(ordinary.relay.fm_repeater&&ordinary.relay.fm_downlink_eirp_watts==(id==25544?5.:.25)&&
              ordinary.relay.fm_loss_db==(relay.matrix_fm_audio()?matrix::fm::sideband_loss_db:3.)&&
              ordinary.relay.fm_capture_margin_db>=0&&std::isfinite(ordinary.cn0_db_hz)&&
              ordinary.plan.fits&&
              std::abs(ordinary.relay.with_rx_improvement(5.)-ordinary.cn0_db_hz-5.)<1.e-8&&
              std::isfinite(ordinary.relay.downlink_headroom_db(30.)),
              "captured FM estimate failed to produce a downlink plan");
        check(ordinary.inputs.fm_compact==relay.matrix_fm_audio()&&
              ordinary.plan.profile.fm_compact==relay.matrix_fm_audio(),
              "FM capture did not distinguish translated audio and transparent SSB");
        if(id==101101) {
            auto fixed_budget=s;
            fixed_budget.fill_pass=true;
            fixed_budget.minimum_word_seconds=20.;
            const auto gap=matrix::Interruption{2.,0.,0.,20.};
            const auto selected=pass_word_plan(matrix::SatelliteChannel::scheduled(id),relay.uplink_hz,
                                                gap,satellite_page_depth,false);
            check(selected.fits,"Missing fixed SO-131 reference");
            const double required=selected.cn0_db_hz-selected.margin_db+fixed_budget.margin_db;
            fixed_budget.indoor_loss_db=ordinary.cn0_db_hz-required-.05;
            const auto marginal=satellite_link(relay,reference,reference,fixed_budget);
            check(fixed_budget.indoor_loss_db>0.&&marginal.plan.fits&&
                  std::abs(marginal.plan.cn0_db_hz-marginal.cn0_db_hz)<1.e-9&&
                  std::abs(marginal.plan.margin_db-fixed_budget.margin_db-.05)<1.e-8,
                  "SO-131 rejected reserve between integer path-loss bins");
            fixed_budget.indoor_loss_db+=.1;
            const auto below=satellite_link(relay,reference,reference,fixed_budget);
            check(!below.plan.fits&&std::abs(below.plan.margin_shortfall_db-.05)<1.e-8,
                  "SO-131 fractional pricing weakened the requested reserve");
            auto in=ordinary.inputs;
            in.oscillator_environment=matrix::OscillatorEnvironment::offset_only;
            bool refused=false;
            try {(void)matrix::plan_search_for_profile(in,ordinary.plan.profile);}
            catch(const std::invalid_argument&) {refused=true;}
            check(refused,"SO-131 accepted offset-only tuning without a motion bound");
            in.carrier_slew_hz_per_second=0.;
            const auto fixed=matrix::plan_search_for_profile(in,ordinary.plan.profile);
            check(fixed.carrier_slew_hz_per_second==0.&&fixed.mfsk_windows()==6,
                  "SO-131 lost an explicit static declaration");
            const auto dense=pass_word_plan(matrix::SatelliteChannel::scheduled(id),relay.uplink_hz,
                                             {2.,0.,0.,25.},satellite_page_depth);
            check(dense.fits&&dense.profile.so131_narrow&&dense.profile.tone_spacing_hz()==31.25&&
                  dense.profile.mfsk_interleave_depth()==2&&dense.word_seconds>=25.&&
                  dense.search.mfsk_edge_bins(dense.profile)*dense.profile.mfsk_frequency_bin_hz()>=
                      dense.search.carrier_radius_hz+62.5&&dense.search.so131_jump_recovery,
                  "SO-131 lost motion coverage on the dense long-word calendar");
            auto sensitive_gap=gap;
            sensitive_gap.minimum_word_seconds=so131_sensitive_floor;
            const auto sensitive=pass_word_plan(matrix::SatelliteChannel::scheduled(id),relay.uplink_hz,
                                                  sensitive_gap,1,false);
            check(sensitive.fits&&sensitive.profile.so131_narrow&&sensitive.profile.mfsk_sparse_utc&&
                  sensitive.word_seconds==24.576&&sensitive.profile.tone_spacing_hz()==62.5&&
                  sensitive.profile.mfsk_looks==4&&sensitive.profile.copies==12&&
                  sensitive.profile.mfsk_interleave_depth()==2&&sensitive.estimated_receiver_work<.12&&
                  sensitive.cn0_db_hz-sensitive.margin_db+3.<selected.cn0_db_hz-selected.margin_db&&
                  sensitive.search.carrier_radius_hz>=290.&&sensitive.search.mfsk_offset_windows&&
                  sensitive.search.mfsk_edge_bins(sensitive.profile)*sensitive.profile.mfsk_frequency_bin_hz()>=
                      sensitive.search.carrier_radius_hz+62.5,
                  "SO-131 explicit sensitivity calendar lost its gain, budget or complete carrier search");
        }
        auto bank_settings=s;
        bank_settings.fill_pass=true;
        for(bool shared:{false,true}) {
            if(shared)bank_settings.shared_cn0_db_hz=55.;
            const auto plans=pass_receive_plans(relay,relay.uplink_hz,bank_settings);
            check(!plans.empty(),"FM relay has no public receive calendar");
            if(id==101101&&!shared)
                check(std::ranges::any_of(plans,[](const auto& plan) {
                          return !plan.profile.mfsk_sparse_utc&&plan.word_seconds==20.48;
                      })&&std::ranges::any_of(plans,[](const auto& plan) {
                          return !plan.profile.mfsk_sparse_utc&&plan.word_seconds==6.144;
                      }),"SO-131 sensitivity search displaced an established public calendar");
            if(id==27607&&!shared)
                check(plans.size()==4&&plans[0].word_seconds==24.576&&plans[1].word_seconds==5.12&&
                      plans[2].word_seconds==147.456&&plans[3].word_seconds==12.288,
                      "SO-50 lost a short or high-sensitivity public calendar");
            double work=0.;
            bool long_word=false, short_page=false, full_page=false;
            for(const auto& plan:plans) {
                work+=plan.estimated_receiver_work;
                long_word|=plan.word_seconds>=20.;
                short_page|=plan.word_seconds*satellite_page_depth<=30.;
                const auto& profile=plan.profile;
                check(profile.satellite_channel==matrix::SatelliteChannel::scheduled(relay.norad)&&
                      profile.channel_address().satellite_channel==
                          matrix::SatelliteChannel::scheduled(relay.norad),
                      "automatic/shared satellite RX calendar lost its scheduled Matrix identity");
                const bool short_train=profile.so131_narrow&&plan.word_seconds>=20.;
                if(profile.mfsk_sparse_utc&&profile.so131_narrow) {
                    check(!shared&&id==101101&&!profile.fm_compact&&profile.mfsk_interleave_depth()==2&&
                          profile.utc_opening_period()==std::chrono::milliseconds(12288)&&
                          plan.word_seconds==24.576&&profile.mfsk_looks==4&&profile.copies==12,
                          "Unexpected sparse SO-131 sensitivity calendar");
                    profile.validate();
                } else if(profile.mfsk_sparse_utc) {
                    check(!shared&&id==27607&&profile.fm_compact&&profile.mfsk_interleave_depth()==1&&
                          profile.utc_opening_period()==std::chrono::milliseconds(12288)&&
                          profile.tone_samples()==512&&plan.search.carrier_radius_hz>=290.&&
                          plan.search.quiet_slots==matrix::satellite_quiet_slots&&
                          ((profile.fm_half_khz()&&profile.copies==6&&profile.address_step()==1)||
                           (profile.fm_half_khz()&&profile.copies==12&&profile.address_step()==2&&
                            plan.search.mfsk_windows()==6&&plan.search.spread_bins==19)||
                           (!profile.fm_half_khz()&&profile.copies==72&&profile.address_step()==12)),
                          "Unexpected sparse SO-50 grid or carrier coverage");
                    profile.validate();
                }
                full_page|=profile.mfsk_interleave_depth()>=satellite_page_depth;
                check(profile.fm_compact==relay.matrix_fm_audio()&&profile.coded_mfsk&&
                      profile.so131_narrow==(relay.norad==101101)&&
                      (profile.mfsk_sparse_utc||profile.mfsk_interleave_depth()>=(short_train?2:satellite_page_depth)),
                      "Automatic or shared FM calendar lost its public alphabet or 50-bit interleaving");
                if(profile.so131_narrow) {
                    const auto tones=satellite_tone_range(profile);
                    const double step=profile.tone_spacing_hz();
                    check(!profile.fm_compact&&(step==31.25||step==62.5)&&
                          profile.position_count()==16&&tones.low_hz==-8.*step&&tones.high_hz==7.*step&&
                          profile.tone_samples()==profile.mfsk_looks*profile.mfsk_base_look_samples()&&
                          std::abs(profile.fsk_rate_hz()-profile.tone_spacing_hz()/profile.mfsk_looks)<1e-9&&
                          plan.search.carrier_radius_hz>=290.&&
                          plan.search.mfsk_edge_bins(profile)*profile.mfsk_frequency_bin_hz()>=
                              plan.search.carrier_radius_hz+62.5&&plan.search.so131_jump_recovery&&
                          plan.search.mfsk_offset_windows&&plan.search.mfsk_windows()==6&&
                          plan.search.quiet_slots==matrix::satellite_quiet_slots,
                          "SO-131 public calendar lost its narrow direct-FSK alphabet or broad search");
                    continue;
                }
                if(!profile.fm_compact)continue;
                const auto range=satellite_tone_range(profile);
                if(plan.word_seconds*satellite_page_depth<=30.)
                    check(profile.fm_half_khz()&&profile.tone_spacing_hz()==31.25&&
                          range.low_hz==-500.&&range.high_hz==-31.25&&
                          plan.search.carrier_radius_hz>=290.&&plan.search.spread_bins==19&&
                          plan.search.mfsk_windows()==6&&plan.search.mfsk_local_bins(profile)==5&&
                          plan.search.mfsk_edge_bins(profile)==20&&
                          double(plan.search.carrier_radius_hz)+plan.search.wide_offset_guard_hz>=362.5,
                          "Brief FM-D page lost its low half-grid or guarded carrier search");
                if(plan.word_seconds>=20.&&!(id==27607&&profile.mfsk_sparse_utc&&plan.word_seconds==24.576))
                    check(!profile.fm_half_khz()&&profile.tone_spacing_hz()==62.5,
                          "Long FM-D calendar lost the wider motion-tolerant grid");
                const auto edge=std::max(-range.low_hz,range.high_hz);
                check(profile.position_count()==16&&
                      profile.tone_spacing_hz()*profile.position_count()==(profile.fm_half_khz()?500.:1000.)&&
                      edge+plan.search.carrier_radius_hz+profile.tone_spacing_hz()<=1100.&&
                      matrix::fm::sideband_center_hz+range.low_hz>=400.,
                      "FM-D public tone grid plus carrier search does not fit a 2.2 kHz SSB receiver");
            }
            check(work<=1.&&full_page&&long_word&&(!relay.matrix_fm_audio()||short_page),
                  "FM bank exceeded the RX budget or lost the long word or brief 50-bit calendar");
        }
        const double uplink_loss=satellite::path_loss_db(relay.uplink_hz,reference.range_km,reference.elevation_deg)+
            satellite::noise_detail::atmospheric_loss_db(relay.uplink_hz,reference.elevation_deg);
        const double expected_rx_dbm=10.*std::log10(40.)-uplink_loss+30.;
        const double expected_uplink_cn0=expected_rx_dbm-30.-
            10.*std::log10(satellite::noise_detail::spacecraft_kelvin(relay,reference.altitude_km))+
            satellite::noise_detail::inverse_boltzmann;
        check(std::abs(ordinary.relay.spacecraft_input_dbm-expected_rx_dbm)<1.e-8&&
              std::abs(ordinary.relay.uplink_cn0_db_hz-expected_uplink_cn0)<1.e-8,
              "FM uplink C/N0 did not independently match watts, dBW/dBm and kTB units");
        auto faded_settings=s;
        faded_settings.health.fade_db=-12.;
        const auto faded=satellite_link(relay,reference,reference,faded_settings);
        check(std::abs(faded.relay.downlink_loss_db-ordinary.relay.downlink_loss_db-12.)<1.e-8&&
              std::abs(faded.relay.downlink_cn0_db_hz-ordinary.relay.downlink_cn0_db_hz+12.)<1.e-8&&
              faded.relay.uplink_cn0_db_hz==ordinary.relay.uplink_cn0_db_hz,
              "FM health fade did not reduce only the downlink C/N0");
        s.watts=.00001;
        s.gain_db=-30.;
        const auto below=satellite_link(relay,reference,reference,s);
        check(below.relay.fm_repeater&&below.relay.fm_capture_margin_db<0&&
              !std::isfinite(below.cn0_db_hz)&&!below.plan.fits&&
              !std::isfinite(below.relay.with_rx_improvement(100.)),
              "FM downlink bypassed the uplink capture gate");
        s.gain_db=0.;
        s.watts=50.;
        const auto more=satellite_link(relay,reference,reference,s);
        check(more.relay.fm_capture_margin_db>ordinary.relay.fm_capture_margin_db&&
              more.cn0_db_hz==ordinary.cn0_db_hz,
              "FM uplink excess changed fixed output after capture");
        s.indoor_loss_db=20.;
        const auto indoor=satellite_link(relay,reference,reference,s);
        check(indoor.relay.uplink_cn0_db_hz==more.relay.uplink_cn0_db_hz&&
              std::abs(indoor.relay.cn0_db_hz-more.relay.cn0_db_hz+20.)<1.e-8,
              "FM receive-side building loss changed capture or spared the downlink");
        s.indoor_loss_db=0.;
        s.watts=0.;
        s.courtesy=matrix::AveragePower::voice;
        for(double angle:{-5.,12.,20.,55.,90.})
            check(satellite_drive_watts(relay,path(1000,angle),s)==50.,"FM Auto followed a linear ramp");
        s.auto_scale=.75;
        check(satellite_drive_watts(relay,reference,s)==37.5,"FM Auto ignored the selected percentage");
        s.auto_scale=4.;
        check(satellite_drive_watts(relay,reference,s)==200.,"FM Auto retained a product ceiling");
        s.watts=1500.;
        check(satellite_drive_watts(relay,reference,s)==1500.,"manual FM PEP was capped or scaled");
        s.automatic_power=true;
        const auto capped=satellite_link(relay,reference,reference,s);
        check(capped.effective_watts==50.&&capped.courtesy==matrix::AveragePower::full,
              "IC-7100 FM drive exceeded the exciter limit or inherited linear courtesy");
        s.watts=40.;
        check(satellite_drive_watts(relay,reference,s)==40.,"FM USB overwrote fixed station PEP");
        check(satellite_drive_watts(relay,reference,s,1.)==0.,"off-channel FM drive was admitted");
        check(matrix_interruption(relay,{}).gap_seconds==(relay.matrix_fm_audio()?1.:2.)&&
              matrix_interruption(relay,0.)==matrix::Interruption{}&&matrix_interruption(relay,3.).gap_seconds==3.&&
              pass_data_target(relay)==25.,
              "FM fallback lost interruption protection or brief pass target");
    }
}
void uplink_tracking() {
    using namespace satellite;
    using namespace std::chrono_literals;
    // Freeze the 2026-12-23 Cedar Park geometry independently of TLE updates.
    // These are tuning checks, not evidence of a successful on-air decode.
    const Orbit jo("1 43803U 18099AX  26356.43366534  .00007441  00000-0  19115-3 0  9997",
                   "2 43803  97.3905  60.4412 0004076 327.3587  32.7406 15.39587930442532");
    const Orbit ao("1 07530U 74089B   26357.33224381 -.00000035  00000-0  68708-4 0  9994",
                   "2 07530 101.9844  12.5041 0012419 129.9127 241.9009 12.53701165384220");
    constexpr Site site{30.503322,-97.801092};
    constexpr int opening=1798044084; // 16:41:24 UTC
    const auto verify=[&](const Orbit& orbit,int start,double trim,bool fixed) {
        const auto& m=mode(orbit.norad());
        const double offset=matrix_channel(m).offset_hz,carrier=m.uplink_hz+offset;
        const double sign=m.inverting?-1.:1.;
        SatelliteTransfer t{};
        t.index=&m-catalog().data();
        t.schedule=SatelliteSchedule::conditional;
        t.start_utc=start;
        t.end_utc=start+4.096;
        t.latest_end_utc=t.end_utc+15.;
        t.link.inputs.carrier_hz=carrier;
        const auto scheduled=matrix::SatelliteChannel::scheduled(m.norad);
        t.link.plan=shared_satellite_plan(scheduled,carrier,55,13,{});
        // This is a fixed 4.096-second timing fixture, not an assertion
        // about the profile the Auto planner should currently prefer.
        const double audio=satellite_audio_hz(carrier);
        t.link.plan.profile=matrix::Profile{.copies=8,.address_mode=matrix::AddressMode::utc,
            .waveform=matrix::Waveform::mid_15_62,.audio_carrier_hz=audio,
            .rf_shift_hz=carrier-audio,.absolute_carrier_hz=carrier,.satellite_channel=scheduled,
            .coded_mfsk=true,.mfsk_looks=1};
        const auto& p=t.link.plan.profile;
        check(p.fsk_rate_hz()==62.5&&p.tone_spacing_hz()==62.5&&p.position_count()==32,
              "unexpected geometry for the short JO-97 train");
        const auto tx=matrix_uplink(orbit,site,{},t,trim);
        check(tx.fixed_dial_hz.has_value()==fixed&&
              (fixed?(tx.dial_adjustment_hz==0&&tx.audio_offsets_hz.size()>2):
                      (tx.audio_offsets_hz.size()==2&&tx.audio_offsets_hz.front()==tx.audio_offsets_hz.back())),
              "fixed split did not account for the complete launch allowance");
        SatelliteSettings settings;
        settings.trims.set(m,{-350.,trim});
        const matrix::UtcTime first{std::chrono::seconds{start}};
        const matrix::TransmitWindow window{first,first+19096ms,1,tx.audio_offsets_hz};
        const matrix::detail::PlaybackTuning tuning(window);
        // Differentiate actual playback phase between knots, including a late
        // launch. Check the spacecraft RF after the signed sideband and path.
        for(int i=0;i<=100;++i) {
            const double sec=19.096*i/100;
            const double a=std::max(0.,sec-.0001),b=std::min(19.096,sec+.0001);
            const double af=p.transmit_audio_center_hz()+
                (tuning.phase(b)-tuning.phase(a))/(2*std::numbers::pi*(b-a));
            const auto pos=orbit.at(start+sec,site).value();
            const auto dials=satellite_dials(m,offset,settings,pos.range_rate_km_s);
            const double dial=tx.fixed_dial_hz.value_or(dials.tx_hz+tx.dial_adjustment_hz);
            const double rf=(dial+sign*af)*(1.-pos.range_rate_km_s/299792.458);
            check(pos.elevation_deg>5&&std::round(dial)==dial&&
                  std::abs(rf-carrier-trim)<(fixed?.01:.501),
                  "split and playback applied the wrong Doppler, trim or sideband");
            check(af-1000.-62.5>=400.&&af+937.5+62.5<=2600.,
                  "outer keyed tone or first null fell outside the TX passband");
        }
        return t;
    };
    auto t=verify(jo,opening,0.,false); // 3.23 kHz excursion near culmination
    const auto fast=matrix_uplink(jo,site,{},t,0.);
    const auto& relay=catalog()[t.index];
    const double offset=matrix_channel(relay).offset_hz;
    double centered_peak=0,instant_peak=0;
    for(int i=0;i<20;++i) {
        const double utc=opening+i*satellite_tracking_seconds;
        const auto now=satellite_dials(relay,offset,{},jo.at(utc,site)->range_rate_km_s);
        const double dial=stepped_tx_dial(fast,jo,site,{},relay,offset,{},utc,now.tx_hz);
        for(const double fraction:{0.,.5,1.}) {
            const auto q=1.-jo.at(utc+satellite_tracking_seconds*fraction,site)->range_rate_km_s/299792.458;
            const double ideal=(relay.uplink_hz+offset)/q;
            const double audio=t.link.plan.profile.transmit_audio_center_hz();
            instant_peak=std::max(instant_peak,std::abs(now.tx_hz-audio-ideal));
            centered_peak=std::max(centered_peak,std::abs(dial-audio-fast.audio_offsets_hz.front()-ideal));
        }
    }
    check(instant_peak>32.&&centered_peak<18.&&centered_peak<.55*instant_peak,
          "held split did not reduce peak JO-97 uplink error over a tracking tick");
    // Reconstruct the local return and two independent SDR paths for the
    // same assumed transmitter. Indoor loss is a sensitivity trial only.
    struct Endpoint {Site peer;double outdoor,indoor;};
    for(const auto& [peer,outdoor,indoor]:{
            Endpoint{site,55.10,45.15},
            Endpoint{{32.821796,-97.319701,13},53.38,43.41},
            Endpoint{{32.74884,-105.97760,1234},47.48,37.49}}) {
        for(double loss:{0.,10.}) {
            SatelliteSettings settings{35,0,13};
            settings.indoor_loss_db=loss;
            double minimum=1.e9,min_carrier=1.e9;
            for(int j=0;j<=128;++j) {
                const double utc=opening+19.096*j/128.;
                const auto b=satellite_budget(relay,*jo.at(utc,site),*jo.at(utc,peer),settings);
                minimum=std::min(minimum,b.cn0_db_hz);
                min_carrier=std::min(min_carrier,1000.*std::pow(10.,b.carrier_eirp_dbw/10.));
            }
            check(std::abs(minimum-(loss?indoor:outdoor))<.02&&std::abs(min_carrier-92.51)<.02,
                  "JO-97 destination loss changed the uplink or reused local margin");
        }
    }
    verify(jo,opening-180,125.,true);   // 106 Hz on approach, LSB
    verify(jo,opening-160,-125.,false); // only the launch allowance takes it over the edge
    verify(ao,opening+24080,-125.,true); // 112 Hz, noninverting USB
    check(matrix_uplink(ao,site,{},t,0.).audio_offsets_hz.empty(),"used another spacecraft's correction");
    t.schedule=SatelliteSchedule::simulated;
    check(matrix_uplink(jo,site,{},t,0.).audio_offsets_hz.empty(),"applied radio IF to a simulation");
    t.schedule=SatelliteSchedule::conditional;
    t.link.plan.profile.coded_mfsk=false;
    check(matrix_uplink(jo,site,{},t,0.).audio_offsets_hz.empty(),"applied MFSK tuning outside coded DATA");
}
void occupied_courtesy() {
    using namespace satellite;
    const auto& rs=mode(44909);
    SatelliteSettings settings;
    settings.trims.set(rs,{{},700.});
    matrix::Profile profile;
    const double offset=100.;
    const auto nominal=matrix_courtesy_spectrum(rs,offset,settings,profile);
    profile.hopping=true;
    const auto hopping=matrix_courtesy_spectrum(rs,offset,settings,profile);
    check(std::abs(nominal.low_hz-hopping.low_hz-6*profile.bin_spacing_hz())<1e-5&&
          std::abs(hopping.high_hz-nominal.high_hz-6*profile.bin_spacing_hz())<1e-5,
          "courtesy omitted hopping allocation");
    profile.hopping=false;
    const double dial=rs.uplink_hz+offset+satellite_audio_hz(rs.uplink_hz+offset);
    profile.fhss={matrix::FhssMode::list,400,{dial-20000,dial+30000}};
    const auto spread=matrix_courtesy_spectrum(rs,offset,settings,profile);
    check(std::abs(spread.low_hz-nominal.low_hz+20000)<1e-5&&
          std::abs(spread.high_hz-nominal.high_hz-30000)<1e-5,
          "courtesy omitted FHSS or spacecraft-frame trim");
    // RS-44's nominal carrier misses AO-7 A at this time, while
    // an FHSS allocation can illuminate it. The comparison is in RF.
    std::map<int,Orbit> orbits;
    for(const auto& [id,e]:builtin_elements())orbits.emplace(id,Orbit(e.line1,e.line2));
    const Site site{30.5129,-97.8187,0};
    const double t=orbits.at(44909).epoch_utc()+50.;
    check(!courtesy_overlap(0,0,orbits,site,5,t,t+10)&&
          courtesy_overlap(0,0,orbits,site,5,t,t+10,{},nullptr,spread),
          "full occupied uplink did not reach the sensitive relay");
    const auto& qo=mode(43700);
    settings.qo100=Qo100Station{};
    const auto direct=matrix_courtesy_spectrum(qo,-150000,settings,profile);
    settings.qo100->tx_lo_hz=2256000000.;
    settings.qo100->rx_lo_hz=9750000000.;
    const auto converted=matrix_courtesy_spectrum(qo,-150000,settings,profile);
    check(direct.low_hz==converted.low_hz&&direct.high_hz==converted.high_hz,
          "converter IF entered physical courtesy comparison");
}
void receiver_settings() {
    using namespace satellite;
    const auto& rs=mode(44909);
    for(const int id:{44909,43803,39444,7530,43700}) {
        const auto& relay=mode(id);
        for(const double rate:{-7.,0.,7.})for(const double offset:{-800.,500.}) {
            SatelliteSettings nominal;
            nominal.trims.set(rs,{0.,0.});
            const auto base=satellite_dials(relay,offset,nominal,rate);
            const double q=1-rate/299792.458;
            const double audio=relay.geostationary()?1550.:relay.uplink_hz<300e6?1650.:1775.;
            check(base.rx_hz==std::round((relay.downlink_hz+(relay.inverting?-offset:offset))*q-audio)&&
                  base.tx_hz==std::round((relay.uplink_hz+offset)/q+(relay.inverting?audio:-audio)),
                  "split IF failed to reconstruct the channel after Doppler correction");
            for(const auto trim:{std::optional<double>{},std::optional{-1100.},std::optional{900.}}) {
                auto tuned=nominal;
                tuned.trims.set(rs,{trim,0.});
                const auto d=satellite_dials(relay,offset,tuned,rate);
                const double expected=id==44909?trim.value_or(rs44_reference_rx_trim_hz):0.;
                check(matrix_rx_trim_hz(relay,tuned)==expected&&d.tx_hz==base.tx_hz&&
                      std::abs(d.rx_hz-base.rx_hz-expected*q)<=1.,
                      "receive translation moved uplink, another spacecraft or applied Doppler twice");
            }
        }
    }
    auto up=path(2200,30),down=path(1500,50);
    SatelliteSettings baseline{4,0,13};
    const auto same=satellite_budget(rs,up,down,baseline);
    auto receiver=baseline;
    receiver.peer_gain_db=12;
    const auto better=satellite_budget(rs,up,down,receiver);
    check(better.uplink_cn0_db_hz==same.uplink_cn0_db_hz&&
          better.spacecraft_input_dbm==same.spacecraft_input_dbm&&
          better.carrier_eirp_dbw==same.carrier_eirp_dbw&&
          std::abs(better.downlink_cn0_db_hz-same.downlink_cn0_db_hz-12)<1e-9&&
          better.cn0_db_hz>same.cn0_db_hz&&better.cn0_db_hz<better.uplink_cn0_db_hz,
          "destination gain changed spacecraft drive or bypassed uplink noise");
    receiver.automatic_power=baseline.automatic_power=true;
    check(satellite_drive_watts(rs,up,receiver)==satellite_drive_watts(rs,up,baseline)&&
          satellite_coverage_rad(rs,1300,receiver)==satellite_coverage_rad(rs,1300,baseline),
          "destination gain altered RF power or equal-station map range");
    receiver.automatic_power=baseline.automatic_power=false;
    receiver.peer_gain_db=-6;
    const auto weaker=satellite_link(rs,up,down,receiver,500);
    receiver.peer_gain_db=12;
    const auto stronger=satellite_link(rs,up,down,receiver,500);
    check(stronger.path_loss_db<weaker.path_loss_db&&stronger.effective_watts==weaker.effective_watts&&
          stronger.inputs.carrier_hz==weaker.inputs.carrier_hz&&stronger.inputs.carrier_hz==rs.uplink_hz+500,
          "receiver budget did not reach the planner independently of transmitter power and carrier");
    receiver.trims.set(rs,{0.,0.});
    const auto zero=satellite_link(rs,up,down,receiver,500);
    check(stronger.path_loss_db==zero.path_loss_db&&stronger.cn0_db_hz==zero.cn0_db_hz&&
          stronger.plan.profile.absolute_carrier_hz==zero.plan.profile.absolute_carrier_hz,
          "frequency translation changed modeled amplification or Matrix public carrier");

    // Independent radio corrections apply to the physical split only.
    // AO-7 A and B share a NORAD number and use different translators.
    const auto modes=satellite::catalog();
    const auto& ao_a=modes[3];
    const auto& ao_b=modes[4];
    SatelliteSettings calibrated;
    const auto& ao73=mode(39444);
    calibrated.trims.set(ao73,{{},15000.});
    check(satellite_channel_in_passband(ao73,0,calibrated)&&
          satellite_channel_in_passband(ao73,9900,calibrated)&&
          !satellite_channel_in_passband(ao73,10100,calibrated),
          "cold AO-73 calibration lost the nominal channel or the displaced uplink");
    calibrated.trims.set(ao73,{{},-15000.});
    check(!satellite_channel_in_passband(ao73,0,calibrated),"cold drift reversed its sign");
    calibrated.trims.set(ao_a,{{-850.},125.});
    calibrated.trims.set(ao_b,{{1800.},-275.});
    calibrated.trims.set(rs,{{0.},-400.});
    for(const auto& relay:{ao_a,ao_b,rs})for(const auto rate:{-6.,6.}) {
        const auto trim=calibrated.trims.get(relay);
        const auto d=satellite_dials(relay,500,calibrated,rate);
        const auto nominal=satellite_dials(relay,500,{},rate);
        const double q=1-rate/299792.458;
        check(d.supported&&std::abs(d.rx_hz-nominal.rx_hz-
              (*trim.rx_hz-matrix_rx_trim_hz(relay,{}))*q)<=1. &&
              std::abs(d.tx_hz-nominal.tx_hz-trim.tx_hz/q)<=1.,
              "independent per-mode physical correction or Doppler sign");
    }
    check(matrix_rx_trim_hz(rs,calibrated)==0.&&matrix_tx_trim_hz(ao_a,calibrated)==125.&&
          matrix_tx_trim_hz(ao_b,calibrated)==-275.,"mode or explicit zero correction lost");
    const auto& receive_only=mode(62391);
    calibrated.trims.set(receive_only,{{300.},500.});
    const auto rx=satellite_dials(receive_only,0,calibrated);
    check(rx.supported&&rx.tx_hz==0&&matrix_tx_trim_hz(receive_only,calibrated)==0.,
          "receive-only calibration introduced a transmitter");
    const auto nominal_link=satellite_link(rs,up,down,{},500);
    const auto trimmed_link=satellite_link(rs,up,down,calibrated,500);
    check(nominal_link.inputs.carrier_hz==trimmed_link.inputs.carrier_hz&&
          nominal_link.plan.profile.absolute_carrier_hz==trimmed_link.plan.profile.absolute_carrier_hz,
          "physical corrections changed the public Matrix channel");
}
void indoor_receiver() {
    const auto uplink=path(1000,45),downlink=path(1000,45);
    SatelliteSettings clear{40,0,13};
    clear.shared_cn0_db_hz=40;
    auto indoor=clear;
    indoor.indoor_loss_db=20;
    const auto& rs=mode(44909);
    const auto before=satellite_link(rs,uplink,downlink,clear);
    const auto after=satellite_link(rs,uplink,downlink,indoor);
    const double extra=before.relay.downlink_headroom_db(40);
    check(extra>0&&extra<20&&std::abs(before.relay.with_rx_improvement(-extra)-40)<1.e-8&&
          std::abs(after.relay.downlink_headroom_db(40)-(extra-20))<1.e-8,
          "building reserve did not invert the combined two-leg C/N0");
    // Equal contributions cost 3.01 dB. The remaining ground-only loss
    // budget is not the same as the surplus in the combined ratio.
    auto balanced=before.relay;
    balanced.uplink_cn0_db_hz=balanced.downlink_cn0_db_hz=40;
    balanced.cn0_db_hz=satellite::combine_cn0_db_hz(40,40);
    check(std::abs(balanced.downlink_headroom_db(30)-10*std::log10(9.))<1e-9&&
          balanced.downlink_headroom_db(40)==-std::numeric_limits<double>::infinity()&&
          !std::isfinite(balanced.downlink_headroom_db(41)),
          "extra ground sensitivity concealed a spacecraft input limit");
    check(before.plan.fits&&!after.plan.fits&&after.cn0_db_hz<40&&
          before.plan.cn0_db_hz==after.plan.cn0_db_hz&&after.plan.cn0_db_hz==40&&
          before.effective_watts==after.effective_watts&&before.inputs.reserve_db==after.inputs.reserve_db&&
          satellite_coverage_rad(rs,1300,clear)==satellite_coverage_rad(rs,1300,indoor),
          "building loss changed agreed waveform, nominal map, reserve or TX drive");
    indoor.indoor_loss_db=70;
    const auto severe=satellite_budget(rs,uplink,downlink,indoor);
    check(std::abs(before.relay.downlink_cn0_db_hz-severe.downlink_cn0_db_hz-70)<1.e-8&&
          severe.cn0_db_hz<0,"severe building loss concealed a physically poor downlink");
    indoor.indoor_loss_db=71;
    check(!std::isfinite(satellite_cn0(rs,uplink,downlink,indoor)),"invalid indoor loss admitted");
    indoor.indoor_loss_db=20;
    clear.peer_gain_db=indoor.peer_gain_db=6;
    for(const auto& relay:satellite::catalog()) {
        if(relay.receive_only())continue;
        const auto a=satellite_budget(relay,uplink,downlink,clear);
        const auto b=satellite_budget(relay,uplink,downlink,indoor);
        const auto loss=relay.geostationary()?0.:indoor.indoor_loss_db;
        check(a.uplink_cn0_db_hz==b.uplink_cn0_db_hz&&a.carrier_eirp_dbw==b.carrier_eirp_dbw&&
              std::abs(a.downlink_cn0_db_hz-b.downlink_cn0_db_hz-loss)<1.e-8&&
              std::abs(a.with_rx_improvement(-loss)-b.cn0_db_hz)<1.e-8,
              "indoor loss must affect only the LEO receiver before recombining both noise terms");
    }
}
void installed_antennas() {
    using namespace satellite;
    const auto close=[](double a,double b){return std::abs(a-b)<1.e-8;};
    // A broadside vertical's power is proportional to cos²(elevation).
    // The extra uncertainty is separate from the existing polarization term.
    const auto model=[](double el) {
        const double c=std::cos(el*std::numbers::pi/180.);
        return 3.-10.*std::log10(std::max(c*c,std::pow(10.,-1.2)));
    };
    for(double el:{0.,5.,37.,60.,75.,76.51,90.})
        check(close(installed_loss_db(el),model(el)),"incorrect installed vertical projection or null cap");

    const auto up=path(1000.,45.),down=path(1800.,20.);
    const double tx=model(up.elevation_deg),rx=model(down.elevation_deg);
    const SatelliteSettings calibrated{40.,0.,13.};
    auto transmit=calibrated;transmit.automatic_tx_antenna=true;
    auto receive=calibrated;receive.automatic_rx_antenna=true;
    auto both=transmit;both.automatic_rx_antenna=true;
    for(const auto& m:catalog()) {
        if(m.geostationary()||m.matrix_receive_only())continue;
        const auto flat=satellite_budget(m,up,down,calibrated);
        const auto first=satellite_budget(m,up,down,transmit);
        const auto second=satellite_budget(m,up,down,receive);
        const auto adjusted=satellite_budget(m,up,down,both);
        check(std::isfinite(adjusted.cn0_db_hz)&&adjusted.cn0_db_hz<flat.cn0_db_hz&&
              close(adjusted.uplink_station_loss_db,tx)&&close(adjusted.downlink_station_loss_db,rx)&&
              close(adjusted.uplink_loss_db-flat.uplink_loss_db,tx)&&
              close(adjusted.downlink_loss_db-flat.downlink_loss_db,rx)&&
              close(flat.spacecraft_input_dbm-first.spacecraft_input_dbm,tx)&&
              close(flat.uplink_cn0_db_hz-adjusted.uplink_cn0_db_hz,tx)&&
              first.uplink_cn0_db_hz==adjusted.uplink_cn0_db_hz&&
              second.uplink_cn0_db_hz==flat.uplink_cn0_db_hz&&
              first.carrier_eirp_dbw==adjusted.carrier_eirp_dbw&&second.carrier_eirp_dbw==flat.carrier_eirp_dbw&&
              close(first.downlink_cn0_db_hz-adjusted.downlink_cn0_db_hz,rx)&&
              close(flat.ground_input_dbm-second.ground_input_dbm,rx),
              "installed loss affected the wrong leg or was charged twice");
        // Equivalent known net gains must reproduce the RF calculation,
        // including compression, without changing requested power or noise.
        auto known=calibrated;known.gain_db=-tx;known.peer_gain_db=-rx;
        const auto reference=satellite_budget(m,up,down,known);
        check(close(reference.cn0_db_hz,adjusted.cn0_db_hz)&&
              close(reference.compression_db,adjusted.compression_db)&&
              adjusted.noise.ground_system_kelvin==flat.noise.ground_system_kelvin&&
              satellite_drive_watts(m,up,both)==satellite_drive_watts(m,up,calibrated),
              "a calibrated station and equivalent Auto path have different budgets");
        if(!m.matrix_fm()) {
            check(close(flat.demand_eirp_dbw-adjusted.demand_eirp_dbw,tx)&&
                  flat.noise_demand_eirp_watts==adjusted.noise_demand_eirp_watts&&
                  close(adjusted.cn0_db_hz,combine_cn0_db_hz(adjusted.uplink_cn0_db_hz,adjusted.downlink_cn0_db_hz)),
                  "installed loss bypassed the shared transponder or changed forwarded noise");
            continue;
        }
        check(first.fm_capture_margin_db>0.&&first.cn0_db_hz==flat.cn0_db_hz&&
              close(flat.fm_capture_margin_db-first.fm_capture_margin_db,tx)&&
              adjusted.fm_loss_db==flat.fm_loss_db,"captured FM relay inherited linear gain behavior");
        // Set a calibrated uplink exactly 1 dB above the controlling gate.
        auto weak=calibrated;
        weak.watts*=std::pow(10.,(1.-flat.fm_capture_margin_db)/10.);
        const auto open=satellite_budget(m,up,down,weak);
        weak.automatic_tx_antenna=true;
        weak.peer_gain_db=30.;
        const auto lost=satellite_link(m,up,down,weak);
        check(close(open.fm_capture_margin_db,1.)&&std::isfinite(open.cn0_db_hz)&&
              lost.relay.fm_capture_margin_db<0.&&!std::isfinite(lost.cn0_db_hz)&&!lost.plan.fits,
              "receiver gain rescued an installed uplink below FM capture");
    }
    // A distant edge can be lower yet less affected by the zenith null.
    // Keep the range and highest possible elevation bounds independent.
    const auto& rs=mode(44909);
    const auto center=path(1800.,50.);
    check(upper_elevation_deg(center,0)==50.&&upper_elevation_deg(center,500)>76.,
          "receiver disk missed the high-angle null");
    const auto disk=satellite_budget(rs,up,down,both,0.,upper_elevation_deg(center,500));
    const auto edge=satellite_budget(rs,up,down,both);
    check(disk.uplink_loss_db==edge.uplink_loss_db&&close(disk.downlink_station_loss_db,15.)&&
          close(edge.downlink_cn0_db_hz-disk.downlink_cn0_db_hz,15.-rx),
          "a lower far edge hid the receiver disk's upper elevation loss");
    for(double bad:{-1.,std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity()}) {
        const auto payload=transponder(rs);
        check(!std::isfinite(relay_budget(rs,up,down,{10.,payload,0.,bad,0.}).cn0_db_hz)&&
              !std::isfinite(relay_budget(rs,up,down,{10.,payload,0.,0.,bad}).cn0_db_hz),
              "invalid station loss yielded a usable link");
    }
}
void relay_rf_reference() {
    const auto reference=path(1500,45);
    bool widened=false,preserved=false;
    for(const auto& relay:satellite::catalog()) {
        if(relay.receive_only()||relay.geostationary())continue;
        const auto quote=satellite_link(relay,reference,reference,{40,0,3});
        const auto& in=quote.inputs;
        const auto motion=matrix::estimate_oscillator_motion(in);
        const double old=std::abs(in.shift_hz)*motion.rf.ppm*1.e-6;
        const double two_legs=.5*(relay.uplink_hz+relay.downlink_hz)*motion.rf.ppm*1.e-6;
        const double actual=quote.plan.uncompensated_rf_error_hz;
        check(actual+1.e-8>=std::max(old,two_legs)&&
              quote.plan.profile.nominal_carrier_hz()==relay.uplink_hz&&
              in.carrier_hz==relay.uplink_hz&&in.shift_hz==relay.uplink_hz-satellite_audio_hz(relay.uplink_hz),
              "relay RF envelope omitted one ground reference or moved the public carrier");
        auto plain=in;
        plain.rf_reference_hz.reset();
        const auto before=matrix::plan_link(plain,matrix::Profile{.address_mode=matrix::AddressMode::utc});
        check(std::abs(before.uncompensated_rf_error_hz-old)<1.e-8&&
              std::abs(quote.plan.cn0_db_hz-before.cn0_db_hz)<1.e-8,
              "RF envelope changed thermal power or old oscillator coverage");
        if(relay.norad==44909) {
            widened=true;
            check(actual>before.uncompensated_rf_error_hz+140&&actual<292&&quote.plan.fits&&
                  quote.plan.search.carrier_radius_hz>250&&
                  quote.plan.declared_oscillators.carrier_slew_hz_per_second&&
                  before.declared_oscillators.carrier_slew_hz_per_second&&
                  *quote.plan.declared_oscillators.carrier_slew_hz_per_second>
                    *before.declared_oscillators.carrier_slew_hz_per_second,
                  "RS-44 wider reference did not reach real carrier search and slew");
            auto same=in;
            apply_satellite_rf_reference(same);
            check(same.rf_reference_hz==in.rf_reference_hz,"relay RF reference accumulated on repeated planning");
            const auto& p=quote.plan.profile;
            check(!p.wide_audio_capture()&&quote.plan.minimum_capture_audio_hz>=p.capture_audio_low_hz()&&
                  quote.plan.maximum_capture_audio_hz<=p.capture_audio_high_hz(),
                  "expanded relay capture exceeded the ordinary SSB input");
        } else if(relay.uplink_hz>300e6) {
            preserved=true;
            check(actual>=before.uncompensated_rf_error_hz&&
                  std::abs(actual-(relay.uplink_hz-1550.)*motion.rf.ppm*1.e-6)<1.e-8,
                  "larger U/V envelope was reduced");
        }
    }
    check(widened&&preserved,"relay RF test omitted widened and retained cases");
    matrix::LinkInputs normal;
    normal.carrier_hz=14074000.;normal.shift_hz=*normal.carrier_hz-matrix::grid_center_hz;
    apply_satellite_rf_reference(normal);
    check(!normal.rf_reference_hz,"unrelated RF channel acquired satellite uncertainty");
    normal.carrier_hz=2400100000.;normal.shift_hz=*normal.carrier_hz-matrix::grid_center_hz;
    apply_satellite_rf_reference(normal);
    check(!normal.rf_reference_hz,"QO-100 acquired a LEO RF reference");
    normal.carrier_hz=145965000.;normal.shift_hz=*normal.carrier_hz-matrix::grid_center_hz;
    normal.shift_oscillator="ic-7100";
    normal.rf_reference_hz=400e6;
    apply_satellite_rf_reference(normal);
    check(normal.rf_reference_hz==400e6,"catalog matching reduced an existing reference");
    auto inherited=normal;inherited.rf_reference_hz=1.;
    auto original=inherited;original.rf_reference_hz.reset();
    matrix::Profile profile;profile.address_mode=matrix::AddressMode::utc;
    const auto floor=matrix::plan_link(inherited,profile),no_floor=matrix::plan_link(original,profile);
    check(floor.uncompensated_rf_error_hz==no_floor.uncompensated_rf_error_hz,
          "reference below the physical shift reduced the core bound");
    for(double value:{0.,-1.,std::numeric_limits<double>::quiet_NaN(),matrix::max_rf_shift_hz+1.}) {
        normal.rf_reference_hz=value;
        bool rejected=false;
        try {(void)matrix::plan_link(normal,profile);}catch(const std::invalid_argument&){rejected=true;}
        check(rejected,"invalid RF uncertainty reference reached the planner");
    }
}
void highland_return() {
    // 22 Dec 14:00:00 UTC. Rounded slant ranges and elevations from
    // measurements/rs44-20261222-am/transmit.csv. Constrain the combined
    // level, without assuming the error was actually antenna loss.
    const auto& rs=mode(44909);
    auto up=path(2230.4,24.29),down=path(1457.2,51.54);
    up.altitude_km=down.altitude_km=1250;
    SatelliteSettings s{20,0,13};
    s.shared_cn0_db_hz=35;
    const auto nominal=satellite_link(rs,up,down,s);
    const auto reference=10*std::log10(2500.);
    check(nominal.plan.fits&&std::abs(nominal.cn0_db_hz-reference-3.7)<.1&&
          std::abs(nominal.relay.uplink_cn0_db_hz-66.48)<.1,"Highland nominal path changed");
    s.peer_gain_db=-18;
    const auto adverse=satellite_link(rs,up,down,s);
    check(!adverse.plan.fits&&std::abs(adverse.cn0_db_hz-reference+14)<.5&&
          nominal.effective_watts==adverse.effective_watts&&
          nominal.relay.uplink_cn0_db_hz==adverse.relay.uplink_cn0_db_hz&&
          nominal.relay.carrier_eirp_dbw==adverse.relay.carrier_eirp_dbw,
          "weak remote reception altered satellite drive or qualified a shared waveform");
    const auto shortfall=detail::sensitivity_quote(adverse,10);
    const auto enough=detail::sensitivity_quote(adverse,18);
    check(!shortfall.plan.fits&&enough.plan.fits&&enough.plan.cn0_db_hz==35,
          "sensitivity diagnostic silently changed the agreed waveform");
}
void second_rs44_pass() {
    // Reproduce report-comparison.csv at the five nominal ground settings.
    // The *modeled* values are regression references, not measured gains.
    const auto& relay=mode(44909);
    struct Case {double watts,up_km,up_el,down_km,down_el,up_cn0,down_cn0;};
    for(auto c:{Case{20,2409.3,21.58,2066.5,29.14,65.55,33.72},
                Case{15,1764.2,37.52,1475.4,51.09,67.48,38.58},
                Case{10,1740.2,38.24,2894.9,13.14,65.84,29.19},
                Case{4,1892.8,32.78,3359.1,7.23,61.13,21.63},
                Case{4,2134.7,26.24,1827.6,34.69,59.99,29.23}}) {
        const auto up=path(c.up_km,c.up_el),down=path(c.down_km,c.down_el);
        const auto reference=satellite_budget(relay,up,down,{c.watts});
        const auto full=satellite_budget(relay,up,down,{50,0,13,satellite::NoiseEnvironment::typical,true});
        const auto step=10*std::log10(50./c.watts);
        check(std::abs(reference.uplink_cn0_db_hz-c.up_cn0)<.05&&
              std::abs(reference.downlink_cn0_db_hz-c.down_cn0)<.05&&
              std::abs(full.uplink_cn0_db_hz-reference.uplink_cn0_db_hz-step)<1.e-7&&
              std::abs(full.carrier_eirp_dbw-reference.carrier_eirp_dbw-step)<1.e-7&&
              std::abs(full.cn0_db_hz-reference.cn0_db_hz-step)<1.e-7,
              "unsaturated RS-44 uplink, carrier and combined C/N0 disagree at field geometry");
    }
}
void thermal() {
    using namespace satellite;
    check(std::abs(receiver_noise_kelvin(0,3)-(std::pow(10.,.3)-1)*290)<1e-9,
          "passive feeder emission has the wrong reference plane");
    check(std::abs(receiver_noise_kelvin(3,0)-(std::pow(10.,.3)-1)*290)<1e-9,
          "noise figure to temperature conversion");
    check(std::abs(combine_cn0_db_hz(40,40)-(40-10*std::log10(2.)))<1e-10,
          "independent equal relay noises were not combined in linear units");
    const auto& rs=mode(44909);
    const auto quiet=noise_budget(rs,45,1300,NoiseEnvironment::quiet);
    const auto normal=noise_budget(rs,45,1300,NoiseEnvironment::typical);
    const auto noisy=noise_budget(rs,45,1300,NoiseEnvironment::noisy);
    check(std::abs(normal.ground_system_kelvin-890.03953)<.001&&
          std::abs(normal.spacecraft_system_kelvin-833.49394)<.001,
          "documented receiver/spacecraft thermal reference changed");
    check(normal.ground_system_kelvin==normal.ground_antenna_kelvin+normal.ground_receiver_kelvin&&
          quiet.ground_system_kelvin<normal.ground_system_kelvin&&
          normal.ground_system_kelvin<noisy.ground_system_kelvin,
          "environment noise or reference plane missing");
    check(quiet.spacecraft_system_kelvin==noisy.spacecraft_system_kelvin,
          "listener environment changed the spacecraft footprint noise");
    const auto vhf=noise_budget(mode(43803),45,600);
    const auto hf=noise_budget(mode(7530),45,1450);
    check(hf.ground_system_kelvin>10*vhf.ground_system_kelvin&&
          vhf.ground_system_kelvin>normal.ground_system_kelvin,
          "HF/VHF/UHF antenna temperatures collapsed to one value");
    check(noise_budget(rs,45,600).spacecraft_system_kelvin>
          noise_budget(rs,45,2000).spacecraft_system_kelvin,
          "spacecraft Earth filling omitted altitude");
    const auto p=path(1000,45);
    const RelaySignal signal{10*std::log10(40.),transponder(rs)};
    const auto a=relay_budget(rs,p,p,signal,0,NoiseEnvironment::quiet);
    const auto b=relay_budget(rs,p,p,signal,0,NoiseEnvironment::noisy);
    check(a.cn0_db_hz>b.cn0_db_hz&&a.carrier_eirp_dbw==b.carrier_eirp_dbw&&
          a.uplink_cn0_db_hz==b.uplink_cn0_db_hz,
          "ground noise changed transfer gain or uplink noise");
    const auto high=relay_budget(rs,p,p,signal,100,NoiseEnvironment::quiet);
    check(std::abs(a.with_rx_improvement(100)-high.cn0_db_hz)<1e-9&&
          high.with_rx_improvement(20)-high.cn0_db_hz<.001&&
          a.with_rx_improvement(3)-a.cn0_db_hz>2.98,"RX credit bypassed the uplink noise floor");
    check(high.cn0_db_hz<=high.uplink_cn0_db_hz&&
          high.uplink_cn0_db_hz-high.cn0_db_hz<.001,
          "receive gain escaped forwarded spacecraft noise");
    auto overdriven=signal;
    overdriven.uplink_eirp_dbw+=40;
    const auto close=relay_budget(rs,path(100,90),p,overdriven);
    check(close.compression_db>30&&
          std::abs(std::pow(10.,close.carrier_eirp_dbw/10)+close.noise_eirp_watts-5)<1.e-9&&
          close.uplink_cn0_db_hz>high.uplink_cn0_db_hz,
          "strong/close uplink escaped the shared amplifier limit");
    check(!std::isfinite(relay_budget(rs,path(INFINITY,45),p,signal).cn0_db_hz),
          "nonfinite range produced a usable thermal link");
}
void amplification() {
    using namespace satellite;
    const auto& rs=catalog()[0];
    const auto p=path(1300,65);
    const auto link=satellite_link(rs,p,p,{1});
    const auto& r=link.relay;
    const auto payload=transponder(rs);
    for(const int id:{62391,59112,27607,25544,101101}) {
        auto beacon=mode(id);
        for(bool nominal_uplink:{false,true}) {
            if(nominal_uplink)beacon.uplink_hz=rs.uplink_hz;
            const auto unavailable=transponder(beacon);
            check(unavailable.shared_watts==0&&!std::isfinite(unavailable.gain_db())&&
                  !std::isfinite(target_input_dbm(beacon))&&
                  !std::isfinite(target_eirp_dbw(beacon,p.range_km))&&
                  (beacon.matrix_fm()||satellite_drive_watts(beacon,p,{40})==0),
                  "receive-only helper fabricated a transmit path");
            check(!std::isfinite(relay_budget(beacon,p,p,{0,payload}).cn0_db_hz),
                  "receive-only helper fabricated a relay budget");
        }
    }
    auto no_uplink=rs;
    no_uplink.uplink_hz=0;
    check(!std::isfinite(transponder(no_uplink).gain_db())&&satellite_drive_watts(no_uplink,p,{40})==0,
          "missing uplink fabricated a transmit path");
    check(std::abs(r.spacecraft_input_dbm-(30-r.uplink_loss_db))<1e-9&&
          std::abs(r.ground_input_dbm-(30-r.uplink_loss_db+payload.gain_db()-r.downlink_loss_db))<1e-9&&
          std::abs(r.carrier_eirp_dbw+30-r.spacecraft_input_dbm-payload.gain_db())<1e-9,
          "lost spacecraft gain or charged a path twice");
    check(r.uplink_cn0_db_hz>55&&r.downlink_cn0_db_hz<r.uplink_cn0_db_hz&&
          std::abs(payload.gain_db()-122.9897)<.001,"RS-44 terminal references");
    const auto driven=satellite_link(rs,p,p,{40});
    check(std::abs(driven.relay.carrier_eirp_dbw-r.carrier_eirp_dbw-10*std::log10(40.))<1e-9&&
          driven.relay.compression_db==0&&driven.relay.carrier_eirp_dbw>10*std::log10(.5),
          "unloaded amplifier failed to scale beyond the old 1% cap");
    auto lower=payload;
    lower.conversion_gain_db-=10;
    const auto changed=relay_budget(rs,p,p,{0,lower});
    check(std::abs(changed.carrier_eirp_dbw-r.carrier_eirp_dbw+10)<1e-9&&
          changed.uplink_cn0_db_hz==r.uplink_cn0_db_hz,"amplifier gain changed input noise or carrier");
    for(auto i:{3,4}) {
        const auto ao=transponder(catalog()[i]);
        const auto scale=std::pow(10.,target_eirp_dbw(catalog()[i],3218.688)/10.);
        check(std::abs(scale-(i==3?90.*.2*1.3:50.*.2*1.6/3))<1e-8,"AO-7 reference EIRP lost its polarization plane");
        const auto geometry=path(3218.688,30);
        const auto eirp=10*std::log10(i==3?90.:50.);
        auto peak=ao;
        peak.shared_watts=ao.historical_pep_watts;
        const auto point=relay_budget(catalog()[i],geometry,p,{eirp,peak});
        const auto sustained=relay_budget(catalog()[i],geometry,p,{eirp,ao});
        check(sustained.demand_eirp_dbw==point.demand_eirp_dbw&&
              sustained.available_eirp_watts==(i==3?1.3:1.6)&&
              point.available_eirp_watts==(i==3?2.:8.)&&
              (i==3?sustained.compression_db==0:sustained.compression_db>2.7),
              "historical peak rating was treated as continuous power");
        check(std::abs(std::pow(10.,point.carrier_eirp_dbw/10.)-(i==3?1.:3.))<1.e-8&&
              point.compression_db==0,"limited AO-7 to its beacon drive target");
        if(i==3)check(std::abs(ao.gain_db()-130.)<1e-8,"AO-7 A terminal gain");
    }
    // Two interpretations of AO-7 A's historical -14 dB sensitivity
    // command. The same weaker carrier can have different forwarded noise.
    const auto& a_mode=catalog()[3];
    const RelaySignal one_watt{0,transponder(a_mode)};
    const auto full=relay_budget(a_mode,p,p,one_watt);
    const auto reduced=relay_budget(a_mode,p,p,one_watt,0,NoiseEnvironment::typical,{}, {-14});
    const auto lossy=relay_budget(a_mode,p,p,one_watt,0,NoiseEnvironment::typical,{}, {-14,14});
    check(std::abs(full.carrier_eirp_dbw-reduced.carrier_eirp_dbw-14)<1e-8&&
          reduced.carrier_eirp_dbw==lossy.carrier_eirp_dbw&&
          full.uplink_cn0_db_hz==reduced.uplink_cn0_db_hz&&
          std::abs(reduced.uplink_cn0_db_hz-lossy.uplink_cn0_db_hz-14)<1e-8&&
          std::abs(lossy.noise_eirp_watts-full.noise_eirp_watts)<1e-9,
          "AO-7 historical sensitivity hypotheses collapsed");
    const auto geo=transponder(catalog()[2]);
    check(geo.receive_dbi==24&&std::abs(geo.gain_db()-157.3)<1.e-8&&
          std::abs(target_input_dbm(catalog()[2])-30+geo.gain_db()-3.85)<1e-8,"QO-100 beam gains");
}
void independent_limits() {
    using namespace satellite;
    const auto& rs=mode(44909);
    const Position p{0,0,1300,0,65,1300,0};
    SatelliteSettings settings{0,0,13,NoiseEnvironment::typical,true};
    const auto automatic=satellite_link(rs,p,p,settings);
    settings.relay_model.gain_delta_db=10;
    const auto compressed=satellite_link(rs,p,p,settings);
    check(automatic.effective_watts==50&&compressed.effective_watts==50&&
          compressed.relay.compression_db>0&&automatic.relay.compression_db==0&&
          compressed.relay.spacecraft_input_dbm==automatic.relay.spacecraft_input_dbm,
          "uncertain relay gain changed Auto RF or ignored shared saturation");
    // Compare the same weak, linear 3 W station at both gains.
    settings.relay_model={};
    settings.watts=3;
    const auto baseline=satellite_link(rs,p,p,settings);
    const auto reference=baseline.relay;
    check(baseline.effective_watts==3&&reference.other_eirp_watts==0&&
          reference.available_eirp_watts==5&&reference.noise_eirp_watts>0,
          "unexpected automatic drive or implicit other users");
    settings.relay_model.gain_delta_db=10;
    const auto plus=satellite_link(rs,p,p,settings);
    check(plus.effective_watts==baseline.effective_watts&&
          plus.relay.spacecraft_input_dbm==reference.spacecraft_input_dbm&&
          plus.relay.uplink_cn0_db_hz==reference.uplink_cn0_db_hz&&
          std::abs(plus.relay.carrier_eirp_dbw-reference.carrier_eirp_dbw-10)<1e-9&&
          std::abs(plus.relay.noise_eirp_watts/reference.noise_eirp_watts-10)<1e-9,
          "gain failed to amplify the carrier and the input noise together");
    settings.relay_model.noise_delta_db=10;
    const auto hot=satellite_budget(rs,p,p,settings);
    check(hot.carrier_eirp_dbw==plus.relay.carrier_eirp_dbw&&
          std::abs(hot.uplink_cn0_db_hz-reference.uplink_cn0_db_hz+10)<1e-9&&
          hot.downlink_cn0_db_hz==plus.relay.downlink_cn0_db_hz&&
          hot.noise.ground_system_kelvin==reference.noise.ground_system_kelvin,
          "spacecraft sensitivity changed conversion gain or terrestrial noise");
    settings.relay_model.output_fraction=.25;
    const auto quiet=satellite_budget(rs,p,p,settings);
    check(quiet.carrier_eirp_dbw==hot.carrier_eirp_dbw&&quiet.available_eirp_watts==1.25,
          "capacity reduction changed weak-input gain");
    settings.relay_model.background=.5;
    const auto loaded=satellite_budget(rs,p,p,settings);
    const double delivered=std::pow(10.,loaded.carrier_eirp_dbw/10.);
    check(loaded.compression_db>3&&loaded.uplink_cn0_db_hz==hot.uplink_cn0_db_hz&&
          std::abs(delivered+loaded.noise_eirp_watts+loaded.other_eirp_watts-1.25)<1.e-9&&
          std::abs(loaded.other_eirp_watts/2.5-loaded.noise_eirp_watts/hot.noise_eirp_watts)<1.e-9,
          "shared headroom violated or unequal common limiting");
    settings.relay_model.background=0;
    settings.health.background=1;
    check(satellite_budget(rs,p,p,settings).cn0_db_hz==quiet.cn0_db_hz,
          "explicit quiet background did not override the schedule");
    settings.health.relay=false;
    check(!std::isfinite(satellite_cn0(rs,p,p,settings)),"model override restored a failed relay");
    settings.health={};
    settings.relay_model.output_fraction=0;
    check(!std::isfinite(satellite_cn0(rs,p,p,settings)),"zero available output produced a link");
    settings.relay_model={};
    settings.relay_model.gain_delta_db=NAN;
    check(!std::isfinite(satellite_cn0(rs,p,p,settings)),"invalid gain produced a link");
}
void gain_envelope() {
    using namespace satellite;
    for(const auto& m:catalog()) {
        const auto payload=transponder(m);
        const auto p=path(m.norad==43700?38000.:1700.,30);
        const auto budget=[&](RelayModel model,SpacecraftState health={},double drive=0.) {
            return relay_budget(m,p,p,{drive,payload},0,NoiseEnvironment::typical,health,model);
        };
        RelayModel model;
        if(m.receive_only()) {
            model.gain_basis=RelayGainBasis::noise_limit;
            check(!std::isfinite(budget(model).solo_ceiling_cn0_db_hz),"receive-only ceiling");
            continue;
        }
        const auto base=budget(model);
        const double u=std::pow(10.,base.uplink_cn0_db_hz/10.);
        const double cap=payload.shared_eirp_watts()*u/(u+m.bandwidth_hz);
        check(std::isfinite(base.cn0_db_hz)&&std::abs(base.solo_ceiling_eirp_watts/cap-1)<1e-9&&
              base.cn0_db_hz<=base.solo_ceiling_cn0_db_hz+1e-9&&
              base.solo_ceiling_cn0_db_hz<=base.uplink_cn0_db_hz,"solo uplink/noise bound");
        for(const auto& [basis,db]:{std::pair{RelayGainBasis::idle_minus20,-20.},
                  std::pair{RelayGainBasis::idle_minus12,-12.},std::pair{RelayGainBasis::noise_limit,0.}}) {
            model={};
            model.gain_basis=basis;
            const auto b=budget(model);
            check(std::abs(10*std::log10(b.noise_demand_eirp_watts/b.available_eirp_watts)-db)<1e-9&&
                  b.solo_ceiling_cn0_db_hz==base.solo_ceiling_cn0_db_hz&&
                  b.cn0_db_hz<=base.solo_ceiling_cn0_db_hz+1e-9,"idle anchor or ceiling changed");
            if(db==0)check(std::abs(b.cn0_db_hz-base.solo_ceiling_cn0_db_hz)<1e-9,
                           "noise knee did not reach solo limit");
            model.background=.9;
            model.output_fraction=.25;
            const auto loaded=budget(model);
            check(loaded.linear_gain_db==b.linear_gain_db&&loaded.cn0_db_hz<=b.cn0_db_hz&&
                  std::abs(loaded.solo_ceiling_eirp_watts/cap-.25)<1e-9&&
                  std::abs((std::pow(10.,loaded.carrier_eirp_dbw/10.)+loaded.noise_eirp_watts+
                            loaded.other_eirp_watts)/loaded.available_eirp_watts-1)<1e-9,
                  "load renormalized gain or violated shared capacity");
            model.noise_delta_db=6;
            const auto noisy=budget(model);
            check(noisy.linear_gain_db==b.linear_gain_db&&
                  std::abs(loaded.uplink_cn0_db_hz-noisy.uplink_cn0_db_hz-6)<1e-9&&
                  noisy.solo_ceiling_cn0_db_hz<loaded.solo_ceiling_cn0_db_hz&&
                  noisy.cn0_db_hz<=noisy.solo_ceiling_cn0_db_hz+1e-9,"hotter payload retuned gain");
            SpacecraftState health;
            health.gain_db=-2;health.available=.5;health.fade_db=-3;
            const auto changed=budget(model,health,-5.);
            check(changed.linear_gain_db==b.linear_gain_db-2&&
                  changed.solo_ceiling_cn0_db_hz<noisy.solo_ceiling_cn0_db_hz,
                  "health or weaker station canceled by comparison");
            health.relay=false;
            check(!std::isfinite(budget(model,health).solo_ceiling_cn0_db_hz),"ceiling through outage");
        }
        model.gain_basis=static_cast<RelayGainBasis>(99);
        check(!std::isfinite(budget(model).cn0_db_hz),"invalid gain case admitted");
    }
}
void planning() {
    const auto& rs=mode(44909);
    const auto high=path(1300,75),low=path(2100,10);
    const auto fresh=continuous_link(rs,high,high,{4});
    check(fresh.inputs.reserve_db==3.&&fresh.plan.fits&&fresh.plan.margin_db>=3.,
          "fresh Matrix satellite budget did not apply the 3 dB operating reserve");
    const auto quote=continuous_link(rs,high,high,{4,0,13});
    check(quote.cn0_db_hz==fresh.cn0_db_hz,"reserve changed the physical satellite path");
    check(quote.inputs.path_loss_db==quote.path_loss_db&&quote.inputs.reserve_db==13&&
          quote.inputs.shift_oscillator=="ic-7100"&&quote.inputs.spread=="hf-best","satellite declarations");
    check(quote.plan.fits&&quote.plan.margin_db>=13&&quote.plan.cn0_db_hz<=quote.cn0_db_hz&&
          quote.cn0_db_hz-quote.plan.cn0_db_hz<1,"conservative equivalent C/N0");
    // The public calendar at 55 dB-Hz has spare energy. A ground station
    // with less headroom must see the true cost of the same DATA train.
    SatelliteSettings pass{40};
    pass.minimum_word_seconds=480;
    pass.fill_pass=true;
    const auto shaped=satellite_link(rs,high,high,pass).plan;
    const auto extra=shaped.mfsk_glide_loss_db;
    check(shaped.fits&&extra>0.&&shaped.uninterrupted_margin_db,"Missing priced pass transition");
    pass.margin_db=shaped.margin_db+.5*extra;
    auto marginal=satellite_link(rs,high,high,pass).plan;
    check(!marginal.fits&&marginal.mfsk_glide_loss_db==extra&&
          marginal.margin_db<pass.margin_db&&marginal.uninterrupted_margin_db&&
          std::abs(marginal.margin_shortfall_db-.5*extra)<1.e-8&&
          std::abs(*marginal.uninterrupted_margin_db-*shaped.uninterrupted_margin_db)<1.e-8&&
          std::abs(marginal.required_en0_db-shaped.required_en0_db)<1.e-8&&
          marginal.word_seconds==shaped.word_seconds&&marginal.profile.copies==shaped.profile.copies&&
          marginal.profile.address_step()==shaped.profile.address_step()&&
          marginal.profile.mfsk_interleave_depth()==shaped.profile.mfsk_interleave_depth(),
          "A marginal actual path silently changed shaping, cost or public calendar");
    const auto strong=continuous_link(rs,high,high,{4,6,13},500);
    // Around this operating point Auto improves throughput both by
    // increasing symbol rate and by dropping redundant copies.
    const auto slower=continuous_link(rs,high,high,{3.5,0,13});
    check(slower.plan.fits&&strong.plan.fits&&strong.plan.margin_db>=13&&
          strong.plan.profile.fsk_rate_hz()>slower.plan.profile.fsk_rate_hz()&&
          strong.plan.profile.copies<slower.plan.profile.copies&&
          strong.ten_seconds<slower.ten_seconds&&
          strong.plan.profile.fsk_rate_hz()>quote.plan.profile.fsk_rate_hz()&&strong.ten_seconds<quote.ten_seconds,
          "Auto did not respond to the improved satellite path");
    check(strong.plan.profile.absolute_carrier_hz==rs.uplink_hz+500,"offset omitted from profile");
    const auto shifted=continuous_link(rs,high,high,{4,0,13},500);
    check(shifted.plan.profile.absolute_carrier_hz==rs.uplink_hz+500,"cache lost RF carrier");
    const auto weak=continuous_link(rs,low,low,{.1,0,13});
    check(!weak.plan.fits&&!weak.ten_seconds,"inadequate energy quoted as a usable duration");
    const auto better=detail::sensitivity_quote(weak,3.25);
    check(std::abs(better.cn0_db_hz-weak.relay.with_rx_improvement(3.25))<1.e-10&&
          better.inputs.reserve_db==weak.inputs.reserve_db&&
          better.inputs.transmit_dbm==weak.inputs.transmit_dbm&&
          better.effective_watts==weak.effective_watts,
          "sensitivity diagnostic changed actual transmit power or requested reserve");
    const auto controlled=continuous_link(rs,high,high,{0,0,13,satellite::NoiseEnvironment::typical,true});
    const auto limited=continuous_link(rs,high,high,{4,0,13,satellite::NoiseEnvironment::typical,true});
    check(controlled.effective_watts==50&&limited.effective_watts==4&&
          controlled.cn0_db_hz>limited.cn0_db_hz&&
          std::abs(controlled.inputs.transmit_dbm-limited.inputs.transmit_dbm-10*std::log10(50./4))<1e-9,
          "full-range drive and 4 W station did not reach their respective limits");
    const auto full=continuous_link(rs,low,low,{0,0,13,satellite::NoiseEnvironment::typical,true});
    const auto fixed=continuous_link(rs,low,low,{40,0,13,satellite::NoiseEnvironment::typical,true});
    const auto manual=continuous_link(rs,low,low,{40});
    check(full.effective_watts==35&&fixed.effective_watts==40&&
          fixed.cn0_db_hz>full.cn0_db_hz&&manual.cn0_db_hz==fixed.cn0_db_hz,
          "fixed 40 W changed to Auto with USB control");
    auto high_gain=SatelliteSettings{0,36,13,satellite::NoiseEnvironment::typical,true};
    check(satellite_drive_watts(rs,high,high_gain)==50,
          "large modeled antenna gain changed the requested Auto setting");
    const auto relaxed=continuous_link(rs,high,high,{4,0,3});
    check(relaxed.plan.fits&&relaxed.ten_seconds<quote.ten_seconds,"requested margin ignored");
    const auto& p=quote.plan.profile;
    const auto raw=matrix::encode_message(matrix::MessageKind::raw_bits,std::array<std::uint8_t,10>{});
    check(raw.size()==1&&quote.plan.search.quiet_slots==5&&
          quote.ten_seconds==p.word_offset(0,1)/double(p.iq_rate_hz()),"satellite closure extended RF duration");
    const auto train=matrix::acquisition_train(raw,2,matrix::satellite_quiet_slots);
    check(satellite_airtime(p,raw.size(),2,matrix::satellite_quiet_slots,137)==satellite_airtime(p,train.size(),0,matrix::satellite_quiet_slots,137)&&
          satellite_airtime(p,train.size(),0,matrix::satellite_quiet_slots,137)==p.word_offset(137,train.size())/double(p.iq_rate_hz()),
          "count lead-in separators but exclude trailing quiet from the RF duration");
}
void receive_only_targets() {
    const auto overhead=path(800,65);
    for(const int id:{62391,59112,27607,25544,101101}) {
        const auto& beacon=mode(id);
        check(beacon.receive_only(),"target must be receive-only");
        const auto noise=noise_budget(beacon,65.);
        check(std::isfinite(noise.ground_system_kelvin)&&noise.ground_system_kelvin>0&&
              std::isnan(noise.spacecraft_system_kelvin),"receive-only target has only a downlink noise budget");
        if(beacon.matrix_fm()) {
            check(!std::isfinite(relay_budget(beacon,overhead,overhead,{},0.).cn0_db_hz),
                  "FM target acquired a general linear relay path");
            continue;
        }
        for(const double offset:{0.,145900000.,-290000000.}) {
            const auto quote=satellite_link(beacon,overhead,overhead,
                {40,20,0,satellite::NoiseEnvironment::quiet,true},offset);
            check(!quote.plan.fits&&!quote.ten_seconds&&!quote.effective_watts&&
                  !std::isfinite(quote.cn0_db_hz)&&!quote.inputs.carrier_hz,
                  "receive-only mode produced a transmit link");
            check(!std::isfinite(satellite_cn0(beacon,overhead,overhead,{})),
                  "receive-only mode produced a two-hop budget");
        }
    }
}
void waveform_tradeoff() {
    const auto& rs=mode(44909);
    const auto el=satellite::builtin_elements().at(rs.norad);
    const satellite::Orbit orbit(el.line1,el.line2);
    const auto tx=*orbit.at(1797778980.,{30.5129,-97.8187,0});
    const auto rx=*orbit.at(1797778980.,{27.5129,-97.8187,0});
    // Retain the original uplink-only RF experiment as a control. That
    // narrower bound admits a denser alphabet that the full path may lose.
    const auto narrow=[](matrix::LinkInputs in) {
        in.rf_reference_hz.reset();
        in.shift_hz=*in.carrier_hz-matrix::grid_center_hz;
        in.nominal_rf_shift_hz=in.shift_hz;
        return matrix::plan_link(in,matrix::Profile{.address_mode=matrix::AddressMode::utc});
    };
    const auto link=continuous_link(rs,tx,rx,{1,0,18});
    const auto control=narrow(link.inputs);
    check(control.fits&&control.profile.position_count()==64&&control.profile.copies==15&&
          control.profile.mfsk_interleave_depth()==6&&control.profile.tone_spacing_hz()==31.25&&
          control.profile.fsk_rate_hz()==3.125&&std::abs(satellite_airtime(control.profile,1)-153.6)<.001,
          "lost the denser narrow-reference control");
    const auto& p=link.plan.profile;
    check(link.plan.fits&&p.coded_mfsk&&p.position_count()==32&&p.copies==71&&
          p.mfsk_interleave_depth()==2&&p.tone_spacing_hz()==62.5&&
          p.fsk_rate_hz()==6.25&&std::abs(link.ten_seconds-363.52)<.001&&link.plan.search.mfsk_windows()==1&&
          std::abs(link.cn0_db_hz-31.063544)<.001&&link.plan.margin_db>=18,
          "overlong word was given unjustified narrow-window gain");
    // The constrained receive reference can choose the same airtime through
    // four repeated ten-look visits while retaining seven-word interleaving.
    const auto stronger=continuous_link(rs,tx,rx,{1,3,18.5});
    const auto& fast=stronger.plan.profile;
    const auto previous=narrow(stronger.inputs);
    check(previous.fits&&previous.margin_db>=18.5&&previous.profile.position_count()==32&&
          previous.profile.copies==4&&previous.profile.mfsk_interleave_depth()==7&&
          previous.profile.mfsk_looks==10&&previous.search.mfsk_windows()==1&&
          std::abs(satellite_airtime(previous.profile,1)-20.48)<.001&&
          stronger.plan.fits&&stronger.plan.margin_db>=18.5&&stronger.plan.margin_db<19&&
          stronger.plan.profile.coded_mfsk&&stronger.plan.profile.position_count()==32&&
          stronger.plan.profile.copies==9&&stronger.plan.profile.mfsk_looks==10&&
          stronger.plan.profile.mfsk_interleave_depth()==7&&stronger.plan.search.mfsk_windows()==1&&
          stronger.plan.profile.fsk_rate_hz()==6.25&&std::abs(stronger.ten_seconds-46.08)<.001,
          "lost the interleaved RS-44 forecast");
    // The full oscillator reference and longer acquisition aperture need
    // more redundant visits than the uplink-only reference in this case.
    const auto guarded=continuous_link(rs,tx,rx,{1,3,19});
    const auto uplink_only=narrow(guarded.inputs);
    check(uplink_only.fits&&uplink_only.margin_db>=19&&uplink_only.profile.position_count()==64&&
          uplink_only.profile.copies==6&&uplink_only.profile.mfsk_interleave_depth()==7&&
          uplink_only.profile.mfsk_looks==4&&
          std::abs(satellite_airtime(uplink_only.profile,1)-24.576)<.001&&
          guarded.plan.fits&&guarded.plan.margin_db>=19&&guarded.plan.profile.coded_mfsk&&
          guarded.plan.profile.copies==11&&guarded.plan.profile.mfsk_looks==10&&
          guarded.plan.profile.mfsk_interleave_depth()==7&&guarded.plan.search.mfsk_windows()==1&&
          std::abs(guarded.ten_seconds-56.32)<.001,
          "RS-44 reserve ignored the longer blind aperture or lost the full-window fallback");
    const auto wider=continuous_link(rs,tx,rx,{1,6,22});
    check(wider.plan.fits&&wider.plan.margin_db>=22&&wider.plan.profile.position_count()==32&&
          wider.plan.profile.copies==10&&wider.plan.profile.mfsk_looks==4&&
          wider.plan.profile.mfsk_interleave_depth()==7&&
          wider.plan.profile.tone_spacing_hz()==62.5&&wider.plan.profile.fsk_rate_hz()==15.625&&
          std::abs(wider.ten_seconds-20.48)<.001,"forced narrower spacing on a faster wide path");
    const auto alternate=satellite_15hz_seconds(stronger);
    check(alternate&&std::abs(*alternate-131.072)<.001&&
          continuous_link(rs,tx,rx,{1,3,18.5}).ten_seconds==stronger.ten_seconds,"comparison polluted Auto cache");
    check(!satellite_15hz_seconds(continuous_link(rs,tx,path(1000,0),{})),
          "alternative advertised without a shared path");
}
void relay_interruptions() {
    const auto& rs=mode(44909);
    const auto& to=mode(44881);
    const auto& ao=mode(39444);
    const auto& jo=mode(43803);
    const auto& ao7=mode(7530);
    const auto cycle=matrix_interruption(to);
    check(cycle==matrix::Interruption{5,7,2}&&matrix_interruption(to,1.)==cycle&&
          matrix_interruption(to,10.)==matrix::Interruption{10,7,2}&&
          matrix_interruption(to,0.)==matrix::Interruption{},
          "TO-108 cycle or operator override lost");
    check(matrix_interruption(rs)==matrix::Interruption{10,0,0}&&
          matrix_interruption(ao)==matrix::Interruption{1,0,0}&&
          matrix_interruption(jo)==matrix::Interruption{}&&
          matrix_interruption(ao7)==matrix::Interruption{}&&
          matrix_interruption(jo,5.)==matrix::Interruption{5,0,0,0,true}&&
          matrix_interruption(jo,0.)==matrix::Interruption{}&&
          matrix_interruption(mode(43700),5.)==matrix::Interruption{}&&
          matrix_interruption(mode(62391),5.)==matrix::Interruption{},
          "Relay-specific interruption assumptions leaked to another mode");
    // Same carrier and gap, only the possibility of a frequency jump changes.
    // An amplitude-only quote must not bypass full-width restart pricing.
    auto restart=matrix_interruption(jo,1.);
    auto fade=restart;
    fade.frequency_restart=false;
    const auto jo_channel=matrix::SatelliteChannel::scheduled(jo.norad);
    const auto local=shared_satellite_plan(jo_channel,jo.uplink_hz,37,8,fade);
    const auto wide=shared_satellite_plan(jo_channel,jo.uplink_hz,37,8,restart);
    const auto repeated=shared_satellite_plan(jo_channel,jo.uplink_hz,37,8,fade);
    check(local.fits&&wide.fits&&wide.margin_db>=8&&local.search.mfsk_offset_windows&&
          !wide.search.mfsk_offset_windows&&wide.word_seconds>local.word_seconds&&
          repeated.word_seconds==local.word_seconds&&repeated.margin_db==local.margin_db,
          "An isolated restart reused a local-window fade quote or missed its reserve");
    // The RS-44 and AO-7 A uplinks overlap. Their selected relay policies
    // must remain distinct even at the same absolute carrier.
    check(std::abs(rs.uplink_hz-ao7.uplink_hz)<(rs.bandwidth_hz+ao7.bandwidth_hz)/2&&
          matrix_interruption(rs)!=matrix_interruption(ao7),
          "Overlapping relay policy fixture is invalid");
    const auto rs_address=matrix::SatelliteChannel::scheduled(rs.norad);
    const auto ao_address=matrix::SatelliteChannel::scheduled(ao7.norad);
    for(const auto address:{rs_address,ao_address,rs_address}) {
        const auto same_rf=shared_satellite_plan(address,145'940'000.,48,8,{});
        check(same_rf.fits&&same_rf.profile.satellite_channel==address,
              "Cached geometry reused a different satellite's logical channel");
    }
    check(cycle.surviving_fraction(55.99,.125)==0&&
          std::abs(cycle.surviving_fraction(56.,.125)-11.75/56.)<1.e-12&&
          std::abs(matrix_interruption(rs).surviving_fraction(20.,.125)-9.75/20.)<1.e-12,
          "Finite-word survival bound lost switching or partial-tone allowance");
    const double carrier=to.uplink_hz;
    const auto to_channel=matrix::SatelliteChannel::scheduled(to.norad);
    const auto clear=shared_satellite_plan(to_channel,carrier,48,8,{});
    const auto gap=shared_satellite_plan(to_channel,carrier,48,8,cycle);
    const auto again=shared_satellite_plan(to_channel,carrier,48,8,{});
    check(clear.fits&&gap.fits&&again.fits&&gap.word_seconds>=56&&
          gap.uninterrupted_margin_db&&gap.modeled_outage_fraction>0&&
          std::abs(gap.cn0_db_hz-clear.cn0_db_hz)<1.e-9&&
          *gap.uninterrupted_margin_db>gap.margin_db&&gap.margin_db>=8&&
          clear.profile.copies==again.profile.copies&&clear.word_seconds==again.word_seconds&&
          !again.uninterrupted_margin_db,
          "Interruption-aware plan lost energy, clearance, or cache isolation");
    const auto& p=gap.profile;
    const double tone=p.tone_samples()/p.iq_rate_hz();
    const double active=p.tone_count()*tone;
    const double surviving=cycle.surviving_fraction(active,tone);
    check(surviving>0&&gap.modeled_outage_fraction+1.e-9>=1.-surviving&&
          *gap.uninterrupted_margin_db-gap.margin_db>=-10*std::log10(surviving)-1.e-8,
          "Lost tones must reduce usable energy and saturating score capacity");
    matrix::LinkInputs in;
    in.carrier_hz=to.uplink_hz;
    for(const auto invalid:{matrix::Interruption{5,2,7},matrix::Interruption{-1,0,0},
                            matrix::Interruption{0,7,2},matrix::Interruption{0,0,0,0,true},
                            matrix::Interruption{5,7,2,0,true},
                            matrix::Interruption{std::numeric_limits<double>::quiet_NaN(),0,0}}) {
        in.interruption=invalid;
        bool rejected=false;
        try {(void)matrix::plan_link(in,matrix::Profile{.address_mode=matrix::AddressMode::utc});}
        catch(const std::invalid_argument&) {rejected=true;}
        check(rejected,"Invalid interruption accepted");
    }
}
// Great-circle displacement of a zero-height receiver in geodetic coordinates.
// The vector form also works at either pole and across the date line.
satellite::Site destination(double lat_deg,double lon_deg,double angle,double bearing) {
    constexpr double rad=std::numbers::pi/180.;
    const double lat=lat_deg*rad,lon=lon_deg*rad;
    const double cl=std::cos(lat),sl=std::sin(lat),co=std::cos(lon),so=std::sin(lon);
    const double north=std::cos(bearing)*std::sin(angle);
    const double east=std::sin(bearing)*std::sin(angle);
    const double center=std::cos(angle);
    const double x=cl*co*center-sl*co*north-so*east;
    const double y=cl*so*center-sl*so*north+co*east;
    const double z=sl*center+cl*north;
    return {std::atan2(z,std::hypot(x,y))/rad,std::atan2(y,x)/rad,0};
}
// Reference geometry on the same conservative auxiliary sphere used by the
// map. Both endpoints have the same elevation and range at the outer edge.
satellite::Position coverage_path(double altitude,double angle) {
    constexpr double radius=6400.,rad=std::numbers::pi/180.;
    const double r=radius+altitude;
    const double vertical=r*std::cos(angle)-radius,horizontal=r*std::sin(angle);
    return {0,0,altitude,0,std::atan2(vertical,horizontal)/rad,std::hypot(vertical,horizontal),0};
}
double coverage_limit(double altitude) {
    constexpr double radius=6400.,e=5*std::numbers::pi/180.;
    return std::acos(radius*std::cos(e)/(radius+altitude))-e;
}
bool coverage_fits(const satellite::Mode& mode,double altitude,double angle,SatelliteSettings cfg) {
    const auto p=coverage_path(altitude,angle);
    return p.elevation_deg>=5&&satellite_link(mode,p,p,cfg).plan.fits;
}
void coverage() {
    using namespace satellite;
    const auto& rs=mode(44909);
    const auto elements=builtin_elements().at(rs.norad);
    const Orbit orbit(elements.line1,elements.line2);
    // Find representative real propagated subpoints, including a date-line
    // crossing. The finite search is independent of the machine's clock.
    struct Snapshot {double utc=0,score=1e9;Position sub{};};
    std::array<Snapshot,3> snapshots{};
    for(unsigned n=0;n<480;++n) {
        const double utc=orbit.epoch_utc()+n*30.;
        const auto sub=orbit.at(utc,{});
        if(!sub)continue;
        const std::array scores{std::abs(sub->latitude_deg),
            std::abs(std::abs(sub->latitude_deg)-75.),
            std::abs(180.-std::abs(sub->longitude_deg))};
        for(std::size_t i=0;i<scores.size();++i)
            if(scores[i]<snapshots[i].score)snapshots[i]={utc,scores[i],*sub};
    }
    SatelliteSettings cfg{4,0,13};
    for(const auto& s:snapshots) {
        check(s.score<5,"coverage fixture missed its latitude or seam");
        const double radius=satellite_coverage_rad(rs,s.sub.altitude_km,cfg);
        check(radius>0&&radius<1.,"no usable Matrix coverage");
        for(unsigned i=0;i<12;++i) {
            const double bearing=i*2*std::numbers::pi/12.;
            // Check the exact computed edge against the real WGS-84
            // observer geometry with both legs at the reference station.
            const auto site=destination(s.sub.latitude_deg,s.sub.longitude_deg,radius,bearing);
            const auto path=orbit.at(s.utc,site);
            check(path&&path->elevation_deg>=5&&satellite_link(rs,*path,*path,cfg).plan.fits,
                  "coverage includes an unusable WGS-84 destination");
        }
    }
    const auto& s=snapshots[0];
    const double altitude=s.sub.altitude_km;
    const double broad=satellite_coverage_rad(rs,altitude,cfg);
    check(satellite_coverage_rad(rs,altitude,cfg,rs.bandwidth_hz/2)==0&&
          satellite_coverage_rad(rs,altitude,cfg,NAN)==0,"off-band coverage");
    check(satellite_coverage_rad(rs,0,cfg)==0&&satellite_coverage_rad(rs,NAN,cfg)==0,
          "invalid altitude produced coverage");
    for(const int id:{62391,59112})
        check(satellite_coverage_rad(mode(id),altitude,cfg)==0,"receive-only Matrix coverage");
    auto off=cfg;
    off.health.relay=false;
    check(satellite_coverage_rad(rs,altitude,off)==0,"coverage through an inactive relay");
    off=cfg;
    off.watts=-1.;
    check(satellite_coverage_rad(rs,altitude,off)==0,"coverage with invalid uplink power");
    off=cfg;
    off.watts=.000001;
    off.automatic_power=true;
    check(satellite_coverage_rad(rs,altitude,off)==0,"a declared 1 µW produced a fictitious footprint");
    // A larger requested reserve must eventually limit the downlink before
    // the geometric horizon. Keep this independent of a particular FSK rate.
    bool limited=false;
    for(double margin:{20.,25.,30.}) {
        auto demanding=cfg;
        demanding.margin_db=margin;
        const double reach=satellite_coverage_rad(rs,altitude,demanding);
        if(reach>0&&reach<broad*.9) {
            limited=true;
            const auto site=destination(s.sub.latitude_deg,s.sub.longitude_deg,reach,2.);
            const auto path=orbit.at(s.utc,site);
            check(path&&satellite_link(rs,*path,*path,demanding).plan.fits,
                  "sensitivity-limited edge fails the planner");
            const auto outside=orbit.at(s.utc,destination(s.sub.latitude_deg,s.sub.longitude_deg,
                                                          (reach+broad)*.5,2.));
            check(outside&&outside->elevation_deg>=5&&
                  !satellite_link(rs,*outside,*outside,demanding).plan.fits,
                  "sensitivity-limited coverage includes a failing outer band");
            demanding.courtesy=matrix::AveragePower::voice;
            check(satellite_coverage_rad(rs,altitude,demanding)<reach,"reduced drive did not shrink the footprint");
            break;
        }
    }
    check(limited,"increased reserve never reduced usable coverage");

    // Check both the smooth profile and the IC-7100's stepped curve
    // against an independent angular sweep, including a high reserve.
    const double auto_altitude=1500.;
    bool partial=false;
    for(bool usb:{false,true})for(double reserve:{13.,25.}) {
        SatelliteSettings automatic{0,0,reserve,NoiseEnvironment::typical,usb};
        for(const auto* m:{&rs,&mode(43803),&mode(39444)}) {
            const double limit=coverage_limit(auto_altitude);
            double last=0;
            for(unsigned i=1;i<128;++i) {
                const double angle=limit*i/128.;
                if(coverage_fits(*m,auto_altitude,angle,automatic))last=angle;
            }
            const double reach=satellite_coverage_rad(*m,auto_altitude,automatic);
            check(reach>=last-1e-5&&reach<=limit+1e-5,"automatic coverage missed a sampled usable interval");
            if(last>0) {
                check(reach-last<=limit/128.+1e-4,"automatic coverage exceeds sampled outer edge");
                check(coverage_fits(*m,auto_altitude,reach*(1.-1e-6),automatic),
                      "automatic outer boundary does not fit");
                if(reach<limit*.99)partial=true;
            } else check(reach<=limit/128.+1e-4,"automatic coverage invented an outer interval");
        }
    }
    check(partial,"automatic fixture missed the sensitivity-limited outer interval");
    // A pair of verticals can have an inner hole. A failed overhead
    // sample must not prune the entire interval out to the horizon.
    SatelliteSettings installed{40.,0.,13.};
    installed.automatic_tx_antenna=installed.automatic_rx_antenna=true;
    installed.shared_cn0_db_hz=27.;
    const auto reach=satellite_coverage_rad(rs,auto_altitude,installed);
    check(!coverage_fits(rs,auto_altitude,0.,installed)&&coverage_fits(rs,auto_altitude,.20,installed)&&
          !coverage_fits(rs,auto_altitude,.31,installed)&&reach>.20&&reach<.31&&
          coverage_fits(rs,auto_altitude,reach,installed)&&
          !coverage_fits(rs,auto_altitude,reach+.0001,installed),
          "installed station map lost the outer usable annulus");
    installed.automatic_rx_antenna=false;installed.peer_gain_db=20.;
    check(satellite_coverage_rad(rs,auto_altitude,installed)==reach,
          "a remote antenna changed the equal-station map ring");
    installed.shared_cn0_db_hz=28.;
    check(satellite_coverage_rad(rs,auto_altitude,installed)==0.,
          "optimistic interval bounds became an actual coverage quote");
}
}
int main() {
    try {
        receive_windows();
        rs44_off_center_receive_window();
        ao73_off_center_receive_window();
        acquisition();
        budget();
        elevation_power();
        microwave_chain();
        placement();
        matrix_channels();
        fm_repeater_budget();
        uplink_tracking();
        occupied_courtesy();
        receiver_settings();
        indoor_receiver();
        installed_antennas();
        relay_rf_reference();
        thermal();
        highland_return();
        second_rs44_pass();
        amplification();
        independent_limits();
        gain_envelope();
        planning();
        receive_only_targets();
        waveform_tradeoff();
        relay_interruptions();
        coverage();
        std::cout<<"Satellite link checks passed\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
