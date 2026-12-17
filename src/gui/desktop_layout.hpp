#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <utility>

namespace datapump::gui::ui {
inline constexpr int default_width = 1244, default_height = 976;
inline constexpr int min_width = 1194, min_height = 920;
inline constexpr int fast_default_height = 800, fast_min_height = 720;
inline constexpr int matrix_default_height = 840, matrix_min_height = 800;
inline constexpr int page_scrollbar_width = 20;
inline constexpr int legacy_default_width = 1040, legacy_default_height = 760;
inline constexpr int legacy_min_width = 880, legacy_min_height = 600;
// Preserve established body sizing when the header requires a wider minimum.
inline constexpr int body_growth_width = 1030;
inline constexpr int margin = 16, field_height = 27, label_height = 16;
inline constexpr int action_height = 29, compact_action_height = 20;
inline constexpr int fast_page_top = 86, unslotted_top = 24, unslotted_row_spacing = 56, unslotted_height = 28;
inline constexpr int fast_signal_row_height = 72;
inline constexpr int transmit_scope_rows = 6, transmit_scope_row_height = 17;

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
    matrix_suite_fhss_7, matrix_suite_dwell_7, matrix_suite_loss_7, matrix_suite_ssb_filter,
    matrix_attach_file, matrix_save_file, matrix_previous_text_page, matrix_next_text_page, matrix_toggle_signal_text, matrix_file_draft,
    count
};
inline constexpr bool persistent_slot(Slot slot) {
    switch (slot) {
    case Slot::header: case Slot::fast_mode: case Slot::mode: case Slot::gpu: case Slot::developer_mode: case Slot::shellcode_mode: case Slot::clear:
    case Slot::callsign: case Slot::grid: case Slot::repeatable: case Slot::simulation:
    case Slot::link_power: case Slot::link_loss: case Slot::link_noise:
    case Slot::simulation_oscillator: case Slot::rf_oscillator: case Slot::spread_preset: case Slot::selective_perturbation:
    case Slot::helper_power: case Slot::helper_ratio_limit: case Slot::helper_callsign: case Slot::transmit_helper:
    case Slot::search_margin: case Slot::clock_accuracy: case Slot::clock_region: case Slot::clock_offset: case Slot::audio_error:
    case Slot::dsss_factor: case Slot::dsss_version: case Slot::fhss:
    case Slot::symbol_burst: case Slot::symbol_burst_random: case Slot::wrong_key_admission:
    case Slot::key_actions: case Slot::key:
    case Slot::device: case Slot::mono: case Slot::live_duplex: case Slot::volume: case Slot::exclusive: case Slot::bandwidth: case Slot::carrier: case Slot::rf_shift: case Slot::doppler: case Slot::snr:
    case Slot::fec: case Slot::dsp_workspace: case Slot::diagnostics: case Slot::status:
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
                           bool transmit_scope_visible = true, bool force_transmit_visible = false,
                           bool matrix_developer_mode = false) {
        auto& out = *this;
        constexpr int tabs_y = 227, page_y = 259;
        const int page_bottom = height - 158;
        const int shortfall=std::max(0,min_height-height);
        out[Slot::header] = {margin, 10, 145, 32};
        out[Slot::fast_mode] = {169, 12, 175, 28};
        out[Slot::mode] = {479, 13, width - 1016, 28};
        out[Slot::gpu] = {width - 527, 12, 64, 28};
        out[Slot::developer_mode] = {width - 463, 12, 150, 28};
        out[Slot::shellcode_mode] = {width - 313, 12, 150, 28};
        out[Slot::clear] = {width - 153, 12, 137, 28};
        const int matrix_header_status_x=out[Slot::fast_mode].x+out[Slot::fast_mode].w+12;
        out[Slot::matrix_header_status]={matrix_header_status_x,out[Slot::fast_mode].y,
            std::max(0,out[Slot::gpu].x-12-matrix_header_status_x),out[Slot::fast_mode].h};
        // Family settings and actions sit above the global Test Suites row.
        constexpr int matrix_suite_pad_x=12,matrix_suite_pad_y=2,matrix_suite_gap=6;
        constexpr int matrix_suite_button_height=22;
        constexpr int matrix_suite_y=fast_page_top+6;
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
        constexpr int matrix_suite_toolbar_y=matrix_fhss_suite_y+int(fhss_suite_rows.size())*run_row_step-label_height;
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
        const int matrix_link_first_y=fast_page_top+unslotted_top+matrix_height(-8,-4);
        const int matrix_link_control_height=matrix_height(24,28);
        const int matrix_link_row_spacing=matrix_link_control_height+label_height+1;
        const int matrix_link_second_y=matrix_link_first_y+matrix_link_row_spacing;
        const int matrix_clock_y=matrix_link_second_y+matrix_link_row_spacing;
        const int matrix_key_y=matrix_clock_y+matrix_link_row_spacing;
        const int matrix_helper_y=matrix_key_y+matrix_link_row_spacing;
        const int matrix_operation_y=matrix_helper_y+matrix_link_row_spacing;
        const int matrix_draft_action_y=matrix_operation_y+matrix_link_control_height+2;
        const int matrix_message_y=matrix_draft_action_y+compact_action_height;
        const int matrix_message_height=matrix_height(24,46);
        const bool matrix_tiny=height<matrix_min_height;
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
        constexpr int matrix_tabs_y=fast_page_top-28;
        constexpr int matrix_preset_width=128,matrix_qr_choice_width=92;
        const int matrix_preset_x=width-matrix_inset-matrix_preset_width;
        out[Slot::matrix_link_preset]={matrix_preset_x,matrix_tabs_y,matrix_preset_width,28};
        if(!matrix_developer_mode) {
            out[Slot::matrix_qr_brightness]={matrix_preset_x-matrix_control_gap-matrix_qr_choice_width,
                matrix_tabs_y,matrix_qr_choice_width,28};
        }
        constexpr int matrix_qr_y=fast_page_top+4;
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
        if(matrix_developer_mode) {
            constexpr int baseband_width=172,shift_width=190,environment_width=120,environment_min_width=80;
            place_row(matrix_link_second_y,{{Slot::matrix_link_baseband,baseband_width+environment_width+matrix_link_gap},
                {Slot::matrix_link_shift_oscillator,shift_width+environment_width+matrix_link_gap},
                {Slot::matrix_link_spread,182},{Slot::matrix_link_rf_shift,140},{Slot::matrix_link_doppler,136}});
            // Keep each environment legible as its pair compresses on narrow windows.
            const auto place_environment=[&](Slot oscillator_slot,Slot environment_slot,int oscillator_width) {
                auto& oscillator=out[oscillator_slot];
                const int gap=std::min(matrix_link_gap,oscillator.w);
                const int available=oscillator.w-gap;
                const int environment=std::clamp(available*environment_width/(oscillator_width+environment_width),
                    std::min(available,environment_min_width),available);
                oscillator.w=available-environment;
                out[environment_slot]={oscillator.x+oscillator.w+gap,oscillator.y,environment,oscillator.h};
            };
            place_environment(Slot::matrix_link_baseband,Slot::matrix_link_environment,baseband_width);
            place_environment(Slot::matrix_link_shift_oscillator,Slot::matrix_link_rf_environment,shift_width);
        } else {
            place_row(matrix_link_second_y,{{Slot::matrix_link_baseband,194},{Slot::matrix_link_shift_oscillator,208},
                {Slot::matrix_link_spread,202},{Slot::matrix_link_rf_shift,140},{Slot::matrix_link_doppler,120}});
        }
        place_row(matrix_clock_y,{{Slot::matrix_clock_accuracy,150},{Slot::matrix_clock_region,150},
            {Slot::matrix_clock_offset,150},{Slot::matrix_audio_error,150}});
        const auto& fhss_dwell=out[Slot::matrix_fhss_dwell];
        const int matrix_link_status_x=fhss_dwell.x+fhss_dwell.w+matrix_gap;
        out[Slot::matrix_link_status]={matrix_link_status_x,fhss_dwell.y+fhss_dwell.h-matrix_link_status_height,
            std::max(0,matrix_command_x-matrix_gap-matrix_link_status_x),matrix_link_status_height};
        // The list and its independently scrollable schedule share the page.
        // Leave room above each editor for the native control label.
        const int fhss_left_width=(matrix_width-matrix_gap)*3/5;
        const int fhss_y=fast_page_top+32;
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
        constexpr std::array matrix_playback_controls{Slot::matrix_playback,Slot::matrix_replay,Slot::matrix_quiet_slots};
        constexpr std::array matrix_playback_widths{102,68,84};
        matrix_control_x=matrix_inset;
        for(std::size_t i=0;i<matrix_playback_controls.size();++i) {
            const int control_width=matrix_playback_widths[i];
            out[matrix_playback_controls[i]]={matrix_control_x,matrix_playback_y,control_width,matrix_control_height};
            matrix_control_x+=control_width+matrix_control_gap;
        }
        constexpr int matrix_activity_width=72,matrix_activity_gap=6,matrix_volume_width=96;
        const int matrix_activity_total=2*matrix_activity_width+matrix_activity_gap;
        const int matrix_volume_x=width-matrix_inset-matrix_volume_width;
        const int matrix_activity_x=matrix_volume_x-matrix_control_gap-matrix_activity_total;
        const int matrix_status_width=std::max(0,matrix_activity_x-matrix_control_gap-matrix_control_x);
        out[Slot::matrix_status]={matrix_control_x,matrix_playback_y,matrix_status_width,matrix_control_height};
        out[Slot::matrix_cpu_activity]={matrix_activity_x,matrix_playback_y,matrix_activity_width,matrix_control_height};
        out[Slot::matrix_gpu_activity]={matrix_activity_x+matrix_activity_width+matrix_activity_gap,matrix_playback_y,
            matrix_activity_width,matrix_control_height};
        out[Slot::matrix_volume]={matrix_volume_x,matrix_playback_y,matrix_volume_width,matrix_control_height};
        constexpr int matrix_tx_preview_y=fast_page_top+unslotted_top+9*unslotted_row_spacing;
        out[Slot::matrix_tx_preview]={matrix_inset,matrix_tx_preview_y,matrix_width,
            std::max(0,height-margin-matrix_tx_preview_y)};
        // Fast owns an independent console and developer modem page. These
        // absolute slots are shared by both native adapters.
        const int fast_gap=18,fast_width=width-2*margin;
        const int fast_wide_column=(fast_width-2*fast_gap)/3;
        constexpr int volume_width=132,exclusive_width=116,audio_gap=12;
        const int volume_x=width-margin-exclusive_width-audio_gap-volume_width;
        const int exclusive_x=width-margin-exclusive_width;
        out[Slot::fast_airtime]={352,13,std::max(0,width-889),28};
        constexpr int fast_compact_reference_height=920;
        const bool compact_fast_console=height<fast_compact_reference_height;
        const int compact_source_y=compact_fast_console?186+(height-fast_min_height)*72/(fast_compact_reference_height-fast_min_height):258;
        const int compact_key_y=compact_fast_console?236+(height-fast_min_height)*78/(fast_compact_reference_height-fast_min_height):314;
        const int compact_history_y=compact_fast_console?compact_key_y+53:376;
        out[Slot::fast_text]={margin,114,fast_width-190,compact_fast_console?64+(height-fast_min_height)*64/(fast_compact_reference_height-fast_min_height):128};
        out[Slot::fast_file]={margin,114,fast_width-190,field_height};
        out[Slot::fast_qr_brightness]={width-margin-170,92,170,22};
        const int fast_qr_size=compact_fast_console?100+(height-fast_min_height)*70/(fast_compact_reference_height-fast_min_height):170;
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
        const int fast_min_history=fast_signal_row_height+2+std::clamp((height-fast_min_height)/2,0,48);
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
        constexpr std::array fast_assumptions{Slot::fast_baseband_oscillator,Slot::fast_shift_oscillator,
            Slot::fast_spread,Slot::fast_selective,Slot::fast_margin,Slot::fast_shift_hz};
        // Allow the oscillator and spread choices to display their units.
        // Hidden controls leave their allocated column untouched.
        constexpr std::array fast_assumption_percent{20,20,21,11,13,15};
        constexpr int fast_assumption_gap=8;
        const int fast_assumptions_width=fast_width-5*fast_assumption_gap;
        int fast_assumption_x=margin;
        for(std::size_t i=0;i<fast_assumptions.size();++i) {
            const int column_width=i+1==fast_assumptions.size()?width-margin-fast_assumption_x:
                fast_assumptions_width*fast_assumption_percent[i]/100;
            out[fast_assumptions[i]]={fast_assumption_x,height-130,column_width,field_height};
            fast_assumption_x+=column_width+fast_assumption_gap;
        }
        out[Slot::fast_device]={margin,height-80,fast_wide_column,field_height};
        // Leave room for the longest Expected SNR label beside the menu arrow.
        constexpr int expected_label_allowance=8;
        const int fast_profile_x=margin+fast_wide_column+fast_gap;
        const int fast_profile_width=fast_wide_column-expected_label_allowance;
        const int fast_expected_x=fast_profile_x+fast_profile_width+fast_gap;
        out[Slot::fast_profile]={fast_profile_x,height-80,fast_profile_width,field_height};
        out[Slot::fast_expected_snr]={fast_expected_x,height-80,width-margin-fast_expected_x,field_height};
        out[Slot::fast_mono]={margin,height-32,156,field_height};
        out[Slot::fast_diagnostics]={margin+174,height-31,volume_x-audio_gap-margin-174,26};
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
        const int fast_page_bottom=out[Slot::fast_device].label_above().y-4;
        out[Slot::fast_detail]={margin,fast_detail_y,fast_width,std::clamp(fast_page_bottom-fast_detail_y,0,160)};
        // The suite follows the regular operation controls in row three.
        constexpr int suite_inset=12, suite_gap=8;
        constexpr int suite_y=fast_page_top+unslotted_top+3*unslotted_row_spacing+unslotted_height+suite_inset;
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
        // Keep the waterfall beside the text terminal. Extra height is more
        // valuable for monitoring and transcript history than for the draft.
        out[Slot::legacy_profile]={margin,60,240,field_height};
        out[Slot::legacy_carrier]={276,60,170,field_height};
        out[Slot::legacy_mono]={464,60,156,field_height};
        out[Slot::legacy_transmit]={width-margin-150,59,150,action_height};
        constexpr int legacy_body_y=112,legacy_gap=18,draft_label_gap=24;
        const int legacy_body_bottom=height-104;
        const int legacy_text_width=(fast_width-legacy_gap)*3/5;
        const int legacy_plot_x=margin+legacy_text_width+legacy_gap;
        const int legacy_draft_height=std::clamp((legacy_body_bottom-legacy_body_y)/4,78,150);
        const int legacy_draft_y=legacy_body_bottom-legacy_draft_height;
        out[Slot::legacy_device]={margin,height-80,fast_width-258,field_height};
        out[Slot::legacy_squelch]={width-margin-240,height-80,240,field_height};
        out[Slot::legacy_transcript]={margin,legacy_body_y,legacy_text_width,legacy_draft_y-draft_label_gap-legacy_body_y};
        out[Slot::legacy_text]={margin,legacy_draft_y,legacy_text_width,legacy_draft_height};
        out[Slot::legacy_waterfall]={legacy_plot_x,legacy_body_y,width-margin-legacy_plot_x,legacy_body_bottom-legacy_body_y};
        out[Slot::legacy_status]={margin,height-31,volume_x-audio_gap-margin,24};
        out[Slot::legacy_volume]={volume_x,height-31,volume_width,field_height};
        out[Slot::legacy_exclusive]={exclusive_x,height-31,exclusive_width,field_height};
        out[Slot::callsign] = {margin, 62, 107, field_height};
        out[Slot::grid] = {131, 62, 77, field_height};
        out[Slot::repeatable] = {352, 12, 119, 28};
        out[Slot::key_actions] = {216, 62, 92, field_height};
        out[Slot::dsss_version] = {316, 62, 130, field_height};
        out[Slot::dsss_factor] = {454, 62, 60, field_height};
        out[Slot::fhss] = {522, 62, width - 1079, field_height};
        out[Slot::symbol_burst] = {width - 549, 62, 90, field_height};
        out[Slot::symbol_burst_random] = {width - 451, 62, 76, field_height};
        out[Slot::wrong_key_admission] = {width - 367, 62, 184, field_height};
        out[Slot::key] = {width - 175, 62, 159, field_height};
        // Link and clock assumptions share one row: keep the short clock
        // values together and leave the remaining width to the link inputs.
        constexpr int assumption_x = margin + 100, group_gap = 10;
        constexpr int assumptions_y=106,clock_group_width=370;
        const int clock_x=width-margin-clock_group_width;
        const int assumption_width = clock_x - group_gap - assumption_x;
        const int power_width = (assumption_width - 2 * group_gap) * 32 / 100;
        const int loss_width = (assumption_width - 2 * group_gap) * 28 / 100;
        const int loss_x = assumption_x + power_width + group_gap;
        const int noise_x = loss_x + loss_width + group_gap;
        out[Slot::simulation] = {margin, assumptions_y, 90, field_height};
        out[Slot::link_power] = {assumption_x, assumptions_y, power_width, field_height};
        out[Slot::link_loss] = {loss_x, assumptions_y, loss_width, field_height};
        out[Slot::link_noise] = {noise_x, assumptions_y, clock_x - group_gap - noise_x, field_height};
        out[Slot::clock_accuracy] = {clock_x, assumptions_y, 90, field_height};
        out[Slot::clock_region] = {clock_x+100, assumptions_y, 80, field_height};
        out[Slot::clock_offset] = {clock_x+190, assumptions_y, 80, field_height};
        out[Slot::audio_error] = {clock_x+280, assumptions_y, 90, field_height};
        const int spread_width=200, perturbation_width=140, margin_width=90;
        const int oscillator_width=(width-2*margin-4*group_gap-spread_width-perturbation_width-margin_width)/2;
        const int baseband_x=margin;
        const int shift_x=baseband_x+oscillator_width+group_gap;
        const int spread_x=shift_x+oscillator_width+group_gap;
        const int perturbation_x=spread_x+spread_width+group_gap;
        constexpr int oscillator_y=150,helper_y=194;
        out[Slot::simulation_oscillator]={baseband_x,oscillator_y,oscillator_width,field_height};
        out[Slot::rf_oscillator]={shift_x,oscillator_y,oscillator_width,field_height};
        out[Slot::spread_preset]={spread_x,oscillator_y,spread_width,field_height};
        out[Slot::selective_perturbation]={perturbation_x,oscillator_y,perturbation_width,field_height};
        out[Slot::search_margin]={perturbation_x+perturbation_width+group_gap,oscillator_y,width-margin-(perturbation_x+perturbation_width+group_gap),field_height};
        const int helper_column=(width-2*margin-3*group_gap)/4;
        out[Slot::helper_power]={margin,helper_y,helper_column,field_height};
        out[Slot::helper_ratio_limit]={margin+helper_column+group_gap,helper_y,helper_column,field_height};
        const int helper_callsign_x=margin+2*(helper_column+group_gap);
        out[Slot::helper_callsign]={helper_callsign_x,helper_y,width-margin-helper_callsign_x-69,field_height};
        out[Slot::transmit_helper]={width-margin-61,helper_y,61,field_height};
        out[Slot::tabs] = {margin, tabs_y, width - 2 * margin, std::max(0,page_bottom-tabs_y)};
        out[Slot::page] = {margin, page_y, width - 2 * margin, std::max(0,page_bottom-page_y)};

        constexpr int compose_y = page_y + 26, binary_width = 220;
        // Keep all ten generation rows visible, including native scrollbar
        // space, at the minimum desktop size. Taller windows grow the editors
        // and received history before allocating the remainder to the plots.
        const int height_growth=std::max(0,height-min_height);
        const int compose_height=50+std::min(28,height_growth*28/80);
        // Span the editor and action rows so even the minimum window gives
        // the smallest QR codes three pixels per module with their quiet zone.
        // Limit growth in narrow windows to preserve room for the airtime.
        const int qr_size=std::min(compose_height+8+action_height,87+std::max(0,width-body_growth_width));
        const int editor_width = width - 2 * margin - qr_size - binary_width - 28;
        const int binary_x = margin + editor_width + 14;
        constexpr int previous_width = 240;
        constexpr int force_width = 166;
        const int force_space = force_transmit_visible ? force_width + 8 : 0;
        constexpr int compose_label_y=page_y+4;
        out[Slot::message_label] = {margin, compose_label_y, editor_width - previous_width - force_space - 8, 20};
        out[Slot::paste_previous] = {margin + editor_width - previous_width - force_space, compose_label_y, previous_width, 20};
        out[Slot::force_transmit] = {margin + editor_width - force_width, compose_label_y, force_width, 20};
        const int qr_choice_width=std::max(78,qr_size);
        out[Slot::binary_label] = {binary_x, compose_label_y, binary_width-(qr_choice_width-qr_size), 20};
        out[Slot::message] = {margin, compose_y, editor_width, compose_height};
        out[Slot::binary] = {binary_x, compose_y, binary_width, compose_height};
        out[Slot::qr_brightness] = {width - margin - qr_choice_width, compose_label_y, qr_choice_width, 20};
        out[Slot::qr] = {width - margin - qr_size, compose_y, qr_size, qr_size};

        const int buttons_y = compose_y + compose_height + 8;
        out[Slot::attach_file] = {margin, buttons_y, 96, action_height};
        out[Slot::use_text] = {121, buttons_y, 74, action_height};
        out[Slot::send_key] = {204, buttons_y, 129, action_height};
        out[Slot::transmit] = {342, buttons_y, 94, action_height};
        out[Slot::transmit_noise] = {445, buttons_y, 130, action_height};
        out[Slot::cancel] = {584, buttons_y, 100, action_height};
        out[Slot::airtime] = {695, buttons_y, out[Slot::qr].x - 14 - 695, action_height};

        out[Slot::transmit_scope_caption]={margin,buttons_y+31,width-2*margin-144,transmit_scope_visible?18:0};
        out[Slot::transmit_scope_format]={width-margin-136,buttons_y+31,136,18};
        constexpr int full_scope_height=transmit_scope_rows*transmit_scope_row_height+19;
        // A scaled maximized work area can be shorter than the usual size
        // hint. The list scrolls, so give the plots first claim on this space.
        const int scope_height=std::max(53,full_scope_height-shortfall);
        out[Slot::transmit_scope]={margin,buttons_y+51,width-2*margin,transmit_scope_visible?scope_height:0};
        const int signal_y=out[Slot::transmit_scope].y+out[Slot::transmit_scope].h+23;
        constexpr int files_width = 252;
        const int reception_x=margin;
        // Reclaim the hidden scope for two more full signal rows and taller
        // plots. The format choice stays reachable above the received lists.
        const int signal_height = 84+std::min(26,height_growth*26/80)+(transmit_scope_visible?0:std::max(0,108-shortfall));
        out[Slot::signal_label] = {reception_x, signal_y - 23, width - reception_x - files_width - 34, 21};
        out[Slot::file_label] = {width - margin - files_width, signal_y - 23, files_width, 21};
        out[Slot::signals] = {reception_x, signal_y, width - reception_x - margin - files_width - 14, signal_height};
        out[Slot::files] = {width - margin - files_width, signal_y, files_width, signal_height - 36};
        out[Slot::save_file] = {width - margin - files_width, signal_y + signal_height - 29, files_width, action_height};

        const int plots_y = signal_y + signal_height + 23, plot_height = std::max(0,page_bottom-plots_y);
        // Keep the scrollable profile reference inline with the plots at the
        // right edge, leaving reception history its full width.
        constexpr int reference_width=280;
        const int reference_x=width-margin-reference_width;
        out[Slot::profile_reference] = {reference_x, plots_y, reference_width, plot_height};
        const int plots_width = reference_x - 12 - reception_x;
        const int waterfall_width = plots_width * 24 / 100;
        const int waveform_width = std::max(240, plots_width * 24 / 100);
        const int constellation_width = (plots_width - waterfall_width - waveform_width - 36) / 2;
        const int waveform_x = reception_x + waterfall_width + 12;
        const int constellation_x = waveform_x + waveform_width + 12;
        const int pattern_scores_x = constellation_x + constellation_width + 12;
        const int pattern_scores_width = reference_x - 12 - pattern_scores_x;
        out[Slot::waterfall_label] = {reception_x, plots_y - 23, waterfall_width, 21};
        out[Slot::waterfall] = {reception_x, plots_y, waterfall_width, plot_height};
        out[Slot::waveform_label] = {waveform_x, plots_y - 23, waveform_width, 21};
        out[Slot::waveform] = {waveform_x, plots_y, waveform_width, plot_height};
        out[Slot::constellation_label] = {constellation_x, plots_y - 23, constellation_width, 21};
        out[Slot::constellation] = {constellation_x, plots_y, constellation_width, plot_height};
        out[Slot::pattern_scores_label] = {pattern_scores_x, plots_y - 23, pattern_scores_width, 21};
        out[Slot::pattern_scores] = {pattern_scores_x, plots_y, pattern_scores_width, plot_height};

        // Both adapters use these declared copy/plot actions alongside their
        // shared click/wheel gestures. Small footers fit inside the established
        // signal/plot blocks without changing their exterior geometry.
        const auto signals = out[Slot::signals], waterfall = out[Slot::waterfall], waveform = out[Slot::waveform];
        out[Slot::copy_signal] = {signals.x + 4, signals.y + signals.h - 22, 180, compact_action_height};
        out[Slot::paste_signal] = {signals.x + 190, signals.y + signals.h - 22, 180, compact_action_height};
        out[Slot::recovery_actions] = {signals.x + 376, signals.y + signals.h - 22, 150, compact_action_height};
        out[Slot::clear_waterfall] = {waterfall.x + 4, waterfall.y + waterfall.h - 22, 112, compact_action_height};
        out[Slot::replay_simulation] = {waterfall.x + 122, waterfall.y + waterfall.h - 22, 76, compact_action_height};
        out[Slot::zoom_in] = {waveform.x + 4, waveform.y + waveform.h - 22, 64, compact_action_height};
        out[Slot::zoom_out] = {waveform.x + 72, waveform.y + waveform.h - 22, 72, compact_action_height};
        out[Slot::reset_zoom] = {waveform.x + 148, waveform.y + waveform.h - 22, 88, compact_action_height};

        // The short-pattern page uses the same native control declarations as
        // the console. Reserve a compact reference beside the exact-bit editor
        // and let its reception history grow with the page viewport.
        const int compression_width = width - 2 * margin;
        const int compression_column = (compression_width - 20) / 2;
        const bool short_window=shortfall>0;
        const int explanation_height=short_window?48:54;
        const int short_label_y=page_y+10+explanation_height;
        const int short_bits_y=short_label_y+26,short_bits_height=short_window?52:72;
        const int short_detail_y=short_bits_y+short_bits_height+8,short_detail_height=short_window?42:58;
        const int codes_y=page_y+4+explanation_height,codes_height=short_window?144:166;
        out[Slot::compression_explanation] = {margin, page_y+4, compression_width, explanation_height};
        out[Slot::short_bits_label] = {margin, short_label_y, compression_column, 22};
        out[Slot::short_bits] = {margin, short_bits_y, compression_column, short_bits_height};
        out[Slot::short_bits_detail] = {margin, short_detail_y, compression_column, short_detail_height};
        out[Slot::compression_codes] = {margin + compression_column + 20, codes_y,
            compression_width - compression_column - 20, codes_height};
        const int short_actions_y=std::max(short_detail_y+short_detail_height,codes_y+codes_height)+8;
        out[Slot::short_use_text] = {margin, short_actions_y, 90, action_height};
        out[Slot::short_send_key] = {116, short_actions_y, 150, action_height};
        out[Slot::short_transmit] = {276, short_actions_y, 125, action_height};
        out[Slot::short_transmit_noise] = {411, short_actions_y, 130, action_height};
        out[Slot::short_cancel] = {551, short_actions_y, 115, action_height};
        out[Slot::short_airtime] = {676, short_actions_y, width - margin - 676, action_height};
        const int raw_detail_height=short_window?38:52;
        const int raw_detail_y=page_bottom-raw_detail_height-10;
        const int raw_actions_y=raw_detail_y-(short_window?34:38);
        const int raw_signals_y=short_actions_y+(short_window?59:64);
        out[Slot::compression_signals] = {margin, raw_signals_y, compression_width, std::max(0,raw_actions_y-raw_signals_y-10)};
        out[Slot::copy_raw_signal] = {margin, raw_actions_y, 150, action_height};
        out[Slot::paste_raw_signal] = {margin + 160, raw_actions_y, 180, action_height};
        out[Slot::raw_recovery_actions] = {margin + 350, raw_actions_y, 150, action_height};
        out[Slot::received_raw_bits] = {margin, raw_detail_y, compression_width, raw_detail_height};

        out[Slot::fhss_list_status]={margin,page_y+4,width-2*margin,54};
        out[Slot::fhss_apply]={margin,page_y+64,160,action_height};
        out[Slot::fhss_list]={margin,page_y+106,width-2*margin,std::max(0,page_bottom-page_y-116)};

        // Persistent rows keep the shared target readable without reducing
        // the composition, reception or plot areas.
        const int controls_y = height - 135, extra = std::max(0, width - body_growth_width);
        constexpr int control_gap = 10;
        const int device_width = 170 + extra * 20 / 100, bandwidth_width = 112 + extra * 10 / 100;
        const int carrier_width = 135 + extra * 10 / 100, shift_width = 120 + extra * 10 / 100;
        constexpr int doppler_width = 220;
        int x = margin;
        out[Slot::device] = {x, controls_y, device_width, field_height}; x += device_width + control_gap;
        out[Slot::bandwidth] = {x, controls_y, bandwidth_width, field_height}; x += bandwidth_width + control_gap;
        out[Slot::carrier] = {x, controls_y, carrier_width, field_height}; x += carrier_width + control_gap;
        out[Slot::rf_shift] = {x, controls_y, shift_width, field_height}; x += shift_width + control_gap;
        out[Slot::doppler] = {x, controls_y, doppler_width, field_height}; x += doppler_width + control_gap;
        out[Slot::dsp_workspace] = {x, controls_y, width - margin - x, field_height};
        // Keep enough room for the live Budget target suffix while giving the
        // correction selector only the width its longest choice needs.
        constexpr int snr_width = 350, fec_width = 240;
        const int targets_y = height - 92;
        out[Slot::snr] = {margin, targets_y, snr_width, field_height};
        x=margin+snr_width+control_gap;
        out[Slot::fec] = {x, targets_y, std::min(fec_width,std::max(0,width-margin-x)), field_height};
        // Audio routing and diagnostics sit below the modem settings without
        // narrowing the editors or their labels at the minimum desktop width.
        out[Slot::mono] = {margin, height - 56, 156, 22};
        out[Slot::live_duplex] = {180, height - 56, 100, 22};
        out[Slot::diagnostics] = {290, height - 56, volume_x - audio_gap - 290, 22};
        out[Slot::status] = {margin, height - 31, volume_x - audio_gap - margin, 24};
        out[Slot::volume] = {volume_x, height - 31, volume_width, field_height};
        out[Slot::exclusive] = {exclusive_x, height - 31, exclusive_width, field_height};
    }
};
inline Rect fast_page_rect(int width,int height) {
    // Keep Console controls inside the actual native page, including the
    // receiver-assumption row, without covering the persistent audio labels.
    const int bottom=DesktopLayout(width,height)[Slot::fast_device].label_above().y-4;
    return {margin,fast_page_top,width-2*margin,std::max(0,bottom-fast_page_top)};
}
inline Rect matrix_page_rect(int width,int height) {
    return {margin,fast_page_top,width-2*margin,std::max(0,height-fast_page_top-margin)};
}
}
