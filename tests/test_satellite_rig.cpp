#include "datapump/satellite/rig.hpp"

#include <array>
#include <deque>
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
    int opens = 0;
    std::vector<Bytes> commands;
    bool open(std::string&) override { opened = true; ++opens; return true; }
    void close() noexcept override { opened = false; input.clear(); }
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
        if (cmd == Bytes{0x0f, 0} || cmd == Bytes{0x0f, 1}) {
            split = cmd[1]; ack();
        } else if (cmd == Bytes{0x0f}) {
            reply = {0x0f, split};
        } else if (cmd == Bytes{0x07, 0}) {
            ack();
        } else if (cmd[0] == 0x26 && cmd.size() == 3 && cmd[1] <= 1) {
            if (reject_unselected && cmd[1] == 1) reply = {0xfa};
            else { mode[cmd[1]] = cmd[2]; ack(); }
        } else if (cmd[0] == 0x26 && cmd.size() == 2 && cmd[1] <= 1) {
            reply = {0x26, cmd[1], mode[cmd[1]], 0, 2};
        } else if (cmd[0] == 0x25 && cmd.size() == 7 && cmd[1] <= 1) {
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
    std::uint8_t split = 0;
    std::array<std::uint8_t,2> mode{0,0};
    std::array<Bytes,2> freq{Bytes(5),Bytes(5)};
};
}
int main() {
    try {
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
            {0x0f,0}, {0x07,0}, {0x26,0,1}, {0x25,0,0x23,0x21,0x61,0x35,0x04},
            {0x26,1,0}, {0x25,1,0x23,0x51,0x96,0x45,0x01}, {0x0f,1},
            {0x25,0}, {0x25,1}, {0x0f}, {0x26,0}, {0x26,1}
        };
        check(fake->commands == initial, "incorrect setup sequence or BCD");
        check(rig.tune({435612123,145965123,true,false}).empty(), "unchanged plan failed");
        check(fake->commands.size() == initial.size(), "unchanged plan sent commands");
        check(rig.tune({435612124,145965124,true,false}).empty(), "tracking update failed");
        check(fake->commands.size() == initial.size()+4, "unexpected tracking work");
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
