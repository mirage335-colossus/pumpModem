#include "datapump/satellite/beacon_history.hpp"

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

void competing_offsets() {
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
}

int main() try {
    competing_lines();
    insufficient_evidence();
    stale_prediction();
    competing_offsets();
    restart();
    std::cout<<"Satellite beacon motion checks passed\n";
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
