#include "../src/gui/legacy/ft_footprints.hpp"

#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace datapump::gui::legacy_ui;
using datapump::satellite::Position;
namespace {
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
Position point(double lat,double lon,double height=550) {
    return {lat,lon,height,0,0,0,0};
}
void accepted_caps(FtFootprints& estimate,
                   const std::array<Position,4>& points,
                   FtFootprints::Time start,bool multiple_satellites=false) {
    for(unsigned i=0;i<points.size();++i)
        check(estimate.observe(multiple_satellites?25544+i%2:25544,100+i%2,1000000+7500*i,points[i],
              start+std::chrono::seconds(30*i)),"Valid FT footprint was rejected");
}
void multiple_satellite_enclosure_across_date_line() {
    FtFootprints estimate;
    const auto now=FtFootprints::Time{}+std::chrono::hours(100);
    accepted_caps(estimate,{point(15,179),point(0,164),point(-15,179),point(0,-166)},now,true);
    const auto result=estimate.estimate(now+std::chrono::seconds(91));
    check(result.has_value(),"Diverse, repeated direct satellite receptions did not yield a region");
    check(std::abs(result->site.longitude_deg)>150,
          "A receiver region across the date line wrapped to Greenwich");
    check(result->radius_miles>=50&&result->radius_miles<900,
          "A compact geometric intersection produced an implausibly broad bound");
    check(result->senders==2,"Repeated receptions were counted as separate transmitters");
}
void one_satellite_track_and_nested_caps() {
    const auto start=FtFootprints::Time{}+std::chrono::hours(150);
    FtFootprints track;
    accepted_caps(track,{point(0,-3),point(0,-1),point(0,1),point(0,3)},start);
    check(track.estimate(start+std::chrono::seconds(91)).has_value(),
          "A plausible single-satellite pass track was not accumulated");

    FtFootprints nested;
    check(nested.observe(1,11,1000000,point(0,0,200),start),"Small cap rejected");
    check(nested.observe(1,12,1007500,point(0,0,200),start+std::chrono::seconds(30)),"Small cap repeat rejected");
    check(nested.observe(2,13,1015000,point(0,20,2200),start+std::chrono::seconds(60)),"Wide cap rejected");
    check(nested.observe(3,14,1022500,point(0,-20,2200),start+std::chrono::seconds(90)),"Wide cap rejected");
    const auto result=nested.estimate(start+std::chrono::seconds(91));
    check(result&&result->radius_miles>900,
          "A fully contained small cap lost its boundary extent when its center was feasible");
}
void insufficient_or_impossible_geometry() {
    const auto start=FtFootprints::Time{}+std::chrono::hours(200);
    FtFootprints short_track;
    check(short_track.observe(1,11,1000000,point(10,0),start),"First cap rejected");
    check(short_track.observe(1,12,1007500,point(0,10),start+std::chrono::seconds(30)),"Second cap rejected");
    check(!short_track.estimate(start+std::chrono::seconds(31)),
          "Two slots were treated as a calibrated region");

    FtFootprints impossible;
    accepted_caps(impossible,{point(0,0),point(0,120),point(0,-120),point(0,90)},start);
    check(!impossible.estimate(start+std::chrono::seconds(91)),
          "Disjoint radio-horizon caps produced a position estimate");
}
void duplicate_invalid_and_expired() {
    FtFootprints estimate;
    const auto start=FtFootprints::Time{}+std::chrono::hours(300);
    check(!estimate.observe(0,11,1000000,point(0,0),start),"NORAD zero accepted");
    check(!estimate.observe(25544,0,1000000,point(0,0),start),"Missing sender accepted");
    check(!estimate.observe(25544,11,1000000,point(91,0),start),"Invalid latitude accepted");
    check(!estimate.observe(25544,11,1000000,point(0,0,10),start),"Impossible LEO altitude accepted");
    accepted_caps(estimate,{point(15,179),point(0,164),point(-15,179),point(0,-166)},start);
    check(!estimate.observe(25544,100,1000000,point(10,0),start+std::chrono::seconds(120)),
          "One station changed the geometry twice in a single FT slot");
    check(estimate.observe(65535,101,1002000,point(5,179),start+std::chrono::seconds(15)),
          "A late decoded frame was rejected despite remaining inside the retention interval");
    check(estimate.estimate(start+std::chrono::seconds(91)).has_value(),
          "Out-of-order reception removed newer orbit footprints");
    check(!estimate.estimate(start+std::chrono::minutes(16)),"Stale reception evidence stayed usable");
}
void one_sender_and_future_only() {
    FtFootprints single;
    const auto start=FtFootprints::Time{}+std::chrono::hours(400);
    const std::array points{point(0,-3),point(0,-1),point(0,1),point(0,3)};
    for(unsigned i=0;i<points.size();++i)
        check(single.observe(25544,11,2000000+7500*i,points[i],start+std::chrono::seconds(30*i)),
              "Single-caller geometry sample rejected");
    check(!single.estimate(start+std::chrono::seconds(91)),"One transmitter supplied a community estimate");

    FtFootprints future;
    accepted_caps(future,{point(15,179),point(0,164),point(-15,179),point(0,-166)},start);
    check(!future.estimate(start-std::chrono::seconds(1)),"Future-only observations supplied a position");
}
void ordinary_candidate_has_priority() {
    FtFootprints estimate;
    const auto start=FtFootprints::Time{}+std::chrono::hours(500);
    const std::array points{point(0,-4),point(0,-2),point(0,0),point(0,2),point(0,4),point(1,0)};
    for(unsigned i=0;i<points.size();++i)
        check(estimate.observe(25544,100+i%3,3000000+7500*i,points[i],
              start+std::chrono::seconds(30*i),i<3),"Compatible footprint was rejected");
    const auto ordinary=estimate.estimate(start+std::chrono::seconds(151));
    check(ordinary&&ordinary->senders==3&&!ordinary->catalog_supported,
          "A qualified all-traffic region was replaced by a smaller catalog subset");
}
void catalog_is_fallback_after_combined_caps_fail() {
    FtFootprints estimate;
    const auto start=FtFootprints::Time{}+std::chrono::hours(600);
    const std::array matched{point(0,-3),point(0,-1),point(0,1),point(0,3)};
    for(unsigned i=0;i<matched.size();++i)
        check(estimate.observe(25544,100+i%2,4000000+7500*i,matched[i],
              start+std::chrono::seconds(30*i),true),"Catalog-supported footprint was rejected");
    check(estimate.observe(25544,300,4030000,point(0,120),start+std::chrono::seconds(120)),
          "Ordinary conflicting footprint was rejected at intake");
    bool conflict=false;
    const auto fallback=estimate.estimate(start+std::chrono::seconds(121),&conflict);
    check(fallback&&fallback->catalog_supported&&fallback->senders==2&&!conflict,
          "A qualified catalog subset was not used after the combined caps failed");
    check(!estimate.estimate(start+std::chrono::minutes(17),&conflict)&&!conflict,
          "Expired fallback was retained or reported as a conflict");
}
}
int main() {
    try {
        multiple_satellite_enclosure_across_date_line();
        one_satellite_track_and_nested_caps();
        insufficient_or_impossible_geometry();
        duplicate_invalid_and_expired();
        one_sender_and_future_only();
        ordinary_candidate_has_priority();
        catalog_is_fallback_after_combined_caps_fail();
        std::cout<<"Conditional FT satellite footprint estimates passed\n";
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';return 1;
    }
}
