#include "datapump/satellite/rig.hpp"

#include <array>
#include <algorithm>
#include <cmath>
#include <deque>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
using namespace datapump::satellite;
using Bytes = std::vector<std::uint8_t>;
Bytes frequency_bytes(double value) {
    auto hz=static_cast<std::uint64_t>(std::llround(value));
    Bytes encoded(5);
    for(auto& byte:encoded) {
        const auto low=hz%10;hz/=10;
        const auto high=hz%10;hz/=10;
        byte=static_cast<std::uint8_t>(low+16*high);
    }
    return encoded;
}
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
class FakeCiv final : public CivTransport {
public:
    bool opened = false, reject_unselected = false, corrupt_readback = false, timeout = false;
    bool blank_frequency = false, blank_mode = false, keep_blank = false, reject_vfo = false;
    bool memory_selected = false;
    Bytes memory_frequency{0,0x20,0x13,0x47,0}, memory_mode{5,0,2};
    bool recall_band_mode = false, reject_power = false, ignore_power = false;
    std::array<Bytes,5> power{Bytes{0,0x70},Bytes{0,0x80},Bytes{0,0x90},Bytes{1,0x80},Bytes{1,0x60}};
    int band() const {
        long hz=0,scale=1;
        for (const auto b:freq[keyed&&split==1?1:0]) {hz+=((b&15)+10*(b>>4))*scale;scale*=100;}
        return hz<30000000?0:hz<60000000?1:hz<100000000?2:hz<200000000?3:4;
    }
    std::uint8_t split = 0, keyed = 0;
    std::array<Bytes,2> mode{Bytes{1,1,3},Bytes{5,0,1}};
    std::array<Bytes,2> freq{Bytes{0,0x40,0x07,0x14,0},Bytes{0,0,0x52,0x46,1}};
    std::map<unsigned,Bytes> audio{
        {0x12,{1}}, {0x22,{0}}, {0x40,{0}}, {0x41,{0}}, {0x46,{0}}, {0x48,{0}},
        {3,{0x34}}, {0x83,{0}}, {0x84,{0}}, {0x86,{0,0x50}},
        {0x85,{1,0x28}}, {0x89,{1,0x28}}, {0x90,{3}}, {0x91,{3}}};
    // Tone functions and frequencies follow the selected VFO. Seed the
    // other side with a different squelch and an old access tone.
    struct Tones {
        std::uint8_t enabled = 0;
        Bytes repeater{0,0x08,0x85}, squelch{0,0x10,0};
        bool operator==(const Tones&) const = default;
    };
    std::array<Tones,2> tones{Tones{0x43},Tones{0x4b}};
    bool ignore_tones=false;
    bool ignore_audio = false, ignore_if_select = false, wrong_tx = false, lost_key_ack = false, held_ptt = false;
    bool lose_on_read=false, lose_on_dial_write=false, lost=false;
    Bytes po_meter{0,0}, alc_meter{0,0x38}, swr_meter{0,0}, vd_meter{0,0x81};
    std::vector<Deadline> meter_deadlines;
    bool unsupported_po=false, unsupported_alc=false, slow_meters=false;
    std::uint8_t rit = 0;
    int opens = 0;
    std::function<void()> on_close;
    std::vector<Bytes> commands;
    bool reads_only() const {
        return std::all_of(commands.begin(), commands.end(), [](const Bytes& cmd) {
            return cmd==Bytes{0x21,1} || cmd==Bytes{0x1c,3} || (cmd[0] == 0x1a && cmd.size() == (cmd[1] == 3 ? 2 : 4)) || cmd == Bytes{0x0f} || cmd == Bytes{0x1c,0} || cmd == Bytes{0x14,0x0a} ||
                (cmd.size() == 2 && (cmd[0] == 0x25 || cmd[0] == 0x26 || cmd[0] == 0x16 || cmd[0] == 0x1b));
        });
    }
    bool open(std::string&) override { opened = true; lost=false; ++opens; return true; }
    bool disconnected() const noexcept override { return lost; }
    void close() noexcept override {
        if (opened && on_close) on_close();
        opened = false; input.clear();
    }
    bool write(std::span<const std::uint8_t> frame, Deadline deadline) override {
        check(opened, "write to closed transport");
        check(frame.size() >= 6 && frame[0] == 0xfe && frame[1] == 0xfe &&
              frame[2] == 0x88 && frame[3] == 0xe0 && frame.back() == 0xfd, "invalid CI-V frame");
        Bytes cmd(frame.begin()+4, frame.end()-1);
        commands.push_back(cmd);
        if(lose_on_dial_write&&cmd.size()==7&&cmd[0]==0x25) {
            lose_on_dial_write=false;lost=true;return false;
        }
        // Echo from the serial interface and an unrelated transceive frame.
        input.insert(input.end(), frame.begin(), frame.end());
        const Bytes broadcast{0xfe,0xfe,0x00,0x88,0x00,0x01,0xfd};
        input.insert(input.end(), broadcast.begin(), broadcast.end());
        if (timeout) return true;
        if(cmd.size()==2&&cmd[0]==0x15) {
            meter_deadlines.push_back(deadline);
            if(slow_meters) {std::this_thread::sleep_until(deadline);return true;}
        }
        Bytes reply;
        auto ack = [&] { reply = {0xfb}; };
        if(cmd==Bytes{0x15,0x11}||cmd==Bytes{0x15,0x13}) {
            if(cmd[1]==0x11?unsupported_po:unsupported_alc)reply={0xfa};
            else {reply=cmd;const auto& value=cmd[1]==0x11?po_meter:alc_meter;reply.insert(reply.end(),value.begin(),value.end());}
        } else if(cmd==Bytes{0x15,0x12}||cmd==Bytes{0x15,0x15}) {
            reply=cmd;const auto& value=cmd[1]==0x12?swr_meter:vd_meter;
            reply.insert(reply.end(),value.begin(),value.end());
        } else if (cmd == Bytes{0x1c,3}) {
            reply=cmd;
            const auto& tx=freq[(split==1)!=wrong_tx?1:0];
            reply.insert(reply.end(),tx.begin(),tx.end());
        } else if(cmd==Bytes{0x1c,0,1}||cmd==Bytes{0x1c,0,0}) {
            if(cmd.back()||!held_ptt)keyed=cmd.back();
            if(cmd.back()&&lost_key_ack)return true;
            ack();
        } else if(cmd==Bytes{0x21,1})reply={0x21,1,rit};
        else if(cmd==Bytes{0x21,1,0}||cmd==Bytes{0x21,1,1}) {rit=cmd[2];ack();}
        else if (cmd[0] == 0x16 && (cmd[1] == 0x42 || cmd[1] == 0x43 || cmd[1] == 0x4b)) {
            check(mode[0][0]==5,"tone function outside FM");
            if(cmd.size()==2)reply={0x16,cmd[1],std::uint8_t(tones[0].enabled==cmd[1])};
            else {
                check(cmd.size()==3&&cmd[2]<=1,"malformed tone function");
                if(!ignore_tones)tones[0].enabled=cmd[2]?cmd[1]:0;
                ack();
            }
        } else if (cmd[0] == 0x1b) {
            check(mode[0][0]==5&&cmd[1]<=1,"tone frequency outside FM");
            auto& setting=cmd[1]?tones[0].squelch:tones[0].repeater;
            if(cmd.size()==2) {
                reply=cmd;reply.insert(reply.end(),setting.begin(),setting.end());
            } else {
                check(cmd.size()==2+setting.size(),"malformed tone frequency");
                if(!ignore_tones)setting.assign(cmd.begin()+2,cmd.end());
                ack();
            }
        } else if (cmd[0] == 0x1a || cmd[0] == 0x16) {
            const Bytes key(cmd.begin(),cmd.begin() + (cmd[0] == 0x16 || cmd[1] == 3 ? 2 : 4));
            auto& value = audio.at(key.back());
            if (cmd == key) {
                reply = cmd;
                reply.insert(reply.end(),value.begin(),value.end());
            } else {
                if (!ignore_audio && !(key.back()==0x84&&ignore_if_select))
                    value.assign(cmd.begin()+key.size(),cmd.end());
                ack();
            }
        } else if (cmd == Bytes{0x07}) {
            if (reject_vfo) reply={0xfa};
            else {
                if (!keep_blank) {blank_frequency=false;blank_mode=false;memory_selected=false;}
                ack();
            }
        } else if (cmd == Bytes{0x07,0xb0}) {
            std::swap(freq[0],freq[1]);std::swap(mode[0],mode[1]);std::swap(tones[0],tones[1]);ack();
        } else if (cmd == Bytes{0x14,0x0a}) {
            reply={0x14,0x0a};
            reply.insert(reply.end(),power[band()].begin(),power[band()].end());
        } else if (cmd.size()==4&&cmd[0]==0x14&&cmd[1]==0x0a) {
            if (reject_power)reply={0xfa};
            else {if(!ignore_power)power[band()]={cmd[2],cmd[3]};ack();}
        } else if (cmd == Bytes{0x0f, 0} || cmd == Bytes{0x0f, 1} ||
                   cmd == Bytes{0x0f, 0x10} || cmd == Bytes{0x0f, 0x11} || cmd == Bytes{0x0f, 0x12}) {
            split = cmd[1]; ack();
        } else if (cmd == Bytes{0x0f}) {
            reply = {0x0f, split};
        } else if (cmd == Bytes{0x1c, 0}) {
            reply = {0x1c, 0, keyed};
        } else if (cmd[0] == 0x26 && (cmd.size() == 3 || cmd.size() == 5) && cmd[1] <= 1) {
            if (memory_selected || (reject_unselected && cmd[1] == 1)) reply = {0xfa};
            else {
                mode[cmd[1]] = cmd.size() == 3 ? Bytes{cmd[2],0,2} : Bytes(cmd.begin()+2,cmd.end());
                ack();
            }
        } else if (cmd[0] == 0x26 && cmd.size() == 2 && cmd[1] <= 1) {
            reply = {0x26, cmd[1]};
            const auto value = cmd[1] == 0 && blank_mode ? Bytes{0xff} :
                cmd[1] == 0 && memory_selected ? memory_mode : mode[cmd[1]];
            reply.insert(reply.end(), value.begin(), value.end());
        } else if (cmd[0] == 0x25 && cmd.size() == 7 && cmd[1] <= 1) {
            if (memory_selected) {
                // Simulate a memory-mode dial write and detect any regression.
                memory_frequency=Bytes(cmd.begin()+2,cmd.end());
                reply={0xfa};
            } else {
                if (recall_band_mode && cmd.back() != freq[cmd[1]].back()) mode[cmd[1]] = {5,0,3};
                freq[cmd[1]] = Bytes(cmd.begin()+2, cmd.end()); ack();
            }
        } else if (cmd[0] == 0x25 && cmd.size() == 2 && cmd[1] <= 1) {
            reply = {0x25, cmd[1]};
            auto f = freq[cmd[1]];
            if (cmd[1] == 0 && memory_selected) f = memory_frequency;
            if (blank_frequency && cmd[1] == 0) f = {0xff};
            if (corrupt_readback && cmd[1] == 0) f = {0,0,0,0,0};
            reply.insert(reply.end(), f.begin(), f.end());
        } else {
            throw std::runtime_error("unexpected command, including possible PTT");
        }
        const Bytes header{0xfe,0xfe,0xe0,0x88};
        input.insert(input.end(), header.begin(), header.end());
        input.insert(input.end(), reply.begin(), reply.end());
        input.push_back(0xfd);
        return true;
    }
    bool read(std::uint8_t& byte, Deadline) override {
        if(lose_on_read) {lose_on_read=false;lost=true;return false;}
        if (input.empty()) return false;
        byte = input.front(); input.pop_front(); return true;
    }
private:
    std::deque<std::uint8_t> input;
};

void read_only_reconnect() {
    const RigPlan plan{145950000,0,false,true};
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        check(rig.tune(plan).empty(),"initial receive setup failed");
        f->lose_on_read=true;
        check(!rig.tune(plan,true).empty()&&!f->opened&&rig.previous_state_lost(),"transport loss ignored");
        // The radio rebooted while disconnected. Its current settings are
        // the new baseline and must survive release.
        f->freq[0]={0,0x20,0x13,0x47,0};
        f->mode[0]={5,0,2};f->split=0x10;
        const auto freq=f->freq;const auto mode=f->mode;const auto split=f->split;
        f->commands.clear();
        check(rig.tune(plan,true).empty()&&f->opens==2&&rig.previous_state_lost(),"fresh receive session failed");
        check(rig.release().empty()&&!rig.previous_state_lost()&&f->freq==freq&&f->mode==mode&&f->split==split,
              "reconnect restored an obsolete snapshot");
        check(std::none_of(f->commands.begin(),f->commands.end(),[](const Bytes& c) {
            return c==Bytes{0x1c,0,1};
        }),"reconnect keyed transmitter");
    }
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        check(rig.tune(plan).empty(),"operator-change fixture");
        f->freq[0]={0,0x20,0x13,0x47,0};
        f->commands.clear();
        check(!rig.tune(plan,true).empty()&&!rig.tune(plan,true).empty()&&f->reads_only(),
              "operator change was adopted as a reconnect");
    }
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        check(rig.tune(plan).empty(),"timeout fixture");
        f->timeout=true;
        check(!rig.tune(plan,true).empty(),"timeout accepted");
        f->timeout=false;f->freq[0]={0,0x20,0x13,0x47,0};f->commands.clear();
        check(!rig.tune(plan,true).empty()&&f->reads_only(),
              "timeout authorized a fresh snapshot");
    }
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        check(rig.tune(plan).empty(),"write-loss fixture");
        f->lose_on_dial_write=true;
        auto next=plan;next.rx_dial_hz+=100;
        check(!rig.tune(next).empty(),"uncertain write accepted");
        f->commands.clear();
        check(!rig.tune(next).empty()&&f->commands.empty()&&!rig.release().empty(),
              "uncertain write retried or restored");
    }
}

void blank_memory_vfo() {
    const RigPlan plan{435612123,145965123,true,false};
    const Bytes select_vfo{0x07};
    const auto selections=[&](const FakeCiv& f) {
        return std::count(f.commands.begin(),f.commands.end(),select_vfo);
    };
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();
        const auto freq=f->freq;const auto mode=f->mode;const auto split=f->split;
        f->blank_frequency=f->blank_mode=true;
        Rig rig(std::move(t));
        check(rig.tune(plan).empty()&&selections(*f)==1,"blank memory did not select VFO once");
        check(rig.release().empty()&&f->freq==freq&&f->mode==mode&&f->split==split&&
              !f->blank_frequency&&selections(*f)==1,"VFO snapshot was not restored");
    }
    for(int failure=0;failure<5;++failure) {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();
        f->blank_frequency=f->blank_mode=true;
        if(failure==0)f->blank_mode=false;
        if(failure==1){f->blank_frequency=false;f->mode[0]={0xff};}
        if(failure==2){f->blank_frequency=false;f->freq[0]={0xff,0,0,0,0};}
        if(failure==3)f->keyed=1;
        if(failure==4)f->timeout=true;
        Rig rig(std::move(t));
        check(!rig.tune(plan).empty()&&selections(*f)==0&&f->reads_only(),
              "ambiguous blank memory or TX permitted VFO selection");
    }
    for(bool reject:{false,true}) {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();
        f->blank_frequency=f->blank_mode=true;
        f->keep_blank=!reject;f->reject_vfo=reject;
        Rig rig(std::move(t));
        check(!rig.tune(plan).empty()&&selections(*f)==1,"failed VFO selection accepted");
        f->commands.clear();
        check(!rig.tune(plan).empty()&&f->commands.empty()&&!rig.release().empty(),
              "uncertain VFO selection retried or reported restored");
    }
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        check(rig.tune(plan).empty(),"active session fixture");
        f->blank_frequency=f->blank_mode=true;f->commands.clear();
        check(!rig.tune(plan,true).empty()&&selections(*f)==0&&f->reads_only(),
              "active session selected VFO after an operator change");
    }
}

void populated_memory_vfo() {
    const RigPlan plans[]{RigPlan{145950000,0,false,true},
                          RigPlan{435612123,145965123,true,false}};
    for (const auto& plan : plans) {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();
        const auto freq=f->freq, mode=f->mode;
        const auto split=f->split;
        const auto memory_freq=f->memory_frequency, memory_mode=f->memory_mode;
        f->memory_selected=true;
        Rig rig(std::move(t));
        check(rig.tune(plan).empty()&&!f->memory_selected&&
              std::count(f->commands.begin(),f->commands.end(),Bytes{0x07})==1,
              "populated memory did not select VFO once");
        auto moved=plan;moved.rx_dial_hz+=20;
        check(rig.tune(moved).empty()&&
              std::count(f->commands.begin(),f->commands.end(),Bytes{0x07})==1,
              "Doppler retune reselected VFO");
        check(rig.release().empty()&&f->freq==freq&&f->mode==mode&&f->split==split&&
              f->memory_frequency==memory_freq&&f->memory_mode==memory_mode,
              "populated memory or VFO snapshot was modified");
    }
    for (int failure=0;failure<3;++failure) {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();
        f->memory_selected=true;
        if (failure==0) f->keyed=1;
        if (failure==1) f->memory_mode={0xff};
        if (failure==2) f->memory_frequency={0,0,0,0,0};
        Rig rig(std::move(t));
        check(!rig.tune(plans[0]).empty()&&f->memory_selected&&f->reads_only(),
              "invalid or keyed memory permitted VFO selection");
    }
}

void data_profile() {
    const RigPlan survey{145965000,0,false,true}, split{145965000,435115000,true,false};
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        f->audio[3]={0x16};
        const auto before=f->audio;
        auto wide=split;
        wide.wide_rx=true;
        check(rig.tune(split).empty()&&f->audio.at(3)==Bytes{0x34},"ordinary satellite DATA width");
        check(rig.tune(wide).empty()&&f->audio.at(3)==Bytes{0x40}&&!f->keyed,
              "Matrix width-only change failed to select 3.6 kHz");
        f->commands.clear();
        check(!rig.tune(split,false,true).empty()&&f->commands.empty(),
              "transmission allowed a width-only change");
        check(rig.tune(split).empty()&&f->audio.at(3)==Bytes{0x34},
              "Matrix width remained on ordinary satellite DATA");
        check(rig.tune(wide).empty()&&rig.release().empty()&&f->audio==before,
              "Matrix wide filter did not restore original USB-D width");
    }
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        auto wide=split;
        wide.wide_rx=true;
        f->ignore_audio=true;
        check(!rig.tune(wide).empty()&&!f->keyed&&f->audio.at(3)==Bytes{0x34},
              "unverified Matrix width accepted");
    }
    {
        auto t=std::make_unique<FakeCiv>(); auto* f=t.get();
        Rig rig(std::move(t));
        auto moving=split;
        check(rig.tune(moving).empty() && rig.usb_mod_level()==128,"split modulation readout");
        using namespace std::chrono_literals;
        const auto start=std::chrono::steady_clock::now();
        std::this_thread::sleep_until(start+2500ms);
        moving.rx_dial_hz+=20;
        check(rig.tune(moving).empty(),"first Doppler retune");
        f->audio[0x89]={0,0x44};f->commands.clear();
        std::this_thread::sleep_until(start+5050ms);
        moving.rx_dial_hz+=20;
        check(!rig.tune(moving).empty()&&f->reads_only()&&!rig.usb_mod_level(),
              "Doppler retuning masked an operator USB MOD change");
    }
    for(bool tx:{false,true}) {
        auto t=std::make_unique<FakeCiv>(); auto* f=t.get();
        f->rit=1;f->audio[3]={0x16};f->audio[0x83]={1};f->audio[0x84]={1};f->audio[0x85]={0,0};f->audio[0x91]={1};
        f->audio[0x22]={1};f->audio[0x40]={1};f->audio[tx?0x41:0x48]={1};f->audio[0x46]={1};
        const auto before=f->audio;
        const auto modes=f->mode;
        Rig rig(std::move(t));
        check(rig.tune(tx?split:survey).empty(),"USB audio setup");
        for(auto id:{0x22,0x40,0x41,0x48})check(f->audio.at(id)==Bytes{0},"receive DSP left enabled");
        check(f->audio.at(0x46)==Bytes{0},"VOX remained active during radio control");
        if(!tx) {
            bool active=true;
            check(rig.transmit_state(active).empty()&&!active,"USB-D survey cannot verify RX with prior VOX");
            f->keyed=1;
            check(rig.transmit_state(active).empty()&&active&&f->keyed,
                  "USB-D survey failed to observe physical PTT with prior VOX");
            f->keyed=0;
        }
        check(!f->rit&&f->mode[0]==Bytes({1,1,1})&&f->mode[1]==(tx?Bytes{0,1,1}:modes[1])&&
            f->audio.at(3)==Bytes{0x34}&&f->audio.at(0x83)==Bytes{0}&&f->audio.at(0x84)==Bytes{0}&&
            f->audio.at(0x85)==Bytes({1,0x28})&&f->audio.at(0x91)==Bytes{std::uint8_t(tx?3:1)}&&
            f->audio.at(0x89)==before.at(0x89),"wrong USB-D/LSB-D, AF, squelch, or modulation");
        if(!tx)for(const auto& cmd:f->commands)
            check(cmd.size()<4||cmd[0]!=0x1a||(cmd[3]!=0x91&&cmd[3]!=0x89),
                "survey touched TX input");
        check(rig.release().empty()&&f->rit&&f->mode==modes&&f->audio==before,"USB audio settings not returned");
    }
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();
        Rig rig(std::move(t));
        check(rig.tune(survey).empty(),"survey DSP fixture");
        f->audio[0x41]={1};f->commands.clear();
        check(!rig.tune(survey,true).empty()&&f->reads_only()&&f->audio.at(0x41)==Bytes{1},
              "external notch change ignored or overwritten");
    }
    for(int failure=0;failure<6;++failure) {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();
        Rig rig(std::move(t));
        const auto initial=f->freq;const auto modes=f->mode;
        if(failure==0){f->audio[3]={0x10};f->ignore_audio=true;}
        if(failure==1)f->audio[3]={0x2a};
        if(failure==2) {
            f->audio[0x89]={0,0};
            check(rig.tune(split).empty()&&rig.usb_mod_level()==0&&!rig.key_transmit().empty()&&
                  !f->keyed&&f->audio.at(0x89)==Bytes{0,0},"muted split must stay receive-only");
            check(rig.release().empty()&&f->freq==initial&&f->mode==modes&&!f->split,
                  "muted split restore");
            continue;
        }
        if(failure==3)f->audio[0x84]={2};
        if(failure==5)f->wrong_tx=true;
        if(failure==4) {
            check(rig.tune(split).empty(),"failed profile handoff fixture");
            f->audio[0x91]={1};f->commands.clear();
            check(!rig.tune(split,true).empty()&&f->reads_only(),"external USB source change overwritten");
        } else {
            check(!rig.tune(split).empty(),"unverified USB audio accepted");
            if(failure!=0)check(f->freq==initial&&f->mode==modes&&!f->split,
                    "known setup failure left a changed dial or split");
        }
    }
}
void console_profiles() {
    const RigPlan usb{14074000,14074000,false,false,{},RigProfile::console_usb};
    const RigPlan lsb{7074000,7074000,true,false,{},RigProfile::console_lsb};
    const RigPlan am{10000000,0,false,true,{},RigProfile::console_am};
    const RigPlan fm{146520000,0,false,true,{},RigProfile::console_fm};
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        f->split=0x12;f->audio[0x46]={1};f->audio[0x91]={1};f->audio[3]={0x12};
        const auto freq=f->freq,mode=f->mode;
        const auto audio=f->audio;
        const auto tones=f->tones;
        const auto power=f->power;
        for(auto plan:{usb,lsb,fm,am}) {
            const bool data=console_data(plan.profile);
            const auto code=std::uint8_t(data?(plan.tx_lsb?0:1):plan.profile==RigProfile::console_fm?5:2);
            // The first profile leaves DUP+ with explicit SIMPLEX (0x10).
            // Subsequent changes need only the ordinary split-off command.
            const auto simplex=plan.profile==RigProfile::console_usb?0x10:0;
            check(rig.tune(plan).empty()&&rig.tune(plan,true).empty()&&f->mode[0]==Bytes{code,std::uint8_t(data),1}&&
                  f->split==simplex&&f->freq[1]==freq[1]&&f->mode[1]==mode[1]&&f->audio[0x46]==Bytes{0}&&!rig.rf_power_level(),
                  "Console mode, simplex selection or VOX");
            if(data) {
                check(rig.usb_mod_level()==128&&f->audio.at(0x91)==Bytes{3}&&f->audio.at(3)==Bytes{0x34},
                      "Console USB audio or width");
                check(rig.key_transmit().empty()&&f->keyed,"Console CI-V PTT");
                auto moved=plan;
                moved.rx_dial_hz+=1;moved.tx_dial_hz+=1;
                check(!rig.tune(moved,false,true).empty()&&f->keyed,"Console retuned during TX");
                check(rig.finish_transmit().empty()&&!f->keyed,"Console PTT cleanup");
            } else check(!rig.key_transmit().empty()&&!rig.usb_mod_level(),"AM or FM permitted software PTT");
        }
        check(rig.release().empty()&&f->audio==audio&&f->tones==tones&&f->power==power&&
              f->mode==mode&&f->freq==freq&&f->split==0x12,"Console failed to restore operator settings");
        check(std::none_of(f->commands.begin(),f->commands.end(),[](const Bytes& c) {
            return c[0]==0x14||c==Bytes{7,0xb0}||c==Bytes{0x0f,1};
        }),"Console touched RF power, exchanged VFOs or enabled split");
    }
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        auto powered=usb;powered.tx_power_watts=1;
        auto split=usb;split.tx_dial_hz++;
        auto wrong_side=usb;wrong_side.tx_lsb=true;
        auto voice_tx=fm;voice_tx.receive_only=false;voice_tx.tx_dial_hz=voice_tx.rx_dial_hz;
        for(auto plan:{powered,split,wrong_side,voice_tx})
            check(!rig.tune(plan).empty()&&!f->opens,"invalid Console plan accessed a radio");
        f->audio[0x89]={0,0};
        check(rig.tune(usb).empty()&&rig.usb_mod_level()==0&&!rig.key_transmit().empty()&&!f->keyed,
              "muted USB drive should allow RX only");
        check(rig.release().empty(),"muted Console release");
        f->audio[0x89]={1,0x28};f->wrong_tx=true;
        check(rig.tune(usb).empty()&&!rig.key_transmit().empty()&&!f->keyed,
              "simplex TX frequency was not independently verified");
    }
}
void console_receive_only() {
    const RigPlan usb{14074000,0,false,true,{},RigProfile::console_usb};
    const RigPlan lsb{7074000,0,true,true,{},RigProfile::console_lsb};
    auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
    f->audio[0x46]={1};
    const auto freq=f->freq, mode=f->mode;
    const auto audio=f->audio;
    const auto power=f->power;
    for(auto plan:{usb,lsb}) {
        check(rig.tune(plan).empty()&&rig.tune(plan,true).empty(),"receive-only Console tuning failed");
        check(f->mode[0]==Bytes({std::uint8_t(plan.tx_lsb?0:1),1,1})&&f->audio[0x46]==Bytes{0}&&
              f->freq[1]==freq[1]&&f->mode[1]==mode[1]&&!rig.usb_mod_level()&&
              !rig.key_transmit().empty()&&!f->keyed,"receive-only Console keyed or changed other VFO");
    }
    check(std::none_of(f->commands.begin(),f->commands.end(),[](const Bytes& c) {
        return c[0]==0x14||c==Bytes{0x1c,3}||c==Bytes{7,0xb0}||c==Bytes{0x0f,1}||
            // Two-byte queries verify that the unselected VFO is unchanged.
            (c.size()>2&&(c[0]==0x25||c[0]==0x26)&&c[1]==1)||
            (c.size()>=4&&c[0]==0x1a&&c[1]==5&&(c[3]==0x89||c[3]==0x91));
    }),"receive-only Console touched TX controls");
    auto tx=lsb;tx.receive_only=false;tx.tx_dial_hz=tx.rx_dial_hz;
    check(rig.tune(tx).empty()&&rig.usb_mod_level()&&rig.key_transmit().empty()&&f->keyed,
          "same-profile receive-to-transmit handoff failed");
    check(rig.finish_transmit().empty()&&rig.tune(lsb).empty()&&!rig.key_transmit().empty()&&!f->keyed,
          "same-profile transmit-to-receive handoff keyed");
    check(rig.release().empty()&&f->freq==freq&&f->mode==mode&&f->audio==audio&&f->power==power,
          "receive-only Console did not restore original state");
    auto invalid=usb;invalid.tx_dial_hz=invalid.rx_dial_hz;
    const auto opens=f->opens;
    check(!rig.tune(invalid).empty()&&f->opens==opens,"receive-only accepted a TX dial");
}
void time_receive_only() {
    auto transport=std::make_unique<FakeCiv>();auto* f=transport.get();
    Rig rig(std::move(transport));
    f->audio[0x12]={1};f->audio[0x22]={1};f->audio[0x40]={1};
    f->audio[0x41]={1};f->audio[0x48]={1};f->audio[0x83]={1};
    const auto saved=f->audio;const auto modes=f->mode;const auto freq=f->freq;const auto power=f->power;
    for(const auto profile:{RigProfile::time_usb,RigProfile::time_am}) {
        const bool usb=profile==RigProfile::time_usb;
        const RigPlan plan{usb?59000.:2500000.,0,false,true,{},profile};
        check(rig.tune(plan).empty()&&rig.tune(plan,true).empty(),"time receiver setup failed");
        check(f->mode[0]==Bytes({std::uint8_t(usb?1:2),std::uint8_t(usb),1})&&
              f->audio.at(0x12)==Bytes{3}&&f->audio.at(0x83)==Bytes{0}&&
              f->audio.at(0x22)==Bytes{0}&&f->audio.at(0x40)==Bytes{0}&&
              f->audio.at(0x41)==Bytes{0}&&f->audio.at(0x48)==Bytes{0}&&
              !rig.key_transmit().empty()&&!f->keyed&&!rig.usb_mod_level(),
              "time profile did not preserve the signal or permitted TX");
    }
    check(rig.release().empty()&&f->audio==saved&&f->mode==modes&&f->freq==freq&&f->power==power,
          "time profile failed to restore radio");
    check(std::none_of(f->commands.begin(),f->commands.end(),[](const Bytes& c) {
        return c[0]==0x14||c==Bytes{0x1c,0,1}||(c.size()==3&&c[0]==0x16&&c[1]==0x12&&c[2]>3);
    }),"time reception modified power or keyed");
    auto invalid=RigPlan{59000,59000,false,false,{},RigProfile::time_usb};
    check(!rig.tune(invalid).empty(),"time profile accepted a TX plan");
    f->commands.clear();
    const RigPlan manual{59000,59000,false,false,{},RigProfile::console_usb};
    check(rig.tune(manual).empty()&&std::none_of(f->commands.begin(),f->commands.end(),[](const Bytes& c) {
        return c.size()>=2&&c[0]==0x16&&c[1]==0x12;
    }),"ordinary Console changed AGC");
    check(rig.release().empty(),"ordinary Console failed to release");
}
void tunnel_if_receive_only() {
    auto transport=std::make_unique<FakeCiv>();auto* f=transport.get();Rig rig(std::move(transport));
    f->mode[0]={5,0,2};f->audio[0x84]={0};f->audio[0x86]={0,0x50};
    const auto saved_audio=f->audio;
    const auto saved_mode=f->mode;
    const auto saved_freq=f->freq;
    const RigPlan if_plan{435900000,0,false,true,{},RigProfile::tunnel_if};
    check(rig.tune(if_plan).empty()&&f->mode[0]==Bytes({5,0,1})&&
          f->audio[0x84]==Bytes{1}&&f->audio[0x86]==Bytes({0,0x50})&&
          !rig.key_transmit().empty()&&!f->keyed,
          "12 kHz IF did not select FM receive output or remained keyable");
    auto illegal=if_plan;illegal.receive_only=false;illegal.tx_dial_hz=435900000;
    check(!rig.tune(illegal).empty()&&!f->keyed,"12 kHz IF accepted a transmit-capable plan");
    // A regular USB-D receiver must actively return the connector to AF.
    RigPlan usb{30000,0,false,true,{},RigProfile::data};usb.wide_rx=true;
    check(rig.tune(usb).empty()&&f->mode[0]==Bytes({1,1,1})&&f->audio[0x84]==Bytes{0},
          "USB-D handoff did not select AF output");
    check(rig.release().empty()&&f->audio==saved_audio&&f->mode==saved_mode&&f->freq==saved_freq,
          "IF receiver did not restore borrowed output, mode and dials");
    f->audio[0x85]={0,0};f->audio[0x86]={0,0};
    const auto muted=f->audio;
    check(rig.tune(if_plan).empty()&&rig.tune(if_plan,true).empty()&&
          f->audio[0x86]==Bytes({1,0x28})&&f->audio[0x85]==Bytes({0,0})&&!f->keyed,
          "IF receiver failed to unmute IF alone");
    check(rig.tune(usb).empty()&&f->audio[0x86]==Bytes({0,0})&&f->audio[0x85]==Bytes({1,0x28}),
          "AF handoff did not restore muted IF and unmute AF");
    check(rig.release().empty()&&f->audio==muted&&rig.tune(if_plan).empty()&&
          rig.release().empty()&&f->audio==muted,"Muted AF or IF level not restored on release");
    auto rejected_transport=std::make_unique<FakeCiv>();auto* rejected=rejected_transport.get();
    rejected->audio[0x84]={0};rejected->ignore_if_select=true;
    Rig rejected_rig(std::move(rejected_transport));
    check(!rejected_rig.tune(if_plan).empty()&&!rejected->keyed,
          "IF output readback failure was accepted");
}
void tunnel_echo_if_split() {
    auto transport=std::make_unique<FakeCiv>();auto* f=transport.get();Rig rig(std::move(transport));
    f->audio[0x84]={0};f->audio[0x85]={0,0x40};f->audio[0x86]={0,0x50};
    const auto saved_audio=f->audio;
    const auto saved_mode=f->mode;
    const auto saved_freq=f->freq;
    const auto saved_power=f->power;
    RigPlan plan{145825000,145825000,false,false,2.,RigProfile::tunnel_fm_data};
    plan.tunnel_echo_if=true;
    check(rig.tune(plan).empty()&&f->split==1&&f->mode[0]==Bytes({5,0,1})&&
          f->mode[1]==Bytes({5,1,1})&&f->freq[0]==frequency_bytes(plan.rx_dial_hz)&&
          f->freq[1]==frequency_bytes(plan.tx_dial_hz)&&f->audio[0x84]==Bytes{1}&&
          f->audio[0x91]==Bytes{3}&&f->keyed==0,
          "Tunnel echo IF did not configure FM IF receive with independent FM-D USB transmit");
    const auto output_select_writes=[&] {
        return std::count_if(f->commands.begin(),f->commands.end(),[](const Bytes& c) {
            return c.size()==5&&c[0]==0x1a&&c[1]==0x05&&c[2]==0&&c[3]==0x84;
        });
    };
    const auto configured_selects=output_select_writes();
    auto illegal=plan;illegal.receive_only=true;illegal.tx_dial_hz=0;
    check(!rig.tune(illegal).empty()&&!f->keyed,"Tunnel echo IF accepted receive-only split");
    illegal=plan;illegal.operator_ptt=true;
    check(!rig.tune(illegal).empty()&&!f->keyed,"Tunnel echo IF accepted external PTT");
    illegal=plan;illegal.wide_rx=true;
    check(!rig.tune(illegal).empty()&&!f->keyed,"Tunnel echo IF accepted USB-D receive");
    illegal=plan;illegal.tone_tenths_hz=670;
    check(!rig.tune(illegal).empty()&&!f->keyed,"Tunnel echo IF accepted repeater tone");
    illegal=plan;illegal.legacy_if_hz=435826000;
    check(!rig.tune(illegal).empty()&&!f->keyed,"Tunnel echo IF accepted Legacy IF");
    illegal=plan;illegal.profile=RigProfile::data;
    check(!rig.tune(illegal).empty()&&!f->keyed,"Non-Tunnel profile accepted Tunnel echo IF");
    const auto before_step=output_select_writes();
    for(int offset:{100,2000,5500,-2000,-5500}) {
        auto stepped=plan;stepped.rx_dial_hz+=offset;
        check(rig.tune(stepped).empty()&&f->freq[0]==frequency_bytes(stepped.rx_dial_hz)&&
              f->freq[1]==frequency_bytes(plan.tx_dial_hz)&&
              f->mode[0]==Bytes({5,0,1})&&f->mode[1]==Bytes({5,1,1})&&
              f->audio[0x84]==Bytes{1}&&output_select_writes()==before_step,
              "Tunnel echo correction changed the uplink, IF output or FM-D split");
    }
    check(rig.key_transmit([]{return true;}).empty()&&f->keyed==1&&
          output_select_writes()==configured_selects,
          "Tunnel echo IF reconfigured the shared audio output at PTT");
    check(rig.finish_transmit().empty()&&!f->keyed&&output_select_writes()==configured_selects,
          "Tunnel echo IF did not return to receive without a mode transition");
    check(rig.release().empty()&&f->audio==saved_audio&&f->mode==saved_mode&&
          f->freq==saved_freq&&f->power==saved_power&&!f->keyed,
          "Tunnel echo IF did not restore the independently saved radio settings");

    auto rejected_transport=std::make_unique<FakeCiv>();auto* rejected=rejected_transport.get();
    rejected->audio[0x84]={0};rejected->ignore_if_select=true;
    Rig rejected_rig(std::move(rejected_transport));
    check(!rejected_rig.tune(plan).empty()&&!rejected->keyed,
          "Tunnel echo IF output selection readback failure was accepted");
}
void legacy_satellite_if() {
    auto transport=std::make_unique<FakeCiv>();auto* f=transport.get();Rig rig(std::move(transport));
    f->audio[0x84]={0};f->audio[0x85]={0,0x42};f->audio[0x86]={0,0x55};
    const auto saved_audio=f->audio;
    const auto saved_mode=f->mode;
    const auto saved_freq=f->freq;
    const auto saved_power=f->power;

    // The logical channel remains in the Legacy plan while CI-V tunes the
    // separately calculated physical RF dial that puts it inside 12 kHz IF.
    RigPlan rx{435612123,0,false,true,{},RigProfile::data};
    rx.legacy_if_hz=435612823;
    check(rig.tune(rx).empty()&&f->mode[0]==Bytes({5,0,1})&&
          f->freq[0]==frequency_bytes(435612823)&&f->audio[0x84]==Bytes{1}&&
          f->audio[0x86]==Bytes({0,0x55})&&!f->keyed&&
          std::none_of(f->commands.begin(),f->commands.end(),[](const Bytes& c) {
              return c.size()>=2&&((c[0]==0x1a&&c[1]==3)||
                  (c[0]==0x16&&(c[1]==0x22||c[1]==0x48)));
          }),
          "Legacy satellite IF did not select FM FIL1 and tune its physical center");

    // Leaving IF mode must retune the logical dial and restore ordinary USB
    // output, even though the public rig profile is DATA in both plans.
    rx.legacy_if_hz=0;
    check(rig.tune(rx).empty()&&f->mode[0]==Bytes({1,1,1})&&
          f->freq[0]==frequency_bytes(435612123)&&f->audio[0x84]==Bytes{0}&&
          f->audio[0x85]==Bytes({0,0x42})&&f->audio[0x86]==Bytes({0,0x55}),
          "Legacy AF handoff did not restore USB output or logical radio dial");

    auto split=RigPlan{435612123,145965123,true,false,2.,RigProfile::data};
    split.legacy_if_hz=435612823;
    check(rig.tune(split).empty()&&f->mode[0]==Bytes({5,0,1})&&
          f->mode[1]==Bytes({0,1,1})&&f->freq[0]==frequency_bytes(435612823)&&
          f->freq[1]==frequency_bytes(split.tx_dial_hz)&&f->split==1&&
          f->audio[0x84]==Bytes{1}&&f->audio[0x91]==Bytes{3}&&!f->keyed,
          "Legacy IF setup changed the normal USB-D/LSB-D split or keyed PTT");
    const auto key_count=std::count(f->commands.begin(),f->commands.end(),Bytes{0x1c,0,1});
    check(rig.key_transmit([]{return true;}).empty()&&f->keyed==1&&
          std::count(f->commands.begin(),f->commands.end(),Bytes{0x1c,0,1})==key_count+1,
          "Explicit Legacy IF split transmission was not available");
    check(rig.finish_transmit().empty()&&rig.release().empty()&&
          f->audio==saved_audio&&f->mode==saved_mode&&f->freq==saved_freq&&f->power==saved_power&&
          !f->keyed,"Legacy IF TX and release did not restore borrowed radio state");

    for(double bad:{-1.,std::numeric_limits<double>::quiet_NaN(),
                    std::numeric_limits<double>::infinity()}) {
        auto t=std::make_unique<FakeCiv>();auto* fake=t.get();Rig candidate(std::move(t));
        auto invalid=rx;invalid.legacy_if_hz=bad;
        check(!candidate.tune(invalid).empty()&&!fake->opened&&!fake->keyed,
              "Legacy IF accepted an invalid center or unrelated rig profile");
    }
    auto wrong_profile=rx;wrong_profile.profile=RigProfile::fm_voice;wrong_profile.legacy_if_hz=435612823;
    auto wrong_transport=std::make_unique<FakeCiv>();auto* wrong=wrong_transport.get();Rig wrong_rig(std::move(wrong_transport));
    check(!wrong_rig.tune(wrong_profile).empty()&&!wrong->opened&&!wrong->keyed,
          "Legacy IF was accepted for an unrelated rig profile");
    auto borrowed=rx;borrowed.legacy_if_hz=435612823;borrowed.operator_ptt=true;
    auto t=std::make_unique<FakeCiv>();auto* fake=t.get();Rig candidate(std::move(t));
    check(!candidate.tune(borrowed).empty()&&!fake->opened&&!fake->keyed,
          "Legacy IF allowed externally controlled PTT");
    // Only an IF-capable consumer opts into this split. Changing
    // ownership must keep PTT manual even with an approved power setting.
    split.operator_ptt=true;
    split.operator_console_if=true;
    check(candidate.tune(split).empty()&&fake->audio[0x84]==Bytes{1}&&fake->split==1&&
          fake->mode[1]==Bytes({0,1,1})&&fake->freq[1]==frequency_bytes(split.tx_dial_hz)&&
          !candidate.key_transmit([]{return true;}).empty()&&!fake->keyed,
          "An externally operated Matrix IF split failed setup or allowed CI-V PTT");
    split.operator_ptt=false;
    check(!candidate.tune(split).empty()&&!fake->keyed&&candidate.release().empty(),
          "Matrix IF ownership leaked into a software-keyed split");
}
void voice_profiles() {
    const RigPlan park{440000000,0,false,true,{},RigProfile::quiet};
    const RigPlan fm{437801640,145989423,false,false,2.,RigProfile::fm_voice,670};
    const RigPlan voice{435612123,145965123,true,false,.5,RigProfile::ssb_voice};
    for (bool short_tone : {false,true}) {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        if(short_tone) {
            f->tones[0].squelch={0x08,0x85};
            f->tones[1].repeater={0x08,0x85};
        }
        f->audio[0x46]={1};f->audio[0x91]={1};
        const auto saved_dial=f->freq,saved_modes=f->mode;
        const auto saved_audio=f->audio;
        const auto saved_tones=f->tones;
        const auto saved_power=f->power;
        bool active=true;
        check(rig.tune(park).empty()&&f->split==0&&f->mode[0]==Bytes({5,0,1})&&
              f->freq[0]==Bytes({0,0,0,0x40,4})&&f->freq[1]==saved_dial[1]&&
              f->tones[0].enabled==0x43&&f->tones[0].squelch==(short_tone?Bytes{0x25,0x41}:Bytes{0,0x25,0x41})&&
              rig.transmit_state(active).empty()&&!active&&!rig.key_transmit().empty(),
              "quiet parking or TSQL failed");
        check(std::count(f->commands.begin(),f->commands.end(),Bytes{0x07})==1,"voice did not select VFO");
        check(rig.tune(fm).empty()&&f->split==1&&f->mode[0]==Bytes({5,0,1})&&f->mode[1]==Bytes({5,0,1})&&
              f->tones[0].enabled==0&&f->tones[1].enabled==0x42&&
              f->tones[1].repeater==(short_tone?Bytes{0x06,0x70}:Bytes{0,0x06,0x70})&&
              f->audio[0x90]==Bytes{0}&&f->audio[0x91]==Bytes{1}&&f->audio[0x46]==Bytes{0}&&
              rig.rf_power_level()&&!rig.key_transmit().empty(),
              "split FM microphone routing or TX-only repeater tone failed");
        auto next=fm;next.tx_dial_hz+=13;next.rx_dial_hz-=40;
        const auto before=f->commands.size();
        check(rig.tune(next).empty()&&f->commands.size()-before<=10&&
              std::none_of(f->commands.begin()+before,f->commands.end(),[](const Bytes& b) {
                  return b[0]==0x07||b[0]==0x1b||b[0]==0x14;
              }),"ordinary FM tracking reconfigured the tone, power or VFOs");
        check(rig.tune(next,true).empty(),"static FM check failed");
        next.tone_tenths_hz=744;
        check(rig.tune(next).empty()&&f->tones[1].repeater.back()==0x44,"access tone did not change");
        next.tone_tenths_hz=0;
        check(rig.tune(next).empty()&&f->tones[1].enabled==0,"simple FM kept an access tone");
        check(rig.tune(voice).empty()&&f->split&&f->mode[0]==Bytes({1,0,1})&&f->mode[1]==Bytes({0,0,1})&&
              f->tones==saved_tones&&f->audio[0x90]==Bytes{0}&&f->audio[0x91]==Bytes{1}&&
              !rig.key_transmit().empty()&&!rig.usb_mod_level(),"SSB voice setup or FM handoff failed");
        next=voice;next.tx_lsb=false;
        check(rig.tune(next).empty()&&f->mode[1]==Bytes({1,0,1}),"non-inverting voice sideband");
        next.profile=RigProfile::data;
        check(rig.tune(next).empty()&&f->mode[0]==Bytes({1,1,1})&&f->mode[1]==Bytes({1,1,1})&&
              f->audio[0x90]==saved_audio.at(0x90)&&f->audio[0x91]==Bytes{3}&&rig.usb_mod_level(),
              "voice to data handoff failed");
        check(rig.tune(fm).empty()&&rig.release().empty()&&f->freq==saved_dial&&f->mode==saved_modes&&
              f->audio==saved_audio&&f->tones==saved_tones&&f->power==saved_power&&!f->split,
              "FM release did not restore dials, tones, inputs and power");
        check(std::none_of(f->commands.begin(),f->commands.end(),[](const Bytes& b) {
            return b.size()==3&&b[0]==0x1c&&b[1]==0;
        }),"voice control sent a PTT command");
    }
    for(auto profile:{park,voice,fm}) {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        f->keyed=1;
        check(!rig.tune(profile).empty()&&f->reads_only(),"initial mic PTT overwritten");
        f->keyed=0;
        check(rig.tune(profile).empty(),"setup after releasing mic PTT");
        f->commands.clear();f->keyed=1;
        bool active=false;
        check(rig.transmit_state(active).empty()&&active,"mic PTT not detected");
        profile.rx_dial_hz+=250;
        check(!rig.tune(profile,false,true).empty()&&!rig.tune(profile).empty()&&
              f->reads_only()&&f->keyed,"retuned or unkeyed physical PTT");
    }
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        auto invalid=fm;invalid.tone_tenths_hz=679;
        check(!rig.tune(invalid).empty()&&!f->opens,"invalid FM tone requested hardware access");
        f->ignore_tones=true;
        check(!rig.tune(park).empty(),"unverified quiet squelch accepted");
    }
    for (const auto& malformed:{Bytes{0,0x07,0xff},Bytes{0,0x99,0x99}}) {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        f->tones[0].squelch=malformed;
        check(!rig.tune(park).empty()&&f->tones[0].squelch==malformed,
              "malformed FM tone snapshot accepted for restoration");
    }
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        check(rig.tune(fm).empty(),"FM handoff change fixture");
        f->tones[1].repeater={0,0x07,0x44};
        check(!rig.tune(park).empty()&&f->tones[1].repeater==Bytes({0,0x07,0x44}),
              "FM handoff overwrote an operator tone change");
    }
}
void matrix_fm_profile() {
    const RigPlan plan{436795000,145850000,false,false,35.,RigProfile::matrix_fm_data,670,true};
    auto no_tone=plan;no_tone.tone_tenths_hz=0;
    auto narrow=plan;narrow.wide_rx=false;
    auto receive_only=plan;receive_only.receive_only=true;receive_only.tx_power_watts.reset();
    auto wrong_tone=plan;wrong_tone.tone_tenths_hz=744;
    auto no_power=plan;no_power.tx_power_watts.reset();
    auto lsb=plan;lsb.tx_lsb=true;
    for(const auto& invalid:{no_tone,narrow,receive_only,wrong_tone,no_power,lsb}) {
        auto transport=std::make_unique<FakeCiv>();auto* f=transport.get();Rig rig(std::move(transport));
        check(!rig.tune(invalid).empty()&&!f->opens,
              "Matrix FM accepted a missing access tone, narrow receive or RX-only uplink");
    }
    auto transport=std::make_unique<FakeCiv>();auto* f=transport.get();Rig rig(std::move(transport));
    const auto saved_freq=f->freq;
    const auto saved_mode=f->mode;
    const auto saved_audio=f->audio;
    const auto saved_tones=f->tones;
    const auto saved_power=f->power;
    check(rig.tune(plan).empty()&&f->split==1&&f->mode[0]==Bytes({1,1,1})&&
          f->audio.at(3)==Bytes{0x26}&&f->mode[1]==Bytes({5,1,2})&&f->tones[1].enabled==0x42&&
          f->tones[1].repeater==Bytes({0,0x06,0x70})&&f->audio[0x91]==Bytes{3}&&
          rig.usb_mod_level()&&rig.rf_power_level()&&!f->keyed,
          "Matrix FM did not prepare USB-D receive and toned FM-D split without keying");
    bool active=true;
    check(rig.transmit_state(active).empty()&&!active&&!f->keyed,
          "Matrix FM receive monitoring keyed the radio before an explicit send");
    const auto keys=[&] {
        return std::count(f->commands.begin(),f->commands.end(),Bytes{0x1c,0,1});
    };
    const auto count=keys();
    check(rig.key_transmit([] {return false;}).find("cancelled")!=std::string::npos&&
          keys()==count&&!f->keyed,"Cancelled Matrix FM transmission sent PTT");
    check(rig.tune(plan,true).empty()&&rig.key_transmit([] {return true;}).empty()&&
          keys()==count+1&&f->keyed&&f->split==1,
          "Authorized Matrix FM transmission did not verify and key split PTT");
    check(rig.finish_transmit().empty()&&!f->keyed&&rig.release().empty()&&
          f->freq==saved_freq&&f->mode==saved_mode&&f->audio==saved_audio&&
          f->tones==saved_tones&&f->power==saved_power&&f->split==0,
          "Matrix FM release did not restore borrowed radio state");

    auto ignored_transport=std::make_unique<FakeCiv>();auto* ignored=ignored_transport.get();Rig ignored_rig(std::move(ignored_transport));
    ignored->ignore_tones=true;
    check(!ignored_rig.tune(plan).empty()&&!ignored->keyed,
          "Matrix FM setup accepted unverified access-tone state");
}
void explicit_keying() {
    const RigPlan plan{435612123,145965123,true,false,.5};
    const auto keys=[](const FakeCiv& f) {
        return std::count(f.commands.begin(),f.commands.end(),Bytes{0x1c,0,1});
    };
    for(int condition=0;condition<7;++condition) {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();
        Rig rig(std::move(t));
        check(rig.tune(plan).empty()&&keys(*f)==0,"passive setup keyed");
        const auto original=f->freq;
        if(condition==1)f->audio[0x46]={1};
        if(condition==2)f->keyed=1;
        if(condition==3)f->audio[0x91]={1};
        if(condition==4)f->power[3]={0,4};
        if(condition==5)f->lost_key_ack=true;
        if(condition==6)f->freq[1][0]^=1;
        const auto result=rig.key_transmit();
        if(condition==0) {
            bool active=false;
            check(result.empty()&&keys(*f)==1&&f->keyed==1&&rig.transmit_state(active).empty()&&active,
                  "explicit verified PTT did not key");
            auto meters=rig.transmit_meters();
            check(meters.forward==0&&meters.alc==38&&!meters.vd&&!meters.swr&&f->meter_deadlines.size()==2,
                  "standard raw meters lost zero or valid ALC or requested extended readings");
            f->meter_deadlines.clear();
            meters=rig.transmit_meters(std::chrono::milliseconds(100),true);
            check(meters.forward==0&&meters.alc==38&&meters.swr==0&&meters.vd==81&&f->keyed,
                  "extended readings lost zero SWR or supply voltage");
            check(f->meter_deadlines.size()==4&&std::all_of(f->meter_deadlines.begin(),f->meter_deadlines.end(),
                  [&](auto deadline){return deadline==f->meter_deadlines.front();}),
                  "extended meter reads did not share one deadline");
            f->meter_deadlines.clear();
            meters=rig.transmit_meters(std::chrono::milliseconds(20),true);
            check(meters.forward==0&&meters.alc==38&&!meters.vd&&!meters.swr&&f->meter_deadlines.size()==2,
                  "extended readings did not yield to the primary meters on a short budget");
            f->swr_meter={0,0x8a};f->vd_meter={2,0x56};
            meters=rig.transmit_meters(std::chrono::milliseconds(100),true);
            check(meters.forward==0&&meters.alc==38&&!meters.swr&&!meters.vd&&f->keyed,
                  "invalid BCD or out-of-range extended meter accepted");
            f->unsupported_alc=true;
            meters=rig.transmit_meters();
            check(meters.forward==0&&!meters.alc,"partial unsupported meter lost independent value");
            f->unsupported_po=true;
            meters=rig.transmit_meters();
            check(!meters.forward&&!meters.alc&&f->keyed,"unsupported meter altered TX");
            f->unsupported_alc=f->unsupported_po=false;
            f->po_meter={0};f->alc_meter={2,0x60};
            meters=rig.transmit_meters();
            check(!meters.forward&&!meters.alc,"partial or out-of-range meter accepted");
            f->slow_meters=true;
            const auto before=std::chrono::steady_clock::now();
            meters=rig.transmit_meters(std::chrono::milliseconds(25),true);
            check(!meters.forward&&!meters.alc&&!meters.swr&&!meters.vd&&
                  std::chrono::steady_clock::now()-before<std::chrono::milliseconds(250),
                  "optional meters exceeded their shared short budget");
            f->slow_meters=false;
            check(rig.finish_transmit().empty()&&!f->keyed,"PTT did not return RX");
            check(rig.release().empty(),"keyed session did not restore");
        } else if(condition==5) {
            check(!result.empty()&&keys(*f)==1&&!f->keyed,"uncertain key left TX active");
            check(!rig.key_transmit().empty()&&keys(*f)==1,"uncertain TX was retried");
        } else {
            check(!result.empty()&&keys(*f)==0,"invalid preflight keyed");
            check(f->freq==original||(condition==6&&f->freq[0]==original[0]),"key preflight changed a dial");
        }
        f->keyed=0;f->audio[0x46]={0};
    }
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();
        Rig rig(std::move(t));
        check(rig.tune(plan).empty(),"final authorization fixture");
        const auto configured=f->freq;
        int called=0;
        check(!rig.key_transmit([&] {
            ++called;
            check(f->freq==configured,"final authorization preceded VFO restoration");
            return false;
        }).empty()&&called==1&&keys(*f)==0&&!f->keyed,
              "cancelled final authorization keyed");
    }
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();
        Rig rig(std::move(t));
        check(rig.tune(plan).empty()&&rig.key_transmit().empty(),"shutdown fixture");
        check(rig.release(false).empty()&&!f->keyed,"release(false) retained owned CI-V PTT");
    }
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();
        Rig rig(std::move(t));
        check(rig.tune(plan).empty(),"manual fixture");
        f->keyed=1;f->held_ptt=true;
        check(!rig.finish_transmit(true).empty()&&f->keyed==1&&keys(*f)==0,
              "held external PTT falsely reported RX");
        f->keyed=0;
    }
}
void extended_radio() {
    const auto writes_power=[](const Bytes& cmd) {
        return cmd.size()==4&&cmd[0]==0x14&&cmd[1]==0x0a;
    };
    // Stock frequency tables are not hardware capability checks.
    const RigPlan extended{145965000,170100000,false,false,2.};
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        const auto original=f->freq;
        check(rig.tune({230000000,0,false,true}).empty()&&f->freq[0]==Bytes{0,0,0,0x30,0x02},
              "stock receive gap prevented general coverage");
        check(rig.tune({145965000,170000000,false,false}).empty()&&
              f->freq[1]==Bytes{0,0,0,0x70,0x01},"stock TX limit blocked VFO setup");
        check(!rig.key_transmit().empty()&&rig.release().empty()&&f->freq==original,
              "unpowered extended setup keyed or lost original dials");
    }
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        auto invalid=extended;invalid.tx_power_watts=50.01;
        check(!rig.tune(invalid).empty()&&f->opens==0,"excess power accepted");
        invalid.tx_power_watts=std::numeric_limits<double>::quiet_NaN();
        check(!rig.tune(invalid).empty()&&f->opens==0,"NaN power accepted");
        invalid=extended;invalid.tx_dial_hz=10000000000.;
        check(!rig.tune(invalid).empty()&&f->opens==0,"unrepresentable dial accepted");
        const auto saved_power=f->power;const auto saved_freq=f->freq;
        check(rig.tune(extended).empty()&&rig.rf_power_level()==10,"extended TX power setup failed");
        check(std::any_of(f->commands.begin(),f->commands.end(),writes_power),"extended TX skipped power control");
        check(rig.tune(extended,true).empty()&&rig.key_transmit().empty(),"extended TX preflight failed");
        auto change=extended;change.tx_power_watts=3.;f->commands.clear();
        check(!rig.tune(change,true,true).empty()&&f->commands.empty(),"power changed during TX");
        check(rig.finish_transmit().empty(),"extended TX did not return to RX");
        check(rig.release().empty()&&f->power==saved_power&&f->freq==saved_freq,
              "extended TX did not restore radio state");
    }
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        check(rig.tune(extended).empty(),"extended power guard setup failed");
        f->power[3]={0,0x11};f->commands.clear();
        check(!rig.key_transmit().empty()&&!f->keyed,"extended TX ignored changed RF control");
    }
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        auto no_power=extended;no_power.tx_power_watts.reset();
        check(rig.tune(no_power).empty()&&!rig.rf_power_level()&&!rig.key_transmit().empty()&&!f->keyed,
              "unpowered setup keyed");
    }
    // Small Doppler corrections may cross a stock band edge or a decimal
    // BCD boundary without changing the radio's broad power group.
    for(double edge:{144000000.,400000000.,430000000.}) {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        RigPlan p{435612123,edge-10,false,false,1.};
        const auto saved_power=f->power;const auto saved_freq=f->freq;
        check(rig.tune(p).empty(),"edge setup failed");
        f->keyed=1;f->commands.clear();p.tx_dial_hz=edge+10;
        check(rig.tune(p,true,true).empty()&&
              std::none_of(f->commands.begin(),f->commands.end(),writes_power)&&
              std::none_of(f->commands.begin(),f->commands.end(),[](const Bytes& c){return c==Bytes{7,0xb0};}),
              "edge Doppler changed power or exchanged VFOs during TX");
        f->keyed=0;
        check(rig.release().empty()&&f->power==saved_power&&f->freq==saved_freq,
              "edge radio restoration failed");
    }
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        f->wrong_tx=true;
        check(!rig.tune(extended).empty()&&!f->keyed,"extended TX readback failure ignored");
    }
}
void tracked_power() {
    RigPlan plan{145965123,435612123,true,false,35.};
    plan.track_tx_power=true;
    const auto writes_power=[](const Bytes& c){return c.size()==4&&c[0]==0x14;};
    for(bool manual:{false,true}) {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        const auto saved_power=f->power;
        const auto saved_freq=f->freq;
        check(rig.tune(plan).empty(),"Auto uplink setup failed");
        auto step=plan;step.tx_power_watts=20.;step.rx_dial_hz-=10;step.tx_dial_hz+=20;
        f->commands.clear();f->keyed=1;
        check(!rig.tune(step,false,true).empty()&&f->commands.empty(),
              "unmanaged external PTT authorized power tracking");
        f->keyed=0;
        if(manual) {
            bool active=false;
            check(rig.transmit_state(active,true).empty()&&!active,"manual preparation failed");
            f->keyed=1;f->commands.clear();
            check(!rig.tune(step,false,true).empty()&&f->commands.empty(),
                  "manual preparation was treated as verified TX");
            check(rig.transmit_state(active,true).empty()&&active,"manual TX was not verified");
        } else check(rig.key_transmit().empty(),"CI-V Auto keying failed");
        f->commands.clear();
        auto changed=step;changed.tx_dial_hz=145850000;
        check(!rig.tune(changed,false,true).empty()&&f->commands.empty(),
              "tracked power permitted a keyed band change");
        changed=step;changed.track_tx_power=false;
        check(!rig.tune(changed,false,true).empty()&&f->commands.empty(),
              "tracking permission changed during TX");
        check(rig.tune(step,false,true).empty()&&f->keyed&&rig.rf_power_level()==145&&
              f->power[4]==Bytes({1,0x45})&&f->power[3]==saved_power[3],
              "tracked split power or Doppler step failed");
        step.tx_power_watts=20.01;
        check(rig.tune(step,false,true).empty()&&std::count_if(f->commands.begin(),f->commands.end(),writes_power)==1,
              "sub-step change rewrote the RF register");
        step.tx_power_watts=25.;
        check(rig.tune(step,false,true).empty()&&rig.rf_power_level()==181&&f->keyed&&
              std::count_if(f->commands.begin(),f->commands.end(),writes_power)==2&&
              std::none_of(f->commands.begin(),f->commands.end(),[](const Bytes& c){
                  return c[0]==7||(c[0]==0x0f&&c.size()>1)||(c[0]==0x1c&&c.size()>2);
              }),"tracked rise disturbed PTT, VFOs or split");
        f->keyed=manual?0:1;
        check(rig.finish_transmit(manual).empty()&&rig.release().empty()&&
              f->power==saved_power&&f->freq==saved_freq&&!f->keyed,
              "tracked power did not restore the borrowed controls");
    }
    for(int failure=0;failure<5;++failure) {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        check(rig.tune(plan).empty()&&rig.key_transmit().empty(),"power failure setup failed");
        if(failure==0)f->power[4]={0,9};
        if(failure==1)f->wrong_tx=true;
        if(failure==2)f->keyed=0;
        if(failure==3)f->reject_power=true;
        if(failure==4)f->ignore_power=true;
        f->commands.clear();
        auto step=plan;step.tx_power_watts=25.;
        check(!rig.tune(step,false,true).empty()&&!f->keyed&&!rig.rf_power_level()&&
              std::count_if(f->commands.begin(),f->commands.end(),writes_power)==(failure>=3?1:0),
              "unverified TX power accepted or retried");
        if(failure==0)check(f->power[4]==Bytes({0,9}),"operator's lower RF level was overwritten");
        check(!rig.release().empty(),"uncertain TX power reported successful restoration");
    }
    auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
    auto fixed=plan;fixed.track_tx_power=false;
    check(rig.tune(fixed).empty()&&rig.key_transmit().empty(),"fixed power setup failed");
    f->commands.clear();
    check(!rig.tune(plan,false,true).empty()&&f->commands.empty(),"enabled tracking after keying");
}
void controlled_power() {
    const RigPlan plan{435612123,145965123,true,false,2.};
    const auto writes_power=[](const Bytes& cmd){return cmd.size()==4&&cmd[0]==0x14;};
    const auto exchanges=[](const Bytes& cmd){return cmd==Bytes{0x07,0xb0};};
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();
        const auto saved_power=f->power;const auto saved_freq=f->freq;const auto saved_mode=f->mode;
        Rig rig(std::move(t));
        check(rig.tune(plan).empty(),"power acquisition failed");
        check(f->power[3]==Bytes({0,0x10})&&f->power[4]==saved_power[4],"power set wrong split band");
        f->commands.clear();
        check(rig.tune(plan).empty()&&f->commands.empty(),"stationary power update sent commands");
        auto step=plan;step.rx_dial_hz++;step.tx_dial_hz++;
        check(rig.tune(step).empty()&&std::none_of(f->commands.begin(),f->commands.end(),exchanges)&&
              std::none_of(f->commands.begin(),f->commands.end(),writes_power),"Doppler tick exchanged or rewrote power");
        f->commands.clear();
        check(rig.tune(step,true).empty()&&std::count_if(f->commands.begin(),f->commands.end(),exchanges)==2&&
              std::none_of(f->commands.begin(),f->commands.end(),writes_power),"requested power verification failed");
        auto other=plan;other.rx_dial_hz=145875000;other.tx_dial_hz=435110000;other.tx_lsb=false;
        check(rig.tune(other).empty()&&f->power[3]==saved_power[3]&&f->power[4]==Bytes({0,0x13}),
              "band change lost borrowed power setting");
        check(rig.release().empty()&&f->power==saved_power&&f->freq==saved_freq&&f->mode==saved_mode,
              "radio power or dials not restored");
    }
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();
        Rig rig(std::move(t));
        check(rig.tune({145965000,0,false,true,2.}).empty(),"passive optional power failed");
        check(std::count(f->commands.begin(),f->commands.end(),Bytes{0x07})==1&&
              std::none_of(f->commands.begin(),f->commands.end(),[](const Bytes& c){
                  return c[0]==0x14||(c[0]==7&&c.size()!=1);
              }),"passive listener touched power or exchanged VFOs");
    }
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        auto low=plan;low.tx_power_watts=.5; // 1% of the VHF rated output.
        check(rig.tune(low).empty()&&f->power[3]==Bytes({0,3}),"one-percent control failed");
        f->keyed=1;f->commands.clear();
        low.rx_dial_hz+=50;low.tx_dial_hz-=20;
        check(rig.tune(low,true,true).empty()&&f->freq[1][0]==3&&
              std::none_of(f->commands.begin(),f->commands.end(),exchanges)&&
              std::none_of(f->commands.begin(),f->commands.end(),writes_power),
              "TX Doppler tracking exchanged VFOs or changed drive");
        auto change=low;change.tx_power_watts=2.;f->commands.clear();
        check(!rig.tune(change,true,true).empty()&&f->commands.empty(),"power changed during TX");
        f->keyed=0;
        check(rig.tune(change,true).empty()&&f->power[3]==Bytes({0,0x10}),"RX power update failed");
        check(rig.release().empty(),"one-percent restoration failed");
    }
    // A station can have external attenuation or inefficient antennas. The
    // declared station power can be below the radio's nominal minimum.
    for(double watts:{.000001,.002,.1}) {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        const auto saved_power=f->power;const auto saved_freq=f->freq;const auto saved_mode=f->mode;
        auto low=plan;low.tx_power_watts=watts;
        check(rig.tune(low).empty()&&f->power[3]==Bytes({0,3}),
              "positive sub-percent power did not select 1%");
        check(std::find(f->commands.begin(),f->commands.end(),Bytes({0x14,0x0a,0,3}))!=f->commands.end(),
              "minimum RF POWER write missing");
        check(rig.tune(low,true).empty()&&rig.key_transmit().empty()&&f->keyed,
              "verified minimum setting could not key");
        check(rig.finish_transmit().empty(),"minimum setting did not return to RX");
        auto higher=low;higher.tx_power_watts=1.;
        check(rig.tune(higher,true).empty()&&f->power[3]==Bytes({0,5}),
              "leaving the minimum setting did not apply the higher power");
        check(rig.release().empty()&&f->power==saved_power&&f->freq==saved_freq&&f->mode==saved_mode,
              "minimum setting did not restore the original radio state");
    }
    // RigPlan carries the already planned power. Even values above 4 W
    // are literal watts here; only the satellite planner interprets the
    // operator's full-range selection.
    struct PowerCase {double dial,watts;int band;Bytes raw;};
    for(const auto& c:std::vector<PowerCase>{
            {145965123,5.,3,{0,0x26}}, {145965123,6.,3,{0,0x31}},
            {145965123,40.,3,{2,0x04}}, {145965123,50.,3,{2,0x55}},
            {435110000,35.,4,{2,0x55}}, {14200000,100.,0,{2,0x55}}}) {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        const auto saved_power=f->power;const auto saved_freq=f->freq;const auto saved_mode=f->mode;
        RigPlan high{435612123,c.dial,true,false,c.watts};
        check(rig.tune(high).empty()&&f->power[c.band]==c.raw,
              "planned high power did not set the expected RF control");
        check(rig.tune(high,true).empty()&&rig.key_transmit().empty()&&f->keyed,
              "verified high power could not key");
        f->commands.clear();high.rx_dial_hz+=10;high.tx_dial_hz-=10;
        check(rig.tune(high,true,true).empty()&&
              std::none_of(f->commands.begin(),f->commands.end(),writes_power)&&
              std::none_of(f->commands.begin(),f->commands.end(),exchanges),
              "high-power Doppler update changed the RF control");
        check(rig.finish_transmit().empty()&&rig.release().empty()&&
              f->power==saved_power&&f->freq==saved_freq&&f->mode==saved_mode,
              "high-power session did not restore the original radio state");
    }
    for(const auto& c:std::vector<PowerCase>{
            {145965123,50.01,3,{}}, {435110000,35.01,4,{}}, {14200000,100.01,0,{}}}) {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        check(!rig.tune({435612123,c.dial,true,false,c.watts}).empty()&&!f->opens,
              "power beyond the nominal radio scale was accepted");
    }
    {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        check(rig.tune({435612123,145965123,true,false,50.}).empty(),"full-power guard setup failed");
        f->power[3]={2,0x54};
        check(!rig.key_transmit().empty()&&!f->keyed,"full-power preflight ignored changed RF control");
    }
    for(int problem=0;problem<6;++problem) {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();
        Rig rig(std::move(t));
        check(rig.tune(plan).empty(),"power guard setup failed");
        const auto saved=f->freq;
        if(problem==0)f->power[3]={0,0x11}; // Front-panel change.
        if(problem==1)f->keyed=1;
        if(problem==2)f->power[3]={2,0x99}; // Invalid BCD range.
        if(problem==3)f->timeout=true;
        if(problem==5)f->power[3]={0,9}; // A lower front-panel limit stays authoritative.
        f->commands.clear();
        if(problem==4) {
            check(rig.release(false).empty()&&f->commands.empty()&&f->power[3]==Bytes({0,0x10}),
                  "nonrestoring TX handoff wrote power");
            continue;
        }
        check(!rig.tune(plan,true).empty()&&std::none_of(f->commands.begin(),f->commands.end(),writes_power),
              "unverified or manual power overwritten");
        if(problem<2||problem==5)check(f->freq==saved,"manual power or PTT check left exchanged VFOs");
        if(problem==5)check(f->power[3]==Bytes({0,9}),"lower operator limit was raised");
    }
    for(bool reject:{false,true}) {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();
        f->reject_power=reject;f->ignore_power=!reject;
        Rig rig(std::move(t));
        check(!rig.tune(plan).empty(),"unverified power accepted");
        check(f->freq[0]==Bytes({0x23,0x21,0x61,0x35,4}),"failed power write left VFOs exchanged");
        f->commands.clear();
        check(!rig.tune(plan).empty()&&f->commands.empty(),"partial power write retried");
    }
    for(double value:{0.,-1.,50.01,std::numeric_limits<double>::infinity(),
                      -std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}) {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        auto bad=plan;bad.tx_power_watts=value;
        check(!rig.tune(bad).empty()&&!f->opens,"unsupported power requested hardware access");
    }
}
void handoff() {
    const RigPlan split{435612123,145965123,true,false}, survey{145965000,0,false,true};
    // CI-V 0F can report simplex, DUP- or DUP+. A real IC-7100 on
    // a 147.320 MHz FM repeater returned 12 instead of split off.
    for (auto initial : {0x10,0x11,0x12}) {
        auto transport=std::make_unique<FakeCiv>();
        auto* fake=transport.get();
        fake->split=initial;
        fake->freq[0]={0,0,0x32,0x47,1};
        fake->mode[0]={5,0,3};
        const auto freq=fake->freq,mode=fake->mode;
        Rig rig(std::move(transport));
        check(rig.tune(survey).empty()&&(fake->split==0||fake->split==0x10)&&
              fake->mode[0][0]==1&&fake->freq[1]==freq[1],"repeater to survey handoff");
        check(rig.tune({145964590,0,false,true},true).empty()&&rig.release().empty()&&
              fake->split==initial&&fake->mode==mode&&fake->freq==freq,"repeater state not restored");
    }
    {
        auto transport = std::make_unique<FakeCiv>();
        auto* fake = transport.get();
        fake->recall_band_mode = true;
        const auto before = fake->mode;
        Rig rig(std::move(transport));
        check(rig.tune(survey).empty() && rig.tune({435640000,0,false,true}).empty() &&
              fake->mode[0][0] == 1 && rig.release().empty() && fake->mode == before,
              "survey band recall lost USB mode or initial snapshot");
    }
    bool restored_on_exit = false;
    {
        auto transport = std::make_unique<FakeCiv>();
        auto* fake = transport.get();
        fake->on_close = [&, fake, mode=fake->mode, freq=fake->freq] {
            restored_on_exit = fake->mode == mode && fake->freq == freq && fake->split == 0;
        };
        Rig rig(std::move(transport));
        check(rig.tune(split).empty(), "setup before closing");
    }
    check(restored_on_exit, "destructor closed the port without restoring");
    for (bool survey_only : {false, true}) {
        auto transport = std::make_unique<FakeCiv>();
        auto* fake = transport.get();
        fake->split = survey_only;
        const auto initial_mode = fake->mode;
        const auto initial_freq = fake->freq;
        Rig rig(std::move(transport));
        if (!survey_only) check(rig.tune(split).empty(), "split before survey");
        check(rig.tune(survey).empty(), "survey before restore");
        check(rig.release().empty(), "restore failed");
        check(!fake->opened && fake->split == survey_only && fake->freq == initial_freq &&
              fake->mode == initial_mode, "did not restore original dials, modes, DATA, filters and split");
        if (survey_only) for (const auto& cmd : fake->commands) {
            check(cmd[0] == 0x1a || cmd.size() <= 2 || cmd[1] == 0, "receive-only wrote the unselected VFO");
        }
        fake->commands.clear();
        check(rig.release().empty() && fake->commands.empty(), "duplicate restore");
    }
    for (int i = 0; i < 6; ++i) {
        auto transport = std::make_unique<FakeCiv>();
        auto* fake = transport.get();
        Rig rig(std::move(transport));
        check(rig.tune(split).empty(), "setup before guarded restore");
        fake->commands.clear();
        switch (i) {
        case 0: fake->freq[0][0] = 0x50; break; // Front panel.
        case 1: fake->mode[1][2] = 2; break; // Same sideband, new filter.
        case 2: fake->split = 0; break;
        case 3: fake->keyed = 1; break;
        case 4: fake->timeout = true; break;
        case 5: break; // Explicit release without any CI-V commands.
        }
        if (i == 5) check(rig.release(false).empty() && fake->commands.empty(), "TX pause sent commands");
        else check(!rig.release().empty(), "unsafe restore reported success");
        check(!fake->opened && fake->reads_only(), "unverified handoff wrote to radio");
    }
    for (int i = 0; i < 5; ++i) {
        auto transport = std::make_unique<FakeCiv>();
        auto* fake = transport.get();
        Rig rig(std::move(transport));
        switch (i) {
        case 0: fake->freq[1][0] = 0x9a; break;
        case 1: fake->mode[0] = {1,1}; break;
        case 2: fake->mode[0] = {0x18,0,2}; break;
        case 3: fake->split = 0x13; break; // Undefined for the IC-7100.
        case 4: fake->keyed = 1; break;
        }
        check(!rig.tune(split).empty() && fake->reads_only(), "invalid initial state permitted writes");
    }
    auto transport = std::make_unique<FakeCiv>();
    auto* fake = transport.get();
    Rig rig(std::move(transport));
    check(rig.tune(survey).empty(), "survey setup");
    fake->freq[0][0] = 0x50;
    fake->commands.clear();
    const RigPlan next{145965001,0,false,true};
    check(!rig.tune(next).empty() && !rig.tune(next).empty() && fake->reads_only(),
          "tracking or retry overwrote manual retune");
}
void receive_probe() {
    {
        auto transport=std::make_unique<FakeCiv>();auto* fake=transport.get();Rig rig(std::move(transport));
        const auto frequency=fake->freq,mode=fake->mode;const auto split=fake->split;
        check(rig.check_receive().empty(),"idle receive probe failed");
        check(fake->commands==std::vector<Bytes>{{0x1c,0}},"receive probe sent more than the RX-state query");
        check(!fake->opened&&fake->freq==frequency&&fake->mode==mode&&fake->split==split&&!fake->keyed,
              "receive probe did not close cleanly or changed radio state");
        check(rig.check_receive().empty()&&fake->commands.size()==2,
              "idle probe could not be repeated after closing its transport");
    }
    {
        auto transport=std::make_unique<FakeCiv>();auto* fake=transport.get();Rig rig(std::move(transport));
        fake->keyed=1;
        check(rig.check_receive().find("Cannot verify radio is in RX")!=std::string::npos,
              "receive probe accepted an already-keyed radio");
        check(!fake->opened&&fake->keyed==1&&fake->commands==std::vector<Bytes>{{0x1c,0}},
              "failed receive verification changed radio state or left transport open");
    }
    {
        auto transport=std::make_unique<FakeCiv>();auto* fake=transport.get();Rig rig(std::move(transport));
        fake->lose_on_read=true;
        check(rig.check_receive().find("timed out or disconnected")!=std::string::npos,
              "receive probe hid a missing CI-V reply");
        check(!fake->opened&&fake->commands==std::vector<Bytes>{{0x1c,0}},
              "failed CI-V read did not close after one query");
    }
    {
        auto transport=std::make_unique<FakeCiv>();auto* fake=transport.get();Rig rig(std::move(transport));
        std::stop_source cancelled;cancelled.request_stop();
        const auto error=rig.tune(RigPlan{145950000,0,false,true},false,false,cancelled.get_token());
        check(error=="Radio connection cancelled"&&fake->commands.empty()&&!fake->opened,
              "cancelled serial open proceeded to CI-V traffic");
    }
    {
        auto transport=std::make_unique<FakeCiv>();auto* fake=transport.get();Rig rig(std::move(transport));
        check(rig.tune(RigPlan{145950000,0,false,true}).empty(),"probe idle-guard setup failed");
        fake->commands.clear();
        check(rig.check_receive().find("idle physical IC-7100")!=std::string::npos&&fake->commands.empty(),
              "receive probe acted on an already-configured rig");
        rig.release(false);
    }
}
}
int main() {
    try {
        handoff();voice_profiles();matrix_fm_profile();console_profiles();receive_probe();
        tracked_power();
        blank_memory_vfo();populated_memory_vfo();data_profile();console_receive_only();time_receive_only();tunnel_if_receive_only();tunnel_echo_if_split();legacy_satellite_if();controlled_power();extended_radio();explicit_keying();read_only_reconnect();
        {
            auto transport = std::make_unique<FakeCiv>();
            auto* fake = transport.get();
            Rig rig(std::move(transport));
            const RigPlan plan{435612123,145965123,true,false};
            check(rig.tune(plan).empty(), "static setup failed");
            fake->commands.clear();
            check(rig.tune(plan,true).empty(), "static verification failed");
            const std::vector<Bytes> reads{{0x25,0},{0x25,1},{0x0f},{0x26,0},{0x26,1},
                {0x1a,3},{0x1a,5,0,0x83},{0x1a,5,0,0x84},{0x1a,5,0,0x85},{0x21,1},{0x16,0x22},{0x16,0x40},{0x16,0x41},{0x16,0x48},{0x16,0x46},{0x1a,5,0,0x91},{0x1a,5,0,0x89},{0x1c,3}};
            check(fake->commands == reads, "static check performed a write or omitted state");
            fake->corrupt_readback = true;
            check(!rig.tune(plan,true).empty(), "static manual retune was accepted");
            check(!fake->opened, "static readback failure did not close transport");
        }
        auto transport = std::make_unique<FakeCiv>();
        auto* fake = transport.get();
        Rig rig(std::move(transport));
        check(!rig.tune({std::numeric_limits<double>::quiet_NaN(),145000000,true,false}).empty(), "NaN accepted");
        check(!rig.tune({435000000, std::numeric_limits<double>::infinity(),true,false}).empty(), "infinity accepted");
        check(!rig.tune({-1,145000000,true,false}).empty(), "negative frequency accepted");
        check(!rig.tune({1e10,0,false,true}).empty(), "CI-V receive frequency overflow accepted");
        check(!rig.tune({145965000,0,false,false}).empty(), "zero split TX frequency accepted");
        check(fake->opens == 0, "invalid input opened serial port");
        check(rig.tune({435612123,145965123,true,false}).empty(), "split setup failed");
        const std::vector<Bytes> initial{
            {0x25,0}, {0x25,1}, {0x0f}, {0x26,0}, {0x26,1}, {0x1c,0}, {0x07},
            {0x25,0}, {0x25,1}, {0x0f}, {0x26,0}, {0x26,1}, {0x1c,0},
            {0x0f,0}, {0x25,0,0x23,0x21,0x61,0x35,0x04}, {0x26,0,1,1,1},
            {0x25,1,0x23,0x51,0x96,0x45,0x01}, {0x26,1,0,1,1}, {0x0f,1},
            {0x25,0}, {0x25,1}, {0x0f}, {0x26,0}, {0x26,1},
            {0x1a,3},{0x1a,5,0,0x83},{0x1a,5,0,0x84},{0x1a,5,0,0x85},{0x21,1},{0x16,0x22},{0x16,0x40},{0x16,0x41},{0x16,0x48},{0x16,0x46},{0x1a,5,0,0x91},{0x1a,5,0,0x89},{0x1c,0},{0x1c,3}
        };
        check(fake->commands == initial, "incorrect setup sequence or BCD");
        check(rig.tune({435612123,145965123,true,false}).empty(), "unchanged plan failed");
        check(fake->commands.size() == initial.size(), "unchanged plan sent commands");
        check(rig.tune({435612124,145965124,true,false}).empty(), "tracking update failed");
        check(fake->commands.size() == initial.size()+9, "tracking omitted ownership or dial checks");
        check(rig.tune({145875000,435110000,false,false}).empty(), "USB split failed");
        check(rig.tune({435612789,0,false,true}).empty(), "receive-only failed");
        const auto previous = fake->commands.size();
        fake->corrupt_readback = true;
        check(!rig.tune({435612790,0,false,true}).empty(), "wrong frequency accepted");
        check(!fake->opened, "fault did not close serial");
        fake->corrupt_readback = false;
        check(rig.tune({435612790,0,false,true}).empty(), "recovery failed");
        check(fake->opens == 2 && fake->commands.size() > previous, "recovery did not reinitialize");
        fake->reject_unselected = true;
        check(!rig.tune({435612790,145965123,true,false}).empty(), "negative acknowledgement accepted");
        fake->reject_unselected = false;
        fake->commands.clear();
        check(!rig.tune({435612790,145965123,true,false}).empty() && fake->commands.empty(),
              "partial write retried automatically");
        check(!rig.release().empty(), "unverified write reported restored");
        fake->timeout = true;
        check(!rig.tune({435612790,145965123,true,false}).empty(), "timeout accepted");
        check(!fake->opened, "timeout did not close serial");
        Rig invalid("/tmp/not-a-radio");
        check(!invalid.tune({435612000,0,true,true}).empty(), "arbitrary path accepted");
        std::cout << "satellite CI-V tests passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
