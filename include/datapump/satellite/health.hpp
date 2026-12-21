#pragma once

#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/orbit.hpp"

namespace datapump::satellite {

// Hardware scenarios apply to simulated RF only. The reference comparison
// keeps illumination, mode selection and the observed short duty cycle.
inline constexpr double spacecraft_step_seconds=30;
enum class SpacecraftScenario { reference, typical, stressed };
enum class Service { active, eclipse, undervoltage, other_mode, telemetry, uncommanded, intermittent, unknown };
struct SpacecraftState {
    bool relay=true,beacon=true;
    Service service=Service::active;
    double sunlight=1,charge=-1,warmth=1; // normalized, negative charge means unbuffered
    double available=1;   // usable shared output relative to design
    double background=0;  // requested by other users, in units of design output
    double gain_db=0;     // change in small-signal gain
    double fade_db=0;     // signed downlink pattern loss
    double frequency_hz=0,frequency_rate_hz_s=0; // relayed RF, distinct from range rate
    // Extra oscillator pulling per unit of wanted demand / available power.
    double load_response_hz=0,load_response_hz_s=0;
    bool dynamic=false;
};

SpacecraftState spacecraft_state(const Orbit&,const Mode&,double utc,SpacecraftScenario);
bool spacecraft_covers(const Orbit&,const Mode&,double utc,double duration,SpacecraftScenario);
const char* service_description(Service);
} // namespace datapump::satellite
