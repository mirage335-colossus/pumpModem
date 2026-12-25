#include "../src/gui/legacy/gnss.hpp"
#include "ft8/message.h"

#include <cstring>
#include <iostream>
#include <stdexcept>

using namespace datapump;
using namespace datapump::gui::legacy_ui;
using namespace std::chrono;

namespace {
void check(bool ok,const char* why) {if(!ok)throw std::runtime_error(why);}
void catalog() {
    const auto rows=ft_catalog();
    check(rows.size()>4000&&rows.size_bytes()<=1024*1024,"missing or excessive catalog");
    std::uint32_t last=0;
    for(const auto row:rows) {
        char call[14]{};
        check(row.station>last&&ftx_unpack_call28(row.station,call)&&
            pack_basecall(call,int(std::strlen(call)))+2063592+4194304==int(row.station),
            "catalog key does not round trip with native FT callsign encoding");
        last=row.station;
        check(FtRegion::center(row.grid).has_value(),"invalid locator");
        const auto vote=[&](int age,unsigned grid,bool ineligible=false) {
            return ft_agreement(row.station,grid,(row.day+age)*86400000LL,ineligible);
        };
        check(vote(0,row.grid)==FtAgreement::match&&vote(729,row.grid)==FtAgreement::match&&
              vote(-1,row.grid)==FtAgreement::neutral&&vote(730,row.grid)==FtAgreement::neutral&&
              vote(0,0)==FtAgreement::neutral&&vote(0,row.grid,true)==FtAgreement::neutral&&
              vote(0,row.grid%32400+1,true)==FtAgreement::neutral&&
              vote(0,row.grid%32400+1)==FtAgreement::conflict,"catalog age, grid or portable check");
    }
}

// Synthetic live frames. Only the station/grid pairs below come from the
// historical table. No actual movement or timing is attributed to a station.
struct Claim {std::uint32_t station;std::uint16_t grid;};
constexpr Claim southwest[]={{12668254,8411},{10295206,8411},{178395208,8412},
                             {10890124,8412},{12668098,8401},{158907199,8402}};
constexpr Claim northeast[]={{158629102,10342},{12587506,10342},{12589612,10332},
                             {10813228,10332},{10217176,10343}};
constexpr auto origin=steady_clock::time_point{hours(2)};
constexpr auto date=sys_days{year{2026}/12/24};
using Relay=std::optional<satellite::Position>;
struct Scene {
    FtSurvey survey;
    steady_clock::time_point now=origin;
    legacy::TimeCorrection pair() const {
        return {0,now,duration_cast<microseconds>(date.time_since_epoch()+now-origin).count()};
    }
    CommunityGnss::Snapshot snapshot() const {return CommunityGnss::measure(survey,now,pair());}
    bool feed(Claim claim,int slot,int ms,Relay relay={},bool mobile=false,
              std::string_view source="radio",unsigned hz=144174000,double ppm=-3.,double timing_samples=40.) {
        using namespace legacy;
        const auto mode=relay?Mode::ft4:Mode::ft8;
        const auto t=slot*FtSlot::period(mode);
        now=origin+t+(relay?6s:14s);
        Frequency row{"FT","test",relay?145850000:hz,"USB",1500,mode,"",TimePreset::automatic,relay?44909:0};
        Detection hit{{mode,1500,1,false},"not a GNSS input"};
        hit.ft_start_utc=date+t+FtSlot::offset(mode)-milliseconds(ms);
        hit.sample_end=ftx_waveform_samples(mode);
        hit.ft_calibration=FtxCalibration{claim.station,0,timing_samples,ppm,1,1500,0,claim.grid};
        hit.ft_calibration->catalog_ineligible=mobile;
        return survey.observe(hit,row,source,0.,now,pair(),relay?std::optional{0.}:std::nullopt,relay);
    }
};
void preference() {
    Scene s;
    for(unsigned i=0;i<6;++i)s.feed(southwest[i],i/3,40);
    for(unsigned i=0;i<36;++i)
        s.feed({200+i,northeast[i%5].grid},2+i/6,-600);
    const auto result=s.snapshot();
    check(result.phase&&result.phase->catalog_supported&&result.phase->count==6&&
          std::abs(result.phase->value-40)<.01,"unknown majority displaced matched phase");
    check(result.area&&result.area->catalog_supported&&result.area->senders==6&&
          result.area->site.longitude_deg< -95&&result.area->radius_miles>=200,
          "unknown majority displaced matched local cluster");
    const auto hint=s.survey.region.estimate(s.now);
    check(hint&&hint->site==result.area->site&&hint->local,"scanner region bypassed catalog preference");
    CommunityGnss out;
    out.update(s.survey,s.now,s.pair(),false);
    check(out.status(s.now,false).find("Catalog comparison used")!=std::string::npos,"preference invisible");
    const auto file=result.record(s.now,s.pair().wall_us/1000);
    check(file.size()<1024&&file.find("12668254")==file.npos&&file.find("not a GNSS input")==file.npos&&
        file.find("\"offset_ms\":40.0")!=file.npos,"export disclosed station or replaced measured time");
    // Two incompatible groups of matching calls disable the cross-check.
    // This must not veto either ordinary majority.
    for(unsigned i=0;i<5;++i)s.feed(northeast[i],8+i/3,-600);
    const auto conflict=s.snapshot();
    check(!conflict.conflict&&conflict.phase&&!conflict.phase->catalog_supported&&
          conflict.phase->value==-600&&conflict.area&&!conflict.area->catalog_supported&&
          conflict.area->site.longitude_deg> -85&&s.survey.region.estimate(s.now),
          "ambiguous comparison suppressed ordinary majorities");
    s.now+=16min;
    check(!s.snapshot().phase&&!s.snapshot().area,"catalog outlived live evidence");
}
void ordinary_first() {
    Scene s;
    for(unsigned i=0;i<6;++i)s.feed(southwest[i],i/3,40);
    for(unsigned i=0;i<8;++i)
        s.feed({300+i,southwest[i%6].grid},2+i/4,120,{},false,"radio",144174000,4.);
    const auto mixed=s.snapshot();
    const auto audio=s.survey.frequency.result();
    check(mixed.phase&&!mixed.phase->catalog_supported&&mixed.phase->count==14&&
          std::abs(mixed.phase->value-1200./14)<.01&&mixed.area&&mixed.area->senders==14&&
          !mixed.area->catalog_supported&&audio.count==14&&!audio.catalog_supported&&
          std::abs(audio.value-1.)<.001,"matching calls monopolized a compatible live fit");

    // About 770 km between centers. Both regions have a 200 mi radius,
    // leaving a small gap. Even disjoint majority groups deserve tolerance.
    s.survey.clear();
    for(unsigned i=0;i<6;++i)s.feed(southwest[i],i/3,40);
    for(unsigned i=0;i<10;++i)
        s.feed({400+i,std::uint16_t(southwest[i%6].grid+40)},2+i/5,-460,{},false,"radio",144174000,20.);
    const auto near=s.snapshot();
    check(near.area&&!near.area->catalog_supported&&near.area->senders==10&&
          near.area->site.longitude_deg> -92&&near.phase&&!near.phase->catalog_supported&&
          near.phase->value==-460&&!s.survey.frequency.result().catalog_supported,
          "a modest spatial gap or 500 ms separation overruled the ordinary estimate");

    // Neither a sparse comparison nor a substantially noisier one can
    // overrule a tighter live majority, even with large phase separation.
    for(unsigned n:{3u,6u}) {
        s.survey.clear();
        for(unsigned i=0;i<n;++i)s.feed(southwest[i],i%2,n==3?40:40+int(i)*15);
        for(unsigned i=0;i<10;++i)
            s.feed({500+i,northeast[i%5].grid},2+i/5,-600,{},false,"radio",144174000,40.);
        const auto live=s.snapshot();
        check(live.phase&&!live.phase->catalog_supported&&live.phase->value==-600&&live.area&&
              live.area->catalog_supported==(n==6)&&s.survey.frequency.result().catalog_supported==(n==6),
              "independent timing, location and scale confidence gates failed");
    }

    // Several matching callers spread thinly over too few slots
    // cannot take over. Corroborated multi-band live evidence wins too.
    s.survey.clear();
    for(unsigned i=0;i<6;++i)s.feed(southwest[i],i==5?1:0,40);
    for(unsigned i=0;i<10;++i)s.feed({600+i,northeast[i%5].grid},2+i/5,-600);
    const auto sparse=s.snapshot();
    check(sparse.phase&&!sparse.phase->catalog_supported&&sparse.area&&!sparse.area->catalog_supported,
          "one caller supplied all temporal corroboration for an override");
    s.survey.clear();
    for(unsigned i=0;i<6;++i)s.feed(southwest[i],i/3,40);
    for(unsigned i=0;i<24;++i)
        s.feed({700+i,northeast[i%5].grid},2+i/4,55,{},false,"radio",i<12?144174000:432174000);
    const auto broad=s.survey.region.estimate(s.now);
    check(broad&&broad->corroborated&&!broad->catalog_supported&&broad->senders==24,
          "a single-band comparison displaced a corroborated local region");

    s.survey.clear();
    for(unsigned i=0;i<6;++i)s.feed(southwest[i],i/3,40);
    for(unsigned i=0;i<6;++i)s.feed({600+i,northeast[i%5].grid},2+i/3,-600);
    const auto tie=s.snapshot();
    check(tie.area&&tie.area->catalog_supported&&tie.phase&&tie.phase->catalog_supported,
          "no fallback for disjoint tied groups");
    gui::ui::FieldState list;
    s.survey.time.publish(list);
    check(list.records.size()==6&&s.survey.time.toggle(list.records[0].id)&&
          s.survey.time.result().count==5&&s.snapshot().phase->count==6,
          "manual review disappeared or altered the independent GNSS solution");
}
void timing_uncertainty() {
    Scene s;
    auto coarse=[&](unsigned i,int ms) {
        return s.feed({1200+i,0},i/3,ms,{},false,"radio",7074000,-3.,1280.);
    };
    for(unsigned i=0;i<6;++i)coarse(i,i==5?-250:-80);
    auto phase=s.snapshot().phase;
    check(phase&&phase->count==5&&phase->value==-80&&phase->error==160,
          "uncertain timing fringe hid a usable majority");
    s.survey.clear();
    for(unsigned i=0;i<6;++i)coarse(i,i<3?-80:-280);
    check(!s.snapshot().phase&&!s.survey.time.result().count,"coarse outliers voted themselves a majority");

    // Both groups have 235 ms error allowances. Even a 600 ms gap
    // falls inside the combined guard, despite exceeding the 500 ms floor.
    s.survey.clear();
    for(unsigned i=0;i<6;++i)
        s.feed(southwest[i],i/3,i<3?115:-35,{},false,"radio",7074000,-3.,1280.);
    for(unsigned i=0;i<10;++i)
        s.feed({1300+i,0},2+i/5,i<5?-485:-635,{},false,"radio",7074000,-3.,1280.);
    phase=s.snapshot().phase;
    check(phase&&!phase->catalog_supported&&phase->count==10&&phase->value==-560&&phase->error==235,
          "fixed separation threshold ignored overlapping uncertainty allowances");
}
void independent_paths() {
    Scene s;
    for(unsigned i=0;i<6;++i)s.feed({900+i,southwest[i].grid},i/3,40);
    // An ordinary local majority remains usable even when the relay
    // reference is disjoint, or when that reference contradicts itself.
    for(bool conflicting:{false,true}) {
        s.survey.footprints.clear();
        for(int i=0;i<4;++i)
            s.survey.footprints.observe(44909,1000+i,10000+7500*i,
                {30,i==3?-100.:70.+i*4,600,0,60,680,0},origin+30s*i,i<3||conflicting);
        s.now=origin+95s;
        const auto r=s.snapshot();
        check(r.area&&!r.area->satellite&&!r.area->catalog_supported&&!r.conflict&&
              r.phase&&r.phase->count==6,"comparison-only relay vetoed independent position or timing");
    }
    // Conversely an uncontested live visibility area should survive a
    // pair of geographically incompatible matching terrestrial groups.
    s.survey.clear();
    for(unsigned i=0;i<5;++i)s.feed(southwest[i],i/3,30);
    for(unsigned i=0;i<5;++i)s.feed(northeast[i],2+i/3,30);
    for(int i=0;i<3;++i)
        s.survey.footprints.observe(44909,1100+i,10000+7500*i,
            {30,-102.+i*4,600,0,60,680,0},origin+35s*i);
    s.now=origin+80s;
    const auto r=s.snapshot();
    check(r.area&&r.area->satellite&&!r.conflict&&r.phase&&r.phase->count==10,
          "ambiguous terrestrial comparison vetoed ordinary visibility area");
}
void identities() {
    Scene s;
    for(unsigned i=0;i<6;++i)s.feed(southwest[i],i/3,300);
    // Fully copied labels can still form a plausible but false phase.
    check(s.snapshot().phase&&s.snapshot().phase->value==300,"unexpected authentication assumption");
    s.feed(southwest[5],1,-600);
    check(s.survey.disputes(s.now)==1&&s.snapshot().phase&&s.snapshot().phase->count==5,
          "same-slot identity collision favored the first frame");
    check(!s.feed({southwest[5].station,0},2,300),"a timing collision immediately regained a vote");
    for(unsigned i=0;i<5;++i) {
        const auto id=southwest[i].station;
        check(s.feed({id,northeast[i].grid},3+i/3,300),"live relocation was quarantined");
    }
    for(unsigned i=0;i<5;++i)
        check(s.feed({southwest[i].station,0},5,300),"gridless report excluded after relocation");
    const auto moved=s.snapshot();
    check(moved.phase&&moved.phase->count==5&&moved.area&&!moved.area->catalog_supported&&
          moved.area->site.longitude_deg> -85&&s.survey.disputes(s.now)==1&&s.survey.frequency.count()==5,
          "catalog overruled live relocation or retained old evidence");
    s.now+=15min;
    check(!s.survey.disputes(s.now)&&s.feed(southwest[0],65,30),"expired dispute did not clear");
    s.feed(southwest[0],65,-600);
    check(s.survey.disputes(s.now)==1,"second timing collision not recorded");
    check(s.feed(southwest[0],67,30,{},false,"other")&&!s.survey.disputes(s.now),
          "dispute crossed receiver identities");
    s.survey.clear();
    for(unsigned i=0;i<6;++i)s.feed({southwest[i].station,northeast[i%5].grid},i/3,80,{},true);
    const auto portable=s.snapshot();
    check(portable.phase&&!portable.phase->catalog_supported&&portable.area&&
          !portable.area->catalog_supported&&!s.survey.disputes(s.now),"portable used home location");
    s.survey.clear();
    for(unsigned i=0;i<6;++i)s.feed({southwest[i].station,0},i/3,-40);
    check(s.snapshot().phase&&!s.snapshot().phase->catalog_supported&&!s.snapshot().area,
          "lookup supplied missing live grid");
    s.survey.clear();
    for(unsigned i=0;i<6;++i)s.feed(southwest[i],0,50);
    check(!s.snapshot().area&&!s.snapshot().phase,"one slot bypassed quorum");
    for(unsigned i=0;i<6;++i)s.feed({southwest[i].station,0},1,50);
    check(s.snapshot().phase&&!s.snapshot().phase->catalog_supported,
          "ordinary gridless follow-up was lost or promoted");
    for(unsigned i=0;i<6;++i)s.feed(southwest[i],2,50);
    for(unsigned i=0;i<6;++i)s.feed({southwest[i].station,0},3,-900);
    check(s.snapshot().phase&&s.snapshot().phase->catalog_supported&&s.snapshot().phase->value==50,
          "gridless frames contaminated matched slot phase");
    s.survey.clear();
    for(unsigned i=0;i<6;++i)s.feed(southwest[i],i/3,50,{},false,"radio",14074000);
    check(s.snapshot().phase&&!s.snapshot().area,"HF was treated as a local position");
}
void relays() {
    Scene s;
    auto subpoint=[](double lon) {return satellite::Position{30,lon,600,0,60,680,0};};
    for(unsigned i=0;i<3;++i)s.feed(southwest[i],i*5,60,subpoint(70.+4*i));
    s.feed({808,0},16,-300,subpoint(-98));
    check(!s.snapshot().area&&s.snapshot().phase&&!s.snapshot().phase->catalog_supported,
          "impossible uplink strengthened comparison or suppressed ordinary timing");
    s.survey.clear();
    for(unsigned i=0;i<3;++i)s.feed(southwest[i],i*5,60,subpoint(-101.+4*i));
    const auto first=s.snapshot();
    check(first.area&&first.area->satellite&&!first.area->catalog_supported&&first.phase&&
          !first.phase->catalog_supported,"valid ordinary satellite path missing");
    s.feed({808,0},16,-300,subpoint(80));
    auto fallback=s.snapshot().area;
    check(fallback&&fallback->catalog_supported&&first.area->site==fallback->site,
          "infeasible all-cap intersection prevented supported satellite fallback");
    const auto before=s.now;
    s.feed(southwest[2],10,-600,subpoint(-93));
    s.now=before;
    check(!s.snapshot().area,"withdrawn satellite identity retained a cached footprint");
}
}
int main() {
    try {catalog();preference();ordinary_first();timing_uncertainty();independent_paths();identities();relays();std::cout<<"FT historical locator checks passed\n";}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
