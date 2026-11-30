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
  add_fast_appraisal(test_fast_coherent_clock_interval fast_coherent_clock_interval)
  add_fast_appraisal(test_fast_resampler_certificate fast_resampler_certificate datapump)

  foreach(probe
      clean_timing_contract coherent_clock_generalized coherent_quiet_contract
      coherent_quiet_scalar_probe coherent_quiet_weak_contract fsk_clock_raw
      fsk_compatibility fsk_noise_episode_contract fsk_off_support
      fsk_off_timing_bound fsk_quiet_threshold fsk_timing_interval
      fsk_timing_model_bound fsk_timing_reserve local_fir_frequency_cell)
    add_fast_appraisal(test_fast_${probe} fast_${probe} datapump_fast datapump)
  endforeach()
  add_fast_appraisal(fast_fsk_off_pool_bound fast_fsk_off_pool_bound datapump_fast datapump)
  # These probes pass C++ int arguments to the Fortran LAPACK interface.
  if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.22)
    set(BLA_SIZEOF_INTEGER 4)
    find_package(LAPACK QUIET)
  endif()
  if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.22 AND LAPACK_FOUND AND TARGET LAPACK::LAPACK)
    add_fast_appraisal(fast_quiet_joint_rank fast_quiet_joint_rank datapump_fast datapump LAPACK::LAPACK)
    add_fast_appraisal(fast_weak_direction_body fast_weak_direction_body datapump_fast datapump LAPACK::LAPACK)
  else()
    message(STATUS "Fast quiet-rank and weak-direction calculators require CMake 3.22 and 32-bit integer LAPACK")
  endif()
  add_fast_appraisal(fast_ssb_session_quiet_diagnostic fast_ssb_session_quiet_diagnostic
    datapump_fast datapump)
  target_include_directories(fast_ssb_session_quiet_diagnostic PRIVATE "${PROJECT_SOURCE_DIR}/tests")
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
    target_compile_options(test_fast_local_fir_frequency_cell PRIVATE -Wno-subobject-linkage)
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
