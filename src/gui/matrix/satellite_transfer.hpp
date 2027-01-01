#pragma once
#include "satellite_link.hpp"
#include "datapump/matrix/fm.hpp"
#include "datapump/satellite/passes.hpp"
#include "datapump/satellite/courtesy.hpp"
#include "datapump/satellite/so50.hpp"
#include "datapump/satellite/so131.hpp"

namespace datapump::gui::matrix_ui {
// Full physical uplink allocation, expressed relative to the selected
// spacecraft-frame carrier. Converter IFs never enter this comparison.
satellite::CourtesySpectrum matrix_courtesy_spectrum(const satellite::Mode&,double offset,
    const SatelliteSettings&,const matrix::Profile&);

struct SatelliteOpportunity {
    std::size_t index;
    satellite::Pass window;
    double offset;
    satellite::Adjustment correction;
    unsigned radius_miles=0;
    // Borrowed only during the synchronous forecast. Includes disabled modes.
    const std::map<int,satellite::Orbit>* courtesy_orbits=nullptr;
    const std::map<int,satellite::Adjustment>* courtesy_adjustments=nullptr;
    // Live callers may reserve extra time for audio preparation and manual PTT.
    double launch_slack_seconds=0;
    // Prefer an immediate aligned opening within an already visible pass.
    bool prefer_current=false;
    // Optional destination filter, independent of the local TX pass.
    unsigned reception_radius_miles=0;
    // Explicit peer by default for callers supplying a receiver. The GUI
    // disables this for the implicit return or default simulated listener.
    bool check_receiver=true;
};
// Conditional planning assumes the selected relay is available. Its actual
// operational state must be confirmed separately from visibility or budget.
enum class SatelliteSchedule { simulated, conditional };
// Offline physical channel only. Neither the scheduler nor the decoder
// knows what the attitude or the remaining access time will be.
struct So50Conditions {
    std::uint64_t seed;
    double turn_seconds; // Zero holds the attitude fixed in Earth coordinates.
    double output_watts=satellite::so50_transmitter_watts;
    double timer_remaining=600.;
    double initial_turns=0.;
    double vertical_tecu=0.; // Below-spacecraft electron column. Zero isolates the antenna pattern.
    static So50Conditions rotating(double utc,bool stressed,std::uint64_t seed=27607);
};
// SO-131 has no published PA level, relative antenna alignment, loss,
// spin rate or capture threshold. Keep these independently testable.
struct So131Conditions {
    std::uint64_t seed;
    double turn_seconds;
    double output_watts=.1;
    double separation_deg=90.;
    double loss_db=3.;
    double initial_turns=0.;
    double vertical_tecu=5.;
    double capture_db_hz=matrix::fm::capture_cn0_db_hz;
    static So131Conditions rotating(double utc,bool stressed,std::uint64_t seed=101101);
};
struct FmPathSamples {
    double interval=0;
    std::vector<matrix::FmSample> samples{};
};
FmPathSamples so50_path(const satellite::Orbit&,const satellite::Mode&,
    satellite::Site station,satellite::Site peer,SatelliteSettings,
    double start,double duration,double reference_cn0,So50Conditions);
FmPathSamples so131_path(const satellite::Orbit&,const satellite::Mode&,
    satellite::Site station,satellite::Site peer,SatelliteSettings,
    double start,double duration,double reference_cn0,So131Conditions);
struct SatelliteTransfer {
    std::size_t index;
    // Power is the opening setting. On an integrated reservation C/N0
    // refers to the limiting word. The relay snapshot is instantaneous.
    SatelliteLink link;
    matrix::UtcTime opening;
    double start_utc, end_utc;
    unsigned repeats, quiet;
    std::vector<matrix::SimulationPathGain> gains;
    double residual_hz=0;
    SatelliteSchedule schedule=SatelliteSchedule::simulated;
    std::vector<matrix::SimulationFrequency> frequencies{};
    // Residual first-hop Doppler at the relay. FM audio repeaters remodulate
    // their downlink, so this must never be folded into the ground RX path.
    double uplink_error_hz=0;
    std::optional<satellite::CourtesyOverlap> affected{};
    std::vector<matrix::SimulationInterval> full_drive_intervals{};
    // Hard end of the forecast interval, including any live launch slack.
    double latest_end_utc=0;
    // Physical GEO uplink plus downlink light time at the train midpoint.
    // Other simulated paths retain the caller's configured arrival delay.
    std::optional<double> propagation_seconds{};
    // Average receive-energy loss from the AO-7 keyed edge envelope. The
    // simulator restores this before applying the sample-domain ramp.
    double edge_ramp_loss_db=0;
    // For scheduled MFSK, minimum usable word margin across interleaved
    // DATA and launch times. Carrier and demand remain pointwise minima.
    double min_margin_db=0;
    double min_carrier_eirp_watts=0;
    double min_demand_fraction=0;
    // Extra loss at the peer, after configured building loss and reserve.
    // Recombine both legs at each sample before taking this minimum.
    double downlink_headroom_db=0;
    // Independent one-at-a-time sensitivities, never additive. The relay
    // threshold assumes the modeled spacecraft input. The drive threshold
    // lets both legs weaken together at the current effective relay gain.
    double required_carrier_eirp_watts=0;
    double drive_headroom_db=0;
    // Local TX preview only. The receiver must discover each group blind.
    std::size_t payload_words=0;
    double pass_target_seconds=0; // Desired total DATA time, independent of closing silence.
    // Present when interleaved word energy governs the RF decision.
    std::optional<double> weakest_sample_margin_db{};
    double grid_seconds() const {
        return std::chrono::duration<double>(link.plan.profile.utc_opening_period()).count();
    }
    // Live preparation begins at the reservation boundary. On the sparse
    // calendar the next grid opening takes a significant part of the allowance.
    double estimated_launch_delay() const {
        return schedule==SatelliteSchedule::conditional&&link.plan.profile.mfsk_sparse_utc?
            grid_seconds():0.;
    }
    FmPathSamples fm_path{};
    // A fixed setting and an Auto profile can agree at the opening yet
    // produce different drives later. Launch must retain both decisions.
    satellite::TxPower power{};
    bool usb_power=false;
    // LEO timing and waveform belong to the broadcast. An applied RX
    // point or disk has its own estimate for this exact reservation.
    bool broadcast=false;
    double coverage_fraction=0; // Zero on the local return fallback and GEO.
    std::optional<double> receiver_margin_db{};
};
// Physical, local TX translation only. A fixed split gets the Doppler
// trajectory in the audio. Otherwise track with the radio as usual and
// move the audio allocation by a constant, opposite dial adjustment.
struct MatrixUplink {
    std::optional<double> fixed_dial_hz;
    double dial_adjustment_hz=0;
    std::vector<double> audio_offsets_hz;
};
MatrixUplink matrix_uplink(const satellite::Orbit&,satellite::Site,satellite::Adjustment,
                           const SatelliteTransfer&,double tx_trim_hz);
inline constexpr double satellite_tracking_seconds=.20;
double stepped_tx_dial(const MatrixUplink&,const satellite::Orbit&,satellite::Site,
                       satellite::Adjustment,const satellite::Mode&,double offset,
                       const SatelliteSettings&,double utc,double current_dial_hz);
// Instantaneous tracking setting. Zero denotes an unavailable setting.
double satellite_pass_watts(const satellite::Orbit&,SatelliteOpportunity,
    satellite::Site station,SatelliteSettings,double utc);
// Recheck the opening drive, waveform and remaining path at live launch.
bool live_path_fits(const satellite::Orbit&,const SatelliteTransfer&,satellite::Adjustment,
    satellite::Site station,satellite::Site peer,unsigned reception_radius_miles,SatelliteSettings,double utc);
// A paired-mode caller must freeze both trains before checking either
// receiver. This only fills the additional margin on a passing assessment.
bool check_broadcast_receiver(const satellite::Orbit&,SatelliteOpportunity,
    satellite::Site station,satellite::Site peer,SatelliteSettings,SatelliteTransfer&);
// Planning uses only the forecast. Supply a local pass for LEO, never an
// intersection with the optional destination. Simulation adds a perturbed
// physical path. Conditional live planning carries no simulated path data.
std::optional<SatelliteTransfer> plan_transfer(const satellite::Orbit&,SatelliteOpportunity,
    satellite::Site station,satellite::Site peer,SatelliteSettings,double utc,
    std::size_t payload_words,unsigned quiet,std::optional<unsigned> repeats={},
    SatelliteSchedule schedule=SatelliteSchedule::simulated,bool* receiver_rejected=nullptr);
struct SatellitePassAssessment {
    std::optional<SatelliteTransfer> transfer;
    // Positive extra downlink C/N0 which admitted a complete train on this
    // same window after recombining uplink noise. Absent when sensitivity
    // did not resolve the failure.
    std::optional<double> sensitivity_deficit_db;
    enum Failure { none, no_path, off_band, unsupported_or_timing, receiver_unreachable } failure=none;
};
// Bounded diagnostic. Cache by pass, station and settings, not by UI frame.
// Positive credits are used internally and never return a transmit plan.
SatellitePassAssessment assess_transfer(const satellite::Orbit&,SatelliteOpportunity,
    satellite::Site station,satellite::Site peer,SatelliteSettings,double utc,
    std::size_t payload_words,unsigned quiet,std::optional<unsigned> repeats={},
    SatelliteSchedule schedule=SatelliteSchedule::simulated);
void apply_transfer(matrix::Simulation&,const SatelliteTransfer&);
// Fraction of nominal mean RF energy retained by the AO-7-specific 100 ms
// raised-cosine amplitude ramps at the two edges of one keyed train.
double ao7_edge_ramp_energy_fraction(double duration_seconds);
}
