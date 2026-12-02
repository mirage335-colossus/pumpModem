# The appraisal launcher injects this file into the canonical native build.
enable_testing()

function(add_fast_appraisal target source)
  add_executable(${target} EXCLUDE_FROM_ALL
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../${source}.cpp")
  target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/src")
  if(ARGN)
    target_link_libraries(${target} PRIVATE ${ARGN})
  endif()
endfunction()

function(register_fast_appraisals)
  # Numerical models used to reproduce the accompanying research. Native
  # modem and application targets never link these components.
  add_library(datapump_fast_research_math STATIC EXCLUDE_FROM_ALL
    "${PROJECT_SOURCE_DIR}/src/fast/ssb_channel_model.cpp"
    "${PROJECT_SOURCE_DIR}/src/fast/ssb_folded_preamble.cpp"
    "${PROJECT_SOURCE_DIR}/src/fast/ssb_frontend.cpp"
    "${PROJECT_SOURCE_DIR}/src/fast/ssb_local_fir.cpp"
    "${PROJECT_SOURCE_DIR}/src/fast/ssb_pulse.cpp")
  target_include_directories(datapump_fast_research_math PRIVATE "${PROJECT_SOURCE_DIR}/src")
  target_link_libraries(datapump_fast_research_math PRIVATE datapump_fast datapump_fft datapump)

  add_fast_appraisal(test_fast_coherent_clock_interval fast_coherent_clock_interval)
  add_fast_appraisal(test_fast_resampler_certificate fast_resampler_certificate datapump)
  add_fast_appraisal(fast_split_likelihood_confidence fast_split_likelihood_confidence datapump_fast datapump)
  add_fast_appraisal(fast_bank_likelihood_observations fast_bank_likelihood_observations)
  add_fast_appraisal(fast_terminal_absence_energy fast_terminal_absence_energy datapump_fft)
  target_include_directories(fast_terminal_absence_energy PRIVATE "${PROJECT_SOURCE_DIR}/include")
  add_test(NAME fast_split_likelihood_confidence COMMAND fast_split_likelihood_confidence)
  set_tests_properties(fast_split_likelihood_confidence PROPERTIES LABELS fast_appraisal TIMEOUT 30)

  foreach(probe
      clean_timing_contract coherent_clock_generalized coherent_quiet_contract
      coherent_quiet_scalar_probe coherent_quiet_weak_contract fsk_clock_raw
      fsk_compatibility fsk_noise_episode_contract fsk_off_support
      fsk_off_timing_bound fsk_quiet_threshold fsk_timing_interval
      fsk_timing_model_bound fsk_timing_reserve local_fir_frequency_cell)
    add_fast_appraisal(test_fast_${probe} fast_${probe} datapump_fast datapump)
  endforeach()
  target_link_libraries(test_fast_clean_timing_contract PRIVATE datapump_fast_research_math)
  target_link_libraries(test_fast_local_fir_frequency_cell PRIVATE datapump_fast_research_math)
  foreach(probe ssb_folded_preamble ssb_frontend ssb_frontend_covariance
      projection_dual_contract quiet_component_qr)
    add_executable(test_fast_${probe} EXCLUDE_FROM_ALL
      "${PROJECT_SOURCE_DIR}/tests/test_fast_${probe}.cpp")
    target_include_directories(test_fast_${probe} PRIVATE "${PROJECT_SOURCE_DIR}/src")
    target_link_libraries(test_fast_${probe} PRIVATE datapump_fast_research_math datapump_fast datapump)
    add_test(NAME fast_${probe} COMMAND test_fast_${probe})
    set_tests_properties(fast_${probe} PROPERTIES LABELS fast_appraisal)
  endforeach()
  add_fast_appraisal(fast_fsk_off_pool_bound fast_fsk_off_pool_bound datapump_fast datapump)
  # These probes pass C++ int arguments to the Fortran LAPACK interface.
  if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.22)
    set(BLA_SIZEOF_INTEGER 4)
    find_package(LAPACK QUIET)
  endif()
  if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.22 AND LAPACK_FOUND AND TARGET LAPACK::LAPACK)
    add_fast_appraisal(fast_quiet_joint_rank fast_quiet_joint_rank datapump_fast_research_math datapump_fast datapump LAPACK::LAPACK)
    add_fast_appraisal(fast_weak_direction_body fast_weak_direction_body datapump_fast_research_math datapump_fast datapump LAPACK::LAPACK)
  else()
    message(STATUS "Fast quiet-rank and weak-direction calculators require CMake 3.22 and 32-bit integer LAPACK")
  endif()
  add_fast_appraisal(test_fast_cable_cancel_order_contract fast_cable_cancel_order_contract
    datapump_fast datapump)
  target_sources(test_fast_cable_cancel_order_contract PRIVATE
    "${PROJECT_SOURCE_DIR}/src/audio_policy.cpp" "${PROJECT_SOURCE_DIR}/src/audio_entropy.cpp")

  foreach(probe coherent_clock_interval coherent_clock_generalized coherent_quiet_weak_contract)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
      target_compile_options(test_fast_${probe} PRIVATE -fno-fast-math -ffp-contract=off)
    elseif(MSVC)
      target_compile_options(test_fast_${probe} PRIVATE /fp:strict)
    endif()
  endforeach()
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(test_fast_fsk_clock_raw PRIVATE -Wno-subobject-linkage)
    foreach(probe local_fir_frequency_cell projection_dual_contract quiet_component_qr)
      target_compile_options(test_fast_${probe} PRIVATE -Wno-subobject-linkage)
    endforeach()
  endif()

  # Former CTest appraisal cases can still be selected in this explicit build.
  # The experiment drivers and compatibility sweep use their own arguments.
  foreach(probe clean_timing_contract coherent_clock_interval fsk_quiet_threshold
      fsk_timing_interval local_fir_frequency_cell resampler_certificate)
    add_test(NAME fast_${probe} COMMAND test_fast_${probe})
    set_tests_properties(fast_${probe} PROPERTIES LABELS fast_appraisal)
  endforeach()
  set_tests_properties(fast_clean_timing_contract PROPERTIES TIMEOUT 180)
  set_tests_properties(fast_coherent_clock_interval fast_fsk_quiet_threshold PROPERTIES TIMEOUT 30)
  set_tests_properties(fast_local_fir_frequency_cell fast_resampler_certificate PROPERTIES TIMEOUT 60)
endfunction()

cmake_language(DEFER CALL register_fast_appraisals)
