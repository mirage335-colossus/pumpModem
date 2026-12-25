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
              std::string_view source="radio",unsigned hz=144174000) {
        using namespace legacy;
        const auto mode=relay?Mode::ft4:Mode::ft8;
        const auto t=slot*FtSlot::period(mode);
        now=origin+t+(relay?6s:14s);
        Frequency row{"FT","test",relay?145850000:hz,"USB",1500,mode,"",TimePreset::automatic,relay?44909:0};
        Detection hit{{mode,1500,1,false},"not a GNSS input"};
        hit.ft_start_utc=date+t+FtSlot::offset(mode)-milliseconds(ms);
        hit.sample_end=ftx_waveform_samples(mode);
        hit.ft_calibration=FtxCalibration{claim.station,0,40,-3,1,1500,0,claim.grid};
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
    check(out.status(s.now,false).find("Grid matches")!=std::string::npos,"preference invisible");
    const auto file=result.record(s.now,s.pair().wall_us/1000);
    check(file.size()<1024&&file.find("12668254")==file.npos&&file.find("not a GNSS input")==file.npos&&
        file.find("\"offset_ms\":40.0")!=file.npos,"export disclosed station or replaced measured time");
    // Explicitly matching, but incompatible, *independent* local and
    // timing groups. Even the six vs five imbalance cannot settle this.
    for(unsigned i=0;i<5;++i)s.feed(northeast[i],8+i/3,-600);
    const auto conflict=s.snapshot();
    check(conflict.conflict&&!conflict.phase&&!conflict.area&&!s.survey.region.estimate(s.now),
          "two viable catalog groups were resolved by station count");
    s.now+=16min;
    check(!s.snapshot().phase&&!s.snapshot().area,"catalog outlived live evidence");
}
void identities() {
    Scene s;
    for(unsigned i=0;i<6;++i)s.feed(southwest[i],i/3,300);
    // Fully copied labels can still form a plausible but false phase.
    check(s.snapshot().phase&&s.snapshot().phase->value==300,"unexpected authentication assumption");
    s.feed(southwest[5],1,-600);
    check(s.survey.disputes(s.now)==1&&s.snapshot().phase&&s.snapshot().phase->count==5,
          "same-slot identity collision favored the first frame");
    for(unsigned i=0;i<6;++i) {
        const auto id=southwest[i].station;
        s.feed({id,northeast[i%5].grid},2,300);
        check(!s.feed({id,0},3,300),"gridless report restored disputed identity");
    }
    check(!s.snapshot().phase&&!s.snapshot().area&&s.survey.disputes(s.now)==6&&
          !s.survey.frequency.count(),"early votes survived a contradiction");
    s.now+=15min;
    check(!s.survey.disputes(s.now)&&s.feed(southwest[0],65,30),"expired dispute did not clear");
    s.feed({southwest[0].station,10342},66,30);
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
    check(!s.feed(southwest[0],0,60,subpoint(70))&&!s.survey.time.count(),
          "implausible cataloged uplink supported a false relay");
    for(unsigned i=0;i<3;++i)s.feed(southwest[i],i*5,60,subpoint(-101.+4*i));
    const auto first=s.snapshot();
    check(first.area&&first.area->satellite&&first.area->catalog_supported&&first.phase&&
          first.phase->catalog_supported,"valid matched satellite path missing");
    s.feed({808,0},16,-300,subpoint(80));
    check(first.area==s.snapshot().area,"unmatched footprint invalidated supported satellite geometry");
    s.feed({southwest[0].station,10342},17,60,subpoint(-98));
    check(!s.snapshot().area,"withdrawn satellite identity retained a cached footprint");
}
}
int main() {
    try {catalog();preference();identities();relays();std::cout<<"FT historical locator checks passed\n";}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
