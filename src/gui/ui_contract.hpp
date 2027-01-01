#pragma once
#include "desktop_layout.hpp"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace datapump::gui::ui {
// Numeric identities are stable across frontends. Retired names reserve their
// existing values and have no page or control declarations.
enum class Page { console, compression, flow, transmission, planner, fast_modem, fast_simulation, matrix_setup, matrix_simulation, matrix_processing, matrix_transmission, fhss, robust_setup, matrix_test_suite, matrix_fhss, legacy_trust, legacy_map, legacy_radio, legacy_practice, legacy_suites, matrix_satellite, legacy_satellite, screensaver, legacy_templates, recovery, tunnel_satellite, tunnel_live, predictions_files, predictions_matrix, predictions_tunnel, virtual_recording, count };
enum class Field {
    callsign, grid, repeatable, helper_power, helper_ratio_limit, helper_callsign, simulation, link_power, link_loss, link_noise,
    simulation_oscillator, simulation_oscillator_detail, rf_oscillator, rf_shift, spread_preset, selective_perturbation, search_margin, oscillator_reference, oscillator_sideband,
    clock_accuracy, clock_region, clock_offset, audio_error, dsss_factor, dsss_version, fhss,
    oscillator_search_detail, lpi_estimate, planner_target, planner_command,
    key, message, binary,
    qr_brightness, send_key, device, mono, live_duplex, volume, exclusive, bandwidth, carrier, snr, fec, dsp_workspace,
    files, signals, mode, status, airtime, force_transmit, key_path, message_label, binary_label,
    diagnostics, inspection, flow_detail, transmission_detail, payload_alphabet,
    reference_alphabet, waveform_zoom, short_bits, short_bits_detail, received_raw_bits,
    compression_codes, transmit_scope, transmit_scope_caption, transmit_scope_format, profile_reference,
    gpu, developer_mode, shellcode_mode, fast_mode, fast_profile, fast_expected_snr, fast_symbol_rate, fast_constellation, fast_coding, fast_fec, fast_depth,
    fast_device, fast_mono, fast_volume, fast_exclusive, fast_encryption, fast_key, fast_key_path, fast_source, fast_text, fast_file, fast_epoch, fast_mark_tape, fast_receive_time, fast_status,
    fast_pure_ciphertext, fast_line_code, fast_differential, fast_timing_marker, fast_terminator_marker, fast_preamble_marker,
    fast_progress, fast_rate, fast_tracking, fast_correction, fast_auth, fast_detail, fast_ofdm, fast_history, fast_airtime, fast_diagnostics, fast_snr, fast_qr_brightness, fast_files,
    fast_simulation, fast_sim_link_preset, fast_sim_tx_power, fast_sim_path_loss, fast_sim_noise, fast_sim_noise_spectrum,
    fast_sim_baseband_oscillator, fast_sim_shift_oscillator,
    fast_sim_spread, fast_sim_selective, fast_sim_margin, fast_sim_shift_hz, fast_sim_status, fast_suite_status, fast_suite_noise, fast_suite_log,
    legacy_profile, legacy_carrier, legacy_squelch, legacy_transcript, legacy_text, legacy_status, legacy_device, legacy_volume, legacy_exclusive, legacy_mono,
    matrix_source, matrix_profile, matrix_compute, matrix_workspace, matrix_simulation_model, matrix_simulation_applied,
    matrix_channel, matrix_device, matrix_shift, matrix_copies, matrix_hold,
    matrix_key, matrix_epoch, matrix_ordinal, matrix_arrival, matrix_carrier, matrix_drift, matrix_spread,
    matrix_start_mode, matrix_en0, matrix_delay, matrix_clock, matrix_seed,
    matrix_hopping, matrix_search_kind, matrix_carrier_radius, matrix_start_window,
    matrix_clock_trial, matrix_drift_trial, matrix_covariance_mode, matrix_covariance_width, matrix_covariance_delay,
    matrix_cover_ratio, matrix_energy_aperture,
    matrix_position_pool,
    matrix_radio_mode, matrix_radio_fsk, matrix_radio_fsk_unit, matrix_radio_cover, matrix_radio_cover_unit,
    matrix_radio_reference, matrix_radio_reference_unit, matrix_radio_readout,
    matrix_link_loss, matrix_link_noise, matrix_link_reserve, matrix_link_baseband,
    matrix_link_shift_oscillator, matrix_link_spread, matrix_link_rf_shift, matrix_link_carrier, matrix_link_environment,
    matrix_link_rf_environment, matrix_link_carrier_slew, matrix_link_plan,
    matrix_helper_tx, matrix_helper_lead, matrix_helper_tail, matrix_helper_high_db,
    matrix_helper_aux_mode, matrix_helper_aux_db, matrix_helper_live_assist, matrix_helper_sim_assist,
    matrix_helper_live_tx, matrix_helper_stray_limit,
    matrix_start, matrix_cancel, matrix_playback, matrix_view, matrix_track, matrix_phase, matrix_history_scroll,
    matrix_status, matrix_results, matrix_processing,
    search_arithmetic, doppler, fhss_list, fhss_list_status, receiver_strategy, receiver_cpu_budget,
    symbol_burst, symbol_burst_random, calendar_epoch, calendar_ordinal, live_noise_dbfs_hz,
    wrong_key_admission, minimum_carrier_spacing, data_cadence, calendar_timing, audio_sample_rate,
    matrix_decision,
    matrix_editor_mode, matrix_message_text, matrix_message_bits,
    matrix_signals, matrix_signal_detail, matrix_gpu, matrix_quiet_slots, matrix_scope_view,
    matrix_console_status, matrix_link_status, matrix_link_command, matrix_operation_status,
    matrix_security, matrix_key_status, matrix_volume,
    matrix_suite_status, matrix_suite_results, matrix_suite_test_to_fail,
    matrix_suite_overlap_1, matrix_suite_overlap_2, matrix_suite_overlap_3, matrix_qr_brightness,
    matrix_link_tuned_rf_error, matrix_link_if_frequency, matrix_link_if_oscillator, matrix_link_capture,
    matrix_preamble_repeats, matrix_header_status, matrix_link_preset, matrix_link_doppler,
    matrix_observer_ratio, matrix_fec_channel,
    matrix_fhss, matrix_fhss_dwell, matrix_fhss_list, matrix_fhss_status,
    matrix_clock_accuracy, matrix_clock_region, matrix_clock_offset, matrix_audio_error,
    matrix_suite_fhss_4, matrix_suite_fhss_5, matrix_suite_fhss_6,
    matrix_suite_dwell_4, matrix_suite_dwell_5, matrix_suite_dwell_6,
    matrix_suite_loss_4, matrix_suite_loss_5, matrix_suite_loss_6,
    matrix_carrier_power, matrix_carrier_ratio,
    matrix_carrier_callsign, matrix_aux_only, matrix_carrier_status,
    matrix_suite_carrier_1, matrix_suite_carrier_2, matrix_suite_carrier_3,
    matrix_suite_carrier_4, matrix_suite_carrier_5, matrix_suite_carrier_6, matrix_suite_carrier_7,
    matrix_suite_interference_8, matrix_suite_interference_9, matrix_suite_interference_family,
    matrix_suite_fhss_7, matrix_suite_dwell_7, matrix_suite_loss_7, matrix_suite_ssb_filter,
    matrix_record_pass, matrix_record_tx, matrix_recording_status,
    legacy_callsign, legacy_keys_directory, legacy_cipher, legacy_signature, legacy_receive_keys,
    legacy_key_list, legacy_filter, legacy_not_filter, legacy_filter_text, legacy_hovered_key,
    legacy_historical_search, legacy_key_notice, legacy_identity,
    legacy_map_ft, legacy_map_psk, legacy_map_olivia, legacy_map_morse,
    legacy_map_list, legacy_map_detail, legacy_map_contestia,
    legacy_duration, legacy_key_duration, legacy_frequency_group, legacy_frequencies, legacy_dial, legacy_sideband,
    legacy_shift_oscillator, legacy_rf_detail, legacy_time_review, legacy_time_preset, legacy_time_choices,
    legacy_correction_text, legacy_time_snapshot, legacy_frequency_snapshot,
    legacy_time_scan_scope, legacy_oscillator_prior, legacy_time_precision, legacy_time_scan_status,
    legacy_frequency_review, legacy_frequency_choices, legacy_practice_wpm,
    legacy_practice_pitch, legacy_practice_device, legacy_practice_audio, legacy_practice_marks,
    legacy_practice_example, legacy_practice_preview,
    legacy_practice_text, legacy_practice_status, legacy_history_scroll,
    legacy_practice_decoded, legacy_practice_scroll, legacy_verification, legacy_labels, legacy_suite_status,
    legacy_suite_test_to_fail, legacy_suite_log,
    legacy_suite_mode, legacy_suite_preset, legacy_suite_power, legacy_suite_loss,
    legacy_suite_noise, legacy_suite_spread, legacy_suite_received, legacy_sos_notifications, legacy_sos_search,
    legacy_distress_title, legacy_distress_preview, legacy_distress_danger, legacy_distress_help,
    legacy_distress_truth, legacy_practice_keyer, legacy_practice_reverse,
    legacy_practice_prompt, legacy_sending_status,
    satellite_operation, satellite_target, satellite_rig, satellite_latitude, satellite_longitude,
    satellite_altitude, satellite_offset, satellite_serial, satellite_rx_lo, satellite_tx_lo,
    satellite_gain, satellite_power, satellite_margin, satellite_directory, satellite_list, satellite_status, satellite_feedback,
    satellite_radius, satellite_speed, satellite_import, satellite_place, satellite_peer, retired_satellite_excellent,
    satellite_area, satellite_country, satellite_region, satellite_place_filter, satellite_matches,
    satellite_utc, satellite_noise, satellite_health, satellite_ft4_callers, satellite_relay_gain, satellite_relay_noise, satellite_relay_output, satellite_relay_load, satellite_relay_status, satellite_courtesy, satellite_ptt, satellite_ft_uplink, satellite_orbit_scenario, satellite_map_filter, satellite_history,
    satellite_qo_reference, satellite_qo_tx_gain, satellite_qo_rx_gain, satellite_bands,
    satellite_rx_radius, satellite_rx_latitude, satellite_rx_longitude, satellite_rx_status,
    satellite_projection, retired_satellite_exaggeration, satellite_rotation, satellite_ft_intensive, satellite_orbit,
    legacy_sat_operation, legacy_sat_target, legacy_sat_list, legacy_sat_passes, legacy_sat_pass_scope,
    legacy_sat_latitude, legacy_sat_longitude,
    legacy_sat_port, legacy_sat_offset, legacy_sat_power, legacy_sat_minimum, legacy_sat_status, legacy_sat_detail,
    legacy_sat_projection, retired_legacy_sat_exaggeration, legacy_sat_rotation, legacy_sat_history, legacy_scan_list, legacy_scan_status,
    legacy_rig, legacy_rig_status, legacy_ft_gpu, legacy_ft_slot, legacy_ft_status,
    satellite_rx_trim, satellite_peer_gain, satellite_shared_cn0, legacy_sat_gain, satellite_indoor_loss,
    legacy_sat_trim_target, legacy_sat_rx_trim, legacy_sat_tx_trim,
    legacy_sat_qo_rx_lo, legacy_sat_qo_tx_lo, legacy_sat_qo_gain, legacy_sat_qo_monitor,
    satellite_trim_target, satellite_tx_trim, satellite_calibration_status, satellite_tx_plan,
    transceiver_radio, transceiver_mode, transceiver_receive_path, transceiver_device, transceiver_channels,
    transceiver_rf_shift, transceiver_baseband, transceiver_shift, transceiver_tuning,
    transceiver_fhss_lower, transceiver_fhss_upper, transceiver_gain,
    legacy_template_grid, legacy_template_other, legacy_template_cq, legacy_template_73, legacy_template_context,
    satellite_relay_gaps, satellite_queued_message, legacy_ten_mhz_reference,
    legacy_ft_satellites, legacy_gnss_write, legacy_gnss_status,
    recovery_warning, recovery_source, recovery_range, recovery_span, recovery_power,
    recovery_duty, recovery_probe, recovery_cq, recovery_scenario, recovery_antenna,
    recovery_targets, recovery_status, recovery_results, recovery_survey, recovery_predictions,
    recovery_tle_target, recovery_tle_number, recovery_tle_text, recovery_tle_status,
    recovery_projection, recovery_maintain, recovery_center, recovery_tx_center,
    recovery_tx_width, recovery_no_hf, recovery_prediction_view, recovery_width,
    satellite_pass_use, automatic_file_saving, satellite_auto_clock, satellite_clock_status,
    tunnel_channel, tunnel_key, tunnel_key_path, tunnel_message, tunnel_attachment, tunnel_source,
    tunnel_simulated_rx, tunnel_callsign, tunnel_latitude, tunnel_longitude, tunnel_rx_latitude, tunnel_rx_longitude, tunnel_target,
    tunnel_divider, tunnel_power, tunnel_downlink_loss, tunnel_gain, tunnel_margin, tunnel_indoor,
    tunnel_pass_use, tunnel_spread, tunnel_volume, tunnel_transmit, tunnel_status, tunnel_rate,
    tunnel_received, tunnel_files, tunnel_map, tunnel_waterfall, tunnel_cpu_plot, tunnel_gpu_plot,
    tunnel_test_to_fail, tunnel_suite_results, tunnel_sim_pass, tunnel_blocked_edges,
    tunnel_acquisition, tunnel_probes, tunnel_prior_quiet, retired_tunnel_converter, tunnel_clock_status, tunnel_monitor_echo,
    tunnel_place, tunnel_peer, tunnel_area, tunnel_country, tunnel_region, tunnel_place_filter, tunnel_matches, satellite_tx_status,
    prediction_summary, prediction_sources, prediction_save_status,
    simple_mode, legacy_sat_orbit, legacy_sat_radius, tunnel_radius, screensaver_terrain,
    matrix_mfsk_message_words, tunnel_relays, tunnel_outlook,
    transceiver_time_acceleration, transceiver_added_noise, transceiver_spread,
    virtual_recording_csv, virtual_recording_consent, virtual_recording_status, virtual_recording_stop,
    tunnel_map_projection, tunnel_map_rotation,
    tunnel_history,
    tunnel_sonate_profile, tunnel_reply_yield, tunnel_multipass, tunnel_record_pass,
    count
};
enum class Command {
    none, transmit, force_transmit, transmit_noise, transmit_helper, cancel, clear_received, attach_file, use_text, paste_previous, open_keyfile,
    generate_keyfile, show_key_folder, acknowledge_key_failure, save_file,
    copy_signal, paste_signal, zoom_in, zoom_out, reset_zoom, clear_waterfall,
    pattern_first, pattern_previous, pattern_next, pattern_last, toggle_qr_expanded, dismiss_overlay,
    transmit_short_bits, copy_raw_signal, paste_raw_signal,
    resume_recovery, cancel_recovery,
    planner_target, planner_load_command, planner_stronger, planner_weaker, planner_example_short, planner_example_lpi,
    planner_fast, planner_day, planner_clock, planner_toggle_details, planner_toggle_draft,
    planner_power, planner_loss, planner_noise,
    planner_power_100w, planner_power_4w, planner_power_1w, planner_power_100mw,
    planner_power_2mw, planner_power_1mw, planner_power_30uw, planner_power_1uw,
    fast_open_key, fast_generate_key, fast_choose_file, fast_transmit, fast_listen, fast_cancel, fast_transmit_noise, fast_save, fast_use_text, fast_clear_received, fast_copy_signal, fast_paste_signal, fast_toggle_qr_expanded,
    fast_suite_spreads, fast_suite_expected, fast_suite_channels, fast_source_action,
    legacy_transmit, matrix_start, matrix_cancel, matrix_transmit, matrix_preview, matrix_replay, matrix_replay_pass, matrix_follow, matrix_previous, matrix_next,
    fhss_apply,
    toggle_waterfall_expanded, toggle_helper_waterfall_expanded, load_amateur, replay_simulation,
    new_calendar_anchor, recalibrate_live_noise, planner_sample, matrix_delete_signal, matrix_clear_received,
    matrix_use_text_draft, matrix_use_bits_draft, matrix_zoom_in, matrix_zoom_out,
    matrix_load_link_command, matrix_run_operation,
    matrix_run_suite, matrix_cancel_suite, matrix_run_hf_suite, matrix_run_all_suites,
    matrix_run_hf_mediocre_suite, matrix_run_hf_crystal_suite,
    matrix_run_hf_all_suites, matrix_run_sub9_all_suites, matrix_run_sub9_tcxo_suite, matrix_run_sub9_ocxo_suite,
    matrix_run_eme_ocxo_suite,
    matrix_run_acoustic_suite, matrix_run_eme_xo_suite,
    matrix_run_eme_all_suites, matrix_run_acoustic_all_suites,
    matrix_run_eme_ic7100_if_suite, matrix_run_eme_cb_lead_in_suite, matrix_run_eme_ic_lead_in_suite,
    matrix_run_vhf_cb_suite, matrix_run_vhf_ic_suite, matrix_run_vhf_gpsdo_suite,
    matrix_run_uhf_ic_suite, matrix_run_uhf_gpsdo_suite, matrix_run_vhf_uhf_all_suites,
    // False admission actions follow the individual preset order.
    matrix_run_false_hf, matrix_run_false_hf_gpsdo, matrix_run_false_hf_mediocre, matrix_run_false_hf_crystal,
    matrix_run_false_sub9_tcxo, matrix_run_false_sub9_ocxo, matrix_run_false_eme_ocxo, matrix_run_false_eme_xo,
    matrix_run_false_eme_wide_if, matrix_run_false_eme_cb_lead_in, matrix_run_false_eme_ic_lead_in,
    matrix_run_false_acoustic, matrix_run_false_vhf_cb, matrix_run_false_vhf_ic, matrix_run_false_vhf_gpsdo,
    matrix_run_false_uhf_ic, matrix_run_false_uhf_gpsdo, matrix_run_false_all_suites,
    matrix_transmit_noise, matrix_fhss_apply, matrix_run_clock_suite, matrix_attach_file, matrix_save_file,
    matrix_previous_text_page, matrix_next_text_page, matrix_toggle_signal_text, matrix_file_draft,
    legacy_open_keys, legacy_generate_keys, legacy_send_key, legacy_send_selected, legacy_check_all,
    legacy_uncheck_all, legacy_quarantine_all, legacy_quarantine_key, legacy_approve_key,
    legacy_reject_key, legacy_hide_messages, legacy_block_unsigned, legacy_monitor, legacy_map_clear,
    legacy_older, legacy_newer, legacy_live, legacy_copy_time, legacy_hold_time, legacy_sync_clock,
    legacy_copy_frequency, legacy_apply_calibration, legacy_reset_calibration, legacy_time_scan,
    legacy_practice_key, legacy_practice_release, legacy_practice_dot, legacy_practice_dash,
    legacy_practice_clear, legacy_practice_transmit, legacy_clear_received, legacy_practice_older, legacy_practice_newer,
    legacy_wheel_older, legacy_wheel_newer, legacy_practice_wheel_older, legacy_practice_wheel_newer,
    legacy_read_labels, legacy_find_verified,
    legacy_suite_5, legacy_suite_8, legacy_suite_10, legacy_suite_12, legacy_suite_15,
    legacy_suite_18, legacy_suite_20, legacy_suite_22, legacy_suite_25, legacy_suite_30,
    legacy_suite_35, legacy_suite_40, legacy_suite_45, legacy_suite_50, legacy_suite_60,
    legacy_suite_all, legacy_suite_stop, legacy_suite_save, legacy_confirm_distress,
    legacy_practice_dot_release, legacy_practice_dash_release, legacy_practice_guide,
    legacy_fill_practice, legacy_sending_check,
    satellite_set_site, satellite_open, satellite_load, satellite_reload, satellite_reset_learning, satellite_save, satellite_full_map, satellite_show_pass, retired_satellite_show_gpredict, satellite_show_model,
    satellite_listen, satellite_schedule, satellite_pick_rx, satellite_apply_rx,
    legacy_sat_apply, legacy_sat_listen, legacy_sat_satellites, legacy_sat_passes, legacy_sat_setup, legacy_sat_full_map,
    legacy_scan_add, legacy_scan_group, legacy_scan_remove, legacy_scan_clear, legacy_scan_start,
    satellite_show_calibration, satellite_reset_calibration, satellite_follow,
    legacy_use_cq, legacy_use_73,
    legacy_map_reports, legacy_map_time, legacy_map_frequency,
    legacy_map_ft_time, legacy_map_ft_frequency, legacy_map_gnss, legacy_ft_cal_scan,
    legacy_gnss_apply, legacy_gnss_park, recovery_start, recovery_clear,
    recovery_overview, recovery_show_survey, recovery_show_evidence, recovery_show_predictions,
    recovery_show_tle, recovery_save, recovery_discard, recovery_export_tle,
    tunnel_suggest_channel, tunnel_open_key, tunnel_generate_key, tunnel_attach_file,
    tunnel_use_text, tunnel_transmit, tunnel_transmit_noise, tunnel_cancel, tunnel_save,
    tunnel_clear_received, tunnel_listen, tunnel_full_map, tunnel_pick_up, tunnel_pick_down, tunnel_clear_down, tunnel_suite_sonate2, tunnel_suite_ao129, // Retired; numeric ID remains reserved.
    tunnel_suite_iss, tunnel_suite_all, tunnel_suite_stop, satellite_pick_tx, satellite_apply_tx,
    virtual_recording_stop,
    copy_received_text, // Record activation only. Requires a specific received row ID.
    tunnel_replay_pass
};
enum class Bitmap {
    none, qr, waveform, waterfall, constellation, pattern_scores, pattern, pattern_distances,
    pattern_evidence, payload_alphabet, reference_alphabet, fast_waveform, fast_waterfall, fast_constellation, fast_qr,
    legacy_waterfall, matrix_scope, matrix_search_observation, matrix_waterfall, matrix_tx_preview, waterfall_detail, waterfall_helper_detail,
    cpu_utilization, ram_usage, gpu_utilization, vram_usage, matrix_detector_phase,
    matrix_cpu_activity, matrix_gpu_activity, matrix_suite_cpu_activity, matrix_suite_gpu_activity, matrix_qr, legacy_map, legacy_practice_waterfall, matrix_satellite_map,
    legacy_sat_map, satellite_tuning_bar, recovery_scan,
    tunnel_map, tunnel_waterfall, tunnel_cpu, tunnel_gpu
};
enum class ScreenScope { regular, fast, matrix, legacy, shared };
enum class Kind { label, action, toggle, choice, text, list, bitmap, scrollbar };
// Device-independent semantics, separate from placement and binding identity.
// Renderers may offer subsets without recognizing application fields or labels.
enum class ControlPurpose { auxiliary, operating_parameter, operation, setup, content, planning, presentation };
enum class Menu { none, keyfile, recovery };
enum class TextTone { normal, muted, data, inverse, negative, discouraged, alert, caution, positive };
enum class BitmapCaption { footer, overlay_error, compact };
inline constexpr char satellite_clock_help[] =
    "On by default. Both satellite tabs can use consistent, unauthenticated FT4/FT8 timing from multiple stations "
    "to adjust the system clock by 1 to 4.32 seconds in either direction, within unambiguous slot limits. "
    "During the 3-hour review, Clear received rejects the estimate and returns reception to system time. "
    "Save wanted messages first. To disable Auto clock, uncheck it on Screensaver. "
    "At most one update per 24 hours. The receipt in the predictions directory records only UTC and signed milliseconds.";
inline constexpr char transmit_volume_help[] = "Transmit audio gain relative to the modem's existing output. 100% preserves the original level. Values above 100% can clip. Does not change system volume or received audio.";
inline constexpr char exclusive_audio_help[] = "Off prefers shared audio without silently falling back to direct hardware. If System default is unavailable, advertised PipeWire/PulseAudio routes are tried. Explicit device choices retain their routing. On selects exclusive direct hardware and may prevent other instances from using that device; the default hardware card can differ from the system's default audio route. Exclusive access is unavailable with the Windows WinMM backend.";
inline constexpr std::size_t fast_suite_log_byte_limit=1024*1024;
inline constexpr std::size_t legacy_suite_log_byte_limit=256*1024;
// Overlay controls use viewport-relative insets and optional fixed dimensions.
// A zero width/height fills the space between the corresponding insets.
struct OverlayPlacement {
    int left=0,top=0,right=0,bottom=0,width=0,height=0;
    bool anchor_right=false,anchor_bottom=false;
};
enum class Key { other,escape,enter,space,tab,left,right,up,down,backspace,del };
struct KeyStroke {
    Key key=Key::other;
    bool ctrl=false,shift=false,alt=false;
    bool operator==(const KeyStroke&) const = default;
};
struct KeyBinding {KeyStroke stroke;Command command=Command::none;};
// The same structured record can be composed from native labels in any toolkit.
// Cell coordinates are logical units within one row. Negative width means the
// remaining width minus its magnitude; positive widths are fixed.
struct RecordCell {
    std::string text;
    int x=0,y=0,w=-8,h=24,font_size=13;
    TextTone tone=TextTone::normal;
    bool bold=false;
    bool wrap=false;
    bool operator==(const RecordCell&) const = default;
};
struct Record {
    std::string id;
    std::vector<RecordCell> cells;
    bool enabled=true,activatable=false;
    bool operator==(const Record&) const = default;
};
// Slots share the desktop arrangement in logical layout units. Unslotted
// content flows in declaration order within its page (including native extension fixtures).
struct Control {
    Kind kind;
    Field field = Field::count;
    Command command = Command::none;
    Bitmap bitmap = Bitmap::none;
    Page page = Page::console;
    unsigned row = 0;
    const char* label = "";
    unsigned stretch = 1;
    bool multiline = false;
    std::size_t byte_limit = 1024 * 1024;
    Slot slot = Slot::none;
    Menu menu = Menu::none; // Group named actions into a compact native menu.
    const char* menu_label = "";
    const char* help = "";
    const char* empty_text = "";
    bool persistent = false;
    bool open_upward = false; // Placement preference; native popup fitting may override it.
    bool follow_tail = false;
    bool reveal_selection = false; // Reveal a newly selected list record without moving focus.
    bool activate_on_select = false;
    int list_row_height = 28;
    int footer_height = 0;
    int font_size = 13;
    BitmapCaption bitmap_caption = BitmapCaption::footer;
    Command submit = Command::none;
    Field submit_mode = Field::count;
    Command activate_record = Command::none;
    Command click = Command::none, double_click = Command::none;
    Command wheel_up = Command::none, wheel_down = Command::none;
    int wheel_step = 1;
    Command ctrl_wheel_up = Command::none, ctrl_wheel_down = Command::none;
    unsigned instance=0; // Distinguishes intentional repeated bindings on a page.
    // Zero identifies the desktop; Application stamps an immutable overlay's
    // controls with its generation so delayed native callbacks remain scoped.
    std::uint64_t surface=0;
    OverlayPlacement placement;
    bool document_only = false; // Materialized only by a document control node.
    bool tab_navigation = false; // Multiline editors may reserve Tab for focus.
    bool developer_only = false; // Hide in place without changing the bound value.
    ScreenScope scope = ScreenScope::regular;
    bool read_only = false; // Selectable/scrollable native text without editing.
    ControlPurpose purpose = ControlPurpose::auxiliary;
    Command right_click = Command::none;
    int unslotted_height = ui::unslotted_height;
    Slot panel = Slot::none; // Controls share the frame whose slot matches this value.
    bool scrollable = false; // Multiline editors can scroll independently of the page.
    bool appends_text = false; // The model can append while the editor has pending input.
    bool hide_label = false; // Retain the control's name without drawing a separate label.
    bool prominent_scrollbar = false; // Keep a high-contrast track beside dark plots.
    bool wide_bitmap = false; // Allow more raster columns within the presentation's existing pixel budget.
    bool styled_text = false; // TextSpan ranges carry presentation and signer identity.
    bool secondary_pointer = false;
    bool pointer_coordinates = false; // Deliver normalized pointer positions for this bitmap.
    // Optional shared page geometry in a 1200 x 724 logical frame. Zero
    // width selects the standard row or slot layout.
    Rect page_cell{};
    Command release=Command::none; // Momentary action. Release also on loss of focus/capture.
    bool horizontal_scrollbar=false;
    bool bitmap_wheel=false;
    bool copy_selection=false; // Allow explicit clipboard export from a read-only surface editor.
};
inline bool panel_frame(const Control& c) {return c.panel!=Slot::none&&c.panel==c.slot;}
const std::vector<Control>& console_screen();
const std::vector<Control>& matrix_screen();
struct PageDefinition {
    Page id;
    const char* name;
    const char* title;
    bool document=false;
    int tab_width=100;
    bool developer_only=false;
    bool scrollable=false; // Ordinary controls can extend below the page viewport.
};
const std::vector<PageDefinition>& pages();
const char* window_title();
struct Option {
    std::string id, label;
    bool enabled = true;
    TextTone text_tone = TextTone::normal; // Presentation never changes selectability.
    bool cycle = true; // A shortcut may alias another selection in a cycling control.
};
// A simulation controller may need asynchronous preparation before its host
// can attach. A pending controller has neither readiness nor an error.
struct SimulationStartup {
    bool ready=false;
    std::string error;
};
struct ScrollPosition {
    int position = 0, maximum = 0, page = 1;
    bool operator==(const ScrollPosition&) const = default;
};
inline constexpr int legacy_waterfall_wheel_rows=3;
struct TextSpan {
    std::size_t begin=0,end=0;
    std::string key;
    bool transmitted=false;
    bool sos=false;
    bool operator==(const TextSpan&) const = default;
};
struct FieldState {
    std::string text;
    std::string display_text; // Optional effective-value label; does not replace the saved selection.
    std::string selected;
    bool checked = false;
    bool enabled = true;
    bool visible = true;
    std::vector<Option> options;
    std::vector<Record> records;
    // Increment for an explicit request to collapse selection at the text end.
    // Zero requests nothing; each native editor consumes a revision only once.
    std::uint64_t text_cursor_end_revision = 0;
    // Increment to discard native undo/redo history, even when text is equal.
    // Zero requests nothing; consuming a revision preserves caret and selection.
    std::uint64_t text_history_revision = 0;
    TextTone text_tone = TextTone::normal;
    // Presentation only: a disabled editor may show a current effective value
    // without changing the configured text or the choice/label display_text.
    std::string disabled_text;
    ScrollPosition scroll;
    // Temporary readout in an unfocused editor. Editing and presets use text.
    std::string transient_text;
    std::vector<TextSpan> spans;
    bool text_bold = false;
};
const std::vector<Control>& virtual_recording_screen();
inline TextTone choice_text_tone(const FieldState& state) {
    if(state.display_text.empty())
        for(const auto& option:state.options)
            if(option.id==state.selected&&option.text_tone!=TextTone::normal)return option.text_tone;
    return state.text_tone;
}
inline const std::string& editor_text(const FieldState& state,bool enabled) {
    return !enabled&&!state.disabled_text.empty()?state.disabled_text:state.text;
}
// A newly reported backend error must be visible on this poll, even while a
// temporary operation notice is holding ordinary status updates off screen.
inline void publish_backend_status(FieldState& field,std::string_view status,
    std::string_view error,std::string_view timing,std::string_view previous_error,
    bool ordinary_refresh) {
    if(!ordinary_refresh&&(error.empty()||error==previous_error))return;
    field.text=error.empty()?std::string(status):std::string(error);
    if(!timing.empty())field.text=error.empty()?std::string(timing)+" · "+std::string(status):
        std::string(error)+" · "+std::string(timing);
}
enum class ServiceKind { open_file, save_file, prompt, clipboard, open_folder };
struct ServiceRequest {
    std::uint64_t id = 0;
    ServiceKind kind = ServiceKind::open_file;
    std::string title;
    std::string value; // suggested filename, prompt default, clipboard text, or folder URI
    // Input policy belongs to the request, including custom prompt limits.
    // Native file selectors can return OS paths containing line breaks; text
    // prompts are single-line editors. Both return bounded UTF-8 without NUL.
    std::size_t byte_limit = 32768;
    // Shared lifetime token for revocable output requests. The native queue
    // checks it immediately before dispatch; it contains no source bytes.
    std::shared_ptr<const bool> valid;
};
struct ServiceResult {
    std::uint64_t id = 0;
    bool cancelled = false;
    std::string value; // UTF-8 path or entered text
    std::string error;
    // Opt in when a platform must wait for the controller's actual file write
    // before consuming/exporting it. Existing native selectors need no event.
    bool track_completion = false;
};
enum class ServiceOutput { standard, fast_key_pair };
struct ServiceCompletion {
    std::uint64_t id = 0;
    std::string error; // Empty only after the requested operation completed.
    ServiceOutput output = ServiceOutput::standard;
};
}
