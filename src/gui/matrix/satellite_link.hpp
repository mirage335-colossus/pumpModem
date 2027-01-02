#pragma once

#include "datapump/matrix/link_plan.hpp"
#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/frequency_trim.hpp"
#include "datapump/satellite/orbit.hpp"
#include "datapump/satellite/noise.hpp"
#include "datapump/satellite/passes.hpp"
#include "datapump/satellite/uplink.hpp"

#include <array>
#include <string_view>
#include <vector>

namespace datapump::gui::matrix_ui {
// Fixed rendezvous in the spacecraft frame. A numeric offset (including
// zero) replaces Auto. Neither endpoint infers a channel from local noise.
struct MatrixChannel {
    double offset_hz; // From the catalog uplink center, before trim or Doppler.
    std::string_view reason;
    double ft_guard_hz=0; // Distance from the lower downlink edge, where applicable.
};
MatrixChannel matrix_channel(const satellite::Mode&);

// The residual covers both stations' complete converted path after
// correction, including the LNB, exciter, converter and relay. An entered
// LO frequency alone is not a measurement of either error or slew.
enum class Qo100Reference { preview, unverified, stable, tracked };
struct Qo100Station {
    Qo100Reference reference=Qo100Reference::preview;
    double tx_gain_db=12; // Radio PEP to uplink EIRP, including conversion.
    double rx_gain_db=35; // Antenna gain toward satellite, net of losses.
    double tx_lo_hz=0,rx_lo_hz=0; // Low-side LOs. Zero means direct RF.
    bool operator==(const Qo100Station&) const = default;
};
struct Qo100Limits {double residual_hz,slew_hz_s;};
inline std::optional<Qo100Limits> qo100_limits(Qo100Reference reference) {
    if(reference==Qo100Reference::stable)return Qo100Limits{100,.5};
    if(reference==Qo100Reference::tracked)return Qo100Limits{250,1.5};
    return {};
}

// Select catalog modes independently of passband offsets, Doppler and station converters.
enum class SatelliteBands { amateur, extended, microwave };
bool satellite_in_bands(const satellite::Mode&,SatelliteBands);

struct SatelliteSettings {
    static constexpr int default_margin_db=3;
    double watts=40,gain_db=0,margin_db=default_margin_db; // Zero watts selects the Auto profile.
    satellite::NoiseEnvironment noise=satellite::NoiseEnvironment::typical;
    bool automatic_power=false; // IC-7100 USB control, including fixed PEP selections.
    satellite::SpacecraftScenario scenario=satellite::SpacecraftScenario::reference;
    satellite::SpacecraftState health{};
    matrix::AveragePower courtesy=matrix::AveragePower::full;
    satellite::RelayModel relay_model{};
    satellite::OrbitScenario orbit_scenario=satellite::OrbitScenario::standard;
    std::optional<Qo100Station> qo100{};
    SatelliteBands bands=SatelliteBands::amateur;
    bool automatic_courtesy=false;
    std::optional<double> peer_gain_db{}; // Destination antenna. Unset follows gain_db.
    std::optional<double> shared_cn0_db_hz{}; // Agreed LEO waveform reference, never physical gain.
    double indoor_loss_db=0; // Extra LEO downlink loss at the destination only.
    satellite::FrequencyTrims trims{}; // Independent, spacecraft-frame RX and TX corrections.
    std::optional<double> gap_seconds{}; // Auto, explicit zero for continuous, or single fade.
    double minimum_word_seconds=0; // Shared lower bound on useful coded DATA.
    bool fill_pass=false; // Set only for a finite scheduled LEO transfer.
    double auto_scale=1;
    bool avoid_fragile=false;
    // Resolved installation and vertical pattern on each leg. The GUI
    // classifies nominal gains, including Auto (0 dBi), before budgeting.
    // Explicit low-level studies can also supply already corrected gains.
    bool automatic_tx_antenna=false,automatic_rx_antenna=false;
};

struct SatelliteLink {
    matrix::LinkInputs inputs;
    matrix::LinkPlan plan;
    double cn0_db_hz=0;    // Unrounded two-hop C/N0. No path is minus infinity.
    double ten_seconds=0;  // One raw ten-bit word through the end of DATA. Zero if no fit.
    double path_loss_db=0; // Point quotes round up in dB. Word energy uses the unrounded loss.
    double effective_watts=0;
    satellite::RelayBudget relay;
    matrix::AveragePower courtesy=matrix::AveragePower::full;
    std::optional<double> shared_cn0_db_hz{};
    double mean_watts() const {return effective_watts*matrix::average_fraction(courtesy);}
    double peak_watts() const {return effective_watts*matrix::peak_fraction(courtesy);}
};

matrix::Interruption matrix_interruption(const satellite::Mode&,std::optional<double> gap_seconds={});
// Model slow service constraints here. Fast RF gaps are priced in the
// waveform and retained separately in simulated observations.
satellite::SpacecraftState planning_health(const satellite::Orbit&,const satellite::Mode&,
                                          double utc,const SatelliteSettings&);
// Select a common UTC profile independently of either station's power,
// antenna or current geometry. The channel is always explicit because the
// same RF geometry can serve different spacecraft. This alone does not
// establish a usable link.
// A short page should fit one stripe group. This is the capacity of
// the search, never a requirement to transmit filler or a length.
inline constexpr unsigned satellite_page_depth=5; // 50 DATA bits
matrix::LinkPlan shared_satellite_plan(matrix::SatelliteChannel,double nominal_uplink_hz,double cn0_db_hz,double reserve_db,
                                      matrix::Interruption interruption,unsigned minimum_depth=1,
                                      bool fm_compact=false);
// Apply a public interleave preference with a priced shorter MFSK or
// existing waveform fallback when that preference is not available.
matrix::LinkPlan satellite_profile_plan(const matrix::LinkInputs&,const matrix::Profile&,
                                        std::optional<matrix::Waveform> waveform={});
// Public LEO calendars. The peer can reproduce any of them without knowing
// the sender's location, power, message size or remaining visibility.
// The 24 s floor selects a 24.576 s sparse SO-131 calendar. The integer
// setting uses the existing persisted seconds-per-word field.
inline constexpr double so131_sensitive_floor=24.;
// Two public openings of useful SO-50 DATA, summed over the real payload.
// Activation, launch slack and the receiver's quiet slots do not count.
inline constexpr double so50_auto_minimum_seconds=
    std::chrono::duration<double>(2*matrix::Profile::sparse_opening_period).count();
inline constexpr std::array pass_word_floors{2,5,10,15,20,24,30,45,60,90,120,150,180,225,270,300,360,420,480,540,600,750,900};
matrix::LinkPlan pass_word_plan(matrix::SatelliteChannel,double carrier_hz,matrix::Interruption,unsigned minimum_depth=1,
                                bool fm_compact=false);
double pass_data_target(const satellite::Mode&);
// Extra allowance on both edges for a peer using week-old elements. Add
// this to the local pass uncertainty, even with a fresh local correction.
double matrix_peer_guard_seconds(const satellite::Orbit& published,double altitude_km);
// Track Matrix with Auto pass use. A true result reserves the dial for
// Matrix. Use the full local visibility window, including any elapsed part.
// Active RX, scheduled preflight and TX take precedence independently.
bool matrix_receive_window(const satellite::Pass&,const satellite::Mode&,double utc,double uncertainty_seconds);
std::vector<double> pass_word_options(const satellite::Mode&,double carrier_hz,const SatelliteSettings&);
std::vector<matrix::LinkPlan> pass_receive_plans(const satellite::Mode&,double carrier_hz,const SatelliteSettings&);
// Bound both independent ground RF references of any catalog LEO relay
// sharing this public uplink channel. No change to the channel identifier.
void apply_satellite_rf_reference(matrix::LinkInputs&);
// Audio IF for the public uplink. Both split dials compensate this offset.
double satellite_audio_hz(double nominal_uplink_hz);
double matrix_rx_trim_hz(const satellite::Mode&,const SatelliteSettings&);
double matrix_tx_trim_hz(const satellite::Mode&,const SatelliteSettings&);
bool satellite_channel_in_passband(const satellite::Mode&,double offset,const SatelliteSettings&);
// Possible DATA tone centers relative to the carrier, before sideband
// reversal, the emission skirt or the receiver's carrier uncertainty.
struct SatelliteToneRange { double low_hz,high_hz; };
SatelliteToneRange satellite_tone_range(const matrix::Profile&);
// Advisory for the complete DATA tone allocation in spacecraft uplink Hz.
// The estimate includes a tone-width skirt and configured hopping, but
// excludes optional Helper/cover signals and the actual transmitter mask.
enum class SatellitePlacementKind {
    invalid, inside, thermal_only, relay_edge, qo100_narrow, qo100_wide, qo100_outside
};
struct SatellitePlacement {
    SatellitePlacementKind kind=SatellitePlacementKind::invalid;
    double low_hz=0,high_hz=0;
};
bool overlaps_ft_window(const satellite::Mode&,const SatellitePlacement&,double tx_trim_hz);
SatellitePlacement satellite_placement(const satellite::Mode&,double offset,
                                      const SatelliteSettings&,const matrix::Profile&);
satellite::RelayBudget satellite_budget(const satellite::Mode&,const satellite::Position& up,
                    const satellite::Position& down,SatelliteSettings,double offset=0,
                    double rx_upper_elevation_deg=-90.);
// Matrix SSB dials, including the audio offset and any low-side converters.
struct SatelliteDials {
    double rx_hz,tx_hz;
    bool supported; // The requested dials fit CI-V. Hardware readback is still required.
    double continuous_rx_hz; // Same USB dial before CI-V rounding.
};
SatelliteDials satellite_dials(const satellite::Mode&,double offset,const SatelliteSettings&,
                               double range_rate_km_s=0);
// Instantaneous PEP. Only an IC-7100 applies a band ceiling and radio steps.
double satellite_drive_watts(const satellite::Mode&,const satellite::Position&,const SatelliteSettings&,
                             double offset=0);
// Common illustrative relay model for the forecast, active plan and simulated
// signal level. The destination gain can be configured independently.
double satellite_cn0(const satellite::Mode&,const satellite::Position& up,
                     const satellite::Position& down,SatelliteSettings,double rx_improvement_db=0);
SatelliteLink satellite_link(const satellite::Mode&,const satellite::Position& up,
                             const satellite::Position& down,SatelliteSettings,double offset=0);
// Global outer range for comparable stations at the same viewing angle.
// The local station and its pass never enter this reference calculation.
// Auto power is stepped, so even inside the ring some positions can fail.
double satellite_coverage_rad(const satellite::Mode&,double altitude_km,
                              SatelliteSettings,double offset=0);
// LEO downlink at a surface-area contour of the 5° visibility cap.
// Only elevation, altitude and range are modeled.
std::optional<satellite::Position> broadcast_downlink(double altitude_km,double fraction=.5);
// Optional airtime comparison for the same instantaneous link and reserve.
// Does not change Auto or promise that a whole train fits in the pass.
std::optional<double> satellite_15hz_seconds(const SatelliteLink&);

// Through the last DATA word, including internal quiet intervals between
// bursts. Scoring closing silence needs no relay time. With an already
// composed acquisition train pass its full size and zero repeats.
double satellite_airtime(const matrix::Profile&,std::size_t payload_words,unsigned repeats=0,
                         unsigned quiet_slots=matrix::satellite_quiet_slots,std::uint64_t first_ordinal=0);

namespace detail {
// Fixed calendar proposal only. Requires a complete word energy check.
void prepare_calendar(SatelliteLink&);
// Forecast-only counterfactual. The caller must not use this quote as a
// physical transfer. Changing this ratio does not command more transmit power.
SatelliteLink sensitivity_quote(SatelliteLink,double rx_improvement_db);
}
}
