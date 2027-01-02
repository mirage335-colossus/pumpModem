# Build exactly the dependencies of each surviving test group.
get_property(_tests DIRECTORY PROPERTY TESTS)
get_property(_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
foreach(_target IN LISTS _targets)
  if(_target MATCHES "^test_" OR _target STREQUAL "fast_regression" OR _target STREQUAL "alsa_stub")
    set_property(TARGET ${_target} PROPERTY EXCLUDE_FROM_ALL TRUE)
  endif()
endforeach()
set(_aliases
  "tunnel_sonate_fixed_if=test_tunnel_sonate_if_recording"
  "tunnel_sonate_tracked_if=test_tunnel_sonate_if_recording"
  "tunnel_sonate_echo_replay=test_tunnel_gui"
  "virtual_tunnel_aged=test_virtual_tunnel"
  "virtual_tunnel_gui=test_virtual_gui"
  "virtual_psk_gui=test_virtual_gui"
  "virtual_matrix_gui_noise=test_virtual_matrix_gui"
  "virtual_matrix_acoustic=test_virtual_matrix_gui"
  "virtual_matrix_acoustic_noise=test_virtual_matrix_gui"
  "gui_recovery_solar_gaps=test_gui_recovery_solar"
  "gui_recovery_solar_random=test_gui_recovery_solar"
  "gui_recovery_solar_maintain=test_gui_recovery_solar"
  "gui_recovery_cold_gaps=test_gui_recovery_cold"
  "gui_recovery_cold_controller=test_gui_recovery_search"
  "gui_recovery_save_named=test_gui_recovery_search"
  "gui_recovery_save_unknown=test_gui_recovery_search"
  "gui_recovery_cold_moved=test_gui_recovery_cold_fixed"
  "gui_recovery_cold_fixed_jo97=test_gui_recovery_cold_fixed"
  "gui_recovery_cold_fixed_rs44=test_gui_recovery_cold_fixed"
  "gui_recovery_cold_jo97=test_gui_recovery_cold"
  "gui_recovery_cold_rs44=test_gui_recovery_cold"
  "gui_document_layout=test_document_layout"
  "gui_record_reconciliation=test_record_reconciliation"
  "gui_document_presentation=test_document_presentation"
  "gui_binary_editor=test_binary_editor"
  "gui_native_policy=test_gui_native"
  "alsa_audio_contract=test_alsa_audio"
  "alsa_exclusive_default=test_alsa_audio"
  "alsa_interleave_playback=test_alsa_audio"
  "alsa_continuous_clock=test_alsa_audio"
  "windows_audio_contract=test_windows_audio"
  "windows_wasapi_contract=test_windows_wasapi_contract"
  "gui_fast_loopback=test_gui_fast_live"
  "gui_fast_audio_reconfiguration=test_gui_fast_live"
  "gui_fast_receive_time=test_gui_fast_live"
  "gui_fast_receive_time_short=test_gui_fast_live"
  "gui_fast_receive_time_public=test_gui_fast_live"
  "gui_fast_receive_time_public_revocation=test_gui_fast_live"
  "gui_fast_receive_time_permission=test_gui_fast_live"
  "gui_fast_keygen=test_gui_fast_live"
  "fast_quiet_continuation_echo_rejected=test_fast_quiet_continuation_contract"
  "fast_quiet_continuation_wide_declaration=test_fast_quiet_continuation_contract"
  "fast_configuration_admission=test_fast_configuration_contract"
  "fast_exclusive_capture_gain=test_fast_session"
  "fast_exclusive_capture_weak_start=test_fast_session"
  "fast_exclusive_preamble_gain=test_fast_session"
  "fast_wire_preamble_gain_evidence=test_fast_modem"
  "fast_exclusive_loopback_gain=test_fast_session"
  "fast_exclusive_high_start_gain=test_fast_session"
  "fast_cable_slowest_sensitivity=test_fast_low_rate"
  "fast_parallel_fsk_bulk_nonce=test_fast_parallel_fsk"
  "fast_parallel_fsk_acoustic_onset=test_fast_parallel_fsk"
  "fast_parallel_fsk_aurora_notch=test_fast_parallel_fsk"
  "fast_parallel_fsk_aurora_holdout=test_fast_parallel_fsk"
  "fast_parallel_fsk_diversity_severe=test_fast_parallel_fsk"
  "fast_parallel_fsk_diversity_moderate=test_fast_parallel_fsk"
  "fast_parallel_fsk_diversity_clustered=test_fast_parallel_fsk"
  "fast_parallel_fsk_diversity_physical=test_fast_parallel_fsk"
  "fast_parallel_fsk_reference_recovery=test_fast_parallel_fsk"
  "fast_parallel_fsk_cold_start=test_fast_parallel_fsk"
  "fast_parallel_fsk_single_physical=test_fast_parallel_fsk"
  "fast_parallel_fsk_bank_physical=test_fast_parallel_fsk"
  "fast_ssb_common_first_marker_contract=test_fast_simulation"
  "fast_ssb_diffuse_terminal_contract=test_fast_simulation"
  "fast_ssb_wider_diffuse_terminal_contract=test_fast_simulation"
  "fast_wire_generous_bulk=fast_channel_probe"
  "fast_wire_generous_dense=fast_channel_probe"
  "fast_wire_generous_bulk_44100=fast_channel_probe"
  "fast_wire_generous_dense_44100=fast_channel_probe"
  "fast_wire_generous_60_44100=fast_channel_probe"
  "fast_wire_dense_marker_equalization=test_fast_modem"
  "fast_wire_dense_dropout_recovery=test_fast_modem"
  "fast_wire_dense_terminal_fallback=test_fast_modem"
  "fast_wire_generous_low_snr=fast_channel_probe"
  "fast_ssb_narrow_ofdm_acquisition=fast_channel_probe"
  "fast_ssb_narrow_ofdm_clock_drift=fast_channel_probe"
  "fast_ssb_generous_eme_opening=fast_channel_probe"
  "fast_ssb_eme_carrier_diffuse_private=fast_channel_probe"
  "fast_ssb_eme_carrier_diffuse_positive_edge=fast_channel_probe"
  "fast_ssb_eme_carrier_diffuse_negative_edge=fast_channel_probe"
  "fast_ssb_eme_nonce_after_marker_fade=fast_channel_probe"
  "fast_ssb_eme_opening_fractional_timing=fast_channel_probe"
  "fast_ssb_eme_extended_nonce=fast_channel_probe"
  "fast_ssb_compact_residual_carrier=fast_channel_probe"
  "fast_ssb_eme_held_preamble=fast_channel_probe"
  "fast_ssb_diffuse_compact_54=fast_channel_probe"
  "fast_ssb_diffuse_compact_-54=fast_channel_probe"
  "fast_acoustic_bulk_fsk_diffuse_opening=fast_channel_probe"
  "fast_acoustic_bulk_compact_extended_nonce=fast_channel_probe"
  "fast_acoustic_bulk_compact_burst_repair=fast_channel_probe"
  "fast_ssb_narrow_carrier_54=fast_channel_probe"
  "fast_ssb_narrow_carrier_-54=fast_channel_probe"
  "fast_fm_direct_radio=fast_channel_probe"
  "fast_fm_voice_repeater=fast_channel_probe"
  "fast_fm_diffuse_acquisition=fast_channel_probe"
  "fast_native_session_transport_contract=test_fast_native_session_rate_contract"
  "fast_satellite_if=test_fast_session"
  "fast_session_acoustic_fsk_active_tail=test_fast_session"
  "fast_session_parallel_fsk_preroll=test_fast_session"
  "fast_session_marked_tape=test_fast_session"
  "fast_session_receive_time_shellcode_marked=test_fast_session"
  "gui_self_check=datapump-gui" "gui_workflow=datapump-gui"
  "tui_self_check=datapump-tui" "tui_terminal=datapump_tui_adapter_test"
  "tui_paste_boundaries=datapump_tui_adapter_test" "tui_winconsole=test_winconsole"
  "fb_self_check=datapump-fb" "fb_headless=datapump-fb" "fb_sdl=datapump-fb"
  "gui_adapter_conformance=test_${DATAPUMP_GUI_BACKEND}_adapter"
  "gui_document_conformance=test_fltk_document" "gui_platform_conformance=test_rev_platform"
  "gui_coordinates_1x=test_rev_coordinates" "gui_coordinates_2x=test_rev_coordinates"
  "fast_cli=pump" "fast_cable_benchmark=pump" "fast_snr=fast_regression"
  "build_speculation_codegen=test_speculation"
  "matrix_simulation_replay=matrix_simulation"
  "matrix_audio_sub9=test_matrix_audio"
  "matrix_satellite_if=test_matrix_audio"
  "matrix_so50_activation=test_matrix_audio"
  "matrix_so50_brief_if=test_matrix_audio"
  "matrix_so50_standard_if=test_matrix_audio"
  "matrix_gui_so50_replay=test_matrix_gui_replay"
  "matrix_so50_long_if=test_matrix_audio"
  "matrix_vulkan_core_plan=test_matrix_vulkan_core"
  "matrix_interference_compound=test_matrix_interference"
  "matrix_interference_passband=test_matrix_interference"
  "matrix_long_interleave=test_matrix_interleave"
  "matrix_late_page=test_matrix_interleave"
  "matrix_long_hf_page=test_matrix_interleave"
  "matrix_hf_interleave_census=test_matrix_wire_vectors"
  "matrix_message_fades=test_matrix_interleave"
  "matrix_interleave_vulkan=test_matrix_interleave"
  "matrix_live_projection_vulkan=test_matrix_simulation"
  "matrix_gpu_unavailable=test_matrix_simulation"
  "legacy_ftx_fallback=test_legacy_ftx"
  "web_worker=datapump-worker" "web_preview=datapump-worker"
  "wasm_runtime=datapump-wasm-page" "wasm_live=datapump-wasm-page" "web_live=datapump-worker"
  "audio_entropy_helper_filter=test_audio_entropy_helper_filter")
foreach(_alias IN LISTS _aliases)
  string(REPLACE "=" ";" _pair "${_alias}")
  list(GET _pair 0 _name)
  list(GET _pair 1 _dependency)
  set(_prerequisites_${_name} ${_dependency})
endforeach()
set(_prerequisites_native_relocation ${datapump_executables})
# These suites validate only orchestration/statistics. Native subprocess suites
# declare test_<name> targets so the production receiver is always built first.
set(_prerequisites_fast_manual_cases fast_channel_probe)
foreach(_tail absent ambiguous foreign-lock intermittent-pilots)
  set(_prerequisites_fast_fsk_missing_terminal_${_tail} test_fast_fsk_modem_contract)
endforeach()
foreach(_fsk_case RANGE 0 1)
  set(_prerequisites_fast_fsk_clean_${_fsk_case} test_fast_fsk_modem_contract)
  set(_prerequisites_fast_fsk_stationary_noise_${_fsk_case} test_fast_fsk_modem_contract)
endforeach()
set(_prerequisites_fast_fsk_ssb_band_4 test_fast_fsk_modem_contract)
set(_prerequisites_fast_fsk_wired_constellation_2 test_fast_fsk_modem_contract)
set(_prerequisites_fast_fsk_wired_constellation_4 test_fast_fsk_modem_contract)
foreach(_fsk_acoustic_case weak_echo_4 weak_echo_2 weak_echo_10ms broadband_postamble broadband_postamble_busy room_4 late_echo_4
    direct_reference short_direct_reference short_direct_reference_2 short_near_symbol_echo_2
    short_near_symbol_echo_positive_clock_2
    short_terminal_overlap_negative_clock_2 short_terminal_overlap_positive_clock_2
    short_excessive_delay_withholding_2 short_late_reflection_4 short_late_reflection_holdout_4 short_late_reflection_overlap_4
    short_interior_dropout_4
    short_live_16ms_echo_4 short_live_16ms_band_4
    short_live_16ms_terminal_fade_4 short_live_16ms_long_terminal_fade_4 short_live_16ms_common_gain_step_4
    short_terminal_active_44100 short_terminal_active_48000 short_cold_16ms_echo_7ms_negative_4
    short_clock_holdover_2 short_clock_holdover_4 short_clock_holdover_terminal_4
    short_near_symbol_echo_negative_clock_4 short_near_symbol_echo_positive_clock_4
    short_near_symbol_echo_wide_positive_clock_4 short_near_symbol_echo_wide_negative_clock_4
    short_terminal_last_overlap_wide_clock_4
    short_terminal_first_overlap_negative_clock_4 short_terminal_first_overlap_positive_clock_4
    short_terminal_last_overlap_negative_clock_4 short_terminal_last_overlap_positive_clock_4
    short_carrier_drift_positive_4 short_carrier_drift_negative_4 short_carrier_drift_across_wrap_4)
  set(_prerequisites_fast_fsk_acoustic_${_fsk_acoustic_case} test_fast_fsk_modem_contract)
endforeach()
set(_prerequisites_fast_fsk_binary_codec_contract test_fast_fsk_codec_contract)
set(_prerequisites_gui_legacy_morse_suite test_gui_legacy_live)
set(_prerequisites_gui_legacy_satellite test_gui_legacy_live)
set(_prerequisites_gui_legacy_ats_guide test_gui_legacy_live)
set(_prerequisites_gui_legacy_time_radio test_gui_legacy_live)
set(_prerequisites_gui_legacy_ft_cal_replay test_gui_legacy_stations)
set(_prerequisites_gui_legacy_gnss_scan test_gui_legacy_live)
set(_prerequisites_gui_legacy_gnss_park test_gui_legacy_live)
set(_prerequisites_gui_legacy_ft_cal_scan test_gui_legacy_live)
set(_prerequisites_gui_legacy_ft4_cal_scan test_gui_legacy_live)
set(_prerequisites_gui_legacy_ft_pass_scan test_gui_legacy_live)
set(_prerequisites_gui_legacy_reference_scan test_gui_legacy_live)
set(_prerequisites_gui_legacy_time_scan test_gui_legacy_live)
set(_prerequisites_gui_legacy_sos test_gui_legacy_live)
set(_prerequisites_satellite_panel_fm test_satellite_panel)
set(_prerequisites_satellite_so50_sparse test_satellite_transfer)
set(_prerequisites_satellite_so50_last_opening test_satellite_monitor)
set(_prerequisites_satellite_so131_edges test_satellite_fm)
set(_prerequisites_satellite_live_fm test_satellite_live)
set(_prerequisites_satellite_rs44_archive test_satellite_live)
set(_prerequisites_satellite_panel_maps test_satellite_panel)
set(_prerequisites_satellite_panel_passes test_satellite_panel)
set(_prerequisites_satellite_panel_application test_satellite_panel)
set(_prerequisites_satellite_updater test_satellite_storage datapump-orbit-update)
foreach(_app IN ITEMS datapump-gui pump)
  if(TARGET ${_app})
    list(APPEND _prerequisites_satellite_updater ${_app})
  endif()
endforeach()
set(_prerequisites_fast_fsk_short_preamble_reserve test_fast_fsk_codec_contract)
set(_prerequisites_fast_fsk_radio_preamble_reserve test_fast_fsk_codec_contract)
set(_prerequisites_fast_parallel_fsk_preamble_reserve test_fast_parallel_fsk)
set(_prerequisites_fast_acoustic_moving_ofdm_bulk test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_moving_ofdm_bulk_reserve test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_moving_ofdm_guards test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_moving_ofdm_continued test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_moving_ofdm_four_ray test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_moving_ofdm_eight_ray test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_moving_ofdm_sixteen_ray test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_worst_sixteen_ray test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_worst_weak test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_worst_weak_holdout test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_worst_generous_message test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_worst_late_nonce_gap test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_worst_bulk_opening_eof test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_worst_dense_lower test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_worst_dense_center test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_worst_clean_signed_terminal test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_ofdm_opening_display test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_ofdm_opening_display_reserve test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_worst_weak_wrong_key test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_moving_ofdm_room test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_moving_ofdm_single_terminal_bank test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_moving_ofdm_missing_terminal test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_ofdm_foreign_lock test_fast_acoustic_moving_ofdm)
set(_prerequisites_fast_acoustic_ofdm_ambiguous test_fast_acoustic_moving_ofdm)
foreach(_fsk_diffuse_case radio_diffuse_4 radio_diffuse_2 fm_hf_best fm_hf_best_clocked ssb_hf_moderate acoustic_short_hf_moderate acoustic_hf_moderate acoustic_short_hf_worst acoustic_hf_worst acoustic_short_aurora_worst acoustic_short_diffuse_4 acoustic_diffuse_2 acoustic_short_diffuse_zero_db_4 acoustic_short_diffuse_zero_db_2 acoustic_short_diffuse_faded_binary)
  set(_prerequisites_fast_fsk_${_fsk_diffuse_case} test_fast_fsk_codec_contract)
endforeach()
foreach(_test IN LISTS _tests)
  get_property(_labels TEST ${_test} PROPERTY LABELS)
  if(_test MATCHES "^fast_" OR _test MATCHES "^gui_fast")
    list(APPEND _labels fast)
  elseif(_test MATCHES "^legacy_" OR _test MATCHES "^gui_(legacy|recovery)")
    list(APPEND _labels legacy)
  elseif(_test MATCHES "^build_" OR _test STREQUAL "vendored_lzma_source")
    list(APPEND _labels build)
  elseif(_test MATCHES "^packaging_" OR _test STREQUAL "native_relocation" OR _test STREQUAL "sdk_packaging")
    list(APPEND _labels packaging)
  elseif(_test MATCHES "^gui_" OR _test MATCHES "^rev_")
    list(APPEND _labels gui)
  elseif(NOT "frontends" IN_LIST _labels AND NOT "web" IN_LIST _labels)
    list(APPEND _labels regular)
  endif()
  if(_test MATCHES "^(audio_entropy|keyfile_entropy|speculation|audio_output|background_noise|serpent|helper_carrier|helper_metadata|continuous_clock|stream_codec)$")
    list(APPEND _labels contract)
  endif()
  if(_test MATCHES "^(matrix_|satellite_)" OR _test STREQUAL "gui_matrix")
    list(APPEND _labels matrix)
  endif()
  list(REMOVE_DUPLICATES _labels)
  set_property(TEST ${_test} PROPERTY LABELS "${_labels}")
  if(DEFINED _prerequisites_${_test})
    set(_dependencies ${_prerequisites_${_test}})
  elseif(TARGET test_${_test})
    set(_dependencies test_${_test})
  elseif(_test MATCHES "^fast_acoustic_short_snr_")
    set(_dependencies test_fast_acoustic_short)
  elseif(_test MATCHES "^build_" OR
      _test MATCHES "^(legacy_boundary|fast_boundary|vendored_lzma_source|gui_adapter_boundary|gui_boundary_regression|packaging_support|packaging_cxx_runtime|sdk_packaging|web_renderer|browser_audio|web_preview_client)$")
    set(_dependencies "")
  else()
    message(FATAL_ERROR "Declare build prerequisites for '${_test}' in cmake/TestGroups.cmake")
  endif()
  foreach(_dependency IN LISTS _dependencies)
    if(NOT TARGET ${_dependency})
      message(FATAL_ERROR "Unknown test prerequisite: ${_test} -> ${_dependency}")
    endif()
  endforeach()
  foreach(_group IN LISTS _labels)
    list(APPEND _group_${_group} ${_dependencies})
  endforeach()
  list(APPEND _all_test_targets ${_dependencies})
endforeach()
add_custom_target(datapump-tests DEPENDS ${_all_test_targets})
add_custom_target(datapump-tests-ci-core DEPENDS ${_group_contract} ${_group_regular})
foreach(_group contract regular fast legacy matrix tunnel gui frontends web native packaging build)
  if(_group STREQUAL "native")
    set(_label native_gui)
  else()
    set(_label ${_group})
  endif()
  add_custom_target(datapump-tests-${_group} DEPENDS ${_group_${_label}})
endforeach()
