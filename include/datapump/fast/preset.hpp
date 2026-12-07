#pragma once
#include "datapump/fast/channel_assumptions.hpp"
#include "datapump/fast/profile.hpp"
#include <concepts>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace datapump::fast {
struct GenerousBudget {
    double declared_snr_db;
    double design_snr_db;
    double usable_bandwidth_hz;
    double capacity_bps;
    double bandwidth_loss_percent;
    std::size_t lost_carriers,total_carriers;
};
// Expected SNR is an assumption over the ORIGINAL channel bandwidth. These
// presets neither measure the link nor negotiate settings with the other end.
struct SnrPreset {
    Profile profile;
    double expected_snr_db;
    double reference_bandwidth_hz;
    std::string note;
    std::optional<GenerousBudget> generous = std::nullopt;
};
struct SnrReferenceBand {
    double lower_hz,upper_hz;
    double bandwidth_hz() const noexcept {return upper_hz-lower_hz;}
};
enum class OfdmPolicy { automatic, disabled };

SnrReferenceBand expected_snr_reference_band(Channel channel);
double default_expected_snr(Channel channel);
inline constexpr double cable_apsk_minimum_snr_db=70.;
Profile cable_apsk_profile(CodeRate rate=CodeRate::five_sixths);
// The established 22-bit waveform remains available as a manual selection.
Profile cable_tested_qam_profile();
unsigned generous_additional_loss(Channel channel,double declared_snr_db) noexcept;
// Ideal white-noise capacity over the occupied bandwidth, assuming the same
// received signal power and flat noise density as in the reference band.
double shannon_capacity_bps(const Profile&, double reference_snr_db);
// Numerical sample points for testing or studying custom SNR configurations.
std::vector<double> expected_snr_options(Channel channel,OfdmPolicy policy=OfdmPolicy::automatic);
// Expected SNR is signal power divided by noise power in the channel's fixed
// reference bandwidth. These checks cover optimistic AWGN information rate,
// the marker-lock energy screen and measured service floors for declared spread.
void validate_fast_expected_snr(const Profile&, double expected_snr_db,
                                const ChannelAssumptions& assumptions = {});
// Configured signal-to-noise spectral density in dB-Hz, as used by native
// simulation link budgets. It is not a band-integrated SNR value.
void validate_fast_cn0(const Profile&, double cn0_db_hz, const ChannelAssumptions& = {});
SnrPreset resolve_snr_preset(Channel channel,double expected_snr_db);
SnrPreset resolve_snr_preset(Channel channel,double expected_snr_db,const ChannelAssumptions&,
                             OfdmPolicy policy=OfdmPolicy::automatic);
// Theoretical margin model for the selected waveform. Frequency loss is in
// percentage points beyond the channel's built-in frequency loss.
GenerousBudget generous_budget(const Profile&,double declared_snr_db,unsigned additional_loss_percent);
// Apply the Tested rate bound and declared margins. Search QAM before FSK and
// restrict selection to a single carrier or tone group when OFDM is disabled.
// The result's expected_snr_db is the value for receiver admission. A bank
// uses the equivalent full-bank level to preserve the surviving pairs' SNR.
// The final waveform adds a 20% Short or 40% non-Short preamble reserve.
// Baseline uses each acoustic profile's own Tested reference when comparing eligibility.
SnrPreset resolve_generous_snr_preset(const SnrPreset& tested,double declared_snr_db,
                                    unsigned additional_loss_percent,const ChannelAssumptions&,
                                    OfdmPolicy policy=OfdmPolicy::automatic,bool baseline=false);
// A typed policy can stand alone while an empty braced third argument
// continues to select the channel assumptions overload.
template<std::same_as<OfdmPolicy> Policy>
SnrPreset resolve_snr_preset(Channel channel,double expected_snr_db,Policy policy) {
    return resolve_snr_preset(channel,expected_snr_db,ChannelAssumptions{},policy);
}
// Returns a pilot-tracked QAM profile for an admitted nonzero spread declaration.
// Signal level is validated separately when it is known.
std::optional<Profile> spread_qam_profile(Channel,const ChannelAssumptions&,unsigned constellation);
std::optional<Profile> spread_qpsk_profile(Channel,const ChannelAssumptions&);
// Explicit coherent waveform selection without the acoustic Auto fallback.
std::optional<Profile> spread_acoustic_ofdm_profile(Channel,double,const ChannelAssumptions&);
// An explicit wire edit outside the supported short SSB geometries selects the
// ordinary capacity frame. Matching edits retain the current frame size.
Profile normalize_ssb_frame_size(Profile profile) noexcept;
// Reserve a fourth long-group repair for the dense 22-bit cable waveform.
Profile normalize_dense_cable_burst(Profile profile);
// Clear the narrow Bulk nonce and repair options if a manual edit changes
// to a geometry that cannot use them.
Profile normalize_acoustic_repair(Profile profile) noexcept;

struct SymbolRateOption {std::string id,label;};
std::vector<SymbolRateOption> symbol_rate_options(const Profile& profile);
std::string symbol_rate_option_id(const Profile& profile);
// Explicit rates retain QAM, coding rate, depth and passband centre. The
// fixed short SSB frame requires its standard timing. Auto preserves the
// tracked acoustic timing or restores the channel default for other shapes.
Profile apply_symbol_rate_option(Profile profile,std::string_view id);
}
