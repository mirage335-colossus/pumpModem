#pragma once
#include "device.hpp"
#include "speaker.hpp"

namespace datapump::virtual_radio {
bool supported() noexcept;
void start_host();
void start_guest();
void launch_guest(bool user_started=false);
void stop() noexcept;
bool disconnected() noexcept;
std::size_t guests() noexcept;
unsigned speed() noexcept;
int noise_db() noexcept;
void set_speed(unsigned);
// Only a host can advance the entire group to a future UTC.
bool skip_to(double utc);
bool time_shifted() noexcept;
struct OscillatorErrors { double sample_ppm, rf_ppm; };
void declare_oscillators(std::string_view baseband,std::string_view shift);
OscillatorErrors oscillator_errors() noexcept;
void set_noise_db(int);
void configure(const Radio&);
void monitor(std::string device,Speaker::Hooks hooks={});
std::string monitor_device();
std::string status();
}
