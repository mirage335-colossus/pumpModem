#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace datapump::gui::launch_command {
// Format finite numeric values for Matrix controls and command exports.
std::string format_number(double value);

struct MatrixPower {
    double value;
    std::string unit;
    bool operator==(const MatrixPower&) const = default;
};
struct MatrixCarrier {
    // Absolute physical frequency, including the RF shift. Empty selects Auto.
    std::optional<double> hz;
    bool operator==(const MatrixCarrier&) const = default;
};
struct MatrixCarrierMotion {
    std::optional<double> slew_hz_per_second;
    bool experimental_daily=false;
    std::string environment="auto";
    // A named override replaces the common environment for one reference.
    std::optional<std::string> baseband_environment{}, rf_environment{};
    bool operator==(const MatrixCarrierMotion&) const = default;
};
struct MatrixLinkPatch {
    std::optional<MatrixPower> transmit_power;
    std::optional<double> path_loss_db, noise_dbm_hz, reserve_db, shift_hz;
    std::optional<double> helper_power_w, helper_ratio_limit_db;
    std::optional<std::string> helper_callsign, aux_only;
    std::optional<std::string> baseband_oscillator, shift_oscillator, spread, waveform;
    // Zero explicitly selects the ordinary variable-length receive policy.
    std::optional<unsigned> mfsk_message_words;
    // Omitted FHSS fields preserve the current selection and list.
    std::optional<std::string> fhss, fhss_dwell, fhss_list;
    // Omission preserves the current offset. An explicit Auto resets Upper.
    std::optional<std::string> fhss_lower, fhss_upper;
    // Omission preserves the current declaration. Any supplied mode replaces it.
    std::optional<MatrixCarrierMotion> carrier_motion;
    std::optional<MatrixCarrier> carrier;
    // Zero explicitly restores the full untuned RF allowance or disables the IF stage.
    std::optional<double> receive_tuned_rf_error_hz, if_frequency_hz;
    std::optional<std::string> if_oscillator;
    std::optional<bool> wide_eme_capture;
    std::optional<bool> wide_eme_coarse;
    std::optional<bool> ordinary_eme_capture;
    // Fixed radial adjustment to the RF translation. Omission preserves the
    // current selection when applying a partial declaration.
    std::optional<std::string> doppler;
    // Matrix logical channel. Omission preserves the current selection.
    std::optional<std::string> fec_channel;
    // Canonical clock policy and audio allowance text. Omission preserves
    // the current setting; explicit defaults remain distinct from zero.
    std::optional<std::string> clock_sync, audio_error;
    bool operator==(const MatrixLinkPatch&) const = default;
};
// Matrix accepts partial declarations. The Matrix controller validates the
// resulting complete plan against the current waveform before committing it.
MatrixLinkPatch parse_matrix_link(std::string_view command);
MatrixLinkPatch parse_matrix_link_arguments(std::span<const std::string> arguments);
MatrixCarrier parse_matrix_carrier(std::string_view text);
double parse_matrix_rf_shift(std::string_view text);
std::string format_matrix_rf_shift(double hz);
std::string format_matrix_link(const MatrixLinkPatch& settings);
std::string format_number(double value);
}
