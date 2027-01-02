#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace datapump::tunnel {

enum class Spread { none, hf_best };
enum class FrontEnd { audio, usb, fm, if12 };
std::string_view spread_name(Spread);

// Audio mode models equivalent post-FM SNR. The USB and FM controls add
// complex RF noise before filtering. Neither qualifies an actual receiver.
// Margin is a planning reserve; it does not attenuate simulated samples.
struct DownlinkConfig {
    // Typical outdoor path including antenna and polarization losses.
    // Keep the operator's separate reception reserve available in full.
    static constexpr unsigned typical_loss_db=145, default_margin_db=3;
    double loss_db=typical_loss_db, antenna_gain_db=0, indoor_loss_db=0, margin_db=default_margin_db;
    double relay_power_dbm=30, noise_density_dbm_hz=-164;
    Spread spread=Spread::hf_best;
    std::uint64_t seed=1;
    double reply_delay_seconds=.35;
    bool add_noise=true;
    // Absolute simulated pass time. Keep seed fixed and advance this through
    // uplink/turnaround/reply/guard to preserve correlated fades across frames.
    // White-noise draws use a separate seed domain incorporating this time.
    double scenario_time_seconds=0;
    double fade_period_seconds=0, fade_min_power=1;
    double outage_period_seconds=0, outage_fraction=0;
    // Optional illustrative post-FM cliff, never an RF qualification model.
    bool synthetic_fm_cliff=false;
    double fm_cliff_cn0_db_hz=40, fm_cliff_width_db=2;
    // RF capture model. At input PCM amplitude 0.7 the FM deviation is
    // deviation_hz. rf_offset_hz is the carrier offset from the receiver dial
    // at capture sample zero. Positive offset places the carrier above USB dial.
    // if12 emits real 48 kHz PCM with a 12 kHz IF center and a nominal
    // 12 kHz-wide capture span. It models a receiver front-end boundary, not
    // a promise that a particular radio exposes this bandwidth.
    FrontEnd front_end=FrontEnd::audio;
    double deviation_hz=2000,rf_offset_hz=550,rf_drift_hz_s=0;
    // Signed field at reply start, midpoint and end. A null crossing can
    // reverse the carrier phase. Zero duration disables this envelope.
    std::array<double,3> reply_field{1.,1.,1.};
    double reply_field_seconds=0;
};
// Scalar scenarios for loss sweeps and fixed-duration tests. For SONATE-2
// predicted passes use sonate_exchange() instead.
void configure_relay_channel(DownlinkConfig&,std::string_view relay_id);
struct LinkBudget {
    double received_power_dbm=0, cn0_db_hz=0, planning_cn0_db_hz=0;
};
LinkBudget link_budget(const DownlinkConfig&);
// Remaining allowance after the requested reserve at one nominated rate.
// A planning heuristic only. Pass fit and relay support are separate checks.
double planning_margin_db(const DownlinkConfig&,unsigned divider);

struct ChannelTelemetry {
    DownlinkConfig configuration;
    std::size_t source_samples=0, output_samples=0;
    std::size_t reply_delay_samples=0, propagation_tail_samples=0;
    double source_mean_square=0, noise_variance=0, realized_mean_square=0;
    // RF-model telemetry. rf_noise_variance is E[|n|^2] per complex
    // sample before receiver filtering, with unit-power carrier normalization.
    double rf_noise_variance=0,rf_start_offset_hz=0,rf_end_offset_hz=0;
    std::size_t rf_peak_workspace_bytes=0;
    double delay_spread_ms=0, doppler_width_hz=0;
    double scenario_time_seconds=0, minimum_scenario_power=1, maximum_scenario_power=1;
    std::size_t outage_samples=0;
    LinkBudget budget;
    double wall_seconds=0;
    std::uint64_t seed=0;
    bool cancelled=false;
};
struct ChannelOutput {
    std::vector<float> samples;
    ChannelTelemetry telemetry;
};
// 48 kHz mono. Only audio mode bypasses processing with None, no noise
// and no delay. HF Best uses the shared 0/0.5 ms rays at 0.1 Hz full
// 2-sigma width on analytic audio (63 taps) or complex RF. Filter and
// delayed-ray tails are emitted. One call owns the complete delayed reply;
// never reset the model at audio read boundaries. Input is bounded to 120 s.
ChannelOutput simulate_downlink(std::span<const float>,const DownlinkConfig& = {},
                                std::stop_token={});

enum class PassUse { shortest, percent10, percent25, percent50, percent75 };
inline constexpr std::size_t maximum_projected_exchanges=4096;
struct RecordErasureProjection {
    std::size_t record_bytes=600;
    std::size_t complete_repeats=0, exchanges_considered=0, ignored_partial_exchanges=0;
    std::size_t available_exchanges=0, observed_record_bytes=0;
    // For pages, the deficit is in independent byte equations. Observed
    // initialization symbols count complete 16-bit rows before elimination.
    std::size_t missing_initialization_coordinates=16, erased_inner_symbols=268;
    std::size_t observed_initialization_symbols=0;
    // Report all five page profiles. Keep the full-size bound for callers
    // that do not know which message the sender will choose.
    bool feasible=false, compact_page_feasible=false, tiny_page_feasible=false,
        micro_page_feasible=false, nano_page_feasible=false;
};
// Whole-exchange known erasures. Include 60–80 exchanges at 100x and
// 40–80 at 50x for pages. Other incomplete final sweeps are ignored.
// Surviving bytes are assumed correct. This checks initialization coverage and
// the native RS erasure bound, not reception, integrity or message delivery.
RecordErasureProjection project_record_erasures(unsigned divider,
    std::span<const std::uint8_t> exchange_available,bool page=false);
// Charge an entire local exchange, including a delayed regenerated reply,
// 1 s setup allowance, and 0.85 s receiver/drain guard beyond relay delay.
double exchange_seconds(unsigned divider,double reply_delay_seconds=.35,bool page=false);
// A shadow at either horizon costs a complete regenerated reply if the
// midpoint of its exchange falls inside that portion of the local pass.
bool pass_edge_blocked(double seconds,double midpoint,unsigned percent);
PassUse pass_use(unsigned percent); // 0 means Shortest; otherwise 10/25/50/75.
std::string_view pass_use_name(PassUse);
struct PassBudget {
    double usable_seconds=0, exchange_seconds=0;
    std::size_t complete_exchanges=0;
    std::size_t feasible_exchanges=0, blocked_exchanges=0, faded_exchanges=0;
    // Whole-sweep counts remain separate: feasible_trains requires every
    // exchange in that sweep. Accumulated coverage may recover despite zero.
    std::size_t stripes_per_train=1, complete_trains=0, feasible_trains=0;
    std::optional<RecordErasureProjection> accumulated_record;
};
// Percentages are preferred budgets with a minimum of one complete train,
// always clipped to the actual pass. A train longer than the pass admits none.
PassBudget pass_budget(PassUse,double pass_seconds,double exchange_seconds,
                       std::size_t stripes_per_train=1);

enum class TrialOutcome { received, not_received, unavailable, cancelled };
struct DownlinkTrial {
    std::size_t id=0;
    std::string relay_id;
    unsigned divider=1;
    double loss_db=0;
    Spread spread=Spread::hf_best;
    TrialOutcome outcome=TrialOutcome::not_received;
    // The digital uplink is assumed accepted, never measured or decoded here.
    bool conditional_digital_uplink=true;
    std::size_t uplink_samples=0, downlink_samples=0, payload_bytes=0;
    std::size_t decoded_bytes=0;
    double wall_seconds=0, cpu_seconds=0;
    // CPU time is thread-scoped where the platform provides a thread clock,
    // otherwise process-scoped (and may include concurrent application work).
    bool thread_cpu_clock=false;
    // Tracked retained PCM/payload buffers plus the channel's analytic buffer;
    // excludes receiver workspace, transmitter scratch and allocator overhead.
    std::size_t peak_owned_bytes=0;
    float confidence=0;
    ChannelTelemetry channel;
    std::string detail;
};
struct SuiteCase {
    std::string relay_id;
    unsigned divider=1;
    double loss_db=0;
    Spread spread=Spread::hf_best;
    PassUse pass_use=PassUse::shortest;
    bool page=false;
    std::size_t record_bytes=600;
    PassBudget pass;
    // Several pass-use budgets can refer to the SAME actual waveform trial.
    // They are neither independent trials nor whole-pass delivery measurements.
    std::optional<std::size_t> trial_id;
    TrialOutcome outcome=TrialOutcome::unavailable;
    std::string detail;
};
struct SuiteOptions {
    std::optional<std::string> relay_id;
    DownlinkConfig channel;
    // Default relay output assumptions: SONATE-2 0.5 W, ISS 1 W. Set false
    // only to use an explicitly configured channel.relay_power_dbm instead.
    bool use_relay_power_model=true;
    bool synthetic_relay_scenarios=true;
    std::vector<double> losses_db{110,120,130,140,150,160,170,180,190,200};
    std::vector<Spread> spreads{Spread::hf_best,Spread::none};
    double pass_seconds=600;
    unsigned blocked_percent=0; // each end of the pass
    // Distinct deterministic channel realization for each finite suite round.
    // Round zero preserves the original paired loss-grid realization.
    std::uint64_t round=0;
    bool page=false;
    bool ssb_slow=false; // use the RF USB-D front end for 5x and slower trials
};
struct SuiteReport {
    std::vector<DownlinkTrial> trials;
    std::vector<SuiteCase> cases;
    bool cancelled=false;
    std::size_t measured_trials() const {return trials.size();}
    double wall_seconds=0;
};
// Required grid: every divider, >=10 distinct losses, all five pass-use
// budgets and the selected None/HF Best spreads. Unsupported targets remain
// explicit unavailable rows. Measures opaque STRIPE reception only, not a
// complete record, authentication, digital uplink, physical radio or pass.
using SuiteProgress=std::function<void(const DownlinkTrial&,std::size_t completed_trials,
                                      std::size_t planned_trials)>;
SuiteReport run_suite(const SuiteOptions& = {},std::stop_token = {},SuiteProgress = {});
std::string format_trial(const DownlinkTrial&);
std::string format_case(const SuiteCase&);
std::string summarize_suite(const SuiteReport&);

} // namespace datapump::tunnel
