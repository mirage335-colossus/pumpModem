#include "../src/gui/recovery/run.hpp"
#include "fixture_satellite_radio.hpp"
#include "datapump/audio.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/legacy/session.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace {
using namespace datapump;
using Fake=satellite::fixture::FakeRadio;
const auto rig=std::make_shared<Fake>();
const std::string codec="hw:CARD=RECOVERY_FIXTURE,DEV=0";
unsigned opens=0,frames=0,attempts=0;
bool gap=false,muted=false,underrun=false,discovery_probe=false,automatic_probe=false;
std::atomic<unsigned> changed_drive_reads=0;
bool change_drive=false;
std::stop_source* cancel=nullptr;
void check(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}
void rejects(const auto& call,std::string_view expected) {
    try {call();}
    catch(const std::exception& error) {
        if(std::string_view(error.what()).find(expected)!=std::string_view::npos)return;
        throw;
    }
    throw std::runtime_error("An invalid or interrupted recovery operation succeeded");
}
unsigned index(int norad) {
    const auto modes=satellite::catalog();
    for(unsigned i=0;i<modes.size();++i)if(modes[i].norad==norad)return i;
    throw std::runtime_error("Test satellite missing");
}
unsigned hz(const Fake::Bytes& bcd) {
    unsigned value=0;
    for(auto p=bcd.rbegin();p!=bcd.rend();++p)value=value*100+(*p>>4)*10+(*p&15);
    return value;
}
}
namespace datapump::audio {
// Only the PCM endpoint and the CI-V byte transport are replaced. The
// production interlocks, UTC handoff, encoder and cleanup run unmodified.
void capture(std::uint32_t rate,const std::string& device,const CaptureCallback& consume,
             std::stop_token stop,StreamFormatCallback format,Options options) {
    check(rate==8000&&device==codec&&options.exclusive&&options.minimum_hardware_rate==48000&&
          options.capture_channels==ChannelMode::left_mono&&options.request_capture_timing,"Wrong RX route");
    ++opens;
    if(format)format({rate,48000,3900,4096});
    std::array<float,277> audio;
    audio.fill(.125f);
    for(unsigned block=0;block<440&&!stop.stop_requested();++block) {
        if(block==3&&gap)options.capture_discontinuity();
        if(block==4&&cancel)cancel->request_stop();
        if(!consume(audio))break;
    }
}
void playback(std::uint32_t rate,const std::string& device,const PlaybackCallback& next,
              std::stop_token stop,StreamFormatCallback format,ChannelMode channels,Options options) {
    using namespace std::chrono;
    check(rate==8000&&device==codec&&channels==ChannelMode::stereo&&options.exclusive&&
          options.minimum_hardware_rate==48000&&options.transmit_gain==1.,"Wrong TX route or envelope");
    ++attempts;
    format({rate,48000,3900,4096});
    const auto now=system_clock::now();
    const auto phase=now-legacy::FtSlot::boundary_at(legacy::Mode::ft4,now);
    check(phase>=milliseconds(452)&&phase<milliseconds(520),"Wrong FT4 slot phase");
    {
        std::lock_guard lock(rig->mutex);
        check(rig->keyed&&rig->split,"No verified CI-V split PTT");
        if(discovery_probe) {
            check(hz(rig->frequency[1])==145823000&&hz(rig->frequency[0])==145823000&&
                  rig->mode[1][0]==1&&rig->mode[1][1]==1&&rig->mode[0][0]==1&&rig->mode[0][1]==1,
                  "Unknown-frequency probe must use the selected USB-D carrier");
            check(rig->power[0]==Fake::Bytes{0,0x26},"Unknown-frequency probe did not retain requested power");
        } else if(cancel) {
            check(hz(rig->frequency[1])==145900500&&hz(rig->frequency[0])==29450500&&
                  rig->mode[1][0]==1&&rig->mode[1][1]==1,"Non-inverting relay needs USB-D");
        } else {
            check(hz(rig->frequency[1])==145968500&&hz(rig->frequency[0])==435636500,
                  "Incorrect RF mapping on inverting relay");
            check(rig->mode[0][0]==1&&rig->mode[0][1]==1&&rig->mode[1][0]==0&&rig->mode[1][1]==1,
                  "Expected USB-D receive and LSB-D transmit");
            if(automatic_probe)
                check(rig->power[0]==Fake::Bytes{2,0x24},"Recovery Auto did not request the 88% VHF step");
            else check(rig->power[0]==Fake::Bytes{0,0x26},"Expected literal 5 W at 10% of VHF full scale");
        }
    }
    if(cancel) {cancel->request_stop();return;}
    std::array<float,400> block;
    std::size_t samples=0;
    float peak=0;
    while(!stop.stop_requested()) {
        const auto count=next(block);
        if(!count)break;
        if(underrun)throw Error("Injected recovery underrun");
        samples+=count;
        for(std::size_t i=0;i<count;++i)peak=std::max(peak,std::abs(block[i]));
    }
    check(samples==legacy::ftx_waveform_samples(legacy::Mode::ft4)&&peak>.1f,"Missing complete FT4 frame");
    ++frames;
}
}
int main() try {
    using namespace datapump::gui;
    matrix_ui::SatelliteHardware hw;
    hw.monitor=std::make_shared<satellite::Monitor>([] {
        return std::make_unique<satellite::fixture::LocalRadio>(rig);
    });
    std::string generation="1";
    hw.discover=[&](auto,auto) {return matrix_ui::Ic7100Usb{"/dev/ttyUSB4",codec,"TEST",generation,{}};};
    hw.playback=[](const auto&) {
        const bool changed=change_drive&&++changed_drive_reads>1;
        return matrix_ui::Ic7100Playback{changed?"Edited playback":"Fixture playback",muted};
    };
    rig->usb_mod_level=44;
    const auto original=rig->frequency,mode=rig->mode,power=rig->power;
    recovery_ui::Radio radio(hw);
    const auto rs=index(44909);
    const auto cq="CQ K1ABC FN42";
    const auto send=[&] {radio.transmit(rs,145967000,5,cq,{});};
    rejects([&]{radio.transmit(recovery_ui::discovery_target,145967000,5,cq,{});},"unavailable");
    for(int banned:{24278,43700,62391,27607}) {
        const auto i=index(banned);
        rejects([&]{radio.transmit(i,satellite::catalog()[i].uplink_hz,5,cq,{});},"unavailable");
    }
    rejects([&]{radio.transmit(rs,145994900,5,cq,{});},"guarded");
    rejects([&]{radio.transmit(rs,145967000,51,cq,{});},"power");
    rejects([&]{radio.transmit(rs,145967000,5,"OTHER K1ABC 73",{});},"CQ");
    std::stop_source cancelled;
    cancelled.request_stop();
    rejects([&]{radio.transmit(rs,145967000,5,cq,cancelled.get_token());},"cancel");
    const recovery_ui::ProbeWindow vhf{145825000,10000,recovery_ui::Bands::amateur,true};
    rejects([&]{recovery_ui::DiscoveryProbes p({14200000,10000,recovery_ui::Bands::amateur,true},1);},"Invalid");
    check(recovery_ui::probe_window(vhf).has_value(),"HF exclusion rejected a VHF-only window");
    check(!recovery_ui::probe_window({29500000,10000,recovery_ui::Bands::extended,true}),
          "HF exclusion admitted a wholly sub-VHF interval");
    check(!recovery_ui::probe_window({30000000,10000,recovery_ui::Bands::extended,true}),
          "HF exclusion silently clipped an interval straddling the VHF boundary");
    check(recovery_ui::probe_window({14200000,10000,recovery_ui::Bands::amateur,false}).has_value(),
          "HF-enabled amateur probe interval was rejected");
    recovery_ui::DiscoveryProbes probes(vhf,1234);
    const auto first=probes.take(),second=probes.take();
    const auto probe_bounds=*recovery_ui::probe_window(vhf);
    check(probe_bounds.low_hz==145820150&&probe_bounds.high_hz==145829850,
          "FT4 probe omitted conservative edge guards");
    check(first>=probe_bounds.low_hz&&first<=probe_bounds.high_hz&&second>=probe_bounds.low_hz&&
          second<=probe_bounds.high_hz&&first!=second,"Random probe escaped bounds or immediately repeated");
    rejects([&]{radio.transmit_discovery(vhf,145824500,5,"OTHER K1ABC 73",{});},"CQ");
    rejects([&]{radio.transmit_discovery(vhf,145824500,51,cq,{});},"power");
    rejects([&]{radio.transmit_discovery(vhf,14200000,5,cq,{});},"outside");
    check(!attempts&&!opens&&rig->commands.empty(),"Invalid probe touched hardware");
    for(double dial:{435600000.,435600500.,145870000.}) {
        const auto target=dial==145870000.?index(43700):dial==435600500.?recovery_ui::discovery_target:rs;
        const auto rx=radio.capture(target,dial,{});
        check(rx.pcm.size()==120000&&rx.usb_dial_hz==dial&&rx.start_utc>0&&
              rx.pcm.front()==.125f&&rx.pcm.back()==.125f,"Recovery tile duration or timestamp");
        std::lock_guard lock(rig->mutex);
        check(!rig->keyed&&hz(rig->frequency[0])==dial&&rig->mode[0][0]==1&&rig->mode[0][1]==1,
              "Recovery listened on stale dial or incorrect sideband");
    }
    gap=true;
    rejects([&]{radio.capture(rs,435600000,{});},"gap");
    gap=false;
    std::stop_source interrupt;
    cancel=&interrupt;
    rejects([&]{radio.capture(rs,435600000,interrupt.get_token());},"cancel");
    cancel=nullptr;
    check(!rig->key_entered&&!attempts&&opens==5,"Listening caused PTT or opened unexpected audio");
    generation="2";
    rejects(send,"changed");
    generation="1";
    muted=true;
    rejects(send,"muted");
    check(!rig->key_entered&&radio.last_keyed_seconds()==0,"Muted probe keyed");
    muted=false;
    std::stop_source keyed_cancel;
    cancel=&keyed_cancel;
    rejects([&]{radio.transmit(index(7530),145902000,1,cq,keyed_cancel.get_token());},"cancel");
    cancel=nullptr;
    {
        std::lock_guard lock(rig->mutex);
        check(!rig->keyed&&radio.last_keyed_seconds()>0,"Cancelled probe left keyed or uncharged");
    }
    discovery_probe=true;
    radio.transmit_discovery(vhf,145824500,5,cq,{});
    discovery_probe=false;
    check(radio.last_keyed_seconds()>0&&frames==1&&radio.last_drive().find("Recovery FT4 fixed")!=std::string::npos,
          "Unknown-frequency probe did not complete one fixed-power FT4 frame");
    send();
    check(radio.last_keyed_seconds()>0&&frames==2,"Successful probe occupancy missing");
    // At 15 degrees the Legacy curve is 35 W. A scaled Auto selection
    // requests 43.75 W and must reach 44 W nominal on this VHF exciter.
    const satellite::TxPower automatic{0,1.25};
    const auto demand=satellite::power_watts(automatic,satellite::catalog()[rs].uplink_hz,15.,satellite::PowerRamp::legacy);
    const auto planned=satellite::ic7100_planned_watts(145968500.,demand,automatic);
    check(demand==43.75&&planned==44.&&satellite::ic7100_planned_watts(145968500.,demand,{demand})==43.5,
          "Recovery Auto floor or fixed ceiling was lost");
    const auto send_auto=[&]{radio.transmit(rs,145967000,planned,cq,{},automatic.automatic());};
    automatic_probe=true;
    send_auto();
    check(radio.last_keyed_seconds()>0&&frames==3&&radio.last_drive().find("Recovery FT4 Auto")!=std::string::npos&&
          radio.last_drive().find("USB MOD 44/255")!=std::string::npos&&
          radio.last_drive().find("Fixture playback")!=std::string::npos,
          "Recovery Auto omitted the prepared USB drive observation");
    automatic_probe=false;
    underrun=true;
    rejects(send,"underrun");
    check(radio.last_keyed_seconds()>0&&frames==3&&attempts==6,"Failed PTT time lost or retried");
    underrun=false;
    change_drive=true;
    rejects(send_auto,"playback changed");
    check(changed_drive_reads==2&&radio.last_keyed_seconds()==0&&radio.last_drive().empty()&&frames==3&&attempts==7,
          "An edited paired mixer passed the Auto preflight or retained stale telemetry");
    change_drive=false;
    radio.stop();
    // The live loop must retire a saved correction from different hardware
    // even when this receiver hears nothing on the first tile. No probe
    // is armed, and the first visit must not initiate playback.
    recovery_ui::Settings cfg;
    cfg.live=true;
    cfg.targets={rs};
    cfg.seed.receiver_tag=123;
    cfg.seed.site=satellite::Site{30.5,-97.8,275};
    cfg.seed.adjustments[44909]={4.,0.,std::chrono::duration<double>(
        std::chrono::system_clock::now().time_since_epoch()).count()};
    cfg.sky.adjustments=cfg.seed.adjustments;
    std::stop_source stop;
    recovery_ui::Budget budget;
    bool reset=false;
    recovery_ui::run(cfg,hw,budget,stop.get_token(),[&](const recovery_ui::Report& r) {
        if(r.rows.front().visits==0)return;
        reset=r.learned&&r.learned->receiver_tag&&r.learned->receiver_tag!=123&&r.learned->adjustments.empty();
        stop.request_stop();
    });
    check(reset&&attempts==7&&!budget.next,"Silent receiver change retained old predictions or keyed");
    std::lock_guard lock(rig->mutex);
    check(!rig->keyed&&rig->frequency==original&&rig->power==power&&rig->mode==mode,
          "Recovery failed to restore station");
    check(std::count(rig->commands.begin(),rig->commands.end(),Fake::Bytes{0x1c,0,1})==5,
          "Unexpected repeat keying");
    std::cout<<"Recovery USB fixture passed\n";
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
