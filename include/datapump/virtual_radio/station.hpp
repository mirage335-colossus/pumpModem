#pragma once
#include "device.hpp"

namespace datapump::virtual_radio {
bool supported() noexcept;
void start_host();
void start_guest();
void launch_guest();
void stop() noexcept;
bool disconnected() noexcept;
std::size_t guests() noexcept;
unsigned speed() noexcept;
int noise_db() noexcept;
void set_speed(unsigned);
void set_noise_db(int);
void configure(const Radio&);
void monitor(std::string device);
std::string status();
}
