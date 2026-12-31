#pragma once
#include "device.hpp"
#include "speaker.hpp"

namespace datapump::virtual_radio {
bool supported() noexcept;
// Zero starts at system UTC. A fixed simulation epoch allows reproducible
// practice with the same archived orbital elements.
void start_host(double initial_utc=0);
void start_guest();
void launch_guest(bool user_started=false);
void stop() noexcept;
bool disconnected() noexcept;
std::size_t guests() noexcept;
unsigned speed() noexcept;
int noise_db() noexcept;
void set_speed(unsigned);
// Reset the shared host timeline to system UTC at 1× and start a new epoch.
void reset_time();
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
