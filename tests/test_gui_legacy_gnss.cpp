#include "../src/gui/legacy/gnss.hpp"
#include "../src/gui/legacy/ft_scan.hpp"
#include <iostream>
#include <stdexcept>

using namespace datapump;
using namespace datapump::gui;
using namespace datapump::gui::legacy_ui;
using namespace std::chrono;

namespace {
constexpr auto start=steady_clock::time_point{hours(10)};
constexpr auto epoch=system_clock::time_point{seconds(1798070400)};
using Mode=legacy::Mode;
void check(bool ok,const char* why) {if(!ok)throw std::runtime_error(why);}
legacy::TimeCorrection pair_at(steady_clock::time_point now) {
    return {0,now,duration_cast<microseconds>((epoch+(now-start)).time_since_epoch()).count()};
}
bool feed(FtSurvey& survey,unsigned station,int slot,int offset_ms,unsigned dial,
          unsigned grid=0,std::optional<satellite::Position> relay={},bool history=false) {
    const auto mode=relay?Mode::ft4:Mode::ft8;
    const auto age=seconds(relay?6:14);
    const auto elapsed=slot*legacy::FtSlot::period(mode);
    const auto now=start+elapsed+age;
    const legacy::Frequency row{"FT","test",dial,"USB",1500,mode,"",legacy::TimePreset::automatic,relay?44909:0};
    legacy::Detection d{{mode,1500,1,history},"NEVER_EXPORT_THIS"};
    d.ft_start_utc=epoch+elapsed+legacy::FtSlot::offset(mode)-milliseconds(offset_ms);
    d.sample_end=legacy::ftx_waveform_samples(mode);
    d.ft_calibration=legacy::FtxCalibration{station,0,40,-3,1,1500,0,static_cast<std::uint16_t>(grid)};
    return survey.observe(d,row,"SERIAL_PRIVATE",0.,now,pair_at(now),
                          relay?std::optional{relay->range_rate_km_s}:std::nullopt,relay);
}
std::string last;
unsigned attempts=0;
bool fail=false;
bool save(std::string_view r) noexcept {
    ++attempts;
    if(fail)return false;
    last=r;return true;
}
void timing_and_export() {
    FtSurvey survey;
    CommunityGnss out(save);
    auto update=[&](int t,bool enabled=true) {
        auto now=start+seconds(t);
        out.update(survey,now,pair_at(now),enabled);
    };
    update(0);
    check(!attempts,"No evidence overwrote a previous file");
    check(!feed(survey,100,0,80,14074000,12345,{},true),"History supplied a GNSS observation");
    for(unsigned i=0;i<4;++i)
        check(feed(survey,100+i,i/2,i==3?600:80,14074000,12345+i),"Missing timing input");
    update(30,false);
    check(!attempts&&out.snapshot().phase&&!out.snapshot().area,"Opt-out wrote data or HF provided a receiver fix");
    check(survey.time.toggle("ft-4"),"Could not manually select a timing outlier");
    update(30);
    check(attempts==1&&last.size()<1024&&last.ends_with("}\n")&&
          last.find("\"position\":null")!=last.npos&&last.find("\"offset_ms\":80.0")!=last.npos&&
          last.find("\"host_plus_offset_unix_ms\":1798070430080")!=last.npos&&
          last.find("\"senders\":3")!=last.npos&&last.find("NEVER_EXPORT")==last.npos&&
          last.find("PRIVATE")==last.npos,"Invalid output, wrong slot sign or manual timing affected GNSS");
    update(31);
    check(attempts==1,"Unchanged evidence rewrote the file");
    auto step=pair_at(start+32s);step.wall_us+=1000000;
    out.update(survey,start+32s,step,true);
    check(attempts==2&&last.find("\"ft_slot_time\":null")!=last.npos,"Clock step kept the old phase");
    update(33,false);
    check(attempts==2,"Disabled export kept writing");
    fail=true;update(34);update(35);
    check(attempts==3&&out.status(start+35s,false).find("failed")!=last.npos,"Write retry was unbounded or silent");
    fail=false;update(45);
    check(attempts==4&&last.find("\"offset_ms\":80.0")!=last.npos,"Write did not recover");
    update(950);update(960);
    check(attempts==5&&last.find("\"ft_slot_time\":null")!=last.npos,"Expired time persisted or rewrote repeatedly");
}
void local_and_relay() {
    FtSurvey survey;
    // Adjacent cells in two rows in EM. A satellite sender's locator
    // must never count as the missing fifth terrestrial grid report.
    constexpr unsigned grids[]={8401,8402,8411,8412,8401,8402};
    for(unsigned i=0;i<4;++i)
        check(feed(survey,201+i,i/2,30+10*(i%2),144174000,grids[i]),"Missing local input");
    check(feed(survey,901,5,30,145850000,8401,satellite::Position{0,0,600,0,60,680,2}),
          "Missing satellite input");
    auto now=start+50s;
    check(!CommunityGnss::measure(survey,now,pair_at(now)).area,"One relay grid supplied a local position");
    for(unsigned i=4;i<6;++i)check(feed(survey,201+i,3,30,432174000,grids[i]),"Missing UHF input");
    now=start+60s;
    CommunityGnss out(save);
    out.update(survey,now,pair_at(now),true);
    const auto site=out.snapshot().station(now);
    check(site&&site->radius_miles==250&&out.snapshot().area->senders==6&&
          last.find("local_vhf_uhf")!=last.npos&&last.find("\"radius_miles\":200")!=last.npos,
          "VHF station area or conservative map radius missing");
    check(!out.snapshot().station(now+15min),"Stale position was still applicable");
    survey.clear();
    out.update(survey,now,pair_at(now),true);
    check(!out.snapshot().station(now)&&last.find("\"position\":null")!=last.npos,"Clear kept a GNSS position");
    for(unsigned i=0;i<3;++i)
        check(feed(survey,501+i,8*i,70,145850000,8401+i,
            satellite::Position{0,-4.+4*i,600,0,60,680,2}),"Missing FT4 track");
    now=start+130s;
    out.update(survey,now,pair_at(now),true);
    check(out.snapshot().area&&out.snapshot().area->satellite&&!out.snapshot().station(now)&&
          last.find("ft4_visibility")!=last.npos&&last.find("\"latitude_deg\":0.00")!=last.npos,
          "Broad visibility area was discarded, confused with remote grids or understated for maps");
    for(unsigned i=0;i<6;++i)
        check(feed(survey,601+i,10+i/2,30,144174000,grids[i]),"Missing conflicting local inputs");
    now=start+200s;
    const auto conflict=CommunityGnss::measure(survey,now,pair_at(now));
    check(conflict.conflict&&!conflict.area&&!conflict.station(now),"Conflicting regions were averaged into a fix");
}
}
int main() {
    try {timing_and_export();local_and_relay();std::cout<<"Community GNSS estimates and export passed\n";}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
