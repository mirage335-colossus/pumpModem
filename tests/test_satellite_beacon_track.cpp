#include "datapump/satellite/beacon_history.hpp"
#include "datapump/satellite/beacon_acquisition.hpp"

#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using datapump::satellite::BeaconTrack;
using Motion = BeaconTrack::Motion;
constexpr double start=1797832942., uhf=436925000., vhf=145910000.;

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void competing_lines() {
    BeaconTrack track;
    // One frame can contain several peaks, including a local carrier.
    // Both tracks occupy the same receive window and cross once.
    for (int i=0;i<20;++i) {
        const double predicted=uhf-25*i, fixed=uhf+50;
        auto a=track.observe(start+i,fixed+(i%3-1),predicted);
        auto b=track.observe(start+i,predicted+300+(i%5-2),predicted);
        if (i>=2) check(a==Motion::stationary,"fixed RF counted as Doppler");
        if (i>=2 && i!=10) check(b==Motion::moving,"lost coherent moving RF");
        if (i==10) check(b==Motion::stationary,"ambiguous crossing counted as motion");
        if (i<3) check(!track.bias(start+i),"premature bias");
    }
    check(std::abs(track.bias(start+19).value_or(0)-300)<=1,"local offset");
    check(track.observe(start+20,uhf-500-190,uhf-500)==Motion::provisional,
          "isolated outlier counted as moving");
    check(!track.bias(start+18) && track.bias(start+86418) && !track.bias(start+86419),
          "bias age or outlier refreshed age");
    check(track.observe(start+500,uhf-500+300,uhf-500)==Motion::provisional,
          "older pass supplied motion evidence");
    check(track.observe(start,uhf+300,uhf)==Motion::provisional && !track.bias(start+500),
          "clock rewind retained state");
}

void stationary_audio() {
    BeaconTrack spur,real,unresolved;
    std::array<BeaconTrack,8> crossing;
    for(int i=0;i<24;++i) {
        const double t=start+i;
        const double predicted=uhf-i*25.;
        const double dial=uhf-25.*(i/3*3+1)-1550.;
        // Every third peak from this local tone fits the *same* moving RF
        // trajectory. Intervening epochs resolve it in physical audio.
        const double af=1720.+i%3;
        const auto m=spur.observe(t,dial+af,predicted,false,af);
        check(m!=Motion::moving&&(i<2||m==Motion::stationary),"audio spur followed the stepped dial");
        const double rf=predicted+290+i%2;
        real.observe(t,rf,predicted,false,rf-dial);
        // One of the three physical AF levels coincides with a steady
        // spur. Sparse marks elsewhere still support the moving carrier.
        for(std::size_t j=0;j<crossing.size();++j) {
            const double db=std::array{11.,16.,25.,40.}[j/2];
            auto local=[&]{crossing[j].observe(t,dial+1840.,predicted,false,1840.,db);};
            if(j%2)local();
            if(i%4)crossing[j].observe(t,rf,predicted,false,rf-dial,16.);
            if(!(j%2))local();
        }
        // A perfectly tracked transmission can also have constant audio.
        // Without relative motion the rival supplies no contrary evidence.
        unresolved.observe(t,rf,predicted,false,1550.+i%2);
    }
    check(!spur.bias(start+24)&&!spur.onset(),"fixed audio trained receiver");
    for(const auto& track:crossing)
        check(std::abs(track.bias(start+24).value_or(0)-290)<=1,"audio interference displaced carrier");
    for(auto* track:{&real,&unresolved})
        check(std::abs(track->bias(start+24).value_or(0)-290)<=1,"valid carrier vetoed by audio screen");
}

void insufficient_evidence() {
    BeaconTrack track;
    for (int i=0;i<48;++i) {
        const double prediction=145908900.-8*i;
        auto motion=track.observe(start+i,145908736.+(i%3),prediction);
        check(motion!=Motion::moving && (i<4||motion==Motion::stationary),"fixed VHF");
    }
    check(!track.bias(start+48),"fixed VHF trained receiver");
    track.reset();
    for (int i=0;i<30;++i)
        check(track.observe(start+i,vhf-i,vhf-i)==Motion::provisional,
              "insufficient Doppler excursion");
    track.reset();
    for (int i=0;i<600;++i)
        check(track.observe(start,vhf-i,vhf-i)==Motion::provisional,
              "one epoch had multiple votes");
    constexpr auto bad=std::numeric_limits<double>::quiet_NaN();
    for (auto x : {bad, std::numeric_limits<double>::infinity(), -1.}) {
        check(track.observe(x,vhf,vhf)==Motion::provisional &&
              track.observe(start,x,vhf)==Motion::provisional &&
              track.observe(start,vhf,x)==Motion::provisional &&
              !track.bias(x),"invalid input accepted");
    }
}

void stale_prediction() {
    BeaconTrack track;
    // Two adjacent stationary tones with a change in relative strength.
    // Both interior points lie within 11 Hz of a falling line, but there
    // was no actual measurement between the two RF levels.
    for (bool wide : {false,true}) {
        track.reset();
        for (int i=0;i<4;++i) {
            const double predicted=wide ? uhf-1000+i : uhf-11*i;
            check(track.observe(start+i,uhf-(i<2?0:33),predicted,wide)!=Motion::moving,
                  "two fixed levels mimicked a falling arc");
        }
    }
    track.reset();
    for (int i=0;i<10;++i) {
        const auto motion=track.observe(start+i,uhf+5400-60*i,uhf+2*i,true);
        check(i<3 ? motion==Motion::provisional : motion==Motion::moving,
              "stale orbit prevented independent frequency search");
    }
    check(!track.bias(start+10),"scan applied stale residual");
    check(track.observe(start+10,uhf+4800,uhf+20)==Motion::provisional,
          "search samples survived mode change");
    track.reset();
    for (int i=0;i<15;++i)
        check(track.observe(start+i,uhf+4000+60*i,uhf+2*i,true)!=Motion::moving,
              "wrong direction accepted in stale search");
    track.reset();
    for (int i=0;i<15;++i) {
        const auto f=vhf-20*i;
        track.observe(start+i,f-190,f,true);
    }
    check(!track.bias(start+15),"scan trained receiver on apparent agreement");
}

void restart() {
    using namespace datapump::satellite;
    const auto modes=catalog();
    const auto it=std::ranges::find(modes,62391,&Mode::norad);
    check(it!=modes.end(),"LASARsat missing from catalog");
    const auto& m=*it;
    const auto tle=builtin_elements().at(m.norad);
    Orbit orbit(tle.line1,tle.line2);
    const Site site{30.5129,-97.8187,0};
    const auto tag=beacon_receiver_tag("receiver A");
    const auto arc=[&](double t,double delta) {
        std::vector<BeaconSample> samples;
        for(int i=0;i<6;++i) {
            const auto u=t+i*4;
            auto p=orbit.at(u,site);
            check(p&&p->elevation_deg>0,"reference pass unavailable");
            samples.push_back({uhf,u,uhf*(1-p->range_rate_km_s/299792.458)+delta,tag});
        }
        return samples;
    };
    auto training=arc(1797827064.001339,290);
    const auto restore=[&](auto id,double utc,unsigned miles=5) {
        return restore_beacon_track(orbit,site,m,miles,training,id,{},utc);
    };
    auto track=restore(tag,start);
    check(track.bias(start)==290&&!track.previous_error(start),"missing receiver-specific offset");
    check(!restore(beacon_receiver_tag("receiver B"),start).bias(start)&&
          !restore(beacon_receiver_tag(""),start).bias(start)&&
          !restore(tag,start,25).bias(start)&&!restore(tag,start+86400).bias(start+86400)&&
          !restore(tag,training.front().utc+6).bias(start),"wrong context/age supported tuning");
    for(auto delta:{288.,220.}) {
        auto current=track;
        for(const auto& point:arc(start,delta))
            current.observe(point.utc,point.received_rf_hz,point.received_rf_hz-delta);
        check(current.previous_error(start+21)==delta-290,"did not score frozen prior before update");
        if(delta==288.)check(current.bias(start+21)==delta,"compatible later arc lost");
        else check(!current.bias(start+21)&&current.disputed(start+21),"conflict did not retire offset");
    }
    for(auto& point:training)point.receiver_tag=0;
    check(!restore(tag,start).bias(start),"legacy observations restored calibration");
}

void sparse_arc() {
    for(double sign:{1.,-1.}) {
        BeaconTrack track;
        constexpr std::array errors={1.,-7.,-1.,6.};
        for(int i=0;i<4;++i) {
            const double f=uhf-i*42;
            track.observe(start+4*i,f+sign*(290+errors[i]),f);
            check(!track.bias(start+4*i),"insufficient endpoint agreement");
            track.recheck_saved_arc();
            if(i<3)check(!track.bias(start+4*i),"short saved arc restored");
        }
        check(track.bias(start+12)==sign*290&&!track.bias(start+12+86400),"median center or expiry");
    }
    BeaconTrack fixed,competing,wide,split;
    for(int i=0;i<4;++i) {
        const double f=uhf-i*40,t=start+4*i;
        const double step=uhf-(i<2?0:40);
        fixed.observe(t,step,step);
        competing.observe(t,f+(i%2?50:-50),f);
        wide.observe(t,f+290,f,true);
        split.observe(t+(i>=2?120:0),f+290,f);
    }
    for(auto* t:{&fixed,&competing,&wide,&split}) {
        t->recheck_saved_arc();
        check(!t->bias(start+150),"inadmissible arc learned during restart");
    }
}
void competing_offsets() {
    BeaconTrack ranked;
    for (int i=0;i<10;++i) {
        const double f=vhf-i*30;
        ranked.observe(start+i,f-160,f,false,{},18.);
        ranked.observe(start+i,f+220,f,false,{},16.);
    }
    check(!ranked.bias(start+10)&&ranked.disputed(start+10),"comparable moving lines need arbitration");
    ranked.reset();
    for (int i=0;i<12;++i) {
        const double f=vhf-i*30;
        ranked.observe(start+i,f-160,f,false,{},16.);
        ranked.observe(start+i,f+220,f,false,{},11.);
    }
    check(ranked.bias(start+12)==-160,"weaker sidelobe displaced the persistent carrier");
    BeaconTrack track;
    for (int i=0;i<10;++i) {
        const double f=vhf-i*30;
        track.observe(start+i,f-160,f);
        track.observe(start+i,f+220,f);
    }
    check(!track.bias(start+10),"arbitrarily followed one of two matching lines");
    for (int i=0;i<6;++i) {
        const double f=vhf-i*30;
        track.observe(start+150+i,f-160,f);
    }
    check(track.bias(start+155)==-160,"failed to relearn signed offset");
    track.reset();
    for (int i=0;i<6;++i) {
        const double f=vhf-i*30;
        track.observe(start+i,f+501,f);
    }
    check(!track.bias(start+6),"out-of-window bias");
}
void rs44_reference() {
    using namespace datapump::satellite;
    constexpr double f=435605000., offset=rs44_reference_rx_trim_hz;
    const auto arc=[&](BeaconTrack& track,double utc,double delta) {
        bool seeded=false;
        for(int i=0;i<6;++i) {
            const double predicted=f-i*40;
            track.observe(utc+i*4,predicted+delta,predicted);
            seeded|=track.onset().has_value();
        }
        return seeded;
    };
    BeaconTrack named(44909,f),unknown,other(62391,f),wrong_frequency(44909,f+1000);
    check(arc(named,start,offset)&&named.bias(start+21)==offset,"named RS-44 reference rejected");
    for(auto* t:{&unknown,&other,&wrong_frequency})arc(*t,start,offset);
    for(auto* t:{&unknown,&other,&wrong_frequency})
        check(!t->bias(start+21)&&!t->onset(),"RS-44 reference generalized to unrelated carrier");
    named.reset();
    arc(named,start,offset);
    check(named.bias(start+21)==offset,"reset lost catalog reference");
    named.reference(44909,f+1000);
    check(!named.bias(start+21),"changed reference kept old measurements");
    arc(named,start+60,offset);
    check(!named.bias(start+81),"changed frequency accepted RS-44 offset");
    named.reference(44909,f);
    arc(named,start+120,0);
    check(named.bias(start+141)==0,"named reference excluded nominal center");
    for(double delta:{-1399.,-3101.,-1300.,800.}) {
        named.reset();arc(named,start,delta);
        named.recheck_saved_arc();
        check(!named.bias(start+21)&&!named.onset(),"filled gap between reference windows");
    }
    for(double delta:{-3100.,-2600.,-2099.,-2000.,-1900.,-1400.,-500.,0.,500.}) {
        named.reset();arc(named,start,delta);
        check(named.bias(start+21)==delta,"field or nominal acquisition rejected");
    }
    named.reset();
    for(int i=0;i<12;++i) {
        const double predicted=f-40*i;
        named.observe(start+i,predicted+offset,predicted,false,{},18.);
        named.observe(start+i,predicted,predicted,false,{},17.);
    }
    check(!named.bias(start+12)&&named.disputed(start+12),"competing reference centers escaped dispute");
    named.reset();
    for(int i=0;i<12;++i)
        check(named.observe(start+i,f+offset,f-40*i)!=Motion::moving,
              "offset reference converted fixed carrier to motion");
    check(!named.bias(start+12),"fixed named carrier calibrated receiver");
    const auto modes=catalog();
    const auto mode=std::ranges::find(modes,44909,&Mode::norad);
    check(mode!=modes.end()&&direct_carrier(*mode),"missing RS-44 direct beacon");
    const auto el=builtin_elements().at(44909);
    Orbit orbit(el.line1,el.line2);
    const Site site{30.5129,-97.8187,0};
    const auto tag=beacon_receiver_tag("RS-44 receiver");
    std::vector<BeaconSample> samples;
    constexpr double pass=1797821200.;
    for(int i=0;i<6;++i) {
        const double utc=pass+4*i;
        const auto p=orbit.at(utc,site);
        check(p&&p->elevation_deg>0,"missing RS-44 restart pass");
        samples.push_back({f,utc,f*(1-p->range_rate_km_s/299792.458)+offset,tag});
    }
    const auto restored=restore_beacon_track(orbit,site,*mode,5,samples,tag,{},pass+21);
    check(restored.bias(pass+21)==offset,"named reference failed absolute-RF restoration");
    check(!restore_beacon_track(orbit,site,*mode,5,samples,tag+1,{},pass+21).bias(pass+21),
          "wrong receiver restored named reference");
    check(beacon_bias_in_window(44909,f,-2600,1000)&&
          beacon_bias_in_window(44909,f,-3600,1000)&&
          beacon_bias_in_window(44909,f,-1900,1000)&&
          !beacon_bias_in_window(44909,f,-1300,1000)&&
          !beacon_bias_in_window(44909,f+1,-2600,1000)&&
          !beacon_bias_in_window(62391,f,-2600,1000),"recovery bias window escaped named plan");
}

void independent_passes() {
    using namespace datapump::satellite;
    constexpr double f=435605000.;
    const auto arc=[](BeaconTrack& track,double t,double delta) {
        for(int i=0;i<12;++i) {
            const double predicted=f-40*i;
            track.observe(t+i,predicted+delta,predicted);
        }
    };
    BeaconTrack track(44909,f);
    arc(track,start,-1902);
    check(track.bias(start+12)==-1902&&!track.stable_bias(start+12)&&
          !track.stable_radius_hz(start+12),"one pass narrowed acquisition");
    arc(track,start+600,-1902);
    check(!track.stable_bias(start+612),"nearby arc counted as independent pass");
    // The interval runs from the last hit of the preceding arc.
    arc(track,start+2420,-1904);
    check(track.stable_bias(start+2432)==-1903&&
          track.stable_radius_hz(start+2432).value_or(0)>=12.,
          "independent compatible passes did not narrow");
    check(!track.stable_bias(start+90000)&&!track.stable_radius_hz(start+90000),
          "stale pass retained narrow estimate");
    arc(track,start+4800,-2200);
    check(track.disputed(start+4812)&&!track.stable_bias(start+4812),
          "conflicting pass retained narrow estimate");
    arc(track,start+5000,-2200);
    check(track.bias(start+5012)==-2200&&!track.stable_bias(start+5012),
          "reacquisition inherited disputed passes");
    arc(track,start+7400,-2202);
    check(track.stable_bias(start+7412)==-2201,"independent reacquisition failed");
    track.reference(43803,f);
    check(!track.stable_bias(start+7412)&&!track.bias(start+7412),
          "changed spacecraft retained calibration");
    arc(track,start,-1900);
    check(!track.bias(start+12),"RS-44 field bias escaped reference scope");
}

void acquisition_windows() {
    using namespace datapump::satellite;
    constexpr double f=435605000.;
    // Geometric Doppler may have either sign. The gate receives absolute
    // RF, including the spacecraft and receiver offsets.
    for(double rate:{-7.,0.,7.}) {
        const double q=1.-rate/299792.458;
        for(double offset:{-3100.,-2607.,-2603.,-2000.,-1900.,0.,500.}) {
            check(beacon_candidate(44909,f,f*q+offset,q,false),
                  "physical RF gate rejected supported offset");
        }
        for(double offset:{-3101.,-1300.,-501.,501.}) {
            check(!beacon_candidate(44909,f,f*q+offset,q,false),
                  "physical RF gate admitted gap or outlier");
        }
        check(!beacon_candidate(62391,f,f*q-2600,q,false)&&
              !beacon_candidate(44909,f+1000,(f+1000)*q-2600,q,false),
              "field window applied to unrelated reference");
        // Wide scanning includes the union of possible geometric Doppler
        // and frequency offsets. Its bounds do not depend on a stale q.
        for(double delta:{-15000.,-14000.,-10000.,0.,10000.,13000.})
            check(beacon_candidate(44909,f,f+delta,q,true),
                  "wide scan omitted reachable frequency");
        check(!beacon_candidate(44909,f,f-17000,q,true)&&
              !beacon_candidate(44909,f,f+14000,q,true),
              "wide scan exceeded physical envelope");
    }
    constexpr double nan=std::numeric_limits<double>::quiet_NaN();
    check(!beacon_candidate(44909,f,nan,1,false)&&
          !beacon_candidate(44909,f,f,nan,true)&&
          !beacon_candidate(44909,0,f,1,true),"invalid RF gate input");
}

void manual_beacon_activity() {
    using namespace datapump::satellite;
    const auto modes=catalog();
    const auto laser=std::ranges::find(modes,62391,&Mode::norad);
    const auto relay=std::ranges::find(modes,44909,&Mode::norad);
    check(laser!=modes.end()&&relay!=modes.end(),"missing beacon fixture");
    constexpr double f=436925000.,trim=1800.;
    for(double q:{1.-7./299792.458,1.,1.+7./299792.458}) {
        const double received=(f+trim)*q;
        check(!beacon_candidate(laser->norad,f,received,q,false),"raw gate accepted manual offset");
        check(trimmed_beacon_activity(*laser,f,received,q,false,trim),"manual beacon activity missing");
        check(trimmed_beacon_activity(*laser,f,received+499,q,false,trim)&&
              !trimmed_beacon_activity(*laser,f,received+501,q,false,trim),"manual window boundary");
        check(!trimmed_beacon_activity(*laser,f,received,q,true,trim)&&
              !trimmed_beacon_activity(*laser,f+1,received,q,false,trim)&&
              !trimmed_beacon_activity(*relay,f,received,q,false,trim)&&
              !trimmed_beacon_activity(*laser,f,received,q,false,{})&&
              trimmed_beacon_activity(*laser,f,(f-20000.)*q,q,false,-20000.)&&
              trimmed_beacon_activity(*laser,f,(f+20000.)*q,q,false,20000.)&&
              !trimmed_beacon_activity(*laser,f,(f+20001.)*q,q,false,20001.),"manual window escaped scope");
    }
    const double nan=std::numeric_limits<double>::quiet_NaN();
    check(!trimmed_beacon_activity(*laser,f,f,nan,false,trim)&&
          !trimmed_beacon_activity(*laser,f,f,1,false,nan),"invalid manual window");
}

void acquisition_hypotheses() {
    using namespace datapump::satellite;
    constexpr double f=435605000.;
    // Align to a full cycle. Each hypothesis is revisited without a lock.
    const double cycle=std::floor(start/120.)*120.;
    BeaconTrack track(44909,f);
    for(int i=0;i<4;++i) {
        const double b=beacon_tuning_bias(track,44909,f,cycle+i*30.+1);
        check(b==(i==3?0.:-2250.),"cold start did not revisit both windows");
    }
    BeaconTrack other(62391,uhf);
    check(beacon_tuning_bias(other,62391,uhf,cycle+1)==0.&&
          !relay_receive_bias(other,62391,uhf,cycle+1),
          "RS-44 acquisition prior applied to unrelated beacon");
    const auto arc=[&](double utc,double delta) {
        for(int i=0;i<12;++i) {
            const double predicted=f-40*i;
            track.observe(utc+i,predicted+delta,predicted);
        }
    };
    arc(cycle,-2603.);
    check(beacon_tuning_bias(track,44909,f,cycle+12)==-2603.&&
          !relay_receive_bias(track,44909,f,cycle+12)&&
          !current_relay_receive_bias(track,44909,f,cycle+12),
          "short pass incorrectly qualified for a current-pass relay center");

    BeaconTrack sustained(44909,f);
    for(int i=0;i<20;++i) {
        const double predicted=f-40*i;
        sustained.observe(cycle+i,predicted-2603.,predicted);
    }
    check(current_relay_receive_bias(sustained,44909,f,cycle+19)==-2603.,
          "sustained 20-second same-pass beacon arc did not qualify");
    check(!current_relay_receive_bias(sustained,44909,f+1,cycle+19)&&
          !current_relay_receive_bias(track,62391,f,cycle+12)&&
          !current_relay_receive_bias(sustained,44909,f,cycle+110),
          "current-pass receive correction escaped identity, beacon, or freshness scope");
    for(int i=0;i<5;++i) {
        const double predicted=f-40*(40+i);
        sustained.observe(cycle+40+i,predicted-2000.,predicted);
    }
    check(sustained.disputed(cycle+44)&&
          !current_relay_receive_bias(sustained,44909,f,cycle+44),
          "conflicting moving beacon evidence did not promptly retire current-pass correction");
    BeaconTrack residual_drift(44909,f);
    for(int i=0;i<30;++i) {
        const double predicted=f-40*i;
        residual_drift.observe(cycle+i,predicted-2600.+2.*i,predicted);
    }
    check(!current_relay_receive_bias(residual_drift,44909,f,cycle+29),
          "inconsistent residual drift qualified as a current-pass correction");
    BeaconTrack restored(44909,f);
    for(int i=0;i<20;++i) {
        const double predicted=f-40*i;
        restored.observe(cycle+i,predicted-2603.,predicted);
    }
    restored.finish_restore();
    check(!current_relay_receive_bias(restored,44909,f,cycle+19),
          "restored historical samples qualified as live current-pass support");
    // At a later time a lost line must be searched outside the incumbent
    // window, even before the local estimate expires.
    check(beacon_tuning_bias(track,44909,f,cycle+121)==-2603.&&
          beacon_tuning_bias(track,44909,f,cycle+110)==0.,
          "lost displaced lock did not revisit nominal window");
    arc(cycle+2420,-2607.);
    check(relay_receive_bias(track,44909,f,cycle+2431)==-2605.&&
          !relay_receive_bias(track,44909,f+1,cycle+2431)&&
          !relay_receive_bias(track,62391,f,cycle+2431),
          "qualified relay correction lost scope or precision");
    check(!relay_receive_bias(track,44909,f,cycle+90000),
          "expired correction transferred to relay");
    auto drift=track;
    for(int i=0;i<12;++i) {
        const double predicted=f-40*i;
        drift.observe(cycle+4800+i,predicted-2652,predicted);
    }
    check(drift.stable_bias(cycle+4812)==-2607&&drift.stable_radius_hz(cycle+4812)>=45&&
          beacon_tuning_bias(drift,44909,f,cycle+4812)==-2652,
          "inter-pass scatter hid a real change in the current CW pitch");
    arc(cycle+4800,-2000.);
    check(track.disputed(cycle+4811)&&!relay_receive_bias(track,44909,f,cycle+4811),
          "conflicting arc retained relay correction");
    check(!current_relay_receive_bias(track,44909,f,cycle+4811),
          "disputed current-pass beacon bias remained available");
    // A stable nominal reference does not establish a displaced relay.
    track.reset();
    arc(cycle,20.);
    arc(cycle+2420,22.);
    check(track.stable_bias(cycle+2431)==21.&&
          !relay_receive_bias(track,44909,f,cycle+2431)&&
          !current_relay_receive_bias(track,44909,f,cycle+2431),
          "nominal beacon incorrectly moved the relay");
    BeaconTrack early(44909,f);
    for(int i=0;i<3;++i) {
        const double predicted=f-40*i;
        early.observe(cycle+i,predicted-2600.,predicted);
    }
    check(!current_relay_receive_bias(early,44909,f,cycle+3),
          "three isolated measurements qualified an unfinished Doppler arc");
}
}

int main() try {
    competing_lines();
    stationary_audio();
    insufficient_evidence();
    stale_prediction();
    sparse_arc();
    competing_offsets();
    rs44_reference();
    independent_passes();
    acquisition_windows();
    manual_beacon_activity();
    acquisition_hypotheses();
    restart();
    std::cout<<"Satellite beacon motion checks passed\n";
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
