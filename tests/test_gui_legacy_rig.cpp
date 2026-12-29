#include "../src/gui/legacy/console_rig.hpp"
#include "../src/gui/legacy/ft_region.hpp"
#include "../src/gui/legacy/ft_activity.hpp"
#include "datapump/satellite/catalog.hpp"
#include "fixture_satellite_radio.hpp"
#include <iostream>
#include <cmath>
#include <limits>
#include <numbers>
#include <random>
#include <span>
#include <stdexcept>
#include <vector>

using namespace datapump;
using namespace datapump::gui;
using namespace std::chrono_literals;
namespace {
using F=ui::Field;
using Fake=satellite::fixture::FakeRadio;
using Bytes=Fake::Bytes;
void check(bool ok,const std::string& what) {if(!ok)throw std::runtime_error(what);}
std::uint16_t grid4(unsigned lon_field,unsigned lat_field,unsigned lon_square,unsigned lat_square) {
    return static_cast<std::uint16_t>((((lon_field*18+lat_field)*10+lon_square)*10+lat_square)+1);
}
void region_exercise() {
    using namespace std::chrono;
    legacy_ui::FtRegion region;
    const auto now=steady_clock::time_point{}+hours(1);
    // Nearby EM10/11/20/21 reports with one remote FN42 outlier. Each
    // sender contributes two independently timed frames, but remains one vote.
    for(unsigned slot=1;slot<=2;++slot)for(unsigned i=0;i<5;++i) {
        const auto gl=grid4(4,12,i%2,i/2);
        region.observe(100+i,gl,144174000,15000*slot,now+seconds(slot-1));
    }
    region.observe(999,grid4(6,13,4,2),144174000,30000,now+seconds(1));
    auto estimate=region.estimate(now+seconds(2));
    check(estimate&&estimate->local&&!estimate->corroborated&&estimate->senders==5&&estimate->radius_miles>=200&&
          std::abs(estimate->site.latitude_deg-31.5)<2&&
          std::abs(estimate->site.longitude_deg+97.)<3,
          "Diverse nearby VHF reports did not yield a conservative local search region");
    for(unsigned i=0;i<4;++i)
        region.observe(600+i,grid4(4,12,i%2,i/2),432174000,45000,now+seconds(2));
    estimate=region.estimate(now+seconds(3));
    check(estimate&&estimate->corroborated,"Independent local reports on 2 m and 70 cm did not corroborate");
    // One crowded HF channel should not evict every VHF/UHF vote before
    // the scan can use them together to recover from a mistaken location.
    for(unsigned i=0;i<100;++i)
        region.observe(2000+i,grid4(8,10,1,2),14074000,60000,now+seconds(4));
    estimate=region.estimate(now+seconds(5));
    check(estimate&&estimate->corroborated&&estimate->senders==9,
          "Busy HF traffic erased recent local geographic evidence");
    for(unsigned i=0;i<4;++i)
        region.observe(3000+i,grid4(6,13,3,2),432174000,75000,now+seconds(6));
    estimate=region.estimate(now+seconds(7));
    check(estimate&&!estimate->corroborated,"Competing local reports failed to withdraw corroboration");
    for(unsigned i=0;i<5;++i)
        region.observe(100+i,grid4(4,12,i%2,i/2),144174000,60000,now+minutes(14));
    check(!region.estimate(now+minutes(15)+seconds(4)),"One new slot renewed stale slot diversity");
    region.clear();
    for(unsigned i=0;i<5;++i)
        region.observe(200+i,grid4(4,12,i%2,i/2),144174000,15000,now);
    check(!region.estimate(now+seconds(1)),"One FT slot established a local region");
    region.observe(200,grid4(4,12,0,0),144174000,15000,now+seconds(1));
    check(!region.estimate(now+seconds(2)),"Repeated sender/slot supplied independent VHF region evidence");
    region.clear();
    for(unsigned slot=1;slot<=3;++slot)for(unsigned i=0;i<12;++i) {
        const auto gl=grid4(4,12,i%4,i/4%3);
        const std::uint64_t dial=i%3==0?3573000:i%3==1?7074000:14074000;
        region.observe(300+i,gl,dial,15000*slot,now+seconds(slot-1));
    }
    estimate=region.estimate(now+seconds(2));
    check(estimate&&!estimate->local&&estimate->radius_miles>=1000,
          "HF propagation-shaped station reports were promoted to a local site");
    check(!region.estimate(now+minutes(16)),"Expired FT reports remained a location estimate");
    region.clear();
    for(unsigned i=0;i<12;++i)
        region.observe(100+i,grid4(4,12,i%4,i/4),14074000,15000*(1+i%3),now);
    region.observe(400,grid4(9,9,0,0),7074000,15000,now);
    region.observe(401,grid4(16,4,0,0),3573000,15000,now);
    check(!region.estimate(now),"Remote HF outliers supplied missing band diversity");
    region.clear();
    region.observe(1,0,144174000,15000,now);
    region.observe(2,32401,144174000,30000,now);
    region.observe(3,grid4(4,12,0,0),14074000,45000,now);
    check(!region.estimate(now+seconds(1)),"Invalid or unsupported FT grid entered location evidence");
    region.clear();
    // Longitudes across the dateline average through the short arc.
    for(unsigned slot=1;slot<=2;++slot)for(unsigned i=0;i<5;++i) {
        const auto gl=grid4(i%2?17:0,9,i%2?9:0,i/2);
        region.observe(500+i,gl,144174000,15000*slot,now+seconds(slot-1));
    }
    estimate=region.estimate(now+seconds(2));
    check(estimate&&std::abs(estimate->site.longitude_deg)>160,
          "Longitude wrap produced a region across the world");
}
void ft_activity_exercise() {
    constexpr unsigned rate=8000;
    std::mt19937 generator(0x41f7u);
    std::uniform_real_distribution<float> noise(-.025f,.025f);
    const auto background=[&] {
        std::vector<float> pcm(4096);
        for(auto& sample:pcm)sample=noise(generator);
        return pcm;
    };
    auto quiet=background();
    unsigned extra_visits=0;
    for(unsigned i=0;i<256;++i)extra_visits+=legacy_ui::ft_activity(background());
    std::cout<<"FT activity hints on synthetic noise: "<<extra_visits<<"/256\n";
    check(extra_visits<=2,"Too many activity hints on synthetic noise");
    check(!legacy_ui::ft_activity(quiet),"Broadband noise was treated as FT activity");
    check(!legacy_ui::ft_activity(std::span<const float>(quiet).first(4095)),
          "Short history was treated as a complete quick activity survey");
    const auto fsk=[&](unsigned symbol_samples,unsigned tones,double spacing) {
        auto pcm=background();
        double phase=0;
        for(std::size_t i=0;i<pcm.size();++i) {
            const auto symbol=static_cast<unsigned>(i/symbol_samples);
            const double hz=900.+spacing*((symbol*5+symbol/3)%tones);
            pcm[i]+=.010f*static_cast<float>(std::sin(phase));
            phase=std::remainder(phase+2*std::numbers::pi*hz/rate,2*std::numbers::pi);
        }
        return pcm;
    };
    auto ft4=fsk(384,4,double(rate)/384);
    auto ft8=fsk(1280,8,6.25);
    check(legacy_ui::ft_activity(ft4),"Weak changing FT4 tones were missed by the activity screen");
    check(legacy_ui::ft_activity(ft8),"Weak FT8 tones were missed by the activity screen");
    check(!legacy_ui::ft_activity(fsk(1280,1,0.)),"Stationary carrier got preferential FT visits");
    auto transient=background();
    for(unsigned i=0;i<1024;++i)transient[1400+i]+=.5f*static_cast<float>(
        std::sin(2*std::numbers::pi*1120.*i/rate));
    check(!legacy_ui::ft_activity(transient),"One brief narrowband transient looked like persistent FT activity");
    auto impulse=background();impulse[2190]=1000.f;
    check(!legacy_ui::ft_activity(impulse),"One corrupt sample created persistent FT activity");
    auto invalid=background();invalid[1059]=std::numeric_limits<float>::quiet_NaN();
    check(!legacy_ui::ft_activity(invalid),"Nonfinite audio entered the activity decision");
}
void exercise() {
    auto unit=std::make_shared<Fake>();
    const auto original_power=unit->power;
    auto radio=std::make_shared<satellite::Monitor>([unit] {
        return std::make_unique<satellite::fixture::LocalRadio>(unit);
    });
    matrix_ui::Ic7100Usb usb;
    unsigned scans=0,mixer_reads=0;
    bool muted=false;
    std::string previous;
    matrix_ui::SatelliteHardware station{radio,
        [&](std::string_view,std::string_view serial) {
            ++scans;previous=serial;
            return usb;
        },
        [&](const auto& device) {
            ++mixer_reads;
            check(device==usb,"mixer must belong to the same station");
            return matrix_ui::Ic7100Playback{"paired PCM",muted};
        }};
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields;
    auto field=[&](F f)->auto& {return fields[static_cast<std::size_t>(f)];};
    legacy_ui::ConsoleRig owner(fields,station);
    auto& dial=field(F::legacy_dial).text;
    auto& mode=field(F::legacy_sideband).selected;
    auto& status=field(F::legacy_rig_status).text;
    double utc=1;
    auto poll=[&](double dt=.02,bool sending=false){return owner.poll(utc+=dt,sending);};
    auto until=[&](auto good) {
        const auto deadline=std::chrono::steady_clock::now()+4s;
        while(!good()) {
            poll();
            if(std::chrono::steady_clock::now()>deadline)throw std::runtime_error("Console timeout · "+status);
            std::this_thread::sleep_for(10ms);
        }
    };
    legacy::Settings rx;
    owner.show(true);
    check(!owner.direct()&&!poll()&&!scans&&!owner.select("net"),"manual default must have no hardware side effects");
    dial="0";mode="USB";
    check(owner.select("usb")&&owner.direct(),"manual to USB control");
    poll();
    check(!owner.can_send()&&!owner.configure(rx,false)&&!scans,"no old audio for an unset dial");
    field(F::legacy_time_preset).selected="vlf";
    dial="19500";owner.invalidate();poll();poll(.4);
    check(!scans&&!owner.can_send()&&status.find("Below IC-7100")!=status.npos,
          "A below-range time preset reached the radio");
    field(F::legacy_time_preset).selected="auto";
    // The nominal VHF band edge is not a hardware limit on a modified radio.
    dial="143999999";owner.invalidate();poll();
    check(!scans&&!owner.can_send(),"incomplete input immediately tuned");
    poll(.4);
    check(scans&&!owner.configure(rx,false)&&!owner.can_send(),"unplugged USB used another audio interface");
    usb={"/dev/ttyUSB0","hw:CARD=TEST,DEV=0","station","1",{}};
    poll(1.1);until([&]{return owner.can_send();});
    check(owner.configure(rx,false)&&rx.exclusive&&rx.device==usb.pcm&&!rx.playback_ready&&
          rx.minimum_hardware_rate==48000,"paired Console capture");
    {
        std::lock_guard hold(unit->mutex);
        check(unit->frequency[0]==Bytes{0x99,0x99,0x99,0x43,1}&&unit->mode[0]==Bytes{1,1,1}&&
              !unit->split&&!unit->keyed,"USB-D simplex dial must exactly equal RF Shift");
    }
    legacy::Settings stale;
    check(owner.configure(stale,true),"prepare original dial");
    dial="144000055";owner.invalidate();
    check(!owner.can_send()&&!stale.playback_ready({})&&!unit->key_entered,"old callback survived dial edit");
    stale.playback_finish();
    poll();poll(.1);
    {std::lock_guard hold(unit->mutex);check(unit->frequency[0][0]==0x99,"tuned while typing");}
    poll(.4);until([&]{return owner.can_send();});
    {
        std::lock_guard hold(unit->mutex);
        check(unit->frequency[0]==Bytes{0x55,0,0,0x44,1},"small dial step reported ready before readback");
        unit->keyed=1;unit->held_ptt=true;
    }
    until([&]{return radio->physical_ptt();});
    mode="LSB";owner.invalidate();poll();poll(.4);
    check(!owner.can_send(),"manual PTT must prevent arming");
    {
        std::lock_guard hold(unit->mutex);
        check(unit->keyed&&unit->mode[0]==Bytes{1,1,1},"manual PTT displaced by a mode change");
        unit->held_ptt=false;unit->keyed=0;
    }
    until([&]{return owner.can_send();});
    {std::lock_guard hold(unit->mutex);check(unit->mode[0]==Bytes{0,1,1},"LSB-D missing after PTT release");}
    legacy::Settings tx;
    check(owner.configure(tx,true)&&tx.device==usb.pcm&&tx.exclusive&&!tx.mono&&
          tx.channel_mode==audio::ChannelMode::stereo,"paired Console playback");
    muted=true;bool refused=false;
    try {tx.playback_ready({});}catch(const std::runtime_error&){refused=true;}
    tx.playback_finish();muted=false;
    check(refused&&!unit->key_entered,"muted USB playback keyed PTT");
    poll();poll();
    check(mixer_reads==1&&status.find("USB muted")!=status.npos&&
          field(F::legacy_rig_status).text_tone==ui::TextTone::alert,"missing mute report or repeated mixer polls");
    // Simulate a stalled UI over a complete receive-only retry, with
    // unchanged USB port, serial, device generation, mode and dial.
    check(owner.configure(tx,true),"prepare same-device recovery check");
    const auto epoch=radio->connection_epoch();
    unit->throw_vox=true;
    const auto deadline=std::chrono::steady_clock::now()+5s;
    while(radio->connection_epoch()==epoch||!radio->tuned(satellite::catalog().size()+1)) {
        if(std::chrono::steady_clock::now()>deadline)
            throw std::runtime_error("fixed dial did not recover without GUI · "+radio->status());
        std::this_thread::sleep_for(10ms);
    }
    check(!owner.can_send()&&!tx.playback_ready({})&&!unit->key_entered,"TX survived a lost radio session");
    tx.playback_finish();
    check(poll(1.2),"same-device reconnect must end previous capture");
    until([&]{return owner.can_send();});
    check(status.find("muted")==status.npos,"retained a stale USB warning");
    check(owner.configure(tx,true),"prepare USB generation check");
    std::array<Bytes,2> new_frequency,new_mode;
    {
        std::lock_guard hold(unit->mutex);
        new_frequency=unit->frequency;new_mode=unit->mode;
    }
    usb={"/dev/ttyUSB2","hw:CARD=TEST2,DEV=0","station","2",{}};
    check(!tx.playback_ready({})&&!unit->key_entered,"keyed a replacement USB endpoint");
    tx.playback_finish();
    check(poll(1.2),"changed USB identity must end previous capture");
    until([&]{return owner.can_send();});
    check(previous=="station"&&owner.configure(rx,false)&&rx.device==usb.pcm,"hotplug did not follow the same station");
    {
        std::lock_guard hold(unit->mutex);
        unit->unsupported_po=unit->unsupported_alc=true;
    }
    check(owner.configure(tx,true)&&tx.playback_ready({})&&tx.playback_heartbeat(),"explicit Console PTT failed");
    tx.playback_finish();
    poll();
    check(status.find("LSB-D 144000055 Hz")!=status.npos&&status.find("PO — ALC —")!=status.npos&&
          field(F::legacy_rig_status).text_tone==ui::TextTone::normal,"unmeasured peaks reported as zero");
    {
        std::lock_guard hold(unit->mutex);
        unit->unsupported_po=unit->unsupported_alc=false;
    }
    auto measured_send=[&] {
        check(owner.configure(tx,true)&&tx.playback_ready({}),"metered Console PTT failed");
        until([&]{return radio->meter_peaks().forward.has_value();});
        tx.playback_finish();
        const auto reads=mixer_reads;
        poll();poll();
        check(mixer_reads==reads,"meter feedback polled the mixer");
    };
    measured_send();
    check(status.find("PO 0! ALC 38 raw")!=status.npos&&field(F::legacy_rig_status).text_tone==ui::TextTone::caution,
          "zero indicated PO with active ALC should prompt a check");
    {
        std::lock_guard hold(unit->mutex);
        unit->po_meter={0,0x21};
        unit->unsupported_alc=true;
    }
    measured_send();
    check(status.find("PO 21 ALC — raw")!=status.npos&&field(F::legacy_rig_status).text_tone==ui::TextTone::normal,
          "positive PO with unmeasured ALC inherited an earlier warning or reading");
    {
        std::lock_guard hold(unit->mutex);
        check(unit->key_entered&&!unit->keyed&&!unit->split,"Console PTT cleanup");
        check(unit->power==original_power,"Console must never change operator RF power");
        for(const auto& cmd:unit->commands)
            check(cmd.size()!=4||cmd[0]!=0x14||cmd[1]!=0x0a,"Console issued a power write");
    }
    const auto now=[] {return std::chrono::duration<double>(
        std::chrono::system_clock::now().time_since_epoch()).count();};
    owner.receive_path(satellite::ReceivePath::wide_if);
    check(!owner.can_send()&&owner.radio_audio(true).empty(),"old AF codec exposed during IF handoff");
    dial="14074000";
    for(const bool lsb:{false,true}) {
        mode=lsb?"LSB":"USB";
        owner.invalidate();poll();poll(.4);
        until([&]{return owner.can_send();});
        check(owner.configure(rx,false)&&rx.satellite_if&&rx.if_offsets==std::vector<int>{0,-6000,-3000,3000,6000}&&
              owner.if_dial()==(lsb?14073100:14076800)&&owner.operator_audio_tx(),
              "Console IF did not supply the selected channel and both shoulders");
        until([&]{return rx.satellite_if(now()).has_value();});
        const auto segment=rx.satellite_if(now());
        check(segment&&segment->satellite_if&&segment->if_lsb==lsb&&segment->rate_hz_s==0&&
              segment->offset_hz==(lsb?900:-2800),"Console virtual IF dial, direction or timing mismatch");
        {
            std::lock_guard hold(unit->mutex);
            check(unit->mode[0]==Bytes{5,0,1}&&unit->if_output&&unit->split==1&&
                  unit->mode[1]==(lsb?Bytes{0,1,1}:Bytes{1,1,1})&&
                  unit->frequency[0]==(lsb?Bytes{0,0x31,0x07,0x14,0}:Bytes{0,0x68,0x07,0x14,0})&&
                  unit->frequency[1]==Bytes{0,0x40,0x07,0x14,0}&&!unit->keyed&&unit->power==original_power,
                  "Console IF altered the DATA transmit dial, sideband or power");
        }
        check(owner.configure(tx,true)&&!tx.satellite_if&&tx.playback_ready({})&&!rx.satellite_if(now()),
              "Console IF failed to key explicit DATA playback or admitted keyed RX");
        tx.playback_finish();
        check(rx.satellite_if(now()).has_value(),"Console IF did not resume after playback");
        if(!lsb) {
            {
                std::lock_guard hold(unit->mutex);
                unit->keyed=1;unit->held_ptt=true;
            }
            until([&]{return radio->physical_ptt();});
            check(!owner.can_send()&&owner.operator_audio_tx()&&owner.radio_audio(true)==usb.pcm&&
                  owner.if_dial()==14076800&&!rx.satellite_if(now()),
                  "Operator PTT lost the borrowed codec or exposed keyed IF samples");
            {
                std::lock_guard hold(unit->mutex);
                unit->held_ptt=false;unit->keyed=0;
            }
            until([&]{return owner.can_send()&&rx.satellite_if(now()).has_value();});
        }
    }
    const auto previous_if=rx.satellite_if;
    owner.receive_path(satellite::ReceivePath::automatic);
    check(owner.radio_audio(true).empty()&&!owner.if_dial(),"stale IF codec during AF handoff");
    until([&]{return owner.can_send();});
    check(!previous_if(now())&&owner.configure(rx,false)&&!rx.satellite_if&&rx.if_offsets.empty(),
          "stale IF callback survived Auto");
    {
        std::lock_guard hold(unit->mutex);
        check(!unit->if_output&&!unit->split&&unit->mode[0]==Bytes{0,1,1}&&
              unit->frequency[0]==Bytes{0,0x40,0x07,0x14,0},"Auto failed to restore simplex AF");
    }
    owner.receive_path(satellite::ReceivePath::wide_if);
    for(const auto& side:{"AM","FM"}) {
        mode=side;owner.invalidate();poll();poll(.4);
        until([&]{return owner.configure(rx,false);});
        check(!owner.can_send()&&!owner.configure(tx,true),"receive-only mode admitted data TX");
        check(status.find("PO ")==status.npos,"previous send meters crossed a radio profile change");
        std::lock_guard hold(unit->mutex);
        check(unit->mode[0][0]==(mode=="AM"?2:5)&&!unit->mode[0][1]&&!unit->if_output&&!rx.satellite_if,
              "Force WideIF captured voice as IF");
    }
    owner.receive_path(satellite::ReceivePath::automatic);
    dial="144000055x";owner.invalidate();poll();poll(.4);
    check(!owner.configure(rx,false)&&!owner.can_send(),"malformed RF Shift admitted");
    mode="USB";dial="14074000";owner.invalidate();poll();poll(.4);
    until([&]{return owner.can_send();});
    check(owner.configure(tx,true),"handoff preparation");
    owner.show(false);
    check(!tx.playback_ready({})&&!owner.direct(),"Console could key after leaving its page");
    tx.playback_finish();
    owner.show(true);
    until([&]{return owner.can_send();});
    owner.refresh(false);
    check(!owner.select("manual"),"disabled radio choice was changed");
    owner.refresh(true);
    check(owner.select("manual")&&!owner.direct()&&!owner.can_send(),"manual handoff");
    const auto calls=scans;poll(4);
    check(scans==calls,"manual mode still discovering USB");
    {
        std::lock_guard hold(unit->mutex);
        // Replug forfeits the first snapshot. The second was borrowed
        // during LSB operation, so it is the one restoration can use.
        check(unit->frequency==new_frequency&&unit->mode==new_mode&&unit->power==original_power,
              "restored the wrong USB generation");
    }
}
void scan_exercise() {
    auto unit=std::make_shared<Fake>();
    const auto original_power=unit->power;
    const auto original_b=unit->frequency[1];
    auto radio=std::make_shared<satellite::Monitor>([unit] {
        return std::make_unique<satellite::fixture::LocalRadio>(unit);
    });
    matrix_ui::Ic7100Usb usb{"/dev/ttyUSB0","hw:CARD=TEST,DEV=0","station","1",{}};
    std::string previous;
    matrix_ui::SatelliteHardware station{radio,
        [&](std::string_view,std::string_view serial) {previous=serial;return usb;},
        [](const auto&) {return matrix_ui::Ic7100Playback{"paired PCM",false};}};
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields;
    auto field=[&](F f)->auto& {return fields[static_cast<std::size_t>(f)];};
    legacy_ui::ConsoleRig owner(fields,station);
    field(F::legacy_dial).text="14074000";
    field(F::legacy_sideband).selected="USB";
    owner.show(true);
    double utc=1;
    auto poll=[&](double dt=.02) {return owner.poll(utc+=dt,false);};
    auto until=[&](auto good) {
        const auto deadline=std::chrono::steady_clock::now()+5s;
        while(!good()) {
            poll();
            if(std::chrono::steady_clock::now()>deadline)throw std::runtime_error("Scan timeout · "+field(F::legacy_rig_status).text);
            std::this_thread::sleep_for(10ms);
        }
    };
    legacy::Frequency usb_entry{"FT8","test",14074000,"USB",1500,legacy::Mode::ft8,{}};
    legacy::Frequency lsb_entry{"FT4","test",7047500,"LSB",1500,legacy::Mode::ft4,{}};
    const legacy::Frequency vlf{"Time","VLF",19500,"USB",1000,{},"",legacy::TimePreset::vlf};
    const legacy::Frequency lf{"Time","60 kHz",59000,"USB",1000,{},"",legacy::TimePreset::lf60};
    const legacy::Frequency am{"Time","5 MHz",5000000,"AM",100,{},"",legacy::TimePreset::wwv};
    legacy::Settings rx,tx;
    owner.receive_path(satellite::ReceivePath::wide_if);
    check(!owner.scan_prepare(vlf,"station")&&!owner.direct()&&unit->commands.empty(),
          "time scan touched the IC-7100 for a VLF preset");
    check(owner.scan_prepare(lf,"station")&&!owner.scan_tuned(),"time scan did not start receive-only tuning");
    until([&]{return owner.scan_tuned();});
    check(owner.radio_dial()=="59000"&&owner.radio_mode()=="USB"&&owner.configure(rx,false)&&
          rx.device==usb.pcm&&!owner.configure(tx,true)&&!owner.operator_audio_tx()&&
          field(F::legacy_rig_status).text.find("USB-D RX only 59000")!=std::string::npos,
          "LF scan did not pair receive-only USB-D");
    {
        std::lock_guard hold(unit->mutex);
        check(unit->mode[0]==Bytes{1,1,1}&&unit->receive_dsp[0x12]==3&&!unit->if_output&&!rx.satellite_if,
              "time scan did not select slow AGC for USB-D");
        unit->keyed=1;unit->held_ptt=true;
    }
    until([&]{return owner.scan_ptt();});
    check(owner.scan_prepare(am,"station")&&!owner.scan_tuned(),"time scan reused audio across profiles");
    poll();poll(.4);
    {
        std::lock_guard hold(unit->mutex);
        check(unit->keyed&&unit->mode[0]==Bytes{1,1,1},"time scan moved VFO under physical PTT");
        unit->held_ptt=false;unit->keyed=0;
    }
    until([&]{return owner.scan_tuned();});
    {
        std::lock_guard hold(unit->mutex);
        check(unit->mode[0]==Bytes{2,0,1}&&unit->receive_dsp[0x12]==3&&unit->power==original_power&&
              !unit->key_entered,"time scan omitted AM slow AGC or affected TX");
    }
    check(!owner.scan_prepare(vlf,"station")&&owner.radio_dial()=="5000000"&&
          !owner.configure(tx,true),"unsupported time preset disturbed the active AM scan");
    auto ordinary=lf;ordinary.group="FT8";ordinary.time_preset=legacy::TimePreset::automatic;
    check(owner.scan_prepare(lf,"station"),"could not return to LF");
    until([&]{return owner.scan_tuned();});
    check(owner.scan_prepare(ordinary,"station")&&!owner.scan_tuned(),
          "unchanged dial retained a previous time profile");
    until([&]{return owner.scan_tuned();});
    {
        std::lock_guard hold(unit->mutex);
        check(unit->receive_dsp[0x12]==1&&unit->if_output&&!unit->split&&unit->frequency[1]==original_b,
              "ordinary forced-IF scan inherited time AGC or changed the spare VFO");
    }
    owner.scan_finish();
    owner.receive_path(satellite::ReceivePath::automatic);
    check(!owner.direct()&&!owner.take_scan_warning(),"time scan did not restore cleanly");
    check(owner.scan_prepare(usb_entry,"station")&&owner.direct(),"manual scan did not acquire direct control");
    until([&]{return owner.scan_tuned();});
    check(owner.scan_serial()=="station"&&owner.configure(rx,false)&&rx.device==usb.pcm&&
          !owner.can_send()&&!owner.configure(tx,true),"scan did not pair RX only");
    check(field(F::legacy_rig).selected=="manual"&&field(F::legacy_dial).text=="14074000"&&
          field(F::legacy_sideband).selected=="USB","scan modified Console choices");
    {
        std::lock_guard hold(unit->mutex);
        unit->keyed=1;unit->held_ptt=true;
    }
    until([&]{return owner.scan_ptt();});
    check(owner.scan_prepare(lsb_entry,"station")&&!owner.scan_tuned(),"old scan remained ready after retune");
    poll(.4);poll();
    {
        std::lock_guard hold(unit->mutex);
        check(unit->keyed&&unit->mode[0]==Bytes{1,1,1},"scan retuned during physical PTT");
        unit->held_ptt=false;unit->keyed=0;
    }
    until([&]{return owner.scan_tuned();});
    {
        std::lock_guard hold(unit->mutex);
        check(unit->mode[0]==Bytes{0,1,1}&&unit->frequency[0]==Bytes{0,0x75,0x04,0x07,0}&&
              unit->frequency[1]==original_b&&unit->power==original_power&&!unit->split,
              "scan changed the wrong VFO or power");
        for(const auto& cmd:unit->commands)
            check(cmd.size()<2||!(cmd[0]==0x14&&cmd[1]==0x0a),"scan wrote RF power");
        check(!unit->key_entered,"scan keyed PTT");
    }
    usb={"/dev/ttyUSB1","hw:CARD=OTHER,DEV=0","other","2",{}};
    poll(1.2);
    check(!owner.scan_tuned()&&previous=="station"&&owner.scan_serial()=="station"&&
          !owner.configure(rx,false),"scan adopted a different radio");
    usb={"/dev/ttyUSB2","hw:CARD=TEST2,DEV=0","station","3",{}};
    poll(1.2);until([&]{return owner.scan_tuned();});
    check(owner.configure(rx,false)&&rx.device==usb.pcm,"scan did not recover the pinned radio");
    owner.scan_finish();
    check(owner.take_scan_warning()&&!owner.take_scan_warning(),"Scan lost the warning from USB disconnect");
    check(!owner.direct()&&!owner.scan_tuned()&&!owner.can_send()&&field(F::legacy_rig).selected=="manual",
          "scan finish did not return to manual");
    check(owner.scan_prepare(usb_entry,"station"),"restart scan");
    owner.show(false);
    check(!owner.direct()&&!owner.scan_tuned(),"leaving page retained scan ownership");
}
}
int main() {
    try {ft_activity_exercise();region_exercise();exercise();scan_exercise();std::cout<<"Legacy fixed radio checks passed\n";}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
