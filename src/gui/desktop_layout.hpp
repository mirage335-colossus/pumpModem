#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <utility>

namespace datapump::gui::ui {
// The transceiver row uses the former gap above the tabs plus this extra height.
// Keep each modem's working area the same size at its default and minimum.
inline constexpr int transceiver_row_height = 36;
inline constexpr int fast_content_min_height = 720, matrix_content_min_height = 800;
inline constexpr int default_width = 1244, default_height = 976 + transceiver_row_height;
inline constexpr int min_width = 1194, min_height = 920 + transceiver_row_height;
inline constexpr int fast_default_height = 800 + transceiver_row_height, fast_min_height = fast_content_min_height + transceiver_row_height;
inline constexpr int matrix_default_height = 840 + transceiver_row_height, matrix_min_height = matrix_content_min_height + transceiver_row_height;
inline constexpr int page_scrollbar_width = 20;
inline constexpr int legacy_default_width = 1040, legacy_default_height = 760 + transceiver_row_height;
inline constexpr int legacy_min_width = 880, legacy_min_height = 600 + transceiver_row_height;
inline constexpr int margin = 16, field_height = 27, label_height = 16;
inline constexpr int action_height = 29, compact_action_height = 20;
inline constexpr int fast_page_top = 86 + transceiver_row_height, unslotted_top = 24, unslotted_row_spacing = 56, unslotted_height = 28;
inline constexpr int fast_signal_row_height = 72;

enum class Slot {
    none, header, fast_mode, mode, gpu, developer_mode, shellcode_mode, clear, callsign, grid, repeatable, simulation,
    link_power, link_loss, link_noise,
    simulation_oscillator, rf_oscillator, spread_preset, selective_perturbation, search_margin, helper_power, helper_ratio_limit, helper_callsign, transmit_helper, key_actions,
    key, clock_accuracy, clock_region, clock_offset, audio_error, dsss_factor, dsss_version, fhss, tabs, page, message_label, paste_previous, force_transmit, binary_label, message,
    binary, qr_brightness, qr, attach_file, use_text, send_key, transmit, transmit_noise,
    cancel, airtime, transmit_scope_caption, transmit_scope_format, transmit_scope, profile_reference, signal_label, signals, copy_signal, paste_signal, recovery_actions, file_label, files,
    save_file, waterfall_label, waterfall, clear_waterfall, replay_simulation, waveform_label,
    waveform, zoom_in, zoom_out, reset_zoom, constellation_label,
    constellation, pattern_scores_label, pattern_scores,
    compression_explanation, short_bits_label, short_bits, short_bits_detail, compression_codes,
    short_use_text, short_send_key, short_transmit, short_transmit_noise, short_cancel, short_airtime,
    compression_signals, copy_raw_signal, paste_raw_signal, raw_recovery_actions, received_raw_bits,
    device, mono, live_duplex, volume, exclusive, bandwidth, carrier, rf_shift, doppler, snr, fec, dsp_workspace, diagnostics, status,
    fhss_list, fhss_apply, fhss_list_status,
    fast_profile, fast_expected_snr, fast_symbol_rate, fast_constellation, fast_coding, fast_fec, fast_depth, fast_device, fast_mono, fast_encryption,
    fast_pure_ciphertext, fast_line_code, fast_differential, fast_timing_marker, fast_terminator_marker, fast_preamble_marker,
    fast_key, fast_open_key, fast_generate_key, fast_text, fast_file, fast_epoch, fast_mark_tape, fast_receive_time, fast_source_action,
    fast_transmit, fast_cancel, fast_transmit_noise, fast_save, fast_progress, fast_rate, fast_tracking,
    fast_correction, fast_auth, fast_detail, fast_ofdm, fast_history, fast_status, fast_volume, fast_exclusive,
    fast_waveform, fast_waterfall, fast_constellation_plot, fast_airtime, fast_diagnostics, fast_snr, fast_files, fast_copy_signal, fast_paste_signal, fast_qr, fast_qr_brightness,
    fast_baseband_oscillator, fast_shift_oscillator, fast_spread, fast_selective, fast_margin, fast_shift_hz,
    fast_suite_frame, fast_suite_title, fast_suite_status, fast_suite_noise, fast_suite_spreads, fast_suite_expected, fast_suite_channels, fast_suite_log,
    legacy_profile, legacy_carrier, legacy_squelch, legacy_transcript, legacy_text, legacy_transmit, legacy_waterfall, legacy_status, legacy_device, legacy_volume, legacy_exclusive, legacy_mono,
    symbol_burst, symbol_burst_random, wrong_key_admission,
    matrix_scope, matrix_waterfall, matrix_decision, matrix_phase, matrix_results, matrix_tx_preview,
    matrix_signals, matrix_message_editor, matrix_signal_detail, matrix_message_bits, matrix_history_scroll,
    matrix_delete_signal, matrix_use_text_draft, matrix_use_bits_draft, matrix_scope_view,
    matrix_view, matrix_track, matrix_phase_reference, matrix_follow, matrix_previous, matrix_next,
    matrix_playback, matrix_replay, matrix_quiet_slots, matrix_status,
    matrix_link_power, matrix_link_power_unit, matrix_link_loss, matrix_link_noise, matrix_link_margin,
    matrix_link_baseband, matrix_link_shift_oscillator, matrix_link_environment, matrix_link_rf_environment,
    matrix_link_spread, matrix_link_rf_shift, matrix_link_carrier,
    matrix_link_status, matrix_link_command, matrix_load_link_command,
    matrix_qr, matrix_qr_brightness,
    matrix_security, matrix_key_entry, matrix_open_keyfile, matrix_generate_keyfile, matrix_key_status, matrix_resume_key,
    matrix_operation, matrix_run_operation, matrix_cancel, matrix_transmit_noise, matrix_operation_status, matrix_workspace,
    matrix_cpu_activity, matrix_gpu_activity, matrix_volume,
    matrix_hf_suite_frame, matrix_hf_suite_title, matrix_hf_suite_settings,
    matrix_hf_suite_ic7100, matrix_hf_suite_gpsdo, matrix_hf_suite_mediocre, matrix_hf_suite_crystal,
    matrix_hf_suite_all, matrix_sub9_suite_frame, matrix_sub9_suite_title, matrix_sub9_suite_settings,
    matrix_sub9_suite_tcxo, matrix_sub9_suite_ocxo, matrix_sub9_suite_all,
    matrix_eme_suite_frame, matrix_eme_suite_title, matrix_eme_suite_settings,
    matrix_eme_suite_ocxo, matrix_eme_suite_xo,
    matrix_acoustic_suite_frame, matrix_acoustic_suite_title, matrix_acoustic_suite_settings,
    matrix_acoustic_suite_all,
    matrix_suite_results,
    matrix_eme_suite_all, matrix_acoustic_suite_spreads,
    matrix_eme_suite_ic7100_if, matrix_eme_suite_cb_lead_in, matrix_eme_suite_ic_lead_in,
    matrix_preamble_repeats, matrix_header_status, matrix_link_preset, matrix_link_doppler,
    matrix_vhf_uhf_suite_frame, matrix_vhf_uhf_suite_title, matrix_vhf_uhf_suite_settings, matrix_vhf_uhf_suite_all,
    matrix_vhf_suite_cb, matrix_vhf_suite_ic, matrix_vhf_suite_gpsdo,
    matrix_uhf_suite_ic, matrix_uhf_suite_gpsdo,
    matrix_observer_ratio, matrix_fec_channel,
    matrix_false_suite_frame, matrix_false_suite_title, matrix_false_suite_settings, matrix_false_suite_all,
    matrix_false_suite_hf, matrix_false_suite_hf_gpsdo, matrix_false_suite_hf_mediocre, matrix_false_suite_hf_crystal,
    matrix_false_suite_sub9_tcxo, matrix_false_suite_sub9_ocxo,
    matrix_false_suite_eme_ocxo, matrix_false_suite_eme_xo, matrix_false_suite_eme_wide_if,
    matrix_false_suite_eme_cb_lead_in, matrix_false_suite_eme_ic_lead_in, matrix_false_suite_acoustic,
    matrix_false_suite_vhf_cb, matrix_false_suite_vhf_ic, matrix_false_suite_vhf_gpsdo,
    matrix_false_suite_uhf_ic, matrix_false_suite_uhf_gpsdo,
    matrix_suite_overlap_1, matrix_suite_overlap_2, matrix_suite_overlap_3, matrix_suite_overlap_note,
    matrix_suite_run_all, matrix_suite_cancel, matrix_suite_test_to_fail, matrix_suite_status,
    matrix_suite_cpu_activity, matrix_suite_gpu_activity,
    matrix_suite_fhss_4, matrix_suite_dwell_4, matrix_suite_loss_4,
    matrix_suite_fhss_5, matrix_suite_dwell_5, matrix_suite_loss_5,
    matrix_suite_fhss_6, matrix_suite_dwell_6, matrix_suite_loss_6,
    matrix_fhss, matrix_fhss_dwell, matrix_fhss_list, matrix_fhss_status, matrix_fhss_apply,
    matrix_clock_accuracy, matrix_clock_region, matrix_clock_offset, matrix_audio_error,
    matrix_clock_suite_frame, matrix_clock_suite_title, matrix_clock_suite_settings, matrix_clock_suite_run,
    matrix_carrier_power, matrix_carrier_ratio,
    matrix_carrier_callsign, matrix_aux_only, matrix_carrier_status,
    matrix_suite_carrier_1, matrix_suite_carrier_2, matrix_suite_carrier_3,
    matrix_suite_carrier_4, matrix_suite_carrier_5, matrix_suite_carrier_6, matrix_suite_carrier_7,
    matrix_suite_interference_8, matrix_suite_interference_9, matrix_suite_interference_family,
    matrix_suite_fhss_7, matrix_suite_dwell_7, matrix_suite_loss_7, matrix_suite_ssb_filter,
    matrix_attach_file, matrix_save_file, matrix_previous_text_page, matrix_next_text_page, matrix_toggle_signal_text, matrix_file_draft,
    legacy_callsign, legacy_signature, legacy_receive_keys, reserved_legacy_history,
    legacy_send_key, legacy_send_selected, legacy_hide_messages, legacy_block_unsigned, legacy_monitor,
    legacy_hovered_key, legacy_quarantine_key, legacy_keys_directory, legacy_open_keys,
    legacy_identity, legacy_trust_callsign, legacy_generate_keys, legacy_cipher, legacy_filter, legacy_filter_text,
    legacy_not_filter, legacy_check_all, legacy_uncheck_all, legacy_quarantine_all,
    legacy_key_list, legacy_key_notice, legacy_approve_key, legacy_reject_key,
    legacy_map_ft, legacy_map_psk, legacy_map_olivia, legacy_map_morse, legacy_map_clear,
    legacy_map, legacy_map_list, legacy_map_detail, legacy_map_contestia, legacy_correction_text,
    legacy_duration, legacy_key_duration, legacy_older, legacy_newer, legacy_live,
    legacy_frequency_group, legacy_frequencies, legacy_dial, legacy_sideband,
    legacy_shift_oscillator, legacy_rf_detail, legacy_time_review, legacy_time_preset, legacy_time_choices, legacy_copy_time, legacy_hold_time, legacy_sync_clock,
    legacy_time_scan_scope, legacy_oscillator_prior, legacy_time_precision, legacy_time_scan_status,
    legacy_frequency_review, legacy_frequency_choices, legacy_copy_frequency, legacy_apply_calibration, legacy_reset_calibration, legacy_time_scan,
    legacy_practice_wpm, legacy_practice_pitch, legacy_practice_device, legacy_practice_audio,
    legacy_practice_keyer, legacy_practice_reverse, legacy_practice_guide,
    legacy_practice_key, legacy_practice_dot, legacy_practice_dash, legacy_practice_clear,
    legacy_practice_marks, legacy_practice_text, legacy_practice_status, legacy_practice_help,
    legacy_practice_example, legacy_practice_preview, legacy_practice_transmit,
    legacy_sending_help, legacy_sending_status, legacy_fill_practice, legacy_sending_check,
    legacy_console_dial, legacy_history_scroll,
    legacy_practice_decoded, legacy_practice_waterfall, legacy_practice_scroll, legacy_verification, legacy_read_labels,
    legacy_find_verified,
    legacy_suite_frame, legacy_suite_title, legacy_suite_help, legacy_suite_pitch, legacy_suite_device,
    legacy_suite_5, legacy_suite_8, legacy_suite_10, legacy_suite_12, legacy_suite_15,
    legacy_suite_18, legacy_suite_20, legacy_suite_22, legacy_suite_25, legacy_suite_30,
    legacy_suite_35, legacy_suite_40, legacy_suite_45, legacy_suite_50, legacy_suite_60,
    legacy_suite_all, legacy_suite_stop, legacy_suite_status,
    legacy_suite_test_to_fail, legacy_suite_save, legacy_suite_log,
    legacy_suite_mode, legacy_suite_preset, legacy_suite_power, legacy_suite_loss,
    legacy_suite_noise, legacy_suite_spread, legacy_suite_received,
    legacy_suite_input, legacy_suite_squelch, legacy_sos_notifications, legacy_sos_search,
    legacy_rig, legacy_console_sideband, legacy_rig_status, reserved_legacy_gpu, legacy_ft_status, legacy_console_status,
    ft_intensive, legacy_scan_list, legacy_scan_status, legacy_scan_add, legacy_scan_group, legacy_scan_remove,
    legacy_scan_clear, legacy_scan_start,
    transceiver_radio, transceiver_mode, transceiver_receive_path, transceiver_device, transceiver_channels, transceiver_rf_shift,
    transceiver_baseband, transceiver_shift, transceiver_tuning, transceiver_fhss_lower, transceiver_fhss_upper,
    transceiver_scale, transceiver_gain, legacy_ft_slot,
    legacy_map_reports, legacy_map_time, legacy_map_frequency, legacy_ten_mhz_reference,
    legacy_map_ft_time, legacy_map_ft_frequency, legacy_map_gnss, legacy_ft_satellites, legacy_ft_cal_scan,
    legacy_gnss_write, legacy_gnss_status, legacy_gnss_apply, legacy_gnss_park,
    automatic_file_saving, satellite_auto_clock, simple_mode, matrix_mfsk_message_words,
    transceiver_time_acceleration, transceiver_added_noise, transceiver_spread,
    count
};
// Reserved slot values retain their numeric identities. Only surviving
// common chrome and Matrix header controls are persistent in this helper.
inline constexpr bool persistent_slot(Slot slot) {
    switch (slot) {
    case Slot::transceiver_radio: case Slot::transceiver_mode: case Slot::transceiver_receive_path:
    case Slot::transceiver_device: case Slot::transceiver_channels: case Slot::transceiver_rf_shift:
    case Slot::transceiver_baseband: case Slot::transceiver_shift: case Slot::transceiver_tuning:
    case Slot::transceiver_fhss_lower: case Slot::transceiver_fhss_upper: case Slot::transceiver_scale:
    case Slot::transceiver_gain: case Slot::transceiver_time_acceleration: case Slot::transceiver_added_noise:
    case Slot::transceiver_spread:
        return true;
    case Slot::header: case Slot::fast_mode: case Slot::gpu: case Slot::ft_intensive:
    case Slot::developer_mode: case Slot::shellcode_mode: case Slot::clear:
    case Slot::matrix_header_status: case Slot::matrix_link_preset: case Slot::matrix_qr_brightness:
        return true;
    default: return false;
    }
}
struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    Rect label_above(int height = label_height) const { return {x, y - height, w, height}; }
    Rect without_footer(int height = compact_action_height + 4) const { return {x, y, w, std::max(0, h - height)}; }
    bool operator==(const Rect&) const = default;
};

// One shared desktop arrangement, in logical client coordinates. Adapters
// retain native widget behavior and font drawing. Header/identity and modem
// controls/status surround the tab viewport, so they persist across pages.
struct DesktopLayout {
    std::array<Rect, static_cast<std::size_t>(Slot::count)> slots{};
    const Rect& operator[](Slot slot) const { return slots[static_cast<std::size_t>(slot)]; }
    Rect& operator[](Slot slot) { return slots[static_cast<std::size_t>(slot)]; }
    static constexpr int default_width = ui::default_width, default_height = ui::default_height;
    static constexpr int min_width = ui::min_width, min_height = ui::min_height;
    explicit DesktopLayout(int width = default_width, int height = default_height,
                           bool = true, bool = false,
                           bool matrix_developer_mode = false,bool satellite_scale = false,
                           bool developer_controls = true,bool simple_mode = false,
                           bool receive_path_visible = false,bool virtual_controls=false) {
        auto& out = *this;
        // Lay out the modem pages in their own coordinate space. Translate
        // populated slots once, including the Matrix controls in the tab strip.
        layout_pages(width,height-transceiver_row_height,matrix_developer_mode,developer_controls,simple_mode);
        for(auto& rect:slots)if(rect!=Rect{})rect.y+=transceiver_row_height;
        out[Slot::header] = {margin, 10, 145, 32};
        out[Slot::fast_mode] = {169, 12, 175, 28};
        out[Slot::gpu] = {width - 527, 12, 64, 28};
        out[Slot::developer_mode] = {width - 463, 12, 150, 28};
        out[Slot::clear] = {width - 153, 12, 137, 28};
        if(width<1131) {
            // Reserve space for distress status even at the compact Legacy minimum.
            out[Slot::header]={};
            out[Slot::fast_mode]={margin,12,130,28};
            out[Slot::gpu]={width-487,12,56,28};
            out[Slot::developer_mode]={width-431,12,130,28};
        }
        // Keep the developer-only exception next to its enabling control.
        // The space to the left remains available for FT search and alerts.
        auto& developer=out[Slot::developer_mode];
        if(developer_controls) {
            developer.y=1;developer.h=21;
            out[Slot::shellcode_mode]={developer.x,22,developer.w,21};
        }
        const int tuning_x=developer.x+developer.w+2;
        out[Slot::transceiver_tuning]={tuning_x,16,out[Slot::clear].x-4-tuning_x,26};
        const int matrix_header_status_x=out[Slot::fast_mode].x+out[Slot::fast_mode].w+(width<1131?5:12);
        out[Slot::fast_airtime]={352,13,std::max(0,width-889),28};
        out[Slot::ft_intensive]={out[Slot::gpu].x-167,12,164,28};
        out[Slot::matrix_header_status]={matrix_header_status_x,out[Slot::fast_mode].y,
            std::max(0,out[Slot::gpu].x-(width<1131?5:12)-matrix_header_status_x),out[Slot::fast_mode].h};

        // The scale replaces only the hopping bounds. Manual receivers need
        // both oscillator models even while following a satellite.
        // Closed values at 10 px Courier. Allow 6 px per character plus
        // the native choice arrow and insets. Popups retain the full text.
        constexpr int acceleration_width=60, noise_width=52, spread_width=11*6+30;
        struct Column {Slot slot;int minimum,weight;};
        const auto row=[&](int gap,std::initializer_list<Column> columns,bool replace_channels=false) {
            const auto skip=[&](Slot slot) {
                return (slot==Slot::transceiver_receive_path&&!receive_path_visible)||
                       (slot==Slot::transceiver_channels&&replace_channels);
            };
            int extra=width-2*margin+gap;
            for(const auto& column:columns)if(!skip(column.slot))extra-=column.minimum+gap;
            // Keep the selectors compact. Once their common values fit,
            // give all remaining resolution to the interactive passband.
            extra=std::min(extra,380);
            int x=margin,weight=0,dial_extra=0;
            for(const auto& [slot,minimum,growth]:columns) {
                if(skip(slot))continue;
                int w=minimum+extra*(weight+growth)/100-extra*weight/100;
                weight+=growth;
                if(!developer_controls) {
                    if(slot==Slot::transceiver_fhss_lower||slot==Slot::transceiver_fhss_upper)continue;
                    // Keep the Console oscillators stationary. On satellites
                    // the scale can instead use the reclaimed channel width.
                    constexpr int device_extra=12;
                    if(slot==Slot::transceiver_device&&!replace_channels)w+=device_extra;
                    if(slot==Slot::transceiver_channels) {
                        if(!satellite_scale)dial_extra=w+gap-device_extra;
                        continue;
                    }
                    if(slot==Slot::transceiver_rf_shift)w+=dial_extra;
                }
                if(slot==Slot::transceiver_scale)w=width-margin-x;
                out[slot]=slot==Slot::transceiver_scale?Rect{x,44,w,48}:Rect{x,62,w,field_height};
                x+=w+gap;
            }
        };
        if(satellite_scale) {
            // At the Legacy minimum, share the extra selector's width among
            // the compact controls. Preserve the full tuning scale and
            // restore the normal selector widths as the window grows.
            const bool compact_receive=receive_path_visible&&width<1030;
            const int deficit=std::clamp(950-width,0,70);
            int capacity=0;
            const auto compact=[&](int normal,int available) {
                const int before=deficit*capacity/70;
                capacity+=available;
                return normal-(deficit*capacity/70-before);
            };
            const int radio=compact(92,16),mode=compact(61,0),device=compact(73,12),
                channels=compact(62,compact_receive?0:1),rf=compact(85,24),baseband=compact(79,compact_receive?17:16),
                shift=compact(62,1);
            // At compact sizes, reuse the developer-only channel selector's
            // column for RX path. Wider windows show both controls. The tuner
            // keeps its 320 px minimum in either arrangement.
            if(virtual_controls)
                // Fit a full 320 px passband even on an 880 px Legacy
                // window. The optional RX path shares the channel column
                // at narrow widths. Restore label space as the row grows.
                row(1,{{Slot::transceiver_radio,60,12},{Slot::transceiver_mode,40,5},
                    {Slot::transceiver_receive_path,compact_receive?46:70,3},{Slot::transceiver_device,60,10},
                    {Slot::transceiver_channels,46,4},{Slot::transceiver_rf_shift,63,10},
                    {Slot::transceiver_baseband,50,8},{Slot::transceiver_shift,40,8},
                    {Slot::transceiver_gain,43,5},{Slot::transceiver_time_acceleration,acceleration_width,0},
                    {Slot::transceiver_added_noise,noise_width,0},{Slot::transceiver_scale,320,35}},compact_receive);
            else row(compact_receive?1:2,{{Slot::transceiver_radio,radio,4},{Slot::transceiver_mode,mode,2},
                    {Slot::transceiver_receive_path,compact_receive?70:76,2},{Slot::transceiver_device,device,7},
                    {Slot::transceiver_channels,channels,2},{Slot::transceiver_rf_shift,rf,7},
                    {Slot::transceiver_baseband,baseband,7},{Slot::transceiver_shift,shift,5},
                    {Slot::transceiver_gain,68,0},{Slot::transceiver_scale,320,receive_path_visible?64:66}},compact_receive);
        } else {
            if(virtual_controls)
                row(3,{{Slot::transceiver_radio,receive_path_visible?89:100,receive_path_visible?3:4},{Slot::transceiver_mode,50,1},
                    {Slot::transceiver_receive_path,64,1},{Slot::transceiver_device,receive_path_visible?72:82,3},
                    {Slot::transceiver_channels,44,1},{Slot::transceiver_rf_shift,68,13},
                    {Slot::transceiver_baseband,70,14},{Slot::transceiver_shift,58,12},
                    {Slot::transceiver_time_acceleration,acceleration_width,0},
                    {Slot::transceiver_added_noise,noise_width,0},{Slot::transceiver_spread,spread_width,0},
                    {Slot::transceiver_fhss_lower,40,0},{Slot::transceiver_fhss_upper,40,0}});
            else row(4,{{Slot::transceiver_radio,96,receive_path_visible?4:6},{Slot::transceiver_mode,64,2},
                    {Slot::transceiver_receive_path,76,2},{Slot::transceiver_device,104,5},
                    {Slot::transceiver_channels,70,4},{Slot::transceiver_rf_shift,110,28},
                    {Slot::transceiver_baseband,112,30},{Slot::transceiver_shift,91,25},
                    {Slot::transceiver_fhss_lower,68,0},{Slot::transceiver_fhss_upper,68,0}});
        }
    }
private:
    static constexpr int legacy_gap=10;
    void layout_world_map(int width,int height,bool developer) {
        auto& out=*this;
        const int full=width-2*margin;
        constexpr int gap=6,toolbar=95,toolbar_second=127;
        int top=164;
        // Keep the filters above the map and all five views one click away.
        const int tabs=std::clamp(full/3,320,444);
        const int filters=full-tabs-legacy_gap;
        int x=margin;
        const int extra=filters-5*gap-480;
        for(const auto& [slot,minimum]:std::initializer_list<std::pair<Slot,int>>{
                {Slot::legacy_map_ft,91},{Slot::legacy_map_psk,55},{Slot::legacy_map_olivia,76},
                {Slot::legacy_map_contestia,95},{Slot::legacy_map_morse,69},{Slot::legacy_map_clear,94}}) {
            const int w=minimum+extra/6;
            out[slot]={x,toolbar,w,action_height};x+=w+gap;
        }
        x=width-margin-tabs;
        const int third=(tabs-4)/3;
        out[Slot::legacy_map_reports]={x,toolbar,third,action_height};
        out[Slot::legacy_map_time]={x+third+2,toolbar,third,action_height};
        out[Slot::legacy_map_frequency]={x+2*third+4,toolbar,tabs-2*third-4,action_height};

        // A second tab row keeps FT calibration reviews visible without
        // taking width from the map filters or correction lists.
        constexpr int ft_tab_width=140,scan_button_width=140,satellite_width=140;
        out[Slot::legacy_map_ft_time]={width-margin-3*ft_tab_width-2*gap,toolbar_second,ft_tab_width,action_height};
        out[Slot::legacy_map_ft_frequency]={width-margin-2*ft_tab_width-gap,toolbar_second,ft_tab_width,action_height};
        out[Slot::legacy_map_gnss]={width-margin-ft_tab_width,toolbar_second,ft_tab_width,action_height};
        out[Slot::legacy_ft_satellites]={margin,toolbar_second,satellite_width,action_height};
        out[Slot::legacy_ft_cal_scan]={margin+satellite_width+gap,toolbar_second,scan_button_width,action_height};

        // The common scan controls, including Stop, never change panels.
        const int progress=height-margin-field_height;
        const int scan=progress-gap-action_height;
        const int prior=developer?150+gap:0;
        const int spare=full-183-3*gap-130-140-220-prior;
        const int scope=130+spare/5,precision=140+spare/5;
        const int picker=full-183-3*gap-scope-precision-prior;
        out[Slot::legacy_time_preset]={margin,scan,picker,field_height};
        x=margin+picker+gap;
        out[Slot::legacy_time_scan_scope]={x,scan,scope,field_height};x+=scope+gap;
        out[Slot::legacy_time_precision]={x,scan,precision,field_height};x+=precision+gap;
        if(developer)out[Slot::legacy_oscillator_prior]={x,scan,150,field_height};
        out[Slot::legacy_time_scan]={width-margin-183,scan,183,action_height};
        constexpr int reference=128;
        out[Slot::legacy_ten_mhz_reference]={margin,progress,reference,field_height};
        out[Slot::legacy_time_scan_status]={margin+reference+gap,progress,full-reference-gap,field_height};

        // Compare the usable 2:1 map in both arrangements. The bitmap frame
        // loses 8 px horizontally and 30 vertically to its border and caption.
        // The projection reserves another 12 px on each side.
        constexpr int chrome=2*(30+24)-(8+24);
        constexpr int labels=26,minimum_tray=114,minimum_side=396;
        const int bottom=scan-label_height-gap;
        const int beside=std::min(full-legacy_gap-minimum_side,2*(bottom-top)-chrome);
        int above=std::min(full,2*(bottom-top-labels-minimum_tray)-chrome);
        // On a mid-sized window the unused gutters beside a centered
        // projection can hold both pairs without shrinking the map.
        constexpr int gutter_top=132;
        const int centered=std::min(full-2*(satellite_width+gap),
            2*(bottom-gutter_top-labels-minimum_tray)-chrome);
        if(centered>std::max(above,beside)) {
            top=gutter_top;above=centered;
            const int right=width-margin-ft_tab_width,next=top+action_height+gap;
            out[Slot::legacy_map_ft_time]={right,top,ft_tab_width,action_height};
            out[Slot::legacy_map_ft_frequency]={right,next,ft_tab_width,action_height};
            out[Slot::legacy_map_gnss]={right,next+action_height+gap,ft_tab_width,action_height};
            out[Slot::legacy_ft_satellites]={margin,top,satellite_width,action_height};
            out[Slot::legacy_ft_cal_scan]={margin,next,scan_button_width,action_height};
        }
        const int available=bottom-top;
        const bool side=beside>above;
        const int w=std::max(2,std::max(beside,above)/2*2),h=(w+chrome)/2;
        out[Slot::legacy_map]={side?margin:margin+(full-w)/2,side?top+(available-h)/2:top,w,h};
        const int left=side?margin+w+legacy_gap:margin;
        const int panel_w=width-margin-left;
        const int y=top+labels+(side?0:h);
        const int panel_h=bottom-y;
        // Each pair of correction views uses the same list and action
        // positions. Snapshots occupy the exact slot of their live list.
        if(side) {
            const int detail=std::clamp(panel_h/4,106,160);
            out[Slot::legacy_map_list]={left,y,panel_w,panel_h-detail-labels};
            out[Slot::legacy_map_detail]={left,bottom-detail,panel_w,detail};
            constexpr int review=106;
            out[Slot::legacy_time_review]={left,y,panel_w,review};
            const int actions=bottom-2*action_height-gap;
            const int list_y=y+review+labels;
            out[Slot::legacy_time_choices]={left,list_y,panel_w,actions-gap-list_y};
            const int half=(panel_w-gap)/2;
            out[Slot::legacy_correction_text]={left,actions,half,action_height};
            out[Slot::legacy_copy_time]={left+half+gap,actions,panel_w-half-gap,action_height};
            out[Slot::legacy_hold_time]={left,bottom-action_height,half,action_height};
            out[Slot::legacy_sync_clock]={left+half+gap,bottom-action_height,panel_w-half-gap,action_height};
        } else {
            const int reports=(full-legacy_gap)*52/100;
            out[Slot::legacy_map_list]={left,y,reports,panel_h};
            out[Slot::legacy_map_detail]={left+reports+legacy_gap,y,full-reports-legacy_gap,panel_h};
            constexpr int buttons=174;
            const int columns=full-buttons-2*legacy_gap;
            const int review=columns/2;
            out[Slot::legacy_time_review]={left,y,review,panel_h};
            out[Slot::legacy_time_choices]={left+review+legacy_gap,y,columns-review,panel_h};
            const int step=std::min(action_height+gap,panel_h/4);
            int button_y=y;
            for(auto slot:{Slot::legacy_correction_text,Slot::legacy_copy_time,Slot::legacy_hold_time,Slot::legacy_sync_clock}) {
                out[slot]={width-margin-buttons,button_y,buttons,step-3};
                button_y+=step;
            }
        }
        out[Slot::legacy_frequency_review]=out[Slot::legacy_time_review];
        out[Slot::legacy_frequency_choices]=out[Slot::legacy_time_choices];
        out[Slot::legacy_copy_frequency]=out[Slot::legacy_copy_time];
        out[Slot::legacy_apply_calibration]=out[Slot::legacy_hold_time];
        out[Slot::legacy_reset_calibration]=out[Slot::legacy_sync_clock];

        // GNSS review reuses the report/detail area: status is multi-line,
        // while the opt-in file switch and map action remain easy to reach.
        out[Slot::legacy_gnss_status]=out[Slot::legacy_map_list];
        const auto detail=out[Slot::legacy_map_detail];
        const int action_width=std::min(detail.w,220);
        const int action_x=detail.x+(detail.w-action_width)/2;
        const int action_y=detail.y+std::max(0,(detail.h-3*action_height-2*gap)/2);
        out[Slot::legacy_gnss_park]={action_x,action_y,action_width,action_height};
        out[Slot::legacy_gnss_write]={action_x,action_y+action_height+gap,action_width,action_height};
        out[Slot::legacy_gnss_apply]={action_x,action_y+2*(action_height+gap),action_width,action_height};
    }
    void layout_pages(int width,int height,bool matrix_developer_mode,bool developer_controls,bool simple_mode) {
        auto& out=*this;
        constexpr int page_top=fast_page_top-transceiver_row_height;
        constexpr int tabs_y = 227, page_y = 259;
        const int page_bottom = height - 158;
        // Family settings and actions sit above the global Test Suites row.
        constexpr int matrix_suite_pad_x=12,matrix_suite_pad_y=2,matrix_suite_gap=6;
        constexpr int matrix_suite_button_height=22;
        constexpr int matrix_suite_y=page_top+6;
        constexpr int matrix_suite_x=margin+matrix_suite_pad_x;
        constexpr int matrix_suite_settings_offset=matrix_suite_pad_y+matrix_suite_button_height+1;
        constexpr int matrix_suite_actions_offset=matrix_suite_settings_offset+label_height+1;
        constexpr int matrix_suite_height=matrix_suite_actions_offset+matrix_suite_button_height+matrix_suite_pad_y;
        const int matrix_suite_width=std::max(0,width-2*matrix_suite_x-page_scrollbar_width);
        const int matrix_suite_all_width=std::min(248,matrix_suite_width/3);
        const auto suite_panel=[&](int y,Slot frame,Slot title,Slot settings,Slot all,
                                   int left_inset=0,int right_inset=0) {
            const int x=matrix_suite_x+left_inset;
            const int inner_width=std::max(0,matrix_suite_width-left_inset-right_inset);
            out[frame]={x-matrix_suite_pad_x,y,inner_width+2*matrix_suite_pad_x,matrix_suite_height};
            const int action_width=all==Slot::none?0:matrix_suite_all_width+matrix_suite_gap;
            out[title]={x,y+matrix_suite_pad_y,std::max(0,inner_width-action_width),matrix_suite_button_height};
            out[settings]={x,y+matrix_suite_settings_offset,inner_width,label_height};
            if(all!=Slot::none)
                out[all]={x+inner_width-matrix_suite_all_width,y+matrix_suite_pad_y,
                    matrix_suite_all_width,matrix_suite_button_height};
        };
        // The two smaller suites share the first row. Keep all four HF buttons full width below.
        const int clock_suite_width=std::min(375,matrix_suite_width*36/100);
        const int sub9_inset=clock_suite_width+2*matrix_suite_pad_x+matrix_suite_gap;
        suite_panel(matrix_suite_y,Slot::matrix_clock_suite_frame,Slot::matrix_clock_suite_title,
            Slot::matrix_clock_suite_settings,Slot::none,0,matrix_suite_width-clock_suite_width);
        suite_panel(matrix_suite_y,Slot::matrix_sub9_suite_frame,Slot::matrix_sub9_suite_title,
            Slot::matrix_sub9_suite_settings,Slot::matrix_sub9_suite_all,sub9_inset);
        constexpr int matrix_hf_suite_y=matrix_suite_y+matrix_suite_height+matrix_suite_gap;
        suite_panel(matrix_hf_suite_y,Slot::matrix_hf_suite_frame,Slot::matrix_hf_suite_title,
            Slot::matrix_hf_suite_settings,Slot::matrix_hf_suite_all);
        constexpr int matrix_eme_suite_y=matrix_hf_suite_y+matrix_suite_height+matrix_suite_gap;
        suite_panel(matrix_eme_suite_y,Slot::matrix_eme_suite_frame,Slot::matrix_eme_suite_title,
            Slot::matrix_eme_suite_settings,Slot::matrix_eme_suite_all);
        constexpr int matrix_acoustic_suite_y=matrix_eme_suite_y+matrix_suite_height+matrix_suite_gap;
        suite_panel(matrix_acoustic_suite_y,Slot::matrix_acoustic_suite_frame,Slot::matrix_acoustic_suite_title,
            Slot::matrix_acoustic_suite_settings,Slot::matrix_acoustic_suite_all);
        constexpr int matrix_vhf_uhf_suite_y=matrix_acoustic_suite_y+matrix_suite_height+matrix_suite_gap;
        suite_panel(matrix_vhf_uhf_suite_y,Slot::matrix_vhf_uhf_suite_frame,Slot::matrix_vhf_uhf_suite_title,
            Slot::matrix_vhf_uhf_suite_settings,Slot::matrix_vhf_uhf_suite_all);
        constexpr int matrix_suite_action_row_step=matrix_suite_button_height+4;
        out[Slot::matrix_vhf_uhf_suite_frame].h+=matrix_suite_action_row_step;
        constexpr int first_actions_y=matrix_suite_y+matrix_suite_actions_offset;
        out[Slot::matrix_clock_suite_run]={matrix_suite_x,first_actions_y,clock_suite_width,matrix_suite_button_height};
        const auto& sub9=out[Slot::matrix_sub9_suite_settings];
        const int sub9_space=std::max(0,sub9.w-matrix_suite_gap);
        out[Slot::matrix_sub9_suite_tcxo]={sub9.x,first_actions_y,sub9_space/2,matrix_suite_button_height};
        out[Slot::matrix_sub9_suite_ocxo]={sub9.x+sub9_space/2+matrix_suite_gap,first_actions_y,
            sub9_space-sub9_space/2,matrix_suite_button_height};
        // Leave the most width for the Free-Running Crystal label.
        constexpr int matrix_hf_actions_y=matrix_hf_suite_y+matrix_suite_actions_offset;
        const int matrix_suite_action_space=std::max(0,matrix_suite_width-3*matrix_suite_gap);
        const int matrix_suite_action_width=23*matrix_suite_action_space/100;
        const int matrix_suite_stride=matrix_suite_action_width+matrix_suite_gap;
        out[Slot::matrix_hf_suite_ic7100]={matrix_suite_x,matrix_hf_actions_y,matrix_suite_action_width,matrix_suite_button_height};
        out[Slot::matrix_hf_suite_gpsdo]={matrix_suite_x+matrix_suite_stride,matrix_hf_actions_y,matrix_suite_action_width,matrix_suite_button_height};
        out[Slot::matrix_hf_suite_mediocre]={matrix_suite_x+2*matrix_suite_stride,matrix_hf_actions_y,matrix_suite_action_width,matrix_suite_button_height};
        out[Slot::matrix_hf_suite_crystal]={matrix_suite_x+3*matrix_suite_stride,matrix_hf_actions_y,
            matrix_suite_action_space-3*matrix_suite_action_width,matrix_suite_button_height};
        const int matrix_eme_action_space=std::max(0,matrix_suite_width-4*matrix_suite_gap);
        const int matrix_eme_long_width=matrix_eme_action_space/4;
        const int matrix_eme_short_width=(matrix_eme_action_space-2*matrix_eme_long_width)/3;
        constexpr int matrix_eme_actions_y=matrix_eme_suite_y+matrix_suite_actions_offset;
        int matrix_eme_action_x=matrix_suite_x;
        for(const auto& [slot,button_width]:std::array{
            std::pair{Slot::matrix_eme_suite_ocxo,matrix_eme_long_width},
            std::pair{Slot::matrix_eme_suite_xo,matrix_eme_long_width},
            std::pair{Slot::matrix_eme_suite_ic7100_if,matrix_eme_short_width},
            std::pair{Slot::matrix_eme_suite_cb_lead_in,matrix_eme_short_width},
            std::pair{Slot::matrix_eme_suite_ic_lead_in,matrix_eme_short_width}}) {
            out[slot]={matrix_eme_action_x,matrix_eme_actions_y,button_width,matrix_suite_button_height};
            matrix_eme_action_x+=button_width+matrix_suite_gap;
        }
        out[Slot::matrix_acoustic_suite_spreads]={matrix_suite_x,matrix_acoustic_suite_y+matrix_suite_actions_offset,
            matrix_suite_width,matrix_suite_button_height};
        const auto layout_suite_row=[&](const auto& actions,int y) {
            const auto columns=static_cast<int>(actions.size());
            const int action_space=std::max(0,matrix_suite_width-(columns-1)*matrix_suite_gap);
            for(int column=0;column<columns;++column) {
                const int left=column*action_space/columns;
                const int right=(column+1)*action_space/columns;
                out[actions[column]]={matrix_suite_x+left+column*matrix_suite_gap,y,
                    right-left,matrix_suite_button_height};
            }
        };
        constexpr int matrix_vhf_actions_y=matrix_vhf_uhf_suite_y+matrix_suite_actions_offset;
        layout_suite_row(std::array{Slot::matrix_vhf_suite_cb,Slot::matrix_vhf_suite_ic,Slot::matrix_vhf_suite_gpsdo},
            matrix_vhf_actions_y);
        layout_suite_row(std::array{Slot::matrix_uhf_suite_ic,Slot::matrix_uhf_suite_gpsdo},
            matrix_vhf_actions_y+matrix_suite_action_row_step);

        constexpr int matrix_false_suite_y=matrix_vhf_uhf_suite_y+matrix_suite_height+
            matrix_suite_action_row_step+matrix_suite_gap;
        constexpr int matrix_false_suite_actions_y=matrix_false_suite_y+matrix_suite_actions_offset;
        suite_panel(matrix_false_suite_y,Slot::matrix_false_suite_frame,Slot::matrix_false_suite_title,
            Slot::matrix_false_suite_settings,Slot::matrix_false_suite_all);
        out[Slot::matrix_false_suite_frame].h+=2*matrix_suite_action_row_step;
        layout_suite_row(std::array{Slot::matrix_false_suite_hf,Slot::matrix_false_suite_hf_gpsdo,
            Slot::matrix_false_suite_hf_mediocre,Slot::matrix_false_suite_hf_crystal,
            Slot::matrix_false_suite_sub9_tcxo,Slot::matrix_false_suite_sub9_ocxo},matrix_false_suite_actions_y);
        layout_suite_row(std::array{Slot::matrix_false_suite_eme_ocxo,Slot::matrix_false_suite_eme_xo,
            Slot::matrix_false_suite_eme_wide_if,Slot::matrix_false_suite_eme_cb_lead_in,
            Slot::matrix_false_suite_eme_ic_lead_in,Slot::matrix_false_suite_acoustic},
            matrix_false_suite_actions_y+matrix_suite_action_row_step);
        layout_suite_row(std::array{Slot::matrix_false_suite_vhf_cb,Slot::matrix_false_suite_vhf_ic,
            Slot::matrix_false_suite_vhf_gpsdo,Slot::matrix_false_suite_uhf_ic,Slot::matrix_false_suite_uhf_gpsdo},
            matrix_false_suite_actions_y+2*matrix_suite_action_row_step);

        constexpr int matrix_run_note_y=matrix_false_suite_y+matrix_suite_height+
            2*matrix_suite_action_row_step+matrix_suite_gap;
        out[Slot::matrix_suite_overlap_note]={matrix_suite_x,matrix_run_note_y,matrix_suite_width,label_height};
        constexpr int matrix_overlap_y=matrix_run_note_y+label_height+matrix_suite_gap+label_height;
        constexpr int run_row_step=unslotted_height+matrix_suite_gap+label_height;
        constexpr std::array overlap_slots{Slot::matrix_suite_overlap_1,Slot::matrix_suite_overlap_2,
                                           Slot::matrix_suite_overlap_3};
        constexpr std::array carrier_slots{Slot::matrix_suite_carrier_1,Slot::matrix_suite_carrier_2,
                                           Slot::matrix_suite_carrier_3};
        const int overlap_width=std::max(0,(matrix_suite_width-2*matrix_suite_gap)/3);
        const int filter_column_width=std::max(0,(matrix_suite_width-3*matrix_suite_gap)/4);
        for(std::size_t i=0;i<overlap_slots.size();++i) {
            const int x=matrix_suite_x+int(i)*(filter_column_width+matrix_suite_gap);
            out[overlap_slots[i]]={x,matrix_overlap_y,filter_column_width,unslotted_height};
            const int carrier_x=matrix_suite_x+int(i)*(overlap_width+matrix_suite_gap);
            out[carrier_slots[i]]={carrier_x,matrix_overlap_y+run_row_step,overlap_width,unslotted_height};
        }
        out[Slot::matrix_suite_ssb_filter]={matrix_suite_x+3*(filter_column_width+matrix_suite_gap),
            matrix_overlap_y,filter_column_width,unslotted_height};
        constexpr std::array suite_toolbar{
            std::pair{Slot::matrix_suite_run_all,4},std::pair{Slot::matrix_suite_cancel,2},
            std::pair{Slot::matrix_suite_test_to_fail,3},std::pair{Slot::matrix_suite_status,9},
            std::pair{Slot::matrix_suite_cpu_activity,3},std::pair{Slot::matrix_suite_gpu_activity,3}};
        constexpr int matrix_fhss_suite_y=matrix_overlap_y+2*run_row_step;
        constexpr std::array fhss_suite_rows{
            std::array{Slot::matrix_suite_fhss_4,Slot::matrix_suite_dwell_4,Slot::matrix_suite_loss_4,Slot::matrix_suite_carrier_4},
            std::array{Slot::matrix_suite_fhss_5,Slot::matrix_suite_dwell_5,Slot::matrix_suite_loss_5,Slot::matrix_suite_carrier_5},
            std::array{Slot::matrix_suite_fhss_6,Slot::matrix_suite_dwell_6,Slot::matrix_suite_loss_6,Slot::matrix_suite_carrier_6},
            std::array{Slot::matrix_suite_fhss_7,Slot::matrix_suite_dwell_7,Slot::matrix_suite_loss_7,Slot::matrix_suite_carrier_7}};
        const int fhss_suite_column_width=std::max(0,(matrix_suite_width-3*matrix_suite_gap)/4);
        for(std::size_t row=0;row<fhss_suite_rows.size();++row)
            for(std::size_t column=0;column<fhss_suite_rows[row].size();++column)
                out[fhss_suite_rows[row][column]]={
                    matrix_suite_x+int(column)*(fhss_suite_column_width+matrix_suite_gap),
                    matrix_fhss_suite_y+int(row)*run_row_step,
                    fhss_suite_column_width,unslotted_height};
        constexpr int matrix_interference_y=matrix_fhss_suite_y+int(fhss_suite_rows.size())*run_row_step;
        const int interference_width=std::max(0,(matrix_suite_width-2*matrix_suite_gap)/3);
        out[Slot::matrix_suite_interference_8]={matrix_suite_x,matrix_interference_y,interference_width,unslotted_height};
        out[Slot::matrix_suite_interference_9]={matrix_suite_x+interference_width+matrix_suite_gap,
            matrix_interference_y,interference_width,unslotted_height};
        out[Slot::matrix_suite_interference_family]={matrix_suite_x+2*(interference_width+matrix_suite_gap),
            matrix_interference_y,interference_width,unslotted_height};
        constexpr int matrix_suite_toolbar_y=matrix_interference_y+run_row_step-label_height;
        const int toolbar_width=std::max(0,matrix_suite_width-int(suite_toolbar.size()-1)*matrix_suite_gap);
        int toolbar_weight=0;
        for(const auto& [slot,weight]:suite_toolbar)toolbar_weight+=weight;
        int toolbar_left=0,toolbar_x=matrix_suite_x;
        for(const auto& [slot,weight]:suite_toolbar) {
            const int next=toolbar_left+weight;
            const int w=next*toolbar_width/toolbar_weight-toolbar_left*toolbar_width/toolbar_weight;
            out[slot]={toolbar_x,matrix_suite_toolbar_y,w,unslotted_height};
            toolbar_left=next;
            toolbar_x+=w+matrix_suite_gap;
        }
        constexpr int matrix_suite_results_y=matrix_suite_toolbar_y+unslotted_height+label_height+8;
        out[Slot::matrix_suite_results]={margin+8,matrix_suite_results_y,
            std::max(0,width-2*(margin+8)-page_scrollbar_width),
            std::max(160,height-margin-matrix_suite_results_y)};
        // Matrix's Console gives the receiver plots the full tab body.
        constexpr int matrix_inset=margin+8,matrix_gap=12;
        const int matrix_width=std::max(0,width-2*matrix_inset);
        const int matrix_columns=std::max(0,matrix_width-matrix_gap);
        const int matrix_waterfall_width=matrix_columns*7/10;
        const int matrix_detail_x=matrix_inset+matrix_waterfall_width+matrix_gap;
        const int matrix_detail_width=matrix_columns-matrix_waterfall_width;
        constexpr int matrix_compact_height=720,matrix_full_height=920;
        const int matrix_growth=std::clamp(height-matrix_compact_height,0,matrix_full_height-matrix_compact_height);
        const auto matrix_height=[&](int compact,int full) {
            return compact+(full-compact)*matrix_growth/(matrix_full_height-matrix_compact_height);
        };
        const int matrix_link_first_y=page_top+unslotted_top+matrix_height(-8,-4);
        // A constrained host can be shorter than the desktop minimum. Share
        // that shortfall across the six editor rows instead of collapsing
        // the decision, phase and result panes at 900 × 720.
        const int matrix_link_control_height=matrix_height(24,28)-
            std::clamp((matrix_compact_height-height+5)/6,0,5);
        const int matrix_link_row_spacing=matrix_link_control_height+label_height+1;
        const int matrix_link_second_y=matrix_link_first_y+matrix_link_row_spacing;
        const int matrix_clock_y=matrix_link_second_y+matrix_link_row_spacing;
        const int matrix_key_y=matrix_clock_y+(simple_mode?0:matrix_link_row_spacing);
        const int matrix_helper_y=matrix_key_y+matrix_link_row_spacing;
        const int matrix_operation_y=matrix_helper_y+(simple_mode?0:matrix_link_row_spacing);
        const int matrix_draft_action_y=matrix_operation_y+matrix_link_control_height+2;
        const int matrix_message_y=matrix_draft_action_y+compact_action_height;
        const int matrix_message_height=matrix_height(24,46);
        const bool matrix_tiny=height<matrix_content_min_height;
        const int matrix_browser_header_y=matrix_message_y+matrix_message_height+4;
        const int matrix_signals_y=matrix_browser_header_y+21;
        const int matrix_signals_height=matrix_height(16,61);
        const int matrix_browser_action_width=std::min(112,matrix_waterfall_width/4);
        const int matrix_delete_signal_x=matrix_inset+matrix_waterfall_width-matrix_browser_action_width;
        const int matrix_scope_frame_h=matrix_height(matrix_tiny?16:24,63);
        constexpr int matrix_scope_selector_height=22,matrix_scope_selector_width=124;
        const int matrix_scope_y=matrix_signals_y+matrix_signals_height+4;
        const int matrix_waterfall_y=matrix_scope_y+matrix_scope_frame_h+18;
        constexpr int matrix_control_height=26,matrix_control_gap=8;
        const int matrix_playback_y=height-margin-matrix_control_height;
        const int matrix_view_y=matrix_playback_y-label_height-6-matrix_control_height;
        const int matrix_plot_bottom=matrix_view_y-label_height-8;
        const int matrix_waterfall_height=std::max(0,matrix_plot_bottom-matrix_waterfall_y);
        const int matrix_scope_view_y=matrix_waterfall_y;
        const int matrix_decision_y=matrix_scope_view_y+matrix_scope_selector_height+label_height+4;
        constexpr int matrix_phase_gap=24,matrix_results_gap=18;
        const int matrix_min_phase=matrix_height(36,42),matrix_min_results=matrix_height(14,22);
        const int matrix_sidebar_height=std::max(0,matrix_plot_bottom-matrix_decision_y-matrix_phase_gap-matrix_results_gap);
        const int matrix_decision_height=std::min({108,matrix_sidebar_height/3,
            std::max(0,matrix_sidebar_height-matrix_min_phase-matrix_min_results)});
        const int matrix_phase_height=std::min({188,std::max(matrix_min_phase,matrix_sidebar_height*2/5),
            std::max(0,matrix_sidebar_height-matrix_decision_height-matrix_min_results)});
        const int matrix_phase_y=matrix_decision_y+matrix_decision_height+matrix_phase_gap;
        const int matrix_results_y=matrix_phase_y+matrix_phase_height+matrix_results_gap;
        constexpr int matrix_link_gap=6;
        constexpr int matrix_tabs_y=page_top-28;
        constexpr int matrix_preset_width=128,matrix_qr_choice_width=92;
        const int matrix_preset_x=width-matrix_inset-matrix_preset_width;
        out[Slot::matrix_link_preset]={matrix_preset_x,matrix_tabs_y,matrix_preset_width,28};
        if(!matrix_developer_mode) {
            out[Slot::matrix_qr_brightness]={matrix_preset_x-matrix_control_gap-matrix_qr_choice_width,
                matrix_tabs_y,matrix_qr_choice_width,28};
        }
        constexpr int matrix_qr_y=page_top+4;
        const int matrix_qr_size=std::min(matrix_helper_y-label_height-4-matrix_qr_y,
                                          std::max(116,matrix_width-1004));
        const int matrix_command_width=std::min(matrix_width,matrix_developer_mode?
            std::clamp(matrix_width/4,230,330):matrix_qr_size);
        const int matrix_command_x=width-matrix_inset-matrix_command_width;
        const int matrix_link_width=std::max(0,matrix_command_x-matrix_inset-matrix_gap);
        const auto place_row=[&](int y, std::initializer_list<std::pair<Slot,int>> controls, int reserved_width=0) {
            int requested_total=0;
            for(const auto& entry:controls)requested_total+=entry.second;
            const int available=std::clamp(matrix_link_width-reserved_width-
                matrix_link_gap*(static_cast<int>(controls.size())-1),0,requested_total);
            int x=matrix_inset;
            // Keep the editable carrier readable when the command panel takes
            // a quarter of a narrow window. Share the remaining width.
            const bool protect_carrier=y==matrix_link_first_y && available*172<110*requested_total;
            for(const auto& [slot,requested_width]:controls) {
                const int control_width=!protect_carrier?requested_width*available/requested_total:
                    slot==Slot::matrix_link_carrier?std::min(available,110):
                    requested_width*std::max(0,available-110)/(requested_total-172);
                out[slot]={x,y,control_width,matrix_link_control_height};
                x+=control_width+matrix_link_gap;
            }
        };
        // The two-line FEC channel warning needs 17 columns at the default 8 × 18
        // cell size. Use the status area’s empty caption space above the row.
        constexpr int matrix_link_status_width=17*8,matrix_link_status_height=2*18;
        place_row(matrix_link_first_y,{{Slot::matrix_link_power,90},{Slot::matrix_link_power_unit,64},
            {Slot::matrix_link_loss,92},{Slot::matrix_link_noise,112},{Slot::matrix_link_margin,96},
            {Slot::matrix_link_carrier,172},{Slot::matrix_fhss,88},{Slot::matrix_fhss_dwell,98}},
            matrix_link_status_width+matrix_gap);
        if(matrix_developer_mode)
            place_row(matrix_link_second_y,{{Slot::matrix_link_environment,192},
                {Slot::matrix_link_rf_environment,192},{Slot::matrix_link_spread,270},{Slot::matrix_link_doppler,182}});
        else
            place_row(matrix_link_second_y,{{Slot::matrix_link_spread,350},{Slot::matrix_link_doppler,250}});
        place_row(matrix_clock_y,{{Slot::matrix_clock_accuracy,150},{Slot::matrix_clock_region,150},
            {Slot::matrix_clock_offset,150},{Slot::matrix_audio_error,150}});
        const auto& fhss_dwell=out[Slot::matrix_fhss_dwell];
        const int matrix_link_status_x=fhss_dwell.x+fhss_dwell.w+matrix_gap;
        out[Slot::matrix_link_status]={matrix_link_status_x,fhss_dwell.y+fhss_dwell.h-matrix_link_status_height,
            std::max(0,matrix_command_x-matrix_gap-matrix_link_status_x),matrix_link_status_height};
        // The list and its independently scrollable schedule share the page.
        // Leave room above each editor for the native control label.
        const int fhss_left_width=(matrix_width-matrix_gap)*3/5;
        const int fhss_y=page_top+32;
        const int fhss_editor_height=std::max(0,height-margin-fhss_y-action_height-16);
        out[Slot::matrix_fhss_list]={matrix_inset,fhss_y,fhss_left_width,fhss_editor_height};
        out[Slot::matrix_fhss_status]={matrix_inset+fhss_left_width+matrix_gap,fhss_y,
            matrix_width-fhss_left_width-matrix_gap,fhss_editor_height+action_height+8};
        out[Slot::matrix_fhss_apply]={matrix_inset,fhss_y+fhss_editor_height+8,160,action_height};
        if(matrix_developer_mode) {
            constexpr int matrix_load_width=48;
            const int load_width=std::min(matrix_load_width,matrix_command_width);
            out[Slot::matrix_link_command]={matrix_command_x,matrix_link_first_y,
                matrix_command_width,2*matrix_link_row_spacing+matrix_link_control_height};
            out[Slot::matrix_load_link_command]={width-matrix_inset-load_width,matrix_link_first_y-label_height,
                load_width,label_height};
        } else {
            out[Slot::matrix_qr]={matrix_command_x,matrix_qr_y,matrix_command_width,matrix_command_width};
        }
        constexpr std::array matrix_key_controls{Slot::matrix_security,Slot::matrix_key_entry,
            Slot::matrix_open_keyfile,Slot::matrix_generate_keyfile,Slot::matrix_fec_channel};
        // Share the row's spacing with the four-digit observer estimate,
        // keeping the key controls and key status at their existing widths.
        constexpr int matrix_key_gap=4,matrix_resume_width=100,matrix_observer_ratio_width=176;
        constexpr std::array wide_key_widths{134,166,116,144,112};
        constexpr std::array compact_key_widths{105,120,88,102,96};
        const auto matrix_key_right=matrix_developer_mode?width-matrix_inset:matrix_command_x-matrix_gap;
        const auto& matrix_key_widths=matrix_key_right-matrix_inset>=934?wide_key_widths:compact_key_widths;
        int matrix_key_x=matrix_inset;
        for(std::size_t i=0;i<matrix_key_controls.size();++i) {
            out[matrix_key_controls[i]]={matrix_key_x,matrix_key_y,matrix_key_widths[i],matrix_link_control_height};
            matrix_key_x+=matrix_key_widths[i]+matrix_key_gap;
        }
        const int matrix_resume_x=matrix_key_right-matrix_resume_width;
        // Two text lines share the key-control row. Keep the recovery button
        // clear of both lines when a keyfile error requires acknowledgement.
        constexpr int matrix_key_text_line_height=16;
        const int matrix_key_text_width=std::max(0,matrix_resume_x-matrix_key_gap-matrix_key_x);
        const int matrix_key_text_y=matrix_key_y+matrix_link_control_height-2*matrix_key_text_line_height;
        out[Slot::matrix_key_status]={matrix_key_x,matrix_key_text_y+matrix_key_text_line_height,
            matrix_key_text_width,matrix_key_text_line_height};
        out[Slot::matrix_observer_ratio]={matrix_key_x,matrix_key_text_y,
            std::min(matrix_observer_ratio_width,matrix_key_text_width),matrix_key_text_line_height};
        out[Slot::matrix_resume_key]={matrix_resume_x,matrix_key_y,matrix_resume_width,matrix_link_control_height};
        // The carrier row spans the window below the QR code and key controls.
        constexpr std::array matrix_carrier_controls{Slot::matrix_carrier_power,Slot::matrix_carrier_ratio,
            Slot::matrix_carrier_callsign,Slot::matrix_aux_only};
        constexpr std::array matrix_carrier_widths{158,184,194,112};
        int matrix_carrier_x=matrix_inset;
        for(std::size_t i=0;i<matrix_carrier_controls.size();++i) {
            out[matrix_carrier_controls[i]]={matrix_carrier_x,matrix_helper_y,
                matrix_carrier_widths[i],matrix_link_control_height};
            matrix_carrier_x+=matrix_carrier_widths[i]+matrix_control_gap;
        }
        out[Slot::matrix_carrier_status]={matrix_carrier_x,matrix_helper_y,
            std::max(0,width-matrix_inset-matrix_carrier_x),matrix_link_control_height};
        const bool matrix_compact_operations=width<1100;
        const int matrix_operation_width=matrix_compact_operations?104:std::clamp(matrix_width/5,138,196);
        constexpr int matrix_cancel_width=160; // Leaves room for "Cancel quiet wait" and button padding.
        constexpr std::array matrix_operation_controls{Slot::matrix_operation,
            Slot::matrix_run_operation,Slot::matrix_cancel,Slot::matrix_transmit_noise};
        const std::array matrix_operation_widths{matrix_operation_width,matrix_compact_operations?120:154,
            matrix_cancel_width,matrix_compact_operations?112:144};
        int matrix_operation_x=matrix_inset;
        for(std::size_t i=0;i<matrix_operation_controls.size();++i) {
            out[matrix_operation_controls[i]]={matrix_operation_x,matrix_operation_y,
                matrix_operation_widths[i],matrix_link_control_height};
            matrix_operation_x+=matrix_operation_widths[i]+matrix_control_gap;
        }
        int matrix_operation_right=width-matrix_inset;
        if(matrix_developer_mode) {
            constexpr int matrix_workspace_width=192,matrix_preamble_width=113;
            const int matrix_workspace_x=matrix_operation_right-matrix_workspace_width;
            const int matrix_preamble_x=matrix_workspace_x-matrix_control_gap-matrix_preamble_width;
            out[Slot::matrix_workspace]={matrix_workspace_x,matrix_operation_y,
                matrix_workspace_width,matrix_link_control_height};
            out[Slot::matrix_preamble_repeats]={matrix_preamble_x,matrix_operation_y,
                matrix_preamble_width,matrix_link_control_height};
            matrix_operation_right=matrix_preamble_x-matrix_control_gap;
        }
        out[Slot::matrix_operation_status]={matrix_operation_x,matrix_operation_y,
            std::max(0,matrix_operation_right-matrix_operation_x),matrix_link_control_height};
        out[Slot::matrix_scope]={matrix_inset,matrix_scope_y,matrix_width,matrix_scope_frame_h};
        const int matrix_scope_view_width=std::min(matrix_scope_selector_width,matrix_detail_width);
        out[Slot::matrix_scope_view]={matrix_detail_x+matrix_detail_width-matrix_scope_view_width,matrix_scope_view_y,
            matrix_scope_view_width,matrix_scope_selector_height};
        out[Slot::matrix_signals]={matrix_inset,matrix_signals_y,matrix_waterfall_width,matrix_signals_height};
        out[Slot::matrix_delete_signal]={matrix_delete_signal_x,matrix_browser_header_y+1,
            matrix_browser_action_width,compact_action_height};
        const int matrix_save_width=std::min(100,matrix_waterfall_width/4);
        out[Slot::matrix_save_file]={matrix_delete_signal_x-4-matrix_save_width,
            matrix_browser_header_y+1,matrix_save_width,compact_action_height};
        const int matrix_text_width=matrix_columns/2;
        const int matrix_bits_width=matrix_columns-matrix_text_width;
        const int matrix_bits_x=matrix_inset+matrix_text_width+matrix_gap;
        const int matrix_draft_action_width=std::min(94,matrix_text_width/3);
        out[Slot::matrix_message_editor]={matrix_inset,matrix_message_y,matrix_text_width,matrix_message_height};
        out[Slot::matrix_message_bits]={matrix_bits_x,matrix_message_y,matrix_bits_width,matrix_message_height};
        out[Slot::matrix_use_text_draft]={matrix_inset+matrix_text_width-matrix_draft_action_width,
            matrix_draft_action_y,matrix_draft_action_width,compact_action_height};
        const int matrix_attach_width=std::min(104,matrix_text_width/3);
        out[Slot::matrix_attach_file]={matrix_inset+matrix_text_width-matrix_draft_action_width-4-matrix_attach_width,
            matrix_draft_action_y,matrix_attach_width,compact_action_height};
        out[Slot::matrix_file_draft]={out[Slot::matrix_attach_file].x-4-matrix_attach_width,
            matrix_draft_action_y,matrix_attach_width,compact_action_height};
        out[Slot::matrix_use_bits_draft]={matrix_bits_x+matrix_bits_width-matrix_draft_action_width,
            matrix_draft_action_y,matrix_draft_action_width,compact_action_height};
        out[Slot::matrix_signal_detail]={matrix_detail_x,matrix_signals_y,matrix_detail_width,matrix_signals_height};
        constexpr int matrix_text_page_button_width=24,matrix_text_page_button_gap=4;
        const int matrix_next_text_page_x=matrix_detail_x+matrix_detail_width-matrix_text_page_button_width;
        out[Slot::matrix_next_text_page]={matrix_next_text_page_x,matrix_browser_header_y+1,
            matrix_text_page_button_width,compact_action_height};
        out[Slot::matrix_previous_text_page]={matrix_next_text_page_x-matrix_text_page_button_gap-matrix_text_page_button_width,
            matrix_browser_header_y+1,matrix_text_page_button_width,compact_action_height};
        constexpr int matrix_toggle_width=52;
        out[Slot::matrix_toggle_signal_text]={out[Slot::matrix_previous_text_page].x-matrix_text_page_button_gap-matrix_toggle_width,
            matrix_browser_header_y+1,matrix_toggle_width,compact_action_height};
        constexpr int matrix_scroll_width=16,matrix_scroll_gap=4;
        out[Slot::matrix_waterfall]={matrix_inset,matrix_waterfall_y,
            std::max(0,matrix_waterfall_width-matrix_scroll_width-matrix_scroll_gap),matrix_waterfall_height};
        out[Slot::matrix_history_scroll]={matrix_inset+matrix_waterfall_width-matrix_scroll_width,
            matrix_waterfall_y+4,matrix_scroll_width,std::max(0,matrix_waterfall_height-30)};
        out[Slot::matrix_decision]={matrix_detail_x,matrix_decision_y,matrix_detail_width,matrix_decision_height};
        out[Slot::matrix_phase]={matrix_detail_x,matrix_phase_y,matrix_detail_width,matrix_phase_height};
        out[Slot::matrix_results]={matrix_detail_x,matrix_results_y,matrix_detail_width,
            std::max(0,matrix_plot_bottom-matrix_results_y)};
        constexpr std::array matrix_visualization_controls{Slot::matrix_view,Slot::matrix_track,
            Slot::matrix_phase_reference,Slot::matrix_follow,Slot::matrix_previous,Slot::matrix_next};
        const int matrix_navigation_width=std::clamp(matrix_width/9,94,115);
        const int matrix_choice_width=std::max(0,(matrix_width-3*matrix_navigation_width-5*matrix_control_gap)/3);
        int matrix_control_x=matrix_inset;
        for(std::size_t i=0;i<matrix_visualization_controls.size();++i) {
            const int control_width=i<3?matrix_choice_width:matrix_navigation_width;
            out[matrix_visualization_controls[i]]={matrix_control_x,matrix_view_y,control_width,matrix_control_height};
            matrix_control_x+=control_width+matrix_control_gap;
        }
        constexpr std::array matrix_playback_controls{Slot::matrix_playback,Slot::matrix_replay,Slot::matrix_quiet_slots,Slot::matrix_mfsk_message_words};
        // Leave room for the live decoder status even on a constrained
        // 900-pixel display with the interleave span editor visible.
        const bool compact_status = width < 1036;
        const auto matrix_playback_widths=compact_status ? std::array{92,58,84,80} :
                                                           std::array{102,68,84,140};
        matrix_control_x=matrix_inset;
        for(std::size_t i=0;i<matrix_playback_controls.size();++i) {
            const int control_width=matrix_playback_widths[i];
            out[matrix_playback_controls[i]]={matrix_control_x,matrix_playback_y,control_width,matrix_control_height};
            matrix_control_x+=control_width+matrix_control_gap;
        }
        const int matrix_activity_width=compact_status ? 44 : 72;
        constexpr int matrix_activity_gap=6,matrix_volume_width=96;
        const int matrix_activity_total=2*matrix_activity_width+matrix_activity_gap;
        const int matrix_volume_x=width-matrix_inset-matrix_volume_width;
        const int matrix_activity_x=matrix_volume_x-matrix_control_gap-matrix_activity_total;
        const int matrix_status_width=std::max(0,matrix_activity_x-matrix_control_gap-matrix_control_x);
        out[Slot::matrix_status]={matrix_control_x,matrix_playback_y,matrix_status_width,matrix_control_height};
        out[Slot::matrix_cpu_activity]={matrix_activity_x,matrix_playback_y,matrix_activity_width,matrix_control_height};
        out[Slot::matrix_gpu_activity]={matrix_activity_x+matrix_activity_width+matrix_activity_gap,matrix_playback_y,
            matrix_activity_width,matrix_control_height};
        out[Slot::matrix_volume]={matrix_volume_x,matrix_playback_y,matrix_volume_width,matrix_control_height};
        constexpr int matrix_tx_preview_y=page_top+unslotted_top+9*unslotted_row_spacing;
        out[Slot::matrix_tx_preview]={matrix_inset,matrix_tx_preview_y,matrix_width,
            std::max(0,height-margin-matrix_tx_preview_y)};
        // Fast owns an independent console and developer modem page. These
        // absolute slots are shared by both native adapters.
        const int fast_gap=18,fast_width=width-2*margin;
        const int fast_wide_column=(fast_width-2*fast_gap)/3;
        constexpr int volume_width=132,exclusive_width=116,audio_gap=12;
        const int volume_x=width-margin-exclusive_width-audio_gap-volume_width;
        const int exclusive_x=width-margin-exclusive_width;
        constexpr int fast_compact_reference_height=920;
        const bool compact_fast_console=height<fast_compact_reference_height;
        const int compact_source_y=compact_fast_console?186+(height-fast_content_min_height)*72/(fast_compact_reference_height-fast_content_min_height):258;
        const int compact_key_y=compact_fast_console?236+(height-fast_content_min_height)*78/(fast_compact_reference_height-fast_content_min_height):314;
        const int compact_history_y=compact_fast_console?compact_key_y+53:376;
        out[Slot::fast_text]={margin,114,fast_width-190,compact_fast_console?64+(height-fast_content_min_height)*64/(fast_compact_reference_height-fast_content_min_height):128};
        out[Slot::fast_file]={margin,114,fast_width-190,field_height};
        out[Slot::fast_qr_brightness]={width-margin-170,92,170,22};
        const int fast_qr_size=compact_fast_console?100+(height-fast_content_min_height)*70/(fast_compact_reference_height-fast_content_min_height):170;
        out[Slot::fast_qr]={width-margin-fast_qr_size,123,fast_qr_size,fast_qr_size};
        out[Slot::fast_source_action]={margin,compact_source_y,124,action_height};
        out[Slot::fast_transmit]={margin+134,compact_source_y,144,action_height};
        out[Slot::fast_cancel]={margin+288,compact_source_y,136,action_height};
        out[Slot::fast_transmit_noise]={margin+432,compact_source_y,206,action_height};
        out[Slot::fast_epoch]={margin+648,compact_source_y+9,192,24};
        out[Slot::fast_mark_tape]={margin+850,compact_source_y+9,112,24};
        // Keep the whole security row clear of the received-list headings.
        constexpr int fast_security_width=274,fast_key_action_width=140,fast_key_gap=12;
        const int fast_key_x=margin+fast_security_width+fast_key_gap;
        const int fast_open_key_x=width-margin-2*fast_key_action_width-fast_key_gap;
        out[Slot::fast_encryption]={margin,compact_key_y,fast_security_width,field_height};
        out[Slot::fast_key]={fast_key_x,compact_key_y,fast_open_key_x-fast_key_gap-fast_key_x,field_height};
        out[Slot::fast_open_key]={fast_open_key_x,compact_key_y,fast_key_action_width,field_height};
        out[Slot::fast_generate_key]={width-margin-fast_key_action_width,compact_key_y,fast_key_action_width,field_height};
        const int signals_width=(fast_width-fast_gap)*2/3;
        // Keep one full wrapped signal row at the minimum height and give
        // the browser more space before growing the plots at desktop sizes.
        constexpr int fast_result_gap=60;
        const int fast_min_history=fast_signal_row_height+2+std::clamp((height-fast_content_min_height)/2,0,48);
        const int fast_plot_y=std::max(compact_history_y+fast_min_history+fast_result_gap,height-400);
        const int fast_plot_height=std::clamp(height-197-fast_plot_y,0,195);
        const int fast_history_height=fast_plot_y-compact_history_y-fast_result_gap;
        const int fast_result_actions_y=compact_history_y+fast_history_height+4;
        out[Slot::fast_history]={margin,compact_history_y,signals_width,fast_history_height};
        out[Slot::fast_files]={margin+signals_width+fast_gap,compact_history_y,fast_width-signals_width-fast_gap,fast_history_height};
        out[Slot::fast_copy_signal]={margin,fast_result_actions_y,124,action_height};
        out[Slot::fast_paste_signal]={margin+134,fast_result_actions_y,140,action_height};
        const auto& paste_signal=out[Slot::fast_paste_signal];
        out[Slot::fast_receive_time]={paste_signal.x+paste_signal.w+12,fast_result_actions_y,144,action_height};
        out[Slot::fast_save]={margin+signals_width+fast_gap,fast_result_actions_y,160,action_height};
        const int plot_width=(fast_width-2*fast_gap)/3;
        out[Slot::fast_waveform]={margin,fast_plot_y,plot_width,fast_plot_height};
        out[Slot::fast_waterfall]={margin+plot_width+fast_gap,fast_plot_y,plot_width,fast_plot_height};
        out[Slot::fast_constellation_plot]={margin+2*(plot_width+fast_gap),fast_plot_y,fast_width-2*(plot_width+fast_gap),fast_plot_height};
        out[Slot::fast_snr]={margin,height-196,fast_width,22};
        out[Slot::fast_status]={margin,height-172,fast_width,22};
        // Receiver assumptions belong to Console, independently of whether a
        // simulation or a duplex loopback test injects their selected effects.
        constexpr std::array fast_assumptions{Slot::fast_spread,Slot::fast_selective,Slot::fast_margin};
        constexpr std::array fast_assumption_percent{45,30,25};
        constexpr int fast_assumption_gap=8;
        const int fast_assumptions_width=fast_width-2*fast_assumption_gap;
        int fast_assumption_x=margin;
        for(std::size_t i=0;i<fast_assumptions.size();++i) {
            const int column_width=i+1==fast_assumptions.size()?width-margin-fast_assumption_x:
                fast_assumptions_width*fast_assumption_percent[i]/100;
            out[fast_assumptions[i]]={fast_assumption_x,height-130,column_width,field_height};
            fast_assumption_x+=column_width+fast_assumption_gap;
        }
        const int fast_profile_width=(fast_width-fast_gap)/2;
        const int fast_expected_x=margin+fast_profile_width+fast_gap;
        out[Slot::fast_profile]={margin,height-80,fast_profile_width,field_height};
        out[Slot::fast_expected_snr]={fast_expected_x,height-80,width-margin-fast_expected_x,field_height};
        out[Slot::fast_diagnostics]={margin,height-31,volume_x-audio_gap-margin,26};
        out[Slot::fast_volume]={volume_x,height-31,volume_width,field_height};
        out[Slot::fast_exclusive]={exclusive_x,height-31,exclusive_width,field_height};
        // Developer Modem details page.
        const bool compact_fast_page=height<840;
        out[Slot::fast_symbol_rate]={margin,118,fast_wide_column,field_height};
        out[Slot::fast_constellation]={margin+fast_wide_column+fast_gap,118,fast_wide_column,field_height};
        out[Slot::fast_coding]={margin+2*(fast_wide_column+fast_gap),118,fast_width-2*(fast_wide_column+fast_gap),field_height};
        out[Slot::fast_depth]={margin,172,fast_wide_column,field_height};
        out[Slot::fast_fec]={margin+fast_wide_column+fast_gap,172,fast_wide_column,field_height};
        out[Slot::fast_ofdm]={margin+2*(fast_wide_column+fast_gap),172,fast_width-2*(fast_wide_column+fast_gap),field_height};
        out[Slot::fast_pure_ciphertext]={margin,218,fast_wide_column,field_height};
        out[Slot::fast_line_code]={margin+fast_wide_column+fast_gap,218,fast_wide_column,field_height};
        out[Slot::fast_differential]={margin+2*(fast_wide_column+fast_gap),218,fast_width-2*(fast_wide_column+fast_gap),field_height};
        out[Slot::fast_timing_marker]={margin,262,fast_wide_column,field_height};
        out[Slot::fast_terminator_marker]={margin+fast_wide_column+fast_gap,262,fast_wide_column,field_height};
        out[Slot::fast_preamble_marker]={margin+2*(fast_wide_column+fast_gap),262,fast_width-2*(fast_wide_column+fast_gap),field_height};
        int fast_detail_y;
        if(compact_fast_page) {
            const int metric_width=(fast_width-fast_gap)/2;
            const int metric_right=margin+metric_width+fast_gap;
            out[Slot::fast_progress]={margin,340,fast_width,34};
            out[Slot::fast_rate]={margin,378,metric_width,34};
            out[Slot::fast_tracking]={metric_right,378,width-margin-metric_right,34};
            out[Slot::fast_correction]={margin,416,metric_width,34};
            out[Slot::fast_auth]={metric_right,416,width-margin-metric_right,34};
            fast_detail_y=454;
        } else {
            int metric_y=350;
            for(const auto slot:{Slot::fast_progress,Slot::fast_rate,Slot::fast_tracking,Slot::fast_correction,Slot::fast_auth}) {
                out[slot]={margin,metric_y,fast_width,40};
                metric_y+=46;
            }
            fast_detail_y=metric_y;
        }
        const int fast_page_bottom=out[Slot::fast_profile].label_above().y-4;
        out[Slot::fast_detail]={margin,fast_detail_y,fast_width,std::clamp(fast_page_bottom-fast_detail_y,0,160)};
        // The suite follows the regular operation controls in row three.
        constexpr int suite_inset=12, suite_gap=8;
        constexpr int suite_y=page_top+unslotted_top+3*unslotted_row_spacing+unslotted_height+suite_inset;
        const int suite_x=margin+suite_inset, suite_width=std::max(0,fast_width-2*suite_inset);
        const int suite_bottom=fast_page_bottom-8;
        out[Slot::fast_suite_frame]={margin,suite_y,fast_width,std::max(0,suite_bottom-suite_y)};
        constexpr int suite_title_width=128, suite_title_y=suite_y+suite_inset;
        constexpr int suite_noise_width=210;
        out[Slot::fast_suite_title]={suite_x,suite_title_y,suite_title_width,20};
        out[Slot::fast_suite_status]={suite_x+suite_title_width,suite_title_y,
            std::max(0,suite_width-suite_title_width-suite_gap-suite_noise_width),20};
        out[Slot::fast_suite_noise]={suite_x+suite_width-suite_noise_width,suite_title_y,suite_noise_width,20};
        constexpr int suite_actions_y=suite_title_y+28;
        // Both first-row actions need room for a duration after their scope.
        const int spreads_width=(suite_width-suite_gap)*44/100;
        out[Slot::fast_suite_spreads]={suite_x,suite_actions_y,spreads_width,action_height};
        out[Slot::fast_suite_expected]={suite_x+spreads_width+suite_gap,suite_actions_y,suite_width-spreads_width-suite_gap,action_height};
        out[Slot::fast_suite_channels]={suite_x,suite_actions_y+action_height+suite_gap,suite_width,action_height};
        constexpr int suite_log_y=suite_actions_y+2*action_height+2*suite_gap+label_height;
        out[Slot::fast_suite_log]={suite_x,suite_log_y,suite_width,std::max(0,suite_bottom-suite_inset-suite_log_y)};
        // Legacy controls are below the tabs. The transcript and spectrum grow
        // together, while key management has its own page and scrollable list.
        constexpr int draft_label_gap=24;
        const int legacy_width=width-2*margin;
        const auto legacy_row=[&](int y,std::initializer_list<std::pair<Slot,int>> items,int gap=legacy_gap) {
            int x=margin;
            for(const auto& [slot,w]:items) {out[slot]={x,y,w,field_height};x+=w+gap;}
        };
        // The shared transceiver row carries the radio, dial and mode.
        const int extra_width=std::max(0,width-legacy_min_width);
        const int unit=std::min(28,extra_width/8);
        const bool compact=extra_width<80;
        const int top_gap=compact?4:legacy_gap;
        const int carrier_width=compact?150:154+unit;
        const int slot_width=compact?146:155;
        const int transmit_width=compact?86:102;
        const int key_width=compact?100:100+unit;
        const int profile_width=legacy_width-carrier_width-slot_width-key_width-transmit_width-4*top_gap;
        legacy_row(112,{{Slot::legacy_profile,profile_width},{Slot::legacy_carrier,carrier_width},
                        {Slot::legacy_ft_slot,slot_width}},top_gap);
        out[Slot::legacy_send_key]={width-margin-transmit_width-top_gap-key_width,111,key_width,action_height};
        out[Slot::legacy_transmit]={width-margin-transmit_width,111,transmit_width,action_height};
        // Keep key and SOS options together on the default console. Only
        // narrower windows need a second line for the full captions.
        if(legacy_width>=190+108+240+180+250+4*legacy_gap) {
            legacy_row(162,{{Slot::legacy_callsign,190},{Slot::legacy_signature,108},
                {Slot::legacy_receive_keys,240},
                {Slot::legacy_sos_notifications,180},{Slot::legacy_sos_search,250}});
        } else {
            out[Slot::legacy_callsign]={margin,162,190,field_height};
            const int sign_x=margin+190+legacy_gap;
            const int search_x=sign_x+(legacy_width-190)/2;
            out[Slot::legacy_signature]={sign_x,143,108,field_height};
            out[Slot::legacy_receive_keys]={sign_x,173,250,field_height};
            out[Slot::legacy_sos_notifications]={search_x,143,180,field_height};
            out[Slot::legacy_sos_search]={search_x,173,250,field_height};
        }
        legacy_row(206,{{Slot::legacy_ft_status,254+extra_width-3*unit},
            {Slot::legacy_hide_messages,118+unit},{Slot::legacy_block_unsigned,126+unit},
            {Slot::legacy_monitor,165},{Slot::legacy_send_selected,145+unit}});
        constexpr int legacy_body_y=258;
        const int legacy_body_bottom=height-104;
        const int legacy_text_width=(legacy_width-legacy_gap)*54/100;
        const int legacy_plot_x=margin+legacy_text_width+legacy_gap;
        const int legacy_plot_width=width-margin-legacy_plot_x;
        const int legacy_draft_height=std::clamp((legacy_body_bottom-legacy_body_y)/4,70,150);
        const int legacy_draft_y=legacy_body_bottom-legacy_draft_height;
        // The shared device selectors leave room to align squelch and
        // signer controls at every supported width, extending the waterfall.
        const int signer_bottom=height-80+field_height;
        out[Slot::legacy_squelch]={margin,height-80,legacy_text_width,field_height};
        const int verification_y=legacy_draft_y-draft_label_gap-field_height;
        out[Slot::legacy_transcript]={margin,legacy_body_y,legacy_text_width,verification_y-3-legacy_body_y};
        out[Slot::legacy_verification]={margin,verification_y,legacy_text_width,field_height};
        out[Slot::legacy_text]={margin,legacy_draft_y,legacy_text_width,legacy_draft_height};
        constexpr int history_bar_width=18;
        out[Slot::legacy_waterfall]={legacy_plot_x,legacy_body_y,legacy_plot_width-history_bar_width-2,signer_bottom-legacy_body_y-88};
        out[Slot::legacy_history_scroll]={width-margin-history_bar_width,legacy_body_y,
            history_bar_width,out[Slot::legacy_waterfall].h};
        const int history_y=signer_bottom-85;
        // Reserve room for each caption at the minimum window width.
        constexpr std::array history_slots{Slot::legacy_older,Slot::legacy_newer,Slot::legacy_live,
            Slot::legacy_find_verified,Slot::legacy_read_labels};
        constexpr std::array history_min_widths{56,56,46,75,100};
        constexpr int history_min_total=333;
        const int extra=std::max(0,legacy_plot_width-4*legacy_gap-history_min_total);
        int history_x=legacy_plot_x;
        for(std::size_t i=0;i<history_slots.size();++i) {
            const int w=history_min_widths[i]+extra/5+(int(i)<extra%5?1:0);
            out[history_slots[i]]={history_x,history_y,w,action_height};
            history_x+=w+legacy_gap;
        }
        out[Slot::legacy_duration]={margin+legacy_text_width-225,legacy_draft_y-draft_label_gap,225,22};
        const int legacy_quarantine_width=std::min(186,legacy_plot_width/2);
        out[Slot::legacy_hovered_key]={legacy_plot_x,signer_bottom-field_height,
            legacy_plot_width-legacy_quarantine_width-legacy_gap,field_height};
        out[Slot::legacy_quarantine_key]={width-margin-legacy_quarantine_width,signer_bottom-action_height,
            legacy_quarantine_width,action_height};
        out[Slot::legacy_volume]={volume_x,height-31,volume_width,field_height};
        out[Slot::legacy_exclusive]={exclusive_x,height-31,exclusive_width,field_height};
        out[Slot::legacy_status]={margin,height-31,volume_x-audio_gap-margin,24};
        // Only Console shares the footer with the radio connection.
        // Other pages keep the full width for Legacy status messages.
        const int rig_width=std::min(420,230+extra_width/3);
        out[Slot::legacy_rig_status]={volume_x-audio_gap-rig_width,height-31,rig_width,24};
        out[Slot::legacy_console_status]={margin,height-31,volume_x-2*audio_gap-rig_width-margin,24};

        out[Slot::legacy_keys_directory]={margin,112,legacy_width-200,field_height};
        out[Slot::legacy_open_keys]={width-margin-190,111,190,action_height};
        legacy_row(162,{{Slot::legacy_trust_callsign,190},{Slot::legacy_identity,185+extra_width},
            {Slot::legacy_cipher,210},{Slot::legacy_generate_keys,210}});
        out[Slot::legacy_generate_keys].h=action_height;
        legacy_row(211,{{Slot::legacy_filter,80},{Slot::legacy_filter_text,175},{Slot::legacy_not_filter,122},
            {Slot::legacy_check_all,102},{Slot::legacy_uncheck_all,112},{Slot::legacy_quarantine_all,164}});
        out[Slot::legacy_key_list]={margin,265,legacy_width,std::max(55,height-430)};
        out[Slot::legacy_key_notice]={margin,height-139,legacy_width-12,49};
        out[Slot::legacy_approve_key]={margin,height-80,160,action_height};
        out[Slot::legacy_reject_key]={margin+170,height-80,160,action_height};
        out[Slot::legacy_key_duration]={margin+346,height-80,legacy_width-346,action_height};
        layout_world_map(width,height,developer_controls);
        constexpr int group_width=190;
        legacy_row(112,{{Slot::legacy_frequency_group,group_width},
                        {Slot::legacy_shift_oscillator,legacy_width-group_width-legacy_gap}});
        // Keep the preset's audio and queue columns visible at the minimum
        // size. The two-line scan rows can fit in the narrower pane.
        constexpr int scan_gap=8;
        const int scan_w=std::min({legacy_width/3,460,std::max(250,legacy_width-590-scan_gap)});
        const int scan_x=width-margin-scan_w;
        out[Slot::legacy_frequencies]={margin,168,legacy_width-scan_w-scan_gap,height-380};
        out[Slot::legacy_scan_list]={scan_x,168,scan_w,height-380};
        legacy_row(height-203,{{Slot::legacy_scan_add,160},{Slot::legacy_scan_group,160}});
        const int actions_x=width-margin-std::max(354,scan_w);
        out[Slot::legacy_scan_remove]={actions_x,height-203,84,field_height};
        out[Slot::legacy_scan_clear]={actions_x+94,height-203,84,field_height};
        out[Slot::legacy_scan_start]={actions_x+188,height-203,width-margin-actions_x-188,field_height};
        out[Slot::legacy_scan_status]={margin,height-169,legacy_width,26};
        out[Slot::legacy_rf_detail]={margin,height-117,legacy_width,98};

        legacy_row(112,{{Slot::legacy_practice_wpm,130},{Slot::legacy_practice_pitch,125},
                    {Slot::legacy_practice_device,legacy_width-450},{Slot::legacy_practice_audio,165}});
        out[Slot::legacy_practice_keyer]={margin,159,235,field_height};
        out[Slot::legacy_practice_reverse]={margin+245,159,140,field_height};
        out[Slot::legacy_practice_help]={margin+395,159,legacy_width-535,field_height};
        out[Slot::legacy_practice_guide]={width-margin-130,158,130,action_height};
        out[Slot::legacy_practice_key]={margin,191,legacy_width-460,30};
        out[Slot::legacy_practice_dot]={width-margin-450,191,130,30};
        out[Slot::legacy_practice_dash]={width-margin-310,191,130,30};
        out[Slot::legacy_practice_clear]={width-margin-170,191,170,30};
        out[Slot::legacy_practice_example]={margin,246,legacy_width-180,field_height};
        out[Slot::legacy_practice_transmit]={width-margin-170,245,170,action_height};
        out[Slot::legacy_practice_preview]={margin,300,legacy_width-180,field_height};
        out[Slot::legacy_practice_marks]={width-margin-170,300,170,field_height};
        out[Slot::legacy_sending_help]={margin,330,legacy_width,21};
        out[Slot::legacy_sending_status]={margin,353,legacy_width-300,action_height};
        out[Slot::legacy_fill_practice]={width-margin-290,353,130,action_height};
        out[Slot::legacy_sending_check]={width-margin-150,353,150,action_height};
        const int practice_height=height-468,practice_width=(legacy_width-legacy_gap)*42/100;
        const int practice_half=(practice_height-30)/2;
        const int practice_x=margin+practice_width+legacy_gap;
        out[Slot::legacy_practice_text]={margin,411,practice_width,practice_half};
        out[Slot::legacy_practice_decoded]={margin,441+practice_half,practice_width,practice_height-practice_half-30};
        out[Slot::legacy_practice_waterfall]={practice_x,411,width-margin-practice_x-history_bar_width-2,practice_height};
        out[Slot::legacy_practice_scroll]={width-margin-history_bar_width,411,history_bar_width,practice_height};
        out[Slot::legacy_practice_status]={margin,height-42,legacy_width,26};
        // Only the live output or the simulation preset is visible at a time.
        const int cw_x=margin+12, suite_w=std::max(0,legacy_width-24);
        out[Slot::legacy_suite_frame]={margin,100,legacy_width,std::max(0,height-112)};
        out[Slot::legacy_suite_title]={cw_x,108,suite_w,24};
        out[Slot::legacy_suite_help]={cw_x,134,suite_w,20};
        const int mode_w=std::min(200,suite_w/3),pitch_w=std::min(140,suite_w/4);
        out[Slot::legacy_suite_mode]={cw_x,174,mode_w,field_height};
        out[Slot::legacy_suite_pitch]={cw_x+mode_w+legacy_gap,174,pitch_w,field_height};
        const Rect link{cw_x+mode_w+pitch_w+2*legacy_gap,174,
            std::max(0,suite_w-mode_w-pitch_w-2*legacy_gap),field_height};
        out[Slot::legacy_suite_device]=link;
        out[Slot::legacy_suite_preset]=link;
        const int budget_space=std::max(0,suite_w-3*legacy_gap);
        const int budget_w=std::max(0,std::min(budget_space/4,(budget_space-264)/3));
        constexpr std::array budget_slots{Slot::legacy_suite_power,Slot::legacy_suite_loss,
            Slot::legacy_suite_noise,Slot::legacy_suite_spread};
        for(std::size_t i=0;i<budget_slots.size();++i)
            out[budget_slots[i]]={cw_x+int(i)*(budget_w+legacy_gap),219,
                i==3?budget_space-3*budget_w:budget_w,field_height};
        out[Slot::legacy_suite_squelch]={cw_x,219,suite_w,field_height};
        constexpr std::array<Slot,15> suite_rates{
            Slot::legacy_suite_5,Slot::legacy_suite_8,Slot::legacy_suite_10,Slot::legacy_suite_12,Slot::legacy_suite_15,
            Slot::legacy_suite_18,Slot::legacy_suite_20,Slot::legacy_suite_22,Slot::legacy_suite_25,Slot::legacy_suite_30,
            Slot::legacy_suite_35,Slot::legacy_suite_40,Slot::legacy_suite_45,Slot::legacy_suite_50,Slot::legacy_suite_60};
        const int rate_w=std::max(0,(suite_w-4*legacy_gap)/5);
        for(std::size_t i=0;i<suite_rates.size();++i)
            out[suite_rates[i]]={cw_x+int(i%5)*(rate_w+legacy_gap),256+int(i/5)*32,rate_w,action_height};
        const int all_w=std::min(260,suite_w/3),stop_w=std::min(100,suite_w/7),
            fail_w=std::min(175,suite_w/4),save_w=std::min(175,suite_w/4);
        out[Slot::legacy_suite_all]={cw_x,359,all_w,action_height};
        out[Slot::legacy_suite_stop]={cw_x+all_w+legacy_gap,359,stop_w,action_height};
        out[Slot::legacy_suite_test_to_fail]={cw_x+all_w+stop_w+2*legacy_gap,359,fail_w,action_height};
        out[Slot::legacy_suite_save]={cw_x+all_w+stop_w+fail_w+3*legacy_gap,359,save_w,action_height};
        out[Slot::legacy_suite_status]={cw_x,394,suite_w,20};
        out[Slot::legacy_suite_received]={cw_x,432,suite_w,field_height};
        out[Slot::legacy_suite_log]={cw_x,478,suite_w,std::max(0,height-494)};

        // Generic document/fixture fallback. Modem applications pass their
        // own page viewport without changing the surviving slotted controls.
        out[Slot::tabs] = {margin, tabs_y, width - 2 * margin, std::max(0,page_bottom-tabs_y)};
        out[Slot::page] = {margin, page_y, width - 2 * margin, std::max(0,page_bottom-page_y)};
    }
};
inline Rect fast_page_rect(int width,int height) {
    // Keep Console controls inside the actual native page, including the
    // receiver-assumption row, without covering the persistent profile labels.
    const int bottom=DesktopLayout(width,height)[Slot::fast_profile].label_above().y-4;
    return {margin,fast_page_top,width-2*margin,std::max(0,bottom-fast_page_top)};
}
inline Rect matrix_page_rect(int width,int height) {
    return {margin,fast_page_top,width-2*margin,std::max(0,height-fast_page_top-margin)};
}
}
