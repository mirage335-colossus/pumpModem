# Maintained Fast contracts exercised by the normal test group.
add_executable(test_fast_configuration_contract
  tests/test_fast_configuration_contract.cpp)
target_link_libraries(test_fast_configuration_contract PRIVATE datapump_fast datapump)
target_include_directories(test_fast_configuration_contract PRIVATE src)
add_test(NAME fast_configuration_admission COMMAND test_fast_configuration_contract --admission-only)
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
add_executable(test_fast_fsk_acquisition_prefix_contract
  tests/test_fast_fsk_acquisition_prefix_contract.cpp)
target_include_directories(test_fast_fsk_acquisition_prefix_contract PRIVATE src)
target_link_libraries(test_fast_fsk_acquisition_prefix_contract PRIVATE datapump_fast datapump)
add_test(NAME fast_fsk_acquisition_prefix_contract COMMAND test_fast_fsk_acquisition_prefix_contract)
set_tests_properties(fast_fsk_acquisition_prefix_contract PROPERTIES TIMEOUT 120)
add_executable(test_fast_fsk_timing_word_contract
  tests/test_fast_fsk_timing_word_contract.cpp)
target_include_directories(test_fast_fsk_timing_word_contract PRIVATE src)
target_link_libraries(test_fast_fsk_timing_word_contract PRIVATE datapump_fast datapump)
add_test(NAME fast_fsk_timing_word_contract COMMAND test_fast_fsk_timing_word_contract)
add_executable(test_fast_fsk_energy_prefix
  tests/test_fast_fsk_energy_prefix.cpp)
target_include_directories(test_fast_fsk_energy_prefix PRIVATE include src)
target_link_libraries(test_fast_fsk_energy_prefix PRIVATE Threads::Threads)
add_test(NAME fast_fsk_energy_prefix COMMAND test_fast_fsk_energy_prefix)
add_executable(test_fast_resampler_halo
  tests/test_fast_resampler_halo.cpp)
target_link_libraries(test_fast_resampler_halo PRIVATE datapump)
add_test(NAME fast_resampler_halo COMMAND test_fast_resampler_halo)
add_executable(test_fast_fsk_modem_contract
  tests/test_fast_fsk_modem_contract.cpp)
target_include_directories(test_fast_fsk_modem_contract PRIVATE src)
target_link_libraries(test_fast_fsk_modem_contract PRIVATE datapump_fast datapump)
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
set_tests_properties(fast_fsk_acoustic_weak_echo_4 fast_fsk_acoustic_weak_echo_2 fast_fsk_acoustic_room_4
  fast_fsk_acoustic_broadband_postamble
  fast_fsk_acoustic_weak_echo_10ms fast_fsk_acoustic_late_echo_4 fast_fsk_acoustic_direct_reference
  fast_fsk_acoustic_short_direct_reference fast_fsk_acoustic_short_live_16ms_echo_4
  fast_fsk_acoustic_short_live_16ms_band_4 fast_fsk_acoustic_short_live_16ms_terminal_fade_4
  fast_fsk_acoustic_short_live_16ms_long_terminal_fade_4 fast_fsk_acoustic_short_live_16ms_common_gain_step_4
  fast_fsk_acoustic_short_terminal_active_44100 fast_fsk_acoustic_short_terminal_active_48000
  fast_fsk_acoustic_short_cold_16ms_echo_7ms_negative_4 fast_fsk_acoustic_short_clock_holdover_2
  fast_fsk_acoustic_short_clock_holdover_4
  PROPERTIES TIMEOUT 120)
add_executable(test_fast_fsk_codec_contract
  tests/test_fast_fsk_codec_contract.cpp)
target_include_directories(test_fast_fsk_codec_contract PRIVATE src)
target_link_libraries(test_fast_fsk_codec_contract PRIVATE datapump_fast datapump)
add_test(NAME fast_fsk_codec_contract COMMAND test_fast_fsk_codec_contract)
add_test(NAME fast_fsk_binary_codec_contract COMMAND test_fast_fsk_codec_contract --mode=1)
set_tests_properties(fast_fsk_codec_contract fast_fsk_binary_codec_contract PROPERTIES TIMEOUT 190)
add_executable(test_fast_fsk_wave_format_contract
  tests/test_fast_fsk_wave_format_contract.cpp)
target_link_libraries(test_fast_fsk_wave_format_contract PRIVATE datapump_fast datapump)
add_test(NAME fast_fsk_wave_format_contract COMMAND test_fast_fsk_wave_format_contract)
add_executable(test_fast_fsk_timing_contract
  tests/test_fast_fsk_timing_contract.cpp)
target_include_directories(test_fast_fsk_timing_contract PRIVATE src)
target_link_libraries(test_fast_fsk_timing_contract PRIVATE datapump_fast datapump)
add_test(NAME fast_fsk_timing_contract COMMAND test_fast_fsk_timing_contract)
set_tests_properties(fast_fsk_timing_contract PROPERTIES TIMEOUT 60)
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
