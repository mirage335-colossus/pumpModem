#include "datapump/virtual_radio/transport.hpp"

#include <array>
#include <cstddef>
#include <cstring>
#include <iostream>
#include <stdexcept>

using datapump::virtual_radio::Channel;

int guest_main() {
    try {
        auto channel = Channel::accept_guest();
        std::array<std::byte, 4> input{};
        if (!channel->read(input)) return 10;
        if (!channel->write(input)) return 11;
        std::array<std::byte, 1> eof_probe{};
        return channel->read(eof_probe) ? 12 : 0;
    } catch (...) {
        return 13;
    }
}

int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "--virtual-guest") == 0) return guest_main();
    auto channel = Channel::launch();
    const std::array<std::byte, 4> sent{
        std::byte{0x44}, std::byte{0x50}, std::byte{0x56}, std::byte{0x31}};
    std::array<std::byte, 4> received{};
    if (!channel->write(sent)) return 1;
    if (!channel->read(received)) return 2;
    if (received != sent) return 3;
    bool rejected = false;
    try {
        std::array<std::byte, Channel::max_transfer + 1> oversized{};
        (void)channel->write(oversized);
    } catch (const std::length_error&) { rejected = true; }
    if (!rejected) return 4;
    channel.reset(); // EOF tells the child to exit, then host reaps it.
    std::cout << "virtual transport passed\n";
}
