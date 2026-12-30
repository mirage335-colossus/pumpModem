#include "datapump/virtual_radio/speaker.hpp"
#include "datapump/virtual_radio/device.hpp"

#include <iostream>
#include <stdexcept>

using namespace datapump::virtual_radio;

int main() {
    try {
        bool rejected = false;
        try {
            Speaker speaker{std::string(device_id)};
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        if (!rejected) throw std::runtime_error("virtual station audio was accepted as a speaker");

        rejected = false;
        try {
            Speaker speaker("plughw:CARD=CODEC,DEV=0");
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        if (!rejected) throw std::runtime_error("plugged radio route was accepted as a speaker");

        std::cout << "virtual speaker endpoint checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "virtual speaker check failed: " << error.what() << '\n';
        return 1;
    }
}
