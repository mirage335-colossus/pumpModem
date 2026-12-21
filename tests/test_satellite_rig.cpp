#include "datapump/satellite/rig.hpp"

#include <array>
#include <algorithm>
#include <deque>
#include <functional>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {
using namespace datapump::satellite;
using Bytes = std::vector<std::uint8_t>;
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
class FakeCiv final : public CivTransport {
public:
    bool opened = false, reject_unselected = false, corrupt_readback = false, timeout = false;
    bool recall_band_mode = false, reject_power = false, ignore_power = false;
    std::array<Bytes,5> power{Bytes{0,0x70},Bytes{0,0x80},Bytes{0,0x90},Bytes{1,0x80},Bytes{1,0x60}};
    int band() const {
        long hz=0,scale=1;
        for (const auto b:freq[0]) {hz+=((b&15)+10*(b>>4))*scale;scale*=100;}
        return hz<30000000?0:hz<60000000?1:hz<100000000?2:hz<200000000?3:4;
    }
    std::uint8_t split = 0, keyed = 0;
    std::array<Bytes,2> mode{Bytes{1,1,3},Bytes{5,0,1}};
    std::array<Bytes,2> freq{Bytes{0,0x40,0x07,0x14,0},Bytes{0,0,0x52,0x46,1}};
    int opens = 0;
    std::function<void()> on_close;
    std::vector<Bytes> commands;
    bool reads_only() const {
        return std::all_of(commands.begin(), commands.end(), [](const Bytes& cmd) {
            return cmd == Bytes{0x0f} || cmd == Bytes{0x1c,0} || cmd == Bytes{0x14,0x0a} ||
                (cmd.size() == 2 && (cmd[0] == 0x25 || cmd[0] == 0x26));
        });
    }
    bool open(std::string&) override { opened = true; ++opens; return true; }
    void close() noexcept override {
        if (opened && on_close) on_close();
        opened = false; input.clear();
    }
    bool write(std::span<const std::uint8_t> frame, Deadline) override {
        check(opened, "write to closed transport");
        check(frame.size() >= 6 && frame[0] == 0xfe && frame[1] == 0xfe &&
              frame[2] == 0x88 && frame[3] == 0xe0 && frame.back() == 0xfd, "invalid CI-V frame");
        Bytes cmd(frame.begin()+4, frame.end()-1);
        commands.push_back(cmd);
        // Echo from the serial interface and an unrelated transceive frame.
        input.insert(input.end(), frame.begin(), frame.end());
        const Bytes broadcast{0xfe,0xfe,0x00,0x88,0x00,0x01,0xfd};
        input.insert(input.end(), broadcast.begin(), broadcast.end());
        if (timeout) return true;
        Bytes reply;
        auto ack = [&] { reply = {0xfb}; };
        if (cmd == Bytes{0x07,0xb0}) {
            std::swap(freq[0],freq[1]);std::swap(mode[0],mode[1]);ack();
        } else if (cmd == Bytes{0x14,0x0a}) {
            reply={0x14,0x0a};
            reply.insert(reply.end(),power[band()].begin(),power[band()].end());
        } else if (cmd.size()==4&&cmd[0]==0x14&&cmd[1]==0x0a) {
            if (reject_power)reply={0xfa};
            else {if(!ignore_power)power[band()]={cmd[2],cmd[3]};ack();}
        } else if (cmd == Bytes{0x0f, 0} || cmd == Bytes{0x0f, 1}) {
            split = cmd[1]; ack();
        } else if (cmd == Bytes{0x0f}) {
            reply = {0x0f, split};
        } else if (cmd == Bytes{0x1c, 0}) {
            reply = {0x1c, 0, keyed};
        } else if (cmd[0] == 0x26 && (cmd.size() == 3 || cmd.size() == 5) && cmd[1] <= 1) {
            if (reject_unselected && cmd[1] == 1) reply = {0xfa};
            else {
                mode[cmd[1]] = cmd.size() == 3 ? Bytes{cmd[2],0,2} : Bytes(cmd.begin()+2,cmd.end());
                ack();
            }
        } else if (cmd[0] == 0x26 && cmd.size() == 2 && cmd[1] <= 1) {
            reply = {0x26, cmd[1]};
            const auto& value = mode[cmd[1]];
            reply.insert(reply.end(), value.begin(), value.end());
        } else if (cmd[0] == 0x25 && cmd.size() == 7 && cmd[1] <= 1) {
            if (recall_band_mode && cmd.back() != freq[cmd[1]].back()) mode[cmd[1]] = {5,0,3};
            freq[cmd[1]] = Bytes(cmd.begin()+2, cmd.end()); ack();
        } else if (cmd[0] == 0x25 && cmd.size() == 2 && cmd[1] <= 1) {
            reply = {0x25, cmd[1]};
            auto f = freq[cmd[1]];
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
        if (input.empty()) return false;
        byte = input.front(); input.pop_front(); return true;
    }
private:
    std::deque<std::uint8_t> input;
};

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
        check(std::none_of(f->commands.begin(),f->commands.end(),[](const Bytes& c){return c[0]==0x14||c[0]==7;}),
              "passive listener touched power");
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
    for(double value:{0.,.1,4.1,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}) {
        auto t=std::make_unique<FakeCiv>();auto* f=t.get();Rig rig(std::move(t));
        auto bad=plan;bad.tx_power_watts=value;
        check(!rig.tune(bad).empty()&&!f->opens,"unsupported power requested hardware access");
    }
}
void handoff() {
    const RigPlan split{435612123,145965123,true,false}, survey{145965000,0,false,true};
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
            check(cmd.size() <= 2 || cmd[1] == 0, "receive-only wrote the unselected VFO");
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
        case 1: fake->mode[1][2] = 1; break; // Same sideband, new filter.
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
        case 3: fake->split = 0x12; break;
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
}
int main() {
    try {
        handoff();
        controlled_power();
        {
            auto transport = std::make_unique<FakeCiv>();
            auto* fake = transport.get();
            Rig rig(std::move(transport));
            const RigPlan plan{435612123,145965123,true,false};
            check(rig.tune(plan).empty(), "static setup failed");
            fake->commands.clear();
            check(rig.tune(plan,true).empty(), "static verification failed");
            const std::vector<Bytes> reads{{0x25,0},{0x25,1},{0x0f},{0x26,0},{0x26,1}};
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
        check(fake->opens == 0, "invalid input opened serial port");
        check(rig.tune({435612123,145965123,true,false}).empty(), "split setup failed");
        const std::vector<Bytes> initial{
            {0x25,0}, {0x25,1}, {0x0f}, {0x26,0}, {0x26,1}, {0x1c,0},
            {0x0f,0}, {0x25,0,0x23,0x21,0x61,0x35,0x04}, {0x26,0,1},
            {0x25,1,0x23,0x51,0x96,0x45,0x01}, {0x26,1,0}, {0x0f,1},
            {0x25,0}, {0x25,1}, {0x0f}, {0x26,0}, {0x26,1}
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
