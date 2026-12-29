#pragma once
#include "datapump/satellite/rig.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

// Memory-only serial transport. No device is opened, even on failure.
namespace datapump::satellite::fixture {
struct FakeRadio {
    using Bytes=std::vector<std::uint8_t>;
    struct Tones {
        std::array<Bytes,2> frequencies{Bytes{0,0x08,0x85},Bytes{0,0x08,0x85}};
        std::uint8_t encode=0,squelch=0,dtcs=0;
        bool operator==(const Tones&) const=default;
    };
    std::mutex mutex;
    std::array<Tones,2> tones{};
    std::array<Bytes,2> frequency{Bytes{0,0x40,0x07,0x14,0},Bytes{0,0,0x52,0x46,1}};
    std::array<Bytes,2> mode{Bytes{1,0,2},Bytes{0,0,2}};
    std::array<Bytes,2> power{Bytes{1,0x80},Bytes{1,0x60}};
    std::vector<Bytes> commands;
    std::uint8_t split=0,keyed=0,vox=0,filter_width=0x34,if_output=0;
    std::array<std::uint8_t,256> receive_dsp=[] {
        std::array<std::uint8_t,256> result{};
        result[0x12]=1;
        return result;
    }();
    std::atomic<bool> key_entered=false;
    std::atomic<bool> throw_vox=false;
    std::atomic<bool> pause_power=false, power_waiting=false;
    unsigned key_delay_ms=0;
    unsigned vox_queries=0, throw_vox_query=0;
    bool muted_usb_mod=false, held_ptt=false, unsupported_po=false, unsupported_alc=false;
    unsigned usb_mod_level=128;
    Bytes po_meter{0,0}, alc_meter{0,0x38}, swr_meter{0,0x42}, vd_meter{0,0x83};
};
class LocalRadio final:public CivTransport {
    std::shared_ptr<FakeRadio> radio;
    std::deque<std::uint8_t> input;
public:
    explicit LocalRadio(std::shared_ptr<FakeRadio> r):radio(std::move(r)) {}
    bool open(std::string&) override {return true;}
    void close() noexcept override {input.clear();}
    bool write(std::span<const std::uint8_t> frame,Deadline end) override {
        std::lock_guard lock(radio->mutex);
        using Bytes=FakeRadio::Bytes;
        Bytes c(frame.begin()+4,frame.end()-1),r;
        radio->commands.push_back(c);
        if(c==Bytes{0x14,0x0a}&&radio->pause_power) {
            radio->power_waiting=true;
            while(radio->pause_power&&std::chrono::steady_clock::now()<end)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            if(radio->pause_power)throw std::runtime_error("paused power read exceeded test deadline");
        }
        if(c==Bytes{0x16,0x46}&&++radio->vox_queries==radio->throw_vox_query) {
            radio->keyed=1; // Operator keys while fresh setup is in flight.
            throw std::runtime_error("manual PTT during preflight failure");
        }
        if(c==Bytes{0x16,0x46}&&radio->throw_vox.exchange(false))
            throw std::runtime_error("injected local transport failure");
        const int band=radio->frequency[radio->keyed&&radio->split==1?1:0].back()>=4?1:0;
        if(c==Bytes{0x1c,0})r={0x1c,0,radio->keyed};
        else if(c==Bytes{0x1c,0,1}||c==Bytes{0x1c,0,0}) {
            if(c[2]||!radio->held_ptt)radio->keyed=c[2];
            if(c[2]) {
                radio->key_entered=true;
                std::this_thread::sleep_for(std::chrono::milliseconds(radio->key_delay_ms));
            }
            r={0xfb};
        }
        else if(c==Bytes{0x15,0x11}||c==Bytes{0x15,0x13}) {
            if(c[1]==0x11?radio->unsupported_po:radio->unsupported_alc)r={0xfa};
            else {
                r=c;const auto& value=c[1]==0x11?radio->po_meter:radio->alc_meter;
                r.insert(r.end(),value.begin(),value.end());
            }
        }
        else if(c==Bytes{0x15,0x12}||c==Bytes{0x15,0x15}) {
            r=c;const auto& value=c[1]==0x12?radio->swr_meter:radio->vd_meter;
            r.insert(r.end(),value.begin(),value.end());
        }
        else if(c==Bytes{0x16,0x46})r={0x16,0x46,radio->vox};
        else if(c==Bytes{0x16,0x46,0}||c==Bytes{0x16,0x46,1}){radio->vox=c[2];r={0xfb};}
        else if((c.size()==2||c.size()==3)&&c[0]==0x16&&(c[1]==0x42||c[1]==0x43||c[1]==0x4b)) {
            auto& tones=radio->tones[0];
            auto& flag=c[1]==0x42?tones.encode:c[1]==0x43?tones.squelch:tones.dtcs;
            if(c.size()==2)r={0x16,c[1],flag};
            else {flag=c[2];r={0xfb};}
        }
        else if((c.size()==2||c.size()==5)&&c[0]==0x1b&&c[1]<=1) {
            auto& tone=radio->tones[0].frequencies[c[1]];
            if(c.size()==2){r=c;r.insert(r.end(),tone.begin(),tone.end());}
            else {tone=Bytes(c.begin()+2,c.end());r={0xfb};}
        }
        else if(c==Bytes{0x21,1})r={0x21,1,0};
        else if((c.size()==2||c.size()==3)&&c[0]==0x16&&
                (c[1]==0x12||c[1]==0x22||c[1]==0x40||c[1]==0x41||c[1]==0x48)) {
            auto& value=radio->receive_dsp[c[1]];
            if(c.size()==2)r={0x16,c[1],value};
            else {value=c[2];r={0xfb};}
        }
        else if(c==Bytes{0x1c,3}) {
            r=c;const auto& tx=radio->frequency[radio->split==1?1:0];
            r.insert(r.end(),tx.begin(),tx.end());
        }
        else if(c==Bytes{0x1a,3})r={0x1a,3,radio->filter_width};
        else if(c==Bytes{0x1a,3,0x40}||c==Bytes{0x1a,3,0x34}||c==Bytes{0x1a,3,0x26}) {
            radio->filter_width=c[2];r={0xfb};
        }
        else if(c.size()==4&&c[0]==0x1a&&c[1]==5) {
            r=c;
            if(c.back()==0x89&&radio->muted_usb_mod)r.insert(r.end(),{0,0});
            else if(c.back()==0x89)r.insert(r.end(),{std::uint8_t(radio->usb_mod_level/100),
                std::uint8_t((radio->usb_mod_level/10%10)*16+radio->usb_mod_level%10)});
            else if(c.back()==0x84)r.push_back(radio->if_output);
            else if(c.back()==0x85||c.back()==0x86||c.back()==0x89)r.insert(r.end(),{1,0x28});
            else r.push_back(c.back()==0x91?3:0);
        }
        else if(c==Bytes{0x1a,5,0,0x84,0}||c==Bytes{0x1a,5,0,0x84,1}) {
            radio->if_output=c.back();r={0xfb};
        }
        else if(c==Bytes{0x0f})r={0x0f,radio->split};
        else if(c.size()==2&&c[0]==0x0f){radio->split=c[1];r={0xfb};}
        else if(c==Bytes{7})r={0xfb};
        else if(c==Bytes{7,0xb0}) {
            std::swap(radio->tones[0],radio->tones[1]);
            std::swap(radio->frequency[0],radio->frequency[1]);std::swap(radio->mode[0],radio->mode[1]);r={0xfb};
        } else if(c==Bytes{0x14,0x0a}) {
            r=c;r.insert(r.end(),radio->power[band].begin(),radio->power[band].end());
        } else if(c.size()==4&&c[0]==0x14) {radio->power[band]={c[2],c[3]};r={0xfb};}
        else if(c.size()>=2&&(c[0]==0x25||c[0]==0x26)&&c[1]<=1) {
            auto& value=c[0]==0x25?radio->frequency[c[1]]:radio->mode[c[1]];
            if(c.size()==2){r=c;r.insert(r.end(),value.begin(),value.end());}
            else {value=c[0]==0x26&&c.size()==3?Bytes{c[2],0,2}:Bytes(c.begin()+2,c.end());r={0xfb};}
        } else throw std::runtime_error("unexpected fake monitor CI-V command");
        for(auto b:{0xfe,0xfe,0xe0,0x88})input.push_back(b);
        input.insert(input.end(),r.begin(),r.end());input.push_back(0xfd);return true;
    }
    bool read(std::uint8_t& b,Deadline) override {
        if(input.empty())return false;b=input.front();input.pop_front();return true;
    }
};
}
