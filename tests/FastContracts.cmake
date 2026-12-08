# Maintained Fast contracts exercised by the normal test group.
add_executable(test_fast_completion_policy tests/test_fast_completion_policy.cpp)
target_include_directories(test_fast_completion_policy PRIVATE src)
add_test(NAME fast_completion_policy COMMAND test_fast_completion_policy)
add_executable(test_fast_configuration_contract
  tests/test_fast_configuration_contract.cpp)
target_link_libraries(test_fast_configuration_contract PRIVATE datapump_fast datapump)
target_include_directories(test_fast_configuration_contract PRIVATE src)
add_test(NAME fast_configuration_admission COMMAND test_fast_configuration_contract --admission-only)
add_test(NAME fast_cable_slowest_sensitivity COMMAND test_fast_low_rate --cable-slowest-sensitivity)
add_executable(test_fast_acoustic_moving_ofdm tests/test_fast_acoustic_moving_ofdm.cpp)
target_include_directories(test_fast_acoustic_moving_ofdm PRIVATE src)
target_link_libraries(test_fast_acoustic_moving_ofdm PRIVATE datapump_fast datapump)
add_test(NAME fast_acoustic_moving_ofdm COMMAND test_fast_acoustic_moving_ofdm)
add_test(NAME fast_acoustic_moving_ofdm_bulk COMMAND test_fast_acoustic_moving_ofdm --bulk --seed 1781 --receive-time)
add_test(NAME fast_acoustic_moving_ofdm_bulk_reserve
  COMMAND test_fast_acoustic_moving_ofdm --bulk --seed 1781 --preamble-reserve)
add_test(NAME fast_acoustic_moving_ofdm_guards
  COMMAND test_fast_acoustic_moving_ofdm --short --paths direct --random-nonce --case guards)
add_test(NAME fast_acoustic_moving_ofdm_continued
  COMMAND test_fast_acoustic_moving_ofdm --short --paths direct --case continued)
add_test(NAME fast_acoustic_moving_ofdm_four_ray
  COMMAND test_fast_acoustic_moving_ofdm --short --paths four --seed 417)
add_test(NAME fast_acoustic_moving_ofdm_eight_ray
  COMMAND test_fast_acoustic_moving_ofdm --short --paths eight --seed 417 --lead-ms 631)
add_test(NAME fast_acoustic_moving_ofdm_sixteen_ray
  COMMAND test_fast_acoustic_moving_ofdm --short --paths sixteen --seed 1781 --lead-ms 739)
add_test(NAME fast_acoustic_worst_sixteen_ray
  COMMAND test_fast_acoustic_moving_ofdm --acoustic-worst --paths sixteen --seed 1781 --lead-ms 739 --example-message)
add_test(NAME fast_acoustic_worst_weak
  COMMAND test_fast_acoustic_moving_ofdm --acoustic-worst-weak --seed 1781 --lead-ms 739 --bytes 63)
add_test(NAME fast_acoustic_worst_weak_holdout
  COMMAND test_fast_acoustic_moving_ofdm --acoustic-worst-weak --centered-notch --seed 6421 --lead-ms 587 --bytes 63)
add_test(NAME fast_acoustic_worst_generous_message
  COMMAND test_fast_acoustic_moving_ofdm --acoustic-worst-weak --seed 20261206 --example-message)
add_test(NAME fast_acoustic_worst_late_nonce_gap
  COMMAND test_fast_acoustic_moving_ofdm --acoustic-worst --paths sixteen
    --preamble-reserve --late-nonce-gap --seed 1781 --example-message --security private)
add_test(NAME fast_acoustic_worst_bulk_opening_eof
  COMMAND test_fast_acoustic_moving_ofdm --bulk --acoustic-worst --paths sixteen
    --preamble-reserve --case opening-eof --seed 1781 --bytes 1 --security private)
add_test(NAME fast_acoustic_worst_dense_lower
  COMMAND test_fast_acoustic_moving_ofdm --acoustic-worst-weak --paths dense --lower-notch
    --seed 927154 --example-message --security private)
add_test(NAME fast_acoustic_worst_dense_center
  COMMAND test_fast_acoustic_moving_ofdm --acoustic-worst-weak --paths dense --centered-notch
    --seed 934187 --example-message --security amateur-signature)
add_test(NAME fast_acoustic_worst_clean_signed_terminal
  COMMAND test_fast_acoustic_moving_ofdm --case clean-signed-terminal)
add_test(NAME fast_acoustic_ofdm_opening_display
  COMMAND test_fast_acoustic_moving_ofdm --case opening-display)
add_test(NAME fast_acoustic_ofdm_opening_display_reserve
  COMMAND test_fast_acoustic_moving_ofdm --case opening-display --preamble-reserve)
add_test(NAME fast_acoustic_worst_weak_wrong_key
  COMMAND test_fast_acoustic_moving_ofdm --acoustic-worst-weak --seed 1781 --lead-ms 739 --bytes 63 --case wrong-key)
add_test(NAME fast_acoustic_moving_ofdm_room
  COMMAND test_fast_acoustic_moving_ofdm --short --paths room)
add_test(NAME fast_acoustic_moving_ofdm_single_terminal_bank
  COMMAND test_fast_acoustic_moving_ofdm --short --paths direct --case single-terminal-bank)
add_test(NAME fast_acoustic_moving_ofdm_missing_terminal
  COMMAND test_fast_acoustic_moving_ofdm --short --paths two --case timeout)
add_test(NAME fast_acoustic_ofdm_foreign_lock
  COMMAND test_fast_acoustic_moving_ofdm --case foreign)
add_test(NAME fast_acoustic_ofdm_ambiguous
  COMMAND test_fast_acoustic_moving_ofdm --paths direct --case occupied-noise)
set_tests_properties(fast_acoustic_moving_ofdm fast_acoustic_moving_ofdm_bulk fast_acoustic_moving_ofdm_bulk_reserve
  fast_acoustic_moving_ofdm_guards fast_acoustic_moving_ofdm_continued
  fast_acoustic_moving_ofdm_four_ray fast_acoustic_moving_ofdm_eight_ray fast_acoustic_moving_ofdm_sixteen_ray
  fast_acoustic_moving_ofdm_room fast_acoustic_worst_sixteen_ray fast_acoustic_worst_weak
  fast_acoustic_worst_weak_holdout fast_acoustic_worst_generous_message fast_acoustic_worst_late_nonce_gap
  fast_acoustic_worst_bulk_opening_eof
  fast_acoustic_worst_dense_lower
  fast_acoustic_worst_dense_center fast_acoustic_worst_clean_signed_terminal fast_acoustic_worst_weak_wrong_key
  fast_acoustic_moving_ofdm_single_terminal_bank fast_acoustic_moving_ofdm_missing_terminal
  fast_acoustic_ofdm_foreign_lock fast_acoustic_ofdm_ambiguous fast_acoustic_ofdm_opening_display
  fast_acoustic_ofdm_opening_display_reserve PROPERTIES TIMEOUT 90)
add_test(NAME fast_ssb_common_first_marker_contract COMMAND test_fast_simulation --ssb-first-marker)
set_tests_properties(fast_ssb_common_first_marker_contract PROPERTIES TIMEOUT 60)
add_test(NAME fast_ssb_diffuse_terminal_contract COMMAND test_fast_simulation --ssb-diffuse-terminal)
set_tests_properties(fast_ssb_diffuse_terminal_contract PROPERTIES TIMEOUT 90)
add_test(NAME fast_ssb_wider_diffuse_terminal_contract COMMAND test_fast_simulation --ssb-wider-diffuse-terminal)
set_tests_properties(fast_ssb_wider_diffuse_terminal_contract PROPERTIES TIMEOUT 190)
add_executable(test_fast_fsk_profile_contract
  tests/test_fast_fsk_profile_contract.cpp)
target_link_libraries(test_fast_fsk_profile_contract PRIVATE datapump_fast datapump)
target_include_directories(test_fast_fsk_profile_contract PRIVATE src)
add_test(NAME fast_fsk_profile_contract COMMAND test_fast_fsk_profile_contract)
add_executable(test_fast_fsk_native_input_contract
  tests/test_fast_fsk_native_input_contract.cpp)
target_include_directories(test_fast_fsk_native_input_contract PRIVATE src)
target_link_libraries(test_fast_fsk_native_input_contract PRIVATE datapump_fast datapump)
add_test(NAME fast_fsk_native_input_contract COMMAND test_fast_fsk_native_input_contract)
set_tests_properties(fast_fsk_native_input_contract PROPERTIES TIMEOUT 120)
add_executable(test_fast_native_capture_rate_contract
  tests/test_fast_native_capture_rate_contract.cpp)
target_include_directories(test_fast_native_capture_rate_contract PRIVATE src)
target_link_libraries(test_fast_native_capture_rate_contract PRIVATE datapump_fast datapump)
add_test(NAME fast_native_capture_rate_contract COMMAND test_fast_native_capture_rate_contract)
add_executable(test_fast_native_session_rate_contract
  tests/test_fast_native_session_rate_contract.cpp)
target_include_directories(test_fast_native_session_rate_contract PRIVATE src)
target_link_libraries(test_fast_native_session_rate_contract PRIVATE datapump_fast datapump)
add_test(NAME fast_native_session_transport_contract
  COMMAND test_fast_native_session_rate_contract --controls)
set_tests_properties(fast_native_session_transport_contract PROPERTIES TIMEOUT 30)
add_test(NAME fast_session_acoustic_fsk_active_tail COMMAND test_fast_session --acoustic-fsk-active-tail)
add_test(NAME fast_session_parallel_fsk_preroll COMMAND test_fast_session --parallel-fsk-preroll)
add_test(NAME fast_session_marked_tape COMMAND test_fast_session --marked-tape)
set_tests_properties(fast_session_marked_tape PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
add_test(NAME fast_session_receive_time_shellcode_marked COMMAND test_fast_session --receive-time-shellcode-marked)
set_tests_properties(fast_session_receive_time_shellcode_marked PROPERTIES TIMEOUT 60)
add_executable(test_fast_tape_pcm tests/test_fast_tape_pcm.cpp)
target_include_directories(test_fast_tape_pcm PRIVATE src)
target_link_libraries(test_fast_tape_pcm PRIVATE datapump_fast datapump)
add_test(NAME fast_tape_pcm COMMAND test_fast_tape_pcm)
set_tests_properties(fast_tape_pcm PROPERTIES TIMEOUT 120)
set_tests_properties(fast_session_parallel_fsk_preroll PROPERTIES TIMEOUT 180)
set_tests_properties(fast_session_acoustic_fsk_active_tail PROPERTIES TIMEOUT 160 RUN_SERIAL TRUE)
add_executable(test_fast_fsk_schedule_contract
  tests/test_fast_fsk_schedule_contract.cpp)
target_include_directories(test_fast_fsk_schedule_contract PRIVATE src)
target_link_libraries(test_fast_fsk_schedule_contract PRIVATE datapump_fast datapump)
add_test(NAME fast_fsk_schedule_contract COMMAND test_fast_fsk_schedule_contract)
add_executable(test_fast_fsk_waveform_contract
  tests/test_fast_fsk_waveform_contract.cpp)
target_include_directories(test_fast_fsk_waveform_contract PRIVATE src)
target_link_libraries(test_fast_fsk_waveform_contract PRIVATE datapump_fast datapump)
add_test(NAME fast_fsk_waveform_contract COMMAND test_fast_fsk_waveform_contract)
foreach(component active_waveform active_word active_data active_acquisition active_servo active_stream)
  add_executable(test_fast_fsk_${component}_contract tests/test_fast_fsk_${component}_contract.cpp)
  target_include_directories(test_fast_fsk_${component}_contract PRIVATE src)
  target_link_libraries(test_fast_fsk_${component}_contract PRIVATE datapump_fast datapump)
  add_test(NAME fast_fsk_${component}_contract COMMAND test_fast_fsk_${component}_contract)
endforeach()
add_executable(test_fast_fsk_timing_word_contract
  tests/test_fast_fsk_timing_word_contract.cpp)
target_include_directories(test_fast_fsk_timing_word_contract PRIVATE src)
target_link_libraries(test_fast_fsk_timing_word_contract PRIVATE datapump_fast datapump)
add_test(NAME fast_fsk_timing_word_contract COMMAND test_fast_fsk_timing_word_contract)
add_executable(test_fast_resampler_halo
  tests/test_fast_resampler_halo.cpp)
target_link_libraries(test_fast_resampler_halo PRIVATE datapump)
add_test(NAME fast_resampler_halo COMMAND test_fast_resampler_halo)
add_executable(test_fast_fsk_modem_contract
  tests/test_fast_fsk_modem_contract.cpp)
target_include_directories(test_fast_fsk_modem_contract PRIVATE src)
target_link_libraries(test_fast_fsk_modem_contract PRIVATE datapump_fast datapump)
foreach(tail absent ambiguous foreign-lock intermittent-pilots)
  add_test(NAME fast_fsk_missing_terminal_${tail}
    COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-clock-holdover
      --native-rate=44100 --clock-ppm=-360 --missing-terminal-${tail})
  set_tests_properties(fast_fsk_missing_terminal_${tail} PROPERTIES TIMEOUT 30)
endforeach()
add_test(NAME fast_fsk_wired_constellation_4
  COMMAND test_fast_fsk_modem_contract --wired-reference --case=0 --native-rate=48000 --clock-ppm=75 --snr-db=22)
add_test(NAME fast_fsk_wired_constellation_2
  COMMAND test_fast_fsk_modem_contract --wired-reference --case=1 --native-rate=44100 --clock-ppm=-75 --snr-db=22)
set_tests_properties(fast_fsk_wired_constellation_4 fast_fsk_wired_constellation_2 PROPERTIES TIMEOUT 30)
foreach(fsk_case RANGE 0 1)
  add_test(NAME fast_fsk_clean_${fsk_case}
    COMMAND test_fast_fsk_modem_contract --case=${fsk_case} --tail=zero)
  add_test(NAME fast_fsk_stationary_noise_${fsk_case}
    COMMAND test_fast_fsk_modem_contract --case=${fsk_case} --tail=noise)
  set_tests_properties(fast_fsk_clean_${fsk_case} fast_fsk_stationary_noise_${fsk_case}
    PROPERTIES TIMEOUT 190)
endforeach()
add_test(NAME fast_fsk_ssb_band_4
  COMMAND test_fast_fsk_modem_contract --case=0 --tail=ssb-band --snr-db=13)
set_tests_properties(fast_fsk_ssb_band_4 PROPERTIES TIMEOUT 60)
add_test(NAME fast_fsk_acoustic_weak_echo_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=weak-echo
    --native-rate=44100 --clock-ppm=-75 --no-added-noise)
add_test(NAME fast_fsk_acoustic_weak_echo_2
  COMMAND test_fast_fsk_modem_contract --case=1 --acoustic-path=weak-echo
    --native-rate=48000 --clock-ppm=75 --no-added-noise)
add_test(NAME fast_fsk_acoustic_weak_echo_10ms
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=weak-echo-10ms
    --native-rate=44100 --clock-ppm=-75)
add_test(NAME fast_fsk_acoustic_broadband_postamble
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=weak-echo-10ms
    --native-rate=44100 --clock-ppm=-75 --broadband-postamble)
add_test(NAME fast_fsk_acoustic_broadband_postamble_busy
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=weak-echo-10ms
    --native-rate=44100 --clock-ppm=-75 --busy-broadband-postamble)
add_test(NAME fast_fsk_acoustic_room_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=room
    --native-rate=44100 --clock-ppm=75 --snr-db=18)
add_test(NAME fast_fsk_acoustic_late_echo_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=late-echo
    --native-rate=48000 --clock-ppm=75 --no-added-noise)
add_test(NAME fast_fsk_acoustic_direct_reference
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=ordinary-reference
    --native-rate=48000 --clock-ppm=-75)
add_test(NAME fast_fsk_acoustic_short_direct_reference
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-reference
    --native-rate=44100 --clock-ppm=-75)
add_test(NAME fast_fsk_acoustic_short_direct_reference_2
  COMMAND test_fast_fsk_modem_contract --case=1 --acoustic-path=short-reference
    --native-rate=48000 --clock-ppm=75 --snr-db=18)
add_test(NAME fast_fsk_acoustic_short_near_symbol_echo_2
  COMMAND test_fast_fsk_modem_contract --case=1 --acoustic-path=short-near-symbol-echo
    --native-rate=44100 --clock-ppm=-360)
add_test(NAME fast_fsk_acoustic_short_near_symbol_echo_positive_clock_2
  COMMAND test_fast_fsk_modem_contract --case=1 --acoustic-path=short-near-symbol-echo
    --native-rate=48000 --clock-ppm=360)
add_test(NAME fast_fsk_acoustic_short_terminal_overlap_negative_clock_2
  COMMAND test_fast_fsk_modem_contract --case=1 --acoustic-path=short-terminal-overlap
    --native-rate=44100 --clock-ppm=-360)
add_test(NAME fast_fsk_acoustic_short_terminal_overlap_positive_clock_2
  COMMAND test_fast_fsk_modem_contract --case=1 --acoustic-path=short-terminal-overlap
    --native-rate=48000 --clock-ppm=360)
add_test(NAME fast_fsk_acoustic_short_excessive_delay_withholding_2
  COMMAND test_fast_fsk_modem_contract --case=1 --acoustic-path=short-excessive-delay-withholding
    --native-rate=48000 --clock-ppm=75 --snr-db=26)
add_test(NAME fast_fsk_acoustic_short_late_reflection_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-late-reflection
    --native-rate=48000 --clock-ppm=75 --snr-db=26)
add_test(NAME fast_fsk_acoustic_short_late_reflection_holdout_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-late-reflection-holdout
    --native-rate=44100 --clock-ppm=-75 --snr-db=25)
add_test(NAME fast_fsk_acoustic_short_late_reflection_overlap_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-late-reflection-overlap
    --native-rate=48000 --clock-ppm=75 --snr-db=26)
add_test(NAME fast_fsk_acoustic_short_interior_dropout_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-interior-dropout
    --native-rate=44100 --clock-ppm=-75)
add_test(NAME fast_fsk_acoustic_short_live_16ms_echo_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-echo-16ms
    --native-rate=48000 --clock-ppm=-75)
add_test(NAME fast_fsk_acoustic_short_live_16ms_band_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-echo-16ms-band
    --native-rate=44100 --clock-ppm=75)
add_test(NAME fast_fsk_acoustic_short_live_16ms_terminal_fade_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-echo-16ms-fade
    --native-rate=48000 --clock-ppm=-75)
add_test(NAME fast_fsk_acoustic_short_live_16ms_long_terminal_fade_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-echo-16ms-fade
    --native-rate=48000 --clock-ppm=-75 --long-acoustic-payload)
add_test(NAME fast_fsk_acoustic_short_live_16ms_common_gain_step_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-echo-16ms-fade
    --native-rate=48000 --clock-ppm=-75 --long-acoustic-payload --common-gain-step)
# These full-stream fixtures each use the available receiver allocation. Keep
# their wall check independent of other CTest processes on the same host.
set_tests_properties(fast_fsk_acoustic_short_live_16ms_long_terminal_fade_4
  fast_fsk_acoustic_short_live_16ms_common_gain_step_4 PROPERTIES RUN_SERIAL TRUE)
add_test(NAME fast_fsk_acoustic_short_terminal_active_44100
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-terminal-44100
    --native-rate=44100 --clock-ppm=-75)
add_test(NAME fast_fsk_acoustic_short_terminal_active_48000
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-terminal-48000
    --native-rate=48000 --clock-ppm=75)
add_test(NAME fast_fsk_acoustic_short_cold_16ms_echo_7ms_negative_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-cold-echo-16ms-negative-7ms
    --native-rate=48000 --clock-ppm=-75)
add_test(NAME fast_fsk_acoustic_short_clock_holdover_2
  COMMAND test_fast_fsk_modem_contract --case=1 --acoustic-path=short-clock-holdover
    --native-rate=48000 --clock-ppm=450)
add_test(NAME fast_fsk_acoustic_short_clock_holdover_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-clock-holdover
    --native-rate=44100 --clock-ppm=-360)
add_test(NAME fast_fsk_acoustic_short_clock_holdover_terminal_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-clock-holdover-terminal
    --native-rate=44100 --clock-ppm=-360)
add_test(NAME fast_fsk_acoustic_short_near_symbol_echo_negative_clock_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-near-symbol-echo
    --native-rate=44100 --clock-ppm=-360)
add_test(NAME fast_fsk_acoustic_short_near_symbol_echo_positive_clock_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-near-symbol-echo
    --native-rate=44100 --clock-ppm=360)
add_test(NAME fast_fsk_acoustic_short_near_symbol_echo_wide_positive_clock_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-near-symbol-echo
    --native-rate=48000 --clock-ppm=900 --snr-db=18)
add_test(NAME fast_fsk_acoustic_short_near_symbol_echo_wide_negative_clock_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-near-symbol-echo
    --native-rate=44100 --clock-ppm=-900 --snr-db=18)
add_test(NAME fast_fsk_acoustic_short_terminal_last_overlap_wide_clock_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-terminal-last-slot-overlap
    --native-rate=48000 --clock-ppm=900 --snr-db=18)
add_test(NAME fast_fsk_acoustic_short_terminal_first_overlap_negative_clock_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-terminal-overlap
    --native-rate=44100 --clock-ppm=-360)
add_test(NAME fast_fsk_acoustic_short_terminal_first_overlap_positive_clock_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-terminal-overlap
    --native-rate=48000 --clock-ppm=360)
add_test(NAME fast_fsk_acoustic_short_terminal_last_overlap_negative_clock_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-terminal-last-slot-overlap
    --native-rate=44100 --clock-ppm=-360)
add_test(NAME fast_fsk_acoustic_short_terminal_last_overlap_positive_clock_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-terminal-last-slot-overlap
    --native-rate=48000 --clock-ppm=360)
add_test(NAME fast_fsk_acoustic_short_carrier_drift_positive_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-reference
    --snr-db=18 --native-rate=48000 --clock-ppm=-75 --carrier-drift-hz=0.15)
add_test(NAME fast_fsk_acoustic_short_carrier_drift_negative_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-reference
    --snr-db=18 --native-rate=44100 --clock-ppm=75 --carrier-drift-hz=-0.15)
add_test(NAME fast_fsk_acoustic_short_carrier_drift_across_wrap_4
  COMMAND test_fast_fsk_modem_contract --case=0 --acoustic-path=short-clock-holdover-terminal
    --snr-db=18 --native-rate=48000 --clock-ppm=-75 --carrier-drift-hz=0.8)
set_tests_properties(fast_fsk_acoustic_weak_echo_4 fast_fsk_acoustic_weak_echo_2 fast_fsk_acoustic_room_4
  fast_fsk_acoustic_broadband_postamble fast_fsk_acoustic_broadband_postamble_busy
  fast_fsk_acoustic_weak_echo_10ms fast_fsk_acoustic_late_echo_4 fast_fsk_acoustic_direct_reference
  fast_fsk_acoustic_short_direct_reference fast_fsk_acoustic_short_direct_reference_2
  fast_fsk_acoustic_short_near_symbol_echo_2 fast_fsk_acoustic_short_near_symbol_echo_positive_clock_2
  fast_fsk_acoustic_short_terminal_overlap_negative_clock_2 fast_fsk_acoustic_short_terminal_overlap_positive_clock_2
  fast_fsk_acoustic_short_excessive_delay_withholding_2 fast_fsk_acoustic_short_late_reflection_4
  fast_fsk_acoustic_short_late_reflection_holdout_4
  fast_fsk_acoustic_short_late_reflection_overlap_4
  fast_fsk_acoustic_short_interior_dropout_4
  fast_fsk_acoustic_short_live_16ms_echo_4
  fast_fsk_acoustic_short_live_16ms_band_4 fast_fsk_acoustic_short_live_16ms_terminal_fade_4
  fast_fsk_acoustic_short_live_16ms_long_terminal_fade_4 fast_fsk_acoustic_short_live_16ms_common_gain_step_4
  fast_fsk_acoustic_short_terminal_active_44100 fast_fsk_acoustic_short_terminal_active_48000
  fast_fsk_acoustic_short_cold_16ms_echo_7ms_negative_4 fast_fsk_acoustic_short_clock_holdover_2
  fast_fsk_acoustic_short_clock_holdover_4 fast_fsk_acoustic_short_clock_holdover_terminal_4
  fast_fsk_acoustic_short_near_symbol_echo_negative_clock_4 fast_fsk_acoustic_short_near_symbol_echo_positive_clock_4
  fast_fsk_acoustic_short_near_symbol_echo_wide_positive_clock_4 fast_fsk_acoustic_short_near_symbol_echo_wide_negative_clock_4
  fast_fsk_acoustic_short_terminal_last_overlap_wide_clock_4
  fast_fsk_acoustic_short_terminal_first_overlap_negative_clock_4 fast_fsk_acoustic_short_terminal_first_overlap_positive_clock_4
  fast_fsk_acoustic_short_terminal_last_overlap_negative_clock_4 fast_fsk_acoustic_short_terminal_last_overlap_positive_clock_4
  fast_fsk_acoustic_short_carrier_drift_positive_4 fast_fsk_acoustic_short_carrier_drift_negative_4
  fast_fsk_acoustic_short_carrier_drift_across_wrap_4
  PROPERTIES TIMEOUT 120)
add_executable(test_fast_fsk_codec_contract
  tests/test_fast_fsk_codec_contract.cpp)
target_include_directories(test_fast_fsk_codec_contract PRIVATE src)
target_link_libraries(test_fast_fsk_codec_contract PRIVATE datapump_fast datapump)
add_test(NAME fast_fsk_codec_contract COMMAND test_fast_fsk_codec_contract)
add_test(NAME fast_fsk_binary_codec_contract COMMAND test_fast_fsk_codec_contract --mode=1)
add_test(NAME fast_fsk_short_preamble_reserve COMMAND test_fast_fsk_codec_contract --mode=0
  --preamble-reserve --encrypted=keyed)
add_test(NAME fast_fsk_radio_preamble_reserve COMMAND test_fast_fsk_codec_contract --channel=ssb --mode=1
  --preamble-reserve --encrypted=keyed)
add_test(NAME fast_fsk_radio_diffuse_4 COMMAND test_fast_fsk_codec_contract --channel=ssb --mode=0
  --seed=122075 --delay-ms=1 --doppler-hz=.5 --snr-2500-db=21.8227123 --encrypted=keyed)
add_test(NAME fast_fsk_radio_diffuse_2 COMMAND test_fast_fsk_codec_contract --channel=ssb --mode=1
  --seed=382687 --delay-ms=1 --doppler-hz=.5 --snr-2500-db=21.8227123 --encrypted=keyed --omit-terminal-control)
add_test(NAME fast_fsk_fm_hf_best COMMAND test_fast_fsk_codec_contract --channel=fm --mode=1
  --seed=382687 --delay-ms=.5 --doppler-hz=.1 --snr-2500-db=21.8227123 --encrypted=keyed)
add_test(NAME fast_fsk_ssb_hf_moderate COMMAND test_fast_fsk_codec_contract --channel=ssb --mode=1
  --seed=417 --delay-ms=6 --doppler-hz=10 --snr-2500-db=19.8227123 --clock-ppm=100 --phase-deg=.5
  --encrypted=keyed --omit-terminal-control --overlap-terminal-control)
add_test(NAME fast_fsk_fm_hf_best_clocked COMMAND test_fast_fsk_codec_contract --channel=fm --mode=1
  --seed=13104524732062708118 --delay-ms=.5 --doppler-hz=.1 --snr-2500-db=25.8227123 --clock-ppm=100 --phase-deg=.5
  --encrypted=keyed --omit-terminal-control)
add_test(NAME fast_fsk_acoustic_short_hf_moderate COMMAND test_fast_fsk_codec_contract --mode=1
  --seed=417 --delay-ms=6 --doppler-hz=10 --snr-2500-db=30.4509804 --clock-ppm=100 --phase-deg=.5
  --encrypted=keyed --omit-terminal-control --overlap-terminal-control --busy-quiet-control)
add_test(NAME fast_fsk_acoustic_hf_moderate COMMAND test_fast_fsk_codec_contract --channel=acoustic --mode=1
  --seed=417 --delay-ms=6 --doppler-hz=10 --snr-2500-db=33.4509804 --clock-ppm=100 --phase-deg=.5
  --encrypted=keyed --omit-terminal-control --overlap-terminal-control --busy-quiet-control)
add_test(NAME fast_fsk_acoustic_short_hf_worst COMMAND test_fast_fsk_codec_contract --mode=1
  --seed=417 --delay-ms=7 --doppler-hz=30 --snr-2500-db=30.45098 --clock-ppm=100 --phase-deg=.5
  --encrypted=keyed --omit-terminal-control --overlap-terminal-control --busy-quiet-control
  --allow-one-unconverged-ldpc-frame)
add_test(NAME fast_fsk_acoustic_hf_worst COMMAND test_fast_fsk_codec_contract --channel=acoustic --mode=1
  --seed=1781 --delay-ms=7 --doppler-hz=30 --snr-2500-db=33.45098 --clock-ppm=100 --phase-deg=.5 --encrypted=keyed)
add_test(NAME fast_fsk_acoustic_short_aurora_worst COMMAND test_fast_fsk_codec_contract --mode=1
  --seed=417 --delay-ms=11 --doppler-hz=55 --snr-2500-db=30.45098 --clock-ppm=100 --phase-deg=.5
  --encrypted=keyed --omit-terminal-control --overlap-terminal-control --busy-quiet-control)
add_test(NAME fast_fsk_acoustic_short_diffuse_4 COMMAND test_fast_fsk_codec_contract --mode=0
  --sample-rate=44100 --seed=20261201 --delay-ms=2 --doppler-hz=1 --clock-ppm=450 --phase-deg=.5
  --snr-2500-db=30.4509804 --encrypted=keyed --omit-terminal-control)
add_test(NAME fast_fsk_acoustic_diffuse_2 COMMAND test_fast_fsk_codec_contract --channel=acoustic --mode=1
  --sample-rate=48000 --seed=20261202 --delay-ms=2 --doppler-hz=1 --clock-ppm=450 --phase-deg=.5
  --snr-2500-db=30.4509804 --encrypted=keyed)
add_test(NAME fast_fsk_acoustic_short_diffuse_zero_db_4 COMMAND test_fast_fsk_codec_contract --mode=0
  --sample-rate=48000 --seed=20261201 --delay-ms=2 --doppler-hz=1 --clock-ppm=450 --phase-deg=.5
  --snr-2500-db=8.4509804 --encrypted=keyed --omit-terminal-control --overlap-terminal-control)
add_test(NAME fast_fsk_acoustic_short_diffuse_zero_db_2 COMMAND test_fast_fsk_codec_contract --mode=1
  --sample-rate=48000 --seed=20261202 --delay-ms=2 --doppler-hz=1 --clock-ppm=450 --phase-deg=.5
  --snr-2500-db=8.4509804 --encrypted=keyed --omit-terminal-control)
add_test(NAME fast_fsk_acoustic_short_diffuse_faded_binary COMMAND test_fast_fsk_codec_contract --mode=1
  --sample-rate=48000 --seed=5889667201797297500 --delay-ms=2 --doppler-hz=1 --clock-ppm=450 --phase-deg=.5
  --snr-2500-db=8.4509804 --encrypted=keyed --omit-terminal-control)
set_tests_properties(fast_fsk_codec_contract fast_fsk_binary_codec_contract
  fast_fsk_radio_diffuse_4 fast_fsk_radio_diffuse_2 fast_fsk_fm_hf_best
  fast_fsk_ssb_hf_moderate fast_fsk_fm_hf_best_clocked fast_fsk_acoustic_short_hf_moderate fast_fsk_acoustic_hf_moderate
  fast_fsk_acoustic_short_hf_worst fast_fsk_acoustic_hf_worst fast_fsk_acoustic_short_aurora_worst
  fast_fsk_acoustic_short_diffuse_4 fast_fsk_acoustic_diffuse_2
  fast_fsk_acoustic_short_diffuse_zero_db_4 fast_fsk_acoustic_short_diffuse_zero_db_2
  fast_fsk_acoustic_short_diffuse_faded_binary PROPERTIES TIMEOUT 190)
add_executable(test_fast_fsk_wave_format_contract
  tests/test_fast_fsk_wave_format_contract.cpp)
target_link_libraries(test_fast_fsk_wave_format_contract PRIVATE datapump_fast datapump)
add_test(NAME fast_fsk_wave_format_contract COMMAND test_fast_fsk_wave_format_contract)
add_executable(test_fast_coherent_quiet_contract
  tests/test_fast_coherent_quiet_contract.cpp)
target_include_directories(test_fast_coherent_quiet_contract PRIVATE src)
target_link_libraries(test_fast_coherent_quiet_contract PRIVATE datapump_fast datapump)
add_test(NAME fast_coherent_quiet_contract COMMAND test_fast_coherent_quiet_contract)
set_tests_properties(fast_coherent_quiet_contract PROPERTIES TIMEOUT 60)
add_executable(test_fast_coherent_quiet_schedule_contract
  tests/test_fast_coherent_quiet_schedule_contract.cpp)
target_include_directories(test_fast_coherent_quiet_schedule_contract PRIVATE src)
target_link_libraries(test_fast_coherent_quiet_schedule_contract PRIVATE datapump)
add_test(NAME fast_coherent_quiet_schedule_contract COMMAND test_fast_coherent_quiet_schedule_contract)
add_executable(test_fast_loopback_budget_contract
  tests/test_fast_loopback_budget_contract.cpp)
target_link_libraries(test_fast_loopback_budget_contract PRIVATE datapump_fast datapump)
add_test(NAME fast_loopback_budget_contract COMMAND test_fast_loopback_budget_contract)
add_executable(test_fast_source_bootstrap_contract tests/test_fast_source_bootstrap_contract.cpp)
target_link_libraries(test_fast_source_bootstrap_contract PRIVATE datapump_fast datapump)
add_test(NAME fast_source_bootstrap_contract COMMAND test_fast_source_bootstrap_contract)
add_executable(test_fast_ssb_marker_contract tests/test_fast_ssb_marker_contract.cpp)
target_link_libraries(test_fast_ssb_marker_contract PRIVATE datapump_fast datapump)
target_include_directories(test_fast_ssb_marker_contract PRIVATE src)
add_test(NAME fast_ssb_marker_contract COMMAND test_fast_ssb_marker_contract)
add_executable(test_fast_quiet_continuation_contract tests/test_fast_quiet_continuation_contract.cpp)
target_link_libraries(test_fast_quiet_continuation_contract PRIVATE datapump_fast datapump)
target_include_directories(test_fast_quiet_continuation_contract PRIVATE src)
add_test(NAME fast_quiet_continuation_contract COMMAND test_fast_quiet_continuation_contract)
add_test(NAME fast_quiet_continuation_echo_rejected COMMAND test_fast_quiet_continuation_contract --diffuse-echo)
add_test(NAME fast_quiet_continuation_wide_declaration COMMAND test_fast_quiet_continuation_contract --diffuse-echo-wide-declaration)
add_executable(test_fast_work_pool_contract
  tests/test_fast_work_pool_contract.cpp)
target_link_libraries(test_fast_work_pool_contract PRIVATE datapump)
target_include_directories(test_fast_work_pool_contract PRIVATE src)
add_test(NAME fast_work_pool_contract COMMAND test_fast_work_pool_contract)
add_executable(test_fast_parallel_fsk tests/test_fast_parallel_fsk.cpp)
target_include_directories(test_fast_parallel_fsk PRIVATE src)
target_link_libraries(test_fast_parallel_fsk PRIVATE datapump_fast datapump)
add_test(NAME fast_parallel_fsk COMMAND test_fast_parallel_fsk)
add_test(NAME fast_parallel_fsk_bulk_nonce COMMAND test_fast_parallel_fsk --bulk-nonce)
add_test(NAME fast_parallel_fsk_acoustic_onset COMMAND test_fast_parallel_fsk --acoustic-onset-transient)
add_test(NAME fast_parallel_fsk_preamble_reserve COMMAND test_fast_parallel_fsk --preamble-reserve)
add_test(NAME fast_parallel_fsk_aurora_notch COMMAND test_fast_parallel_fsk --aurora nominal 11.9888)
add_test(NAME fast_parallel_fsk_aurora_holdout COMMAND test_fast_parallel_fsk --aurora holdout 10.608139)
set_tests_properties(fast_parallel_fsk fast_parallel_fsk_bulk_nonce fast_parallel_fsk_acoustic_onset
  fast_parallel_fsk_preamble_reserve fast_parallel_fsk_aurora_notch fast_parallel_fsk_aurora_holdout PROPERTIES TIMEOUT 90)
foreach(geometry IN ITEMS severe moderate clustered)
  add_test(NAME fast_parallel_fsk_diversity_${geometry}
    COMMAND test_fast_parallel_fsk --diversity ${geometry} 0.55)
  set_tests_properties(fast_parallel_fsk_diversity_${geometry} PROPERTIES TIMEOUT 120)
endforeach()
add_test(NAME fast_parallel_fsk_diversity_physical COMMAND test_fast_parallel_fsk --diversity-physical)
set_tests_properties(fast_parallel_fsk_diversity_physical PROPERTIES TIMEOUT 120)
add_test(NAME fast_parallel_fsk_reference_recovery COMMAND test_fast_parallel_fsk --reference-recovery)
add_test(NAME fast_parallel_fsk_cold_start COMMAND test_fast_parallel_fsk --cold-start)
set_tests_properties(fast_parallel_fsk_reference_recovery fast_parallel_fsk_cold_start PROPERTIES TIMEOUT 180)
add_test(NAME fast_parallel_fsk_single_physical COMMAND test_fast_parallel_fsk --single-physical)
add_test(NAME fast_parallel_fsk_bank_physical COMMAND test_fast_parallel_fsk --bank-physical)
set_tests_properties(fast_parallel_fsk_single_physical PROPERTIES TIMEOUT 240)
set_tests_properties(fast_parallel_fsk_bank_physical PROPERTIES TIMEOUT 120)

add_executable(test_fast_single_fsk tests/test_fast_single_fsk.cpp)
target_include_directories(test_fast_single_fsk PRIVATE src)
target_link_libraries(test_fast_single_fsk PRIVATE datapump_fast datapump)
add_test(NAME fast_single_fsk COMMAND test_fast_single_fsk)
set_tests_properties(fast_single_fsk PROPERTIES TIMEOUT 90)
