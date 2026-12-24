#include "../src/gui/legacy/console_rig.hpp"
#include "datapump/satellite/catalog.hpp"
#include "fixture_satellite_radio.hpp"
#include <iostream>
#include <stdexcept>

using namespace datapump;
using namespace datapump::gui;
using namespace std::chrono_literals;
namespace {
using F=ui::Field;
using Fake=satellite::fixture::FakeRadio;
using Bytes=Fake::Bytes;
void check(bool ok,const std::string& what) {if(!ok)throw std::runtime_error(what);}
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
    for(const auto& side:{"AM","FM"}) {
        mode=side;owner.invalidate();poll();poll(.4);
        until([&]{return owner.configure(rx,false);});
        check(!owner.can_send()&&!owner.configure(tx,true),"receive-only mode admitted data TX");
        check(status.find("PO ")==status.npos,"previous send meters crossed a radio profile change");
        std::lock_guard hold(unit->mutex);
        check(unit->mode[0][0]==(mode=="AM"?2:5)&&!unit->mode[0][1],"wrong AM/FM mode");
    }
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
        check(unit->mode[0]==Bytes{1,1,1}&&unit->receive_dsp[0x12]==3,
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
        check(unit->receive_dsp[0x12]==1,"ordinary scan inherited a time receiver's AGC");
    }
    owner.scan_finish();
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
    try {exercise();scan_exercise();std::cout<<"Legacy fixed radio checks passed\n";}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
