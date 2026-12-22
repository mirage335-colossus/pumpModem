#include "datapump/satellite/beacon_history.hpp"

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
    for(double delta:{-2099.,-3101.,-1300.,800.}) {
        named.reset();arc(named,start,delta);
        named.recheck_saved_arc();
        check(!named.bias(start+21)&&!named.onset(),"filled gap between reference windows");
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
          !beacon_bias_in_window(44909,f,-1300,1000)&&
          !beacon_bias_in_window(44909,f+1,-2600,1000)&&
          !beacon_bias_in_window(62391,f,-2600,1000),"recovery bias window escaped named plan");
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
    restart();
    std::cout<<"Satellite beacon motion checks passed\n";
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
