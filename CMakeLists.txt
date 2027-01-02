cmake_minimum_required(VERSION 3.21)
option(DATAPUMP_BUILD_WASM "Build the socket-free browser WebAssembly application" OFF)
set(_datapump_native_default ON)
if(DATAPUMP_BUILD_WASM)
  set(_datapump_native_default OFF)
endif()
option(DATAPUMP_BUILD_CLI "Build the native command-line application" ${_datapump_native_default})
option(DATAPUMP_BUILD_GUI "Build the native C++ desktop application" ${_datapump_native_default})
option(DATAPUMP_BUILD_TUI "Build the independent terminal application" OFF)
option(DATAPUMP_BUILD_FB "Build the independent software framebuffer SDL application" OFF)
option(DATAPUMP_BUILD_FRAMEBUFFER_LIBRARY "Build the embeddable framebuffer library without an SDL host" OFF)
set(DATAPUMP_TUI_BACKEND "auto" CACHE STRING "Terminal adapter (auto, ncurses or winconsole)")
set_property(CACHE DATAPUMP_TUI_BACKEND PROPERTY STRINGS auto ncurses winconsole)
set(DATAPUMP_FB_HOST "sdl" CACHE STRING "Framebuffer application host (sdl)")
set_property(CACHE DATAPUMP_FB_HOST PROPERTY STRINGS sdl)
set(DATAPUMP_GUI_BACKEND "fltk" CACHE STRING "Single GUI backend to compile (fltk or rev)")
set_property(CACHE DATAPUMP_GUI_BACKEND PROPERTY STRINGS fltk rev)
option(DATAPUMP_PORTABLE "Install a relocatable bundle with native dependencies" ON)
option(DATAPUMP_SANITIZERS "Enable address and undefined behavior sanitizers" OFF)
option(DATAPUMP_TEST_NATIVE_GUI "Register GUI conformance tests requiring a private display" OFF)
if(DATAPUMP_PORTABLE)
  set(OPENSSL_USE_STATIC_LIBS TRUE CACHE BOOL "Link OpenSSL statically")
  set(OPENSSL_MSVC_STATIC_RT TRUE CACHE BOOL "Use OpenSSL built for the static MSVC runtime")
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING "MSVC runtime")
endif()
project(DataPump VERSION 1.0.0 LANGUAGES C CXX)
# Resolve the worker for the target OS after CMake has loaded its toolchain.
set(_datapump_worker_default OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND DATAPUMP_PORTABLE AND DATAPUMP_BUILD_GUI AND NOT DATAPUMP_BUILD_WASM)
  set(_datapump_worker_default ON)
endif()
option(DATAPUMP_BUILD_WEB_WORKER "Build the socket-free inherited-pipe application worker" ${_datapump_worker_default})
# CMake and distribution metadata require a numeric version. Keep the public
# application/release identity separate so its leading zeros and underscore remain.
set(DATAPUMP_VERSION "001_00")
include(cmake/BuildDependencies.cmake)
include(cmake/SdkBuild.cmake)
include(cmake/WasmBuild.cmake)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
  add_compile_options(/utf-8)
endif()
find_package(OpenSSL 3.0 REQUIRED COMPONENTS Crypto)
add_library(datapump_native_offline STATIC src/native_offline.cpp)
target_include_directories(datapump_native_offline PUBLIC include)
add_custom_target(datapump_native_offline_source
  COMMAND "${CMAKE_COMMAND}" "-DROOT=${CMAKE_CURRENT_SOURCE_DIR}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/NativeOffline.cmake"
  COMMENT "Checking native offline source boundary" VERBATIM)
add_dependencies(datapump_native_offline datapump_native_offline_source)
include(cmake/FastSignatureBackends.cmake)
# Shared full-rate transmission output, also used by host/WASM providers and
# offline audio rendering. It has no receiver or native-device dependency.
add_library(datapump_background_noise STATIC src/background_noise.cpp src/audio_output.cpp)
target_include_directories(datapump_background_noise PUBLIC include)
target_link_libraries(datapump_background_noise PUBLIC OpenSSL::Crypto)
if(DATAPUMP_SANITIZERS AND NOT MSVC)
  target_compile_options(datapump_background_noise PUBLIC -O1 -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(datapump_background_noise PUBLIC -fsanitize=address,undefined)
endif()
if(NOT DATAPUMP_BUILD_WASM)
  find_package(Threads REQUIRED)
else()
  # Cooperative fibers run in one Worker; never enable Emscripten pthreads.
  add_library(Threads::Threads INTERFACE IMPORTED)
endif()
include(cmake/VendoredLzma.cmake)
# Shared transport, security, audio utilities and the retained GUI boundary.
# The retired single-carrier DSP is deliberately absent from this target.
add_library(datapump
  src/crypto.cpp src/serpent.cpp src/stream_codec.cpp
  src/execution_resources.cpp
  src/attachment.cpp src/compression_short.cpp src/compression_lzma.cpp
  src/modem.cpp src/runtime.cpp src/resampler.cpp src/qr.cpp
  src/tuning.cpp src/tuning_presets.cpp third_party/qrcodegen/qrcodegen.cpp)
# Preserve the existing numerical policy of the surviving shared/Fast/Legacy code.
if(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
  if(CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    target_compile_options(datapump PUBLIC "$<$<COMPILE_LANGUAGE:CXX>:/clang:-ffp-contract=off>" "$<$<COMPILE_LANGUAGE:CXX>:/clang:-fno-fast-math>")
  else()
    target_compile_options(datapump PUBLIC "$<$<COMPILE_LANGUAGE:CXX>:-ffp-contract=off>" "$<$<COMPILE_LANGUAGE:CXX>:-fno-fast-math>")
  endif()
endif()
target_include_directories(datapump PUBLIC include)
target_include_directories(datapump PRIVATE third_party/qrcodegen)
target_include_directories(datapump PRIVATE third_party/xz/src/liblzma/api)
target_link_libraries(datapump PUBLIC OpenSSL::Crypto Threads::Threads datapump_background_noise)
if(WIN32)
  target_link_libraries(datapump PUBLIC bcrypt)
endif()
target_link_libraries(datapump PRIVATE liblzma)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  # Optional diagnostics must not add a transport/platform requirement.
  include(CheckSymbolExists)
  check_symbol_exists(timer_create "time.h" DATAPUMP_HAVE_LIBC_TIMER_CREATE)
  if(NOT DATAPUMP_HAVE_LIBC_TIMER_CREATE)
    find_library(DATAPUMP_CPU_TIMER_LIBRARY rt)
    if(DATAPUMP_CPU_TIMER_LIBRARY)
      target_link_libraries(datapump PRIVATE ${DATAPUMP_CPU_TIMER_LIBRARY})
    else()
      target_compile_definitions(datapump PUBLIC DATAPUMP_DISABLE_CPU_SAMPLER=1)
    endif()
  endif()
endif()
include(cmake/StaticCxxRuntime.cmake)
datapump_link_static_cxx_runtime(datapump PUBLIC)
if(DATAPUMP_BUILD_WASM)
  target_sources(datapump PRIVATE src/execution_fibers.cpp)
  target_compile_definitions(datapump PUBLIC DATAPUMP_EXECUTION_FIBERS=1)
else()
  target_sources(datapump PRIVATE src/execution.cpp src/virtual_radio/audio.cpp)
  # Platform audio is selected only at a native composition boundary. The
  # common modem/application and the pipe/Wasm targets cannot pull it in.
  add_library(datapump_audio_native OBJECT EXCLUDE_FROM_ALL src/audio.cpp src/audio_policy.cpp src/audio_entropy.cpp)
  if(WIN32)
    target_sources(datapump_audio_native PRIVATE src/audio_entropy_process_win.cpp)
  else()
    target_sources(datapump_audio_native PRIVATE src/audio_entropy_process.cpp)
  endif()
  target_compile_definitions(datapump_audio_native PRIVATE DATAPUMP_AUDIO_ENTROPY_ENABLED=1 DATAPUMP_AUDIO_ENTROPY_PROCESS=1)
  target_link_libraries(datapump_audio_native PRIVATE datapump ${CMAKE_DL_LIBS})
  if(WIN32)
    target_compile_definitions(datapump_audio_native PRIVATE DATAPUMP_WINDOWS_WASAPI=1)
    target_link_libraries(datapump_audio_native PRIVATE winmm ole32 uuid)
    target_link_libraries(datapump PRIVATE advapi32)
  endif()
  # A fresh device open may block in a native driver even after cancellation.
  # Keep that work in a separate, terminable process.  Compile its audio
  # provider without the parent broker so the helper cannot spawn itself.
  add_executable(datapump-audio-entropy EXCLUDE_FROM_ALL
    src/audio_entropy_helper.cpp src/audio.cpp src/audio_policy.cpp)
  target_link_libraries(datapump-audio-entropy PRIVATE datapump datapump_native_offline ${CMAKE_DL_LIBS})
  if(WIN32)
    target_compile_definitions(datapump-audio-entropy PRIVATE DATAPUMP_WINDOWS_WASAPI=1)
    target_link_libraries(datapump-audio-entropy PRIVATE winmm ole32 uuid)
  endif()
endif()
if(MSVC)
  target_compile_options(datapump PRIVATE /W4 /permissive-)
else()
  target_compile_options(datapump PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  if(DATAPUMP_SANITIZERS)
    # Keep instrumented DSP practical in Debug without changing its -g flags
    # or assertions. PUBLIC also covers the CLI, GUI and linked test targets.
    target_compile_options(datapump PUBLIC -O1 -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(datapump PUBLIC -fsanitize=address,undefined)
  endif()
endif()
if(NOT MSVC)
  # Preserve the pinned upstream QR source; project-only conversion warnings
  # do not imply a requirement to modify vendored, independently tested code.
  set_source_files_properties(third_party/qrcodegen/qrcodegen.cpp PROPERTIES COMPILE_OPTIONS "-Wno-conversion")
endif()
# Independent Legacy codecs, key formats and trust graph. The raw level-I
# primitive, Reed-Solomon arithmetic and audio API are shared facilities.
include(cmake/LegacyFT.cmake)
add_library(datapump_legacy STATIC EXCLUDE_FROM_ALL src/legacy/modem.cpp src/legacy/psk.cpp
  src/legacy/olivia.cpp src/legacy/session.cpp src/legacy/morse.cpp src/legacy/sos.cpp src/legacy/ftx.cpp src/legacy/ftx_search.cpp src/legacy/ft4_recovery.cpp
  src/legacy/auth.cpp src/legacy/fec.cpp src/legacy/browser.cpp src/legacy/monitor.cpp
  src/legacy/duration.cpp src/legacy/frequencies.cpp src/legacy/practice.cpp
  src/legacy/tones.cpp src/legacy/lowfer.cpp src/legacy/ticks.cpp src/legacy/clock.cpp
  src/legacy/wwv.cpp src/legacy/lf_time.cpp src/legacy/bpc.cpp src/legacy/als.cpp
  src/legacy/wwvb_phase.cpp src/legacy/wwvb_extended.cpp src/legacy/dcf_phase.cpp src/legacy/bpl.cpp
  src/legacy/rbu.cpp src/legacy/pcsk.cpp src/legacy/wspr.cpp src/legacy/opera.cpp)
target_include_directories(datapump_legacy PUBLIC include)
target_link_libraries(datapump_legacy PRIVATE datapump datapump_legacy_sqi datapump_legacy_ftx)
add_custom_target(datapump_legacy_boundary
  COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_CURRENT_SOURCE_DIR}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/legacy_boundary.cmake
  COMMENT "Checking Legacy modem isolation" VERBATIM)
add_dependencies(datapump_legacy datapump_legacy_boundary)
if(MSVC)
  target_compile_options(datapump_legacy PRIVATE /W4 /permissive-)
else()
  target_compile_options(datapump_legacy PRIVATE -Wall -Wextra -Wpedantic)
endif()
if(DATAPUMP_BUILD_CLI)
  add_executable(pump src/main.cpp)
  target_link_libraries(pump PRIVATE datapump datapump_native_offline)
endif()
# Shared numerical primitive with no dependency on either modem receiver.
add_library(datapump_fft STATIC src/search_fft.cpp)
target_link_libraries(datapump_fft PRIVATE datapump)
add_library(datapump_fast STATIC src/fast/profile.cpp src/fast/preset.cpp src/fast/codec.cpp src/fast/compression.cpp src/fast/attachment.cpp
  src/fast/amateur_key.cpp src/fast/signing_keyfile.cpp src/fast/line_code.cpp src/fast/sync_keystream.cpp
  src/fast/tape_mark.cpp src/fast/tape_mark_fsk.cpp src/fast/tape_mark_ofdm.cpp src/fast/tape_mark_single_carrier.cpp
  src/fast/modem.cpp src/fast/acoustic_ofdm.cpp src/fast/simulation.cpp src/fast/session.cpp src/fast/file_transfer.cpp src/fast/telemetry.cpp src/fast/ldpc.cpp
  src/fast/fsk_schedule.cpp src/fast/fsk_transmitter.cpp src/fast/fsk_compatibility.cpp src/fast/fsk_receiver.cpp
  src/fast/fsk_parallel_transmitter.cpp src/fast/fsk_parallel_receiver.cpp
  src/fast/fsk_active_word.cpp src/fast/fsk_active_data.cpp
  src/fast/fsk_active_acquisition.cpp src/fast/fsk_active_startup.cpp src/fast/fsk_active_servo.cpp
  src/fast/fsk_active_stream.cpp
  src/fast/fsk_active_receiver.cpp
  src/fast/fsk_quiet_threshold.cpp src/fast/fsk_timing_interval.cpp src/fast/fsk_timing_word.cpp
  src/fast/coherent_quiet.cpp src/fast/coherent_quiet_curve.cpp
  src/fast/coherent_quiet_observer.cpp
  src/fast/receive_pcm_queue.cpp src/fast/cable_loopback.cpp
  src/fast/ssb_inverse.cpp src/fast/ssb_quiet.cpp
  src/fast/ssb_carrier.cpp src/fast/ssb_ofdm_carrier.cpp src/fast/ssb_fsk_carrier.cpp src/fast/ssb_qam_carrier.cpp
  src/fast/ssb_receiver.cpp)
target_include_directories(datapump_fast PUBLIC include)
target_include_directories(datapump_fast PRIVATE src third_party/xz/src/liblzma/api)
# Crypto, GF(256), FFT and hardware primitives cross this boundary.
# The boundary check below keeps Fast independent of other modem engines.
target_link_libraries(datapump_fast PRIVATE datapump datapump_fft liblzma datapump_fast_signatures)
add_custom_target(datapump_fast_boundary
  COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_CURRENT_SOURCE_DIR}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/fast_boundary.cmake
  COMMENT "Checking Fast modem DSP isolation" VERBATIM)
add_dependencies(datapump_fast datapump_fast_boundary)
if(DATAPUMP_BUILD_CLI)
  target_sources(pump PRIVATE src/fast/cli.cpp)
  target_link_libraries(pump PRIVATE datapump_fast)
endif()
if(MSVC)
  target_compile_options(datapump_fast PRIVATE /W4 /permissive-)
else()
  target_compile_options(datapump_fast PRIVATE -Wall -Wextra -Wpedantic)
endif()
set(datapump_executables)
set(DATAPUMP_INSTALL_AUDIO_HELPER OFF)
if(NOT DATAPUMP_BUILD_WASM AND (DATAPUMP_BUILD_CLI OR DATAPUMP_BUILD_GUI OR
    DATAPUMP_BUILD_TUI OR DATAPUMP_BUILD_FB OR DATAPUMP_BUILD_FRAMEBUFFER_LIBRARY))
  set(DATAPUMP_INSTALL_AUDIO_HELPER ON)
  list(APPEND datapump_executables datapump-audio-entropy)
endif()
if(DATAPUMP_BUILD_CLI)
  target_compile_definitions(pump PRIVATE DATAPUMP_VERSION="${DATAPUMP_VERSION}")
  if(MSVC)
    target_link_options(pump PRIVATE "/MANIFEST:EMBED" "/MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/src/pump.manifest")
  endif()
  list(APPEND datapump_executables pump)
endif()
# The independent download script and the app use the same offline codec.
add_library(datapump_orbital_files STATIC EXCLUDE_FROM_ALL
  third_party/sgp4/SGP4.cpp src/satellite/orbit.cpp src/satellite/gp.cpp src/satellite/orbital_files.cpp
  src/satellite/elements.cpp src/satellite/orbit_update.cpp)
target_include_directories(datapump_orbital_files PUBLIC include PRIVATE third_party/sgp4)
add_custom_target(datapump_satellite_offline
  COMMAND "${CMAKE_COMMAND}" "-DROOT=${CMAKE_CURRENT_SOURCE_DIR}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/SatelliteOffline.cmake"
  COMMENT "Checking offline satellite and serial control boundary" VERBATIM)
add_dependencies(datapump_orbital_files datapump_satellite_offline)
if(UNIX AND NOT DATAPUMP_BUILD_WASM AND TARGET pump)
  target_link_libraries(pump PRIVATE datapump_orbital_files)
endif()
include(CTest)
if(DATAPUMP_BUILD_GUI)
  include(cmake/NativeGui.cmake)
  list(APPEND datapump_executables datapump-gui)
endif()
if(NOT DATAPUMP_BUILD_WASM)
  include(cmake/PortableFrontends.cmake)
  if(UNIX AND TARGET datapump_orbital_files)
    add_executable(datapump-orbit-update tools/orbit_update.cpp)
    target_link_libraries(datapump-orbit-update PRIVATE datapump_orbital_files)
    if(DATAPUMP_BUILD_CLI OR DATAPUMP_BUILD_GUI OR DATAPUMP_BUILD_TUI OR DATAPUMP_BUILD_FB)
      list(APPEND datapump_executables datapump-orbit-update)
      install(PROGRAMS update-satellite-predictions.sh DESTINATION bin)
    endif()
  endif()
endif()
# The common Helper waveform and metadata generator is shared with Matrix.
add_library(datapump_helper STATIC src/helper_carrier.cpp src/helper_metadata.cpp)
target_include_directories(datapump_helper PUBLIC include PRIVATE src)
target_link_libraries(datapump_helper PUBLIC datapump)
include(cmake/TriadVulkan.cmake)
add_library(datapump_matrix STATIC EXCLUDE_FROM_ALL
  src/matrix/modem.cpp src/matrix/receiver.cpp src/matrix/interference.cpp src/matrix/mfsk_sections.cpp src/matrix/link_plan.cpp src/matrix/data_observer.cpp
  src/matrix/workspace.cpp src/matrix/coherent.cpp src/matrix/statistical.cpp src/matrix/helper.cpp
  src/matrix/carrier.cpp src/matrix/auxiliary_monitor.cpp
  src/matrix/energy_search.cpp src/matrix/assignment.cpp src/matrix/scoring_vulkan.cpp src/matrix/projection_vulkan.cpp
  src/matrix/coherent_tensor.cpp src/matrix/preview.cpp
  src/matrix/simulation.cpp src/matrix/simulation_vulkan.cpp src/matrix/audio.cpp
  src/matrix/recorded_capture.cpp src/matrix/message.cpp)
target_include_directories(datapump_matrix PUBLIC include PRIVATE src)
target_link_libraries(datapump_matrix PUBLIC datapump PRIVATE datapump_fft datapump_helper)
if(DATAPUMP_TRIAD_VULKAN_ENABLED)
  include(cmake/MatrixVulkan.cmake)
  datapump_enable_vulkan_compute(datapump_matrix DATAPUMP_MATRIX_VULKAN)
  datapump_enable_vulkan_compute(datapump_legacy DATAPUMP_LEGACY_VULKAN)
endif()
set(DATAPUMP_MATRIX_CUDA AUTO CACHE STRING "Build Matrix CUDA Tensor scoring (AUTO, ON or OFF)")
set_property(CACHE DATAPUMP_MATRIX_CUDA PROPERTY STRINGS AUTO ON OFF)
if(NOT DATAPUMP_MATRIX_CUDA MATCHES "^(AUTO|ON|OFF)$")
  message(FATAL_ERROR "DATAPUMP_MATRIX_CUDA must be AUTO, ON or OFF")
endif()
if(NOT DATAPUMP_MATRIX_CUDA STREQUAL "OFF" AND NOT DATAPUMP_BUILD_WASM)
  find_package(CUDAToolkit 12 QUIET)
  if(CUDAToolkit_FOUND)
    target_compile_definitions(datapump_matrix PRIVATE DATAPUMP_MATRIX_CUDA=1)
    target_link_libraries(datapump_matrix PRIVATE CUDA::cudart CUDA::cublas)
    include(CheckLanguage)
    check_language(CUDA)
    if(CMAKE_CUDA_COMPILER)
      enable_language(CUDA)
      # Matrix already exists when it is the first target to enable CUDA.
      # Copy the compiler-detected or user-configured architectures after detection.
      set_property(TARGET datapump_matrix PROPERTY CUDA_ARCHITECTURES "${CMAKE_CUDA_ARCHITECTURES}")
      target_sources(datapump_matrix PRIVATE src/matrix/coherent_cuda_epilogue.cu)
      target_compile_definitions(datapump_matrix PRIVATE DATAPUMP_MATRIX_CUDA_EPILOGUE=1)
      if(TARGET CUDA::cufft)
        target_sources(datapump_matrix PRIVATE src/matrix/projection_cuda.cu)
        target_link_libraries(datapump_matrix PRIVATE CUDA::cufft)
        target_compile_definitions(datapump_matrix PRIVATE DATAPUMP_MATRIX_CUDA_PROJECTION=1)
        if(BUILD_TESTING)
          add_executable(test_matrix_cuda_projection EXCLUDE_FROM_ALL tests/test_matrix_cuda_projection.cpp)
          target_link_libraries(test_matrix_cuda_projection PRIVATE datapump_matrix)
          target_include_directories(test_matrix_cuda_projection PRIVATE src)
        endif()
      endif()
      set_target_properties(datapump_matrix PROPERTIES CUDA_STANDARD 20 CUDA_STANDARD_REQUIRED ON)
      target_compile_options(datapump_matrix PRIVATE $<$<COMPILE_LANGUAGE:CUDA>:--fmad=false>)
    endif()
  elseif(DATAPUMP_MATRIX_CUDA STREQUAL "ON")
    message(FATAL_ERROR "DATAPUMP_MATRIX_CUDA=ON requires CUDA Toolkit 12 or newer")
  endif()
elseif(DATAPUMP_MATRIX_CUDA STREQUAL "ON")
  message(FATAL_ERROR "Matrix CUDA scoring requires a native build")
endif()
if(MSVC)
  target_compile_options(datapump_matrix PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4;/permissive-;/fp:strict>)
else()
  target_compile_options(datapump_matrix PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic>)
endif()
if(BUILD_TESTING)
  add_executable(test_matrix_wire_vectors tests/test_matrix_wire_vectors.cpp)
  target_include_directories(test_matrix_wire_vectors PRIVATE third_party/xz/src/liblzma/api)
  target_link_libraries(test_matrix_wire_vectors PRIVATE datapump_matrix liblzma)
  if(DATAPUMP_BUILD_WASM)
    find_program(DATAPUMP_NODE_EXECUTABLE node HINTS "${DATAPUMP_WASM_SDK_ROOT}/node/bin" REQUIRED NO_DEFAULT_PATH)
    target_link_options(test_matrix_wire_vectors PRIVATE -sENVIRONMENT=node -sMODULARIZE=0
      -sEXPORTED_FUNCTIONS=_main -sASSERTIONS=1)
    set_target_properties(test_matrix_wire_vectors PROPERTIES SUFFIX ".js")
    add_test(NAME matrix_wire_vectors COMMAND "${DATAPUMP_NODE_EXECUTABLE}" "$<TARGET_FILE:test_matrix_wire_vectors>")
    set_tests_properties(matrix_wire_vectors PROPERTIES LABELS web)
  else()
    add_test(NAME matrix_wire_vectors COMMAND test_matrix_wire_vectors)
  endif()
endif()
if(NOT DATAPUMP_BUILD_WASM)
  add_executable(matrix_simulation EXCLUDE_FROM_ALL tools/matrix-simulation.cpp)
  target_link_libraries(matrix_simulation PRIVATE datapump_matrix)
  if(BUILD_TESTING)
    if(DATAPUMP_TRIAD_VULKAN_ENABLED)
      add_executable(test_matrix_vulkan_core EXCLUDE_FROM_ALL tests/test_matrix_vulkan_core.cpp)
      target_link_libraries(test_matrix_vulkan_core PRIVATE datapump_matrix datapump_vulkan
        glslang::glslang glslang::SPIRV glslang::glslang-default-resource-limits)
      add_test(NAME matrix_vulkan_core_plan COMMAND test_matrix_vulkan_core --plan)
      set_tests_properties(matrix_vulkan_core_plan PROPERTIES LABELS "contract;matrix" TIMEOUT 30)
      target_include_directories(test_matrix_vulkan_core PRIVATE src)
      target_include_directories(test_matrix_vulkan_core SYSTEM PRIVATE
        "${_triad_vkfft_root}/vkFFT" "${DATAPUMP_GLSLANG_C_INCLUDE_DIR}" "${DATAPUMP_VULKAN_INCLUDE_DIR}")
      target_compile_definitions(test_matrix_vulkan_core PRIVATE VKFFT_BACKEND=0)
      add_executable(test_matrix_vulkan_coherent EXCLUDE_FROM_ALL tests/test_matrix_vulkan_coherent.cpp)
      target_link_libraries(test_matrix_vulkan_coherent PRIVATE datapump_matrix)
      target_include_directories(test_matrix_vulkan_coherent PRIVATE src)
      add_executable(test_matrix_simulation_vulkan EXCLUDE_FROM_ALL tests/test_matrix_simulation_vulkan.cpp)
      target_link_libraries(test_matrix_simulation_vulkan PRIVATE datapump_matrix)
      target_include_directories(test_matrix_simulation_vulkan PRIVATE src)
      target_include_directories(test_matrix_simulation_vulkan SYSTEM PRIVATE "${DATAPUMP_VULKAN_INCLUDE_DIR}")
      # Only explicit hardware qualification may require a physical adapter.
      if(DATAPUMP_TRIAD_VULKAN_REQUIRE_DEVICE)
        foreach(check matrix_vulkan_core matrix_vulkan_coherent matrix_simulation_vulkan)
          add_test(NAME ${check} COMMAND test_${check})
          set_tests_properties(${check} PROPERTIES LABELS "matrix_gpu" TIMEOUT 180 RUN_SERIAL TRUE)
        endforeach()
      endif()
    endif()
    add_executable(test_matrix_simulation tests/test_matrix_simulation.cpp)
    target_link_libraries(test_matrix_simulation PRIVATE datapump_matrix)
    target_include_directories(test_matrix_simulation PRIVATE src)
    add_test(NAME matrix_simulation COMMAND test_matrix_simulation)
    add_executable(test_matrix_observer tests/test_matrix_observer.cpp)
    target_link_libraries(test_matrix_observer PRIVATE datapump_matrix)
    target_include_directories(test_matrix_observer PRIVATE src)
    add_test(NAME matrix_observer COMMAND test_matrix_observer)
    add_executable(test_matrix_fm_exciter tests/test_matrix_fm_exciter.cpp)
    target_link_libraries(test_matrix_fm_exciter PRIVATE datapump_matrix datapump)
    target_include_directories(test_matrix_fm_exciter PRIVATE src)
    add_test(NAME matrix_fm_exciter COMMAND test_matrix_fm_exciter)
    add_executable(test_matrix_interference tests/test_matrix_interference.cpp)
    target_link_libraries(test_matrix_interference PRIVATE datapump_matrix)
    target_include_directories(test_matrix_interference PRIVATE src)
    add_test(NAME matrix_interference COMMAND test_matrix_interference)
    add_test(NAME matrix_interference_compound COMMAND test_matrix_interference --compound)
    add_test(NAME matrix_interference_passband COMMAND test_matrix_interference --passband)
    add_executable(test_matrix_so131 tests/test_matrix_so131.cpp)
    target_include_directories(test_matrix_so131 PRIVATE src)
    target_link_libraries(test_matrix_so131 PRIVATE datapump_matrix)
    add_test(NAME matrix_so131 COMMAND test_matrix_so131)
    add_executable(test_matrix_satellite_recordings EXCLUDE_FROM_ALL tests/test_matrix_satellite_recordings.cpp)
    target_include_directories(test_matrix_satellite_recordings PRIVATE src)
    target_link_libraries(test_matrix_satellite_recordings PRIVATE datapump_gui_application datapump_matrix datapump_satellite)
    target_compile_definitions(test_matrix_satellite_recordings PRIVATE
      SATELLITE_ARCHIVE="${CMAKE_CURRENT_SOURCE_DIR}/_ref/satellite/Astra-6.3/measurements"
      AO73_20261231_ARCHIVE="${CMAKE_CURRENT_SOURCE_DIR}/_ref/satellites/AO-73/20261231-1107")
    # Explicit offline field replay only. Neither capture support library
    # belongs to the application or the regular synthetic test suite.
    find_library(DATAPUMP_HF_SNDFILE NAMES sndfile libsndfile.so.1)
    find_library(DATAPUMP_HF_FFTW3 NAMES fftw3 libfftw3.so.3)
    if(DATAPUMP_HF_SNDFILE AND DATAPUMP_HF_FFTW3)
      add_executable(test_matrix_hf_recordings EXCLUDE_FROM_ALL tests/test_matrix_hf_recordings.cpp)
      target_link_libraries(test_matrix_hf_recordings PRIVATE datapump_matrix
        "${DATAPUMP_HF_SNDFILE}" "${DATAPUMP_HF_FFTW3}")
      target_compile_definitions(test_matrix_hf_recordings PRIVATE
        HF_ARCHIVE="${CMAKE_CURRENT_SOURCE_DIR}/_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261228"
        HF_SECTION_ARCHIVE="${CMAKE_CURRENT_SOURCE_DIR}/_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261229")
    endif()
    add_executable(test_matrix_interleave tests/test_matrix_interleave.cpp)
    target_link_libraries(test_matrix_interleave PRIVATE datapump_matrix)
    target_include_directories(test_matrix_interleave PRIVATE src)
    add_test(NAME matrix_interleave COMMAND test_matrix_interleave)
    add_test(NAME matrix_long_interleave COMMAND test_matrix_interleave --long-fades)
    add_test(NAME matrix_late_page COMMAND test_matrix_interleave --late-page)
    add_test(NAME matrix_long_hf_page COMMAND test_matrix_interleave --late-hf)
    add_test(NAME matrix_hf_interleave_census COMMAND test_matrix_wire_vectors --console-interleave-census)
    add_test(NAME matrix_message_fades COMMAND test_matrix_interleave --message-fades)
    if(DATAPUMP_TRIAD_VULKAN_ENABLED AND DATAPUMP_TRIAD_VULKAN_REQUIRE_DEVICE)
      add_test(NAME matrix_interleave_vulkan COMMAND test_matrix_interleave --check-gpu)
      add_test(NAME matrix_live_projection_vulkan COMMAND test_matrix_simulation --rolling-live-gpu)
      set_tests_properties(matrix_interleave_vulkan matrix_live_projection_vulkan
        PROPERTIES LABELS "matrix_gpu" TIMEOUT 180 RUN_SERIAL TRUE)
    endif()
    add_executable(test_matrix_frequency tests/test_matrix_frequency.cpp)
    target_link_libraries(test_matrix_frequency PRIVATE datapump_matrix)
    target_include_directories(test_matrix_frequency PRIVATE src)
    add_test(NAME matrix_frequency COMMAND test_matrix_frequency)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
      add_test(NAME matrix_gpu_unavailable COMMAND test_matrix_simulation --no-accelerator)
      set_tests_properties(matrix_gpu_unavailable PROPERTIES TIMEOUT 30
        ENVIRONMENT "VK_DRIVER_FILES=/nonexistent/icd.json;VK_ICD_FILENAMES=/nonexistent/icd.json;CUDA_VISIBLE_DEVICES=-1")
    endif()
    add_executable(test_matrix_assignment tests/test_matrix_assignment.cpp)
    target_link_libraries(test_matrix_assignment PRIVATE datapump_matrix)
    target_include_directories(test_matrix_assignment PRIVATE src)
    add_test(NAME matrix_assignment COMMAND test_matrix_assignment)
    # The rebalancer test compares wall-clock stalls with useful work.
    # Other full-receiver simulations can mask its injected timings.
    set_tests_properties(matrix_assignment PROPERTIES RUN_SERIAL TRUE)
    add_executable(test_matrix_channel_process tests/test_matrix_channel_process.cpp)
    target_include_directories(test_matrix_channel_process PRIVATE include src)
    if(MSVC)
      target_compile_options(test_matrix_channel_process PRIVATE /fp:strict)
    else()
      target_compile_options(test_matrix_channel_process PRIVATE -ffp-contract=off -fno-fast-math)
    endif()
    add_test(NAME matrix_channel_process COMMAND test_matrix_channel_process)
    set_tests_properties(matrix_channel_process PROPERTIES LABELS contract TIMEOUT 30)
    add_executable(test_matrix_auxiliary tests/test_matrix_auxiliary.cpp)
    target_link_libraries(test_matrix_auxiliary PRIVATE datapump_matrix)
    add_test(NAME matrix_auxiliary COMMAND test_matrix_auxiliary)
    add_executable(test_matrix_capture_replay tests/test_matrix_capture_replay.cpp)
    target_link_libraries(test_matrix_capture_replay PRIVATE datapump_matrix datapump)
    add_test(NAME matrix_capture_replay COMMAND test_matrix_capture_replay)
    set_tests_properties(matrix_capture_replay PROPERTIES LABELS matrix TIMEOUT 60)
    add_executable(test_matrix_recorded_capture tests/test_matrix_recorded_capture.cpp)
    target_link_libraries(test_matrix_recorded_capture PRIVATE datapump_matrix datapump)
    add_test(NAME matrix_recorded_capture COMMAND test_matrix_recorded_capture)
    set_tests_properties(matrix_recorded_capture PROPERTIES LABELS matrix TIMEOUT 30)
    add_executable(test_matrix_audio tests/test_matrix_audio.cpp src/gui/matrix/satellite_link.cpp)
    target_include_directories(test_matrix_audio PRIVATE src)
    target_compile_definitions(test_matrix_audio PRIVATE
      AO73_20261231_ARCHIVE="${CMAKE_CURRENT_SOURCE_DIR}/_ref/satellites/AO-73/20261231-1107")
    target_link_libraries(test_matrix_audio PRIVATE datapump_matrix datapump_satellite)
    add_test(NAME matrix_audio COMMAND test_matrix_audio)
    add_test(NAME matrix_audio_sub9 COMMAND test_matrix_audio --sub9-audio)
    add_test(NAME matrix_satellite_if COMMAND test_matrix_audio --satellite-if)
    add_test(NAME matrix_so50_activation COMMAND test_matrix_audio --so50-activation)
    add_test(NAME matrix_so50_brief_if COMMAND test_matrix_audio --so50-brief-if)
    add_test(NAME matrix_so50_long_if COMMAND test_matrix_audio --so50-long-if)
    add_test(NAME matrix_so50_standard_if COMMAND test_matrix_audio --so50-standard-if)
    set_tests_properties(matrix_so50_activation matrix_so50_brief_if PROPERTIES TIMEOUT 120)
    set_tests_properties(matrix_so50_standard_if PROPERTIES TIMEOUT 120)
    set_tests_properties(matrix_so50_long_if PROPERTIES TIMEOUT 300)
  endif()
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
  target_compile_options(datapump_fft PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off -fno-fast-math)
elseif(MSVC)
  target_compile_options(datapump_fft PRIVATE /fp:strict)
endif()
if(BUILD_TESTING AND NOT DATAPUMP_BUILD_WASM)
  add_executable(test_execution tests/test_execution.cpp)
  target_link_libraries(test_execution PRIVATE datapump)
  add_test(NAME execution COMMAND test_execution)
  set_tests_properties(execution PROPERTIES LABELS "web")
  include(cmake/GuiShared.cmake)
  # Manually invoked, deterministic SO-50 field replay. It has no default
  # fixture path and is deliberately absent from CTest.
  find_library(DATAPUMP_SO50_FFTW3F NAMES fftw3f libfftw3f.so.3)
  if(DATAPUMP_SO50_FFTW3F)
    add_executable(test_so50_replay EXCLUDE_FROM_ALL tests/test_so50_replay.cpp)
    target_sources(test_so50_replay PRIVATE src/gui/matrix/satellite_link.cpp)
    target_include_directories(test_so50_replay PRIVATE src src/gui tests)
    target_link_libraries(test_so50_replay PRIVATE datapump_matrix datapump_satellite datapump "${DATAPUMP_SO50_FFTW3F}")
  endif()
  add_executable(test_speculation tests/test_speculation.c)
  target_include_directories(test_speculation PRIVATE include)
  set_property(TARGET test_speculation PROPERTY INTERPROCEDURAL_OPTIMIZATION FALSE)
  if(CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    target_compile_options(test_speculation PRIVATE -O2 -fno-lto)
    target_link_options(test_speculation PRIVATE -fno-lto)
  endif()
  if(DATAPUMP_SANITIZERS AND NOT MSVC)
    target_compile_options(test_speculation PRIVATE -O1 -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(test_speculation PRIVATE -fsanitize=address,undefined)
  endif()
  add_test(NAME speculation COMMAND test_speculation)
  foreach(component psk olivia session satellite_if simulation morse sos morse_channels browser discovery fec auth ftx ft4_recovery monitor
          duration frequencies practice tones lowfer ticks clock time_activity time_carrier time_recordings frequency_fit time_geography wwv lf_time wwvb_phase wwvb_extended
          dcf_phase bpl bpc als rbu pcsk wspr opera)
    add_executable(test_legacy_${component} tests/test_legacy_${component}.cpp)
    target_link_libraries(test_legacy_${component} PRIVATE datapump_legacy)
    add_test(NAME legacy_${component} COMMAND test_legacy_${component})
  endforeach()
  # Exercise the application's measured audio bridge without coupling modem libraries.
  target_link_libraries(test_legacy_morse_channels PRIVATE datapump_gui_application datapump_fast)
  target_link_libraries(test_legacy_ftx PRIVATE datapump_legacy_ftx)
  target_link_libraries(test_legacy_satellite_if PRIVATE datapump_legacy_ftx)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_test(NAME legacy_ftx_fallback COMMAND test_legacy_ftx --require-fallback)
    set_tests_properties(legacy_ftx_fallback PROPERTIES
      ENVIRONMENT "VK_DRIVER_FILES=/nonexistent/icd.json;VK_ICD_FILENAMES=/nonexistent/icd.json")
  endif()
  add_executable(test_legacy_monitor_native tests/test_legacy_monitor.cpp)
  target_compile_definitions(test_legacy_monitor_native PRIVATE DATAPUMP_LEGACY_MONITOR_NATIVE=1)
  target_link_libraries(test_legacy_monitor_native PRIVATE datapump_legacy)
  add_test(NAME legacy_monitor_native COMMAND test_legacy_monitor_native)
  add_test(NAME legacy_boundary COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_CURRENT_SOURCE_DIR}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/legacy_boundary.cmake)
  add_executable(test_gui_legacy tests/test_gui_legacy.cpp)
  target_link_libraries(test_gui_legacy PRIVATE datapump_gui_application datapump_legacy datapump)
  add_test(NAME gui_legacy COMMAND test_gui_legacy)
  foreach(component plots keys qth world_map stations clock morse_log morse_sim gnss gnss_file ft_catalog ft_footprints ft_motion ft_bearing)
    add_executable(test_gui_legacy_${component} tests/test_gui_legacy_${component}.cpp)
    target_link_libraries(test_gui_legacy_${component} PRIVATE datapump_gui_application datapump_legacy datapump)
    add_test(NAME gui_legacy_${component} COMMAND test_gui_legacy_${component})
    set_tests_properties(gui_legacy_${component} PROPERTIES LABELS "gui")
  endforeach()
  target_link_libraries(test_gui_legacy_ft_catalog PRIVATE datapump_legacy_ftx)
  foreach(component clock clock_evidence clock_receipt multiband exchange passive passive_year relay_maintenance longevity legacy catalog detector cw beacon_track orbit gp orbital_events observed recovery rig usb mixer terrain storage monitor map panel capture live region traffic simulation passes link transfer interruptions station_time planning illumination health scale transceiver fm)
    add_executable(test_satellite_${component} tests/test_satellite_${component}.cpp)
    target_link_libraries(test_satellite_${component} PRIVATE datapump_satellite)
    if(component STREQUAL "panel")
      # Keep the 60 s bound on each independent area. The all-in-one
      # executable is also useful for checking cross-page state in order.
      add_test(NAME satellite_panel COMMAND test_satellite_panel --radio)
      # Each full-pass replay includes all pre-capture openings. Separate
      # manual and Auto passes from the radio, courtesy and GEO checks.
      add_test(NAME satellite_panel_passes COMMAND test_satellite_panel --passes)
      set_tests_properties(satellite_panel satellite_panel_passes PROPERTIES RUN_SERIAL TRUE TIMEOUT 60)
      add_test(NAME satellite_panel_fm COMMAND test_satellite_panel --fm)
      add_test(NAME satellite_panel_maps COMMAND test_satellite_panel --maps)
      add_test(NAME satellite_panel_application COMMAND test_satellite_panel --application)
      set_tests_properties(satellite_panel_fm satellite_panel_maps satellite_panel_application PROPERTIES TIMEOUT 60)
      set_tests_properties(satellite_panel_application PROPERTIES RUN_SERIAL TRUE)
    else()
      add_test(NAME satellite_${component} COMMAND test_satellite_${component})
    endif()
    set_tests_properties(satellite_${component} PROPERTIES TIMEOUT 60)
  endforeach()
  if(UNIX)
    find_program(DATAPUMP_BASH bash)
    if(DATAPUMP_BASH)
      set(updater_apps)
      foreach(app IN ITEMS datapump-gui pump)
        if(TARGET ${app})
          list(APPEND updater_apps "$<TARGET_FILE:${app}>")
        endif()
      endforeach()
      add_test(NAME satellite_updater COMMAND "${DATAPUMP_BASH}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_satellite_updater.sh" $<TARGET_FILE:test_satellite_storage>
        $<TARGET_FILE:datapump-orbit-update> ${updater_apps})
      set_tests_properties(satellite_updater PROPERTIES TIMEOUT 30)
    endif()
  endif()
  target_compile_definitions(test_satellite_longevity PRIVATE
    FORECAST_ARCHIVE="${CMAKE_CURRENT_SOURCE_DIR}/_ref/satellite/Astra-6.3/measurements/forecast-aging.tle")
  target_compile_definitions(test_satellite_passive_year PRIVATE
    FORECAST_ARCHIVE="${CMAKE_CURRENT_SOURCE_DIR}/_ref/satellite/Astra-6.3/measurements/forecast-aging.tle")
  target_link_libraries(test_satellite_clock PRIVATE datapump_gui_application datapump_legacy_ftx datapump_legacy)
  target_link_libraries(test_satellite_clock_evidence PRIVATE datapump_gui_application datapump_legacy_ftx datapump_legacy)
  target_link_libraries(test_satellite_clock_receipt PRIVATE datapump_gui_application)
  target_link_libraries(test_satellite_exchange PRIVATE datapump_gui_application datapump_tunnel)
  target_include_directories(test_satellite_exchange PRIVATE src)
  target_link_libraries(test_satellite_passive PRIVATE datapump_gui_application)
  target_link_libraries(test_satellite_relay_maintenance PRIVATE datapump_gui_application)
  target_link_libraries(test_satellite_passive_year PRIVATE datapump_gui_application)
  target_link_libraries(test_satellite_cw PRIVATE datapump_legacy_ftx datapump_legacy)
  # Fixed-time geometry tests link their own dated element snapshot. The
  # production definition lives in a separate static-library object, so it is
  # only extracted when no test fixture supplies builtin_elements().
  foreach(component legacy health interruptions link panel passes planning recovery relay_maintenance region simulation transfer transceiver)
    target_sources(test_satellite_${component} PRIVATE tests/satellite_fixture_elements.cpp)
  endforeach()
  target_link_libraries(test_satellite_detector PRIVATE datapump_legacy_ftx datapump_legacy)
  target_link_libraries(test_satellite_link PRIVATE datapump_gui_application datapump_matrix datapump)
  # Offline measurement replay uses the archived raw audio and station dial logs.
  add_executable(matrix_rs44_replay EXCLUDE_FROM_ALL tests/matrix_rs44_replay.cpp)
  target_include_directories(matrix_rs44_replay PRIVATE src)
  target_link_libraries(matrix_rs44_replay PRIVATE datapump_matrix datapump)
  target_link_libraries(test_satellite_transfer PRIVATE datapump_gui_application datapump_matrix datapump)
  add_test(NAME satellite_so50_last_opening COMMAND test_satellite_monitor --so50-last-opening)
  set_tests_properties(satellite_so50_last_opening PROPERTIES TIMEOUT 45)
  add_test(NAME satellite_so50_sparse COMMAND test_satellite_transfer --so50-sparse)
  set_tests_properties(satellite_so50_sparse PROPERTIES TIMEOUT 180)
  target_link_libraries(test_satellite_fm PRIVATE datapump_gui_application datapump_matrix datapump)
  target_include_directories(test_satellite_fm PRIVATE src)
  add_test(NAME satellite_so131_edges COMMAND test_satellite_fm --so131-edges)
  # Each complete replay fits its deadline alone. Running them beside
  # the full Matrix simulation can exhaust the same wall-clock limit.
  set_tests_properties(satellite_fm satellite_so131_edges PROPERTIES RUN_SERIAL TRUE TIMEOUT 180)
  target_link_libraries(test_satellite_interruptions PRIVATE datapump_gui_application datapump_matrix datapump)
  # Includes blind acquisition across all seven interleaver depths.
  set_tests_properties(satellite_interruptions PROPERTIES TIMEOUT 180)
  target_link_libraries(test_satellite_map PRIVATE datapump_gui_application)
  target_link_libraries(test_satellite_scale PRIVATE datapump_gui_application datapump)
  target_link_libraries(test_satellite_transceiver PRIVATE datapump_gui_application datapump_matrix datapump_legacy datapump)
  target_link_libraries(test_satellite_legacy PRIVATE datapump_gui_application datapump_legacy datapump)
  target_link_libraries(test_satellite_live PRIVATE datapump_gui_application datapump_matrix datapump)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_test(NAME satellite_live_fm COMMAND test_satellite_live --fm)
    set_tests_properties(satellite_live_fm PROPERTIES TIMEOUT 60)
    add_test(NAME satellite_rs44_archive COMMAND test_satellite_live --rs44-archive)
    set_tests_properties(satellite_rs44_archive PROPERTIES TIMEOUT 90)
  endif()
  target_link_libraries(test_satellite_panel PRIVATE datapump_gui_application datapump_matrix datapump)
  add_executable(test_gui_matrix tests/test_gui_matrix.cpp)
  target_link_libraries(test_gui_matrix PRIVATE datapump_gui_application datapump_matrix datapump)
  add_test(NAME gui_matrix COMMAND test_gui_matrix)
  add_executable(test_matrix_pass_recording tests/test_matrix_pass_recording.cpp)
  target_include_directories(test_matrix_pass_recording PRIVATE src)
  target_link_libraries(test_matrix_pass_recording PRIVATE datapump_gui_application datapump_matrix datapump)
  add_test(NAME matrix_pass_recording COMMAND test_matrix_pass_recording)
  set_tests_properties(matrix_pass_recording PROPERTIES LABELS "matrix;gui" TIMEOUT 30)
  add_executable(test_matrix_transmit_recording tests/test_matrix_transmit_recording.cpp)
  target_include_directories(test_matrix_transmit_recording PRIVATE src)
  target_link_libraries(test_matrix_transmit_recording PRIVATE datapump_gui_application datapump_matrix datapump)
  add_test(NAME matrix_transmit_recording COMMAND test_matrix_transmit_recording)
  set_tests_properties(matrix_transmit_recording PROPERTIES LABELS "matrix;gui" TIMEOUT 30)
  add_executable(test_matrix_gui_replay tests/test_matrix_gui_replay.cpp)
  target_include_directories(test_matrix_gui_replay PRIVATE src)
  target_link_libraries(test_matrix_gui_replay PRIVATE datapump_gui_application datapump_matrix datapump)
  add_test(NAME matrix_gui_replay COMMAND test_matrix_gui_replay)
  set_tests_properties(matrix_gui_replay PROPERTIES LABELS "matrix;gui" TIMEOUT 30)
  add_test(NAME matrix_gui_so50_replay COMMAND test_matrix_gui_replay --so50)
  set_tests_properties(matrix_gui_so50_replay PROPERTIES LABELS "matrix;gui" TIMEOUT 180)
  # The family replays check a wall-clock deadline. Do not compete with
  # another complete Matrix simulation during this check.
  set_tests_properties(gui_matrix PROPERTIES RUN_SERIAL TRUE)
  add_executable(test_gui_matrix_duplex tests/test_gui_matrix_duplex.cpp)
  target_link_libraries(test_gui_matrix_duplex PRIVATE datapump_gui_application datapump_matrix datapump)
  add_test(NAME gui_matrix_duplex COMMAND test_gui_matrix_duplex)
  set_tests_properties(gui_matrix_duplex PROPERTIES LABELS matrix TIMEOUT 90)
  set_tests_properties(satellite_panel satellite_panel_passes satellite_panel_fm satellite_panel_maps satellite_panel_application satellite_transceiver gui_matrix_duplex PROPERTIES ENVIRONMENT
    "XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/satellite-test-data;HOME=${CMAKE_CURRENT_BINARY_DIR}/satellite-test-data;LOCALAPPDATA=${CMAKE_CURRENT_BINARY_DIR}/satellite-test-data")
  set_tests_properties(gui_legacy PROPERTIES LABELS "gui")
  add_executable(test_gui_legacy_rig tests/test_gui_legacy_rig.cpp)
  target_link_libraries(test_gui_legacy_rig PRIVATE datapump_gui_application datapump_satellite datapump_legacy datapump)
  add_test(NAME gui_legacy_rig COMMAND test_gui_legacy_rig)
  set_tests_properties(gui_legacy_rig PROPERTIES LABELS "gui" TIMEOUT 45)
  foreach(component transmit security stream short_page simulation sonate sonate_page sonate_schedule sonate_live sonate_recording sonate_if_recording sonate_archive_tx regenerated pass_replay offline radio receiver tracking sideband mission maintenance sonate_packets observation packet_carrier plots gui sensitivity pass probe probe_sweep endurance evolution sparse time_scan)
    add_executable(test_tunnel_${component} tests/test_tunnel_${component}.cpp)
    target_include_directories(test_tunnel_${component} PRIVATE src)
    target_link_libraries(test_tunnel_${component} PRIVATE datapump_gui_application datapump_tunnel
      datapump_satellite datapump_matrix datapump_fast datapump_legacy datapump)
    add_test(NAME tunnel_${component} COMMAND test_tunnel_${component})
    set_tests_properties(tunnel_${component} PROPERTIES LABELS "gui;tunnel" TIMEOUT 150
      ENVIRONMENT "XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/satellite-test-data;HOME=${CMAKE_CURRENT_BINARY_DIR}/satellite-test-data;LOCALAPPDATA=${CMAKE_CURRENT_BINARY_DIR}/satellite-test-data")
  endforeach()
  target_compile_definitions(test_tunnel_offline PRIVATE
    TUNNEL_ARCHIVE="${CMAKE_CURRENT_SOURCE_DIR}/_ref/satellite/Astra-6.3/measurements/forecast-aging.tle"
    SONATE_WINTER="${CMAKE_CURRENT_SOURCE_DIR}/_ref/satellite/Astra-6.3/measurements/sonate-winter.tle"
    SONATE_ARCHIVE="${CMAKE_CURRENT_SOURCE_DIR}/_ref/satellite/Astra-6.3/measurements/sonate-aging.tle")
  set(sonate_echo_archive "${CMAKE_CURRENT_SOURCE_DIR}/_ref/satellites/SONATE-2/20270101-2343")
  target_compile_definitions(test_tunnel_sonate_archive_tx PRIVATE
    SONATE_IF_ARCHIVE="${CMAKE_CURRENT_SOURCE_DIR}/_ref/satellites/SONATE-2/20270101-1105"
    SONATE_ECHO_ARCHIVE="${sonate_echo_archive}")
  target_compile_definitions(test_tunnel_sonate_if_recording PRIVATE
    SONATE_IF_ARCHIVE="${CMAKE_CURRENT_SOURCE_DIR}/_ref/satellites/SONATE-2/20270101-1105")
  set_tests_properties(tunnel_sonate_if_recording PROPERTIES TIMEOUT 480 RUN_SERIAL TRUE)
  add_test(NAME tunnel_sonate_fixed_if COMMAND test_tunnel_sonate_if_recording
    fixed nm orbit station 5500 -inf 8473)
  add_test(NAME tunnel_sonate_tracked_if COMMAND test_tunnel_sonate_if_recording
    tracked nm 4000 9 8473)
  set_tests_properties(tunnel_sonate_fixed_if tunnel_sonate_tracked_if PROPERTIES LABELS "gui;tunnel" TIMEOUT 150 RUN_SERIAL TRUE)
  add_test(NAME tunnel_sonate_echo_replay COMMAND test_tunnel_gui --sonate-echo-if
    "${sonate_echo_archive}/station/pass-1798847014828474-0/capture.tsv")
  set_tests_properties(tunnel_sonate_echo_replay PROPERTIES LABELS "gui;tunnel" TIMEOUT 480 RUN_SERIAL TRUE)
  target_compile_definitions(test_tunnel_sonate_recording PRIVATE
    SONATE_RECORDING="${CMAKE_CURRENT_SOURCE_DIR}/_ref/satellites/SONATE-2/20261229-2255"
    SONATE_DECEMBER31="${CMAKE_CURRENT_SOURCE_DIR}/_ref/satellites/SONATE-2/20261231-1048"
    SONATE_EVENING="${CMAKE_CURRENT_SOURCE_DIR}/_ref/satellites/SONATE-2/20261231-2326/station/pass-1798759602810273-0")
  foreach(component recovery recovery_radio recovery_tracker recovery_simulation recovery_search recovery_link recovery_replay
          recovery_beacon recovery_relay recovery_recurrence recovery_initial recovery_refresh recovery_association recovery_maintenance recovery_discovery recovery_map recovery_store recovery_multisite recovery_cold recovery_cold_channel)
    add_executable(test_gui_${component} tests/test_gui_${component}.cpp)
    target_link_libraries(test_gui_${component} PRIVATE datapump_gui_application datapump_legacy datapump_satellite datapump_matrix datapump)
    add_test(NAME gui_${component} COMMAND test_gui_${component})
    set_tests_properties(gui_${component} PROPERTIES LABELS "gui" TIMEOUT 90)
  endforeach()
  target_sources(test_gui_recovery_relay PRIVATE tests/satellite_fixture_elements.cpp)
  set_tests_properties(gui_recovery_association PROPERTIES TIMEOUT 300)
  set_tests_properties(gui_recovery_discovery PROPERTIES TIMEOUT 300)
  foreach(component initial refresh maintenance cold_channel cold)
    target_sources(test_gui_recovery_${component} PRIVATE tests/satellite_fixture_elements.cpp)
  endforeach()
  add_executable(test_gui_recovery_solar tests/test_gui_recovery_solar.cpp)
  target_link_libraries(test_gui_recovery_solar PRIVATE datapump_gui_application datapump_legacy datapump_satellite datapump_matrix datapump)
  add_test(NAME gui_recovery_solar COMMAND test_gui_recovery_solar)
  add_test(NAME gui_recovery_solar_gaps COMMAND test_gui_recovery_solar 1)
  add_test(NAME gui_recovery_solar_random COMMAND test_gui_recovery_solar 2)
  add_test(NAME gui_recovery_solar_maintain COMMAND test_gui_recovery_solar 2 150 0 maintain)
  set_tests_properties(gui_recovery_solar gui_recovery_solar_gaps gui_recovery_solar_random
    gui_recovery_solar_maintain PROPERTIES LABELS "gui" TIMEOUT 420)
  add_executable(test_gui_recovery_cold_fixed tests/test_gui_recovery_cold.cpp)
  target_compile_definitions(test_gui_recovery_cold_fixed PRIVATE DATAPUMP_RECOVERY_WITHOUT_ELEMENTS)
  target_link_libraries(test_gui_recovery_cold_fixed PRIVATE datapump_gui_application datapump_legacy datapump_satellite datapump_matrix datapump)
  add_test(NAME gui_recovery_cold_fixed COMMAND test_gui_recovery_cold_fixed)
  add_test(NAME gui_recovery_cold_controller COMMAND test_gui_recovery_search --cold-controller)
  add_test(NAME gui_recovery_save_named COMMAND test_gui_recovery_search --save-named)
  add_test(NAME gui_recovery_save_unknown COMMAND test_gui_recovery_search --save-unknown)
  set_tests_properties(gui_recovery_save_named gui_recovery_save_unknown PROPERTIES LABELS "gui" TIMEOUT 420)
  add_test(NAME gui_recovery_cold_fixed_jo97 COMMAND test_gui_recovery_cold_fixed 43803)
  add_test(NAME gui_recovery_cold_fixed_rs44 COMMAND test_gui_recovery_cold_fixed 44909)
  add_test(NAME gui_recovery_cold_gaps COMMAND test_gui_recovery_cold 44881 1 150)
  add_test(NAME gui_recovery_cold_moved COMMAND test_gui_recovery_cold_fixed 44881 2 150)
  add_test(NAME gui_recovery_cold_jo97 COMMAND test_gui_recovery_cold 43803 0 150)
  add_test(NAME gui_recovery_cold_rs44 COMMAND test_gui_recovery_cold 44909 0 150)
  set_tests_properties(gui_recovery_cold gui_recovery_cold_gaps gui_recovery_cold_moved gui_recovery_cold_jo97
    gui_recovery_cold_fixed gui_recovery_cold_fixed_jo97 gui_recovery_cold_fixed_rs44
    gui_recovery_cold_controller gui_recovery_cold_rs44 PROPERTIES LABELS "gui" TIMEOUT 300)
  add_executable(test_gui_legacy_live tests/test_gui_legacy_live.cpp)
  target_link_libraries(test_gui_legacy_live PRIVATE datapump_gui_application datapump_legacy)
  add_test(NAME gui_legacy_ft_cal_replay COMMAND test_gui_legacy_stations --ft-captures
    "${CMAKE_CURRENT_SOURCE_DIR}/_ref/satellite/Astra-6.3/measurements")
  set_tests_properties(gui_legacy_ft_cal_replay PROPERTIES LABELS "gui;legacy" TIMEOUT 60)
  add_test(NAME gui_legacy_gnss_park COMMAND test_gui_legacy_live --gnss-park)
  add_test(NAME gui_legacy_gnss_scan COMMAND test_gui_legacy_live --gnss-scan)
  add_test(NAME gui_legacy_ft_cal_scan COMMAND test_gui_legacy_live --ft-cal-scan)
  add_test(NAME gui_legacy_ft4_cal_scan COMMAND test_gui_legacy_live --ft4-scan-run)
  add_test(NAME gui_legacy_ft_pass_scan COMMAND test_gui_legacy_live --ft-pass-scan)
  set_tests_properties(gui_legacy_ft_pass_scan PROPERTIES LABELS "gui;legacy" TIMEOUT 45)
  set_tests_properties(gui_legacy_gnss_scan gui_legacy_gnss_park gui_legacy_ft_cal_scan gui_legacy_ft4_cal_scan PROPERTIES LABELS "gui;legacy" TIMEOUT 90 RUN_SERIAL TRUE)
  add_test(NAME gui_legacy_reference_scan COMMAND test_gui_legacy_live --reference-scan)
  set_tests_properties(gui_legacy_reference_scan PROPERTIES LABELS "gui;legacy" TIMEOUT 120 RUN_SERIAL TRUE)
  add_test(NAME gui_legacy_time_scan COMMAND test_gui_legacy_live --time-scan)
  set_tests_properties(gui_legacy_time_scan PROPERTIES LABELS "gui;legacy" TIMEOUT 120 RUN_SERIAL TRUE)
  add_test(NAME gui_legacy_ats_guide COMMAND test_gui_legacy_live --ats-guide)
  set_tests_properties(gui_legacy_ats_guide PROPERTIES LABELS "gui;legacy" TIMEOUT 90 RUN_SERIAL TRUE)
  add_test(NAME gui_legacy_time_radio COMMAND test_gui_legacy_live --time-radio)
  set_tests_properties(gui_legacy_time_radio PROPERTIES LABELS "gui;legacy" TIMEOUT 45)
  add_test(NAME gui_legacy_live COMMAND test_gui_legacy_live)
  set_tests_properties(gui_legacy_live PROPERTIES LABELS "gui")
  add_test(NAME gui_legacy_satellite COMMAND test_gui_legacy_live --satellite)
  set_tests_properties(gui_legacy_satellite PROPERTIES LABELS "gui")
  add_test(NAME gui_legacy_morse_suite COMMAND test_gui_legacy_live --morse-suite)
  set_tests_properties(gui_legacy_morse_suite PROPERTIES LABELS "gui;legacy")
  add_test(NAME gui_legacy_sos COMMAND test_gui_legacy_live --morse-sos)
  set_tests_properties(gui_legacy_sos PROPERTIES LABELS "gui;legacy")
  # The scripted Session replaces only worker scheduling; use the production
  # controller, plots and codecs without also linking the real Session object.
  add_executable(test_gui_legacy_poll tests/test_gui_legacy_poll.cpp)
  target_include_directories(test_gui_legacy_poll PRIVATE src/gui include)
  target_link_libraries(test_gui_legacy_poll PRIVATE datapump_gui_application datapump_legacy Threads::Threads)
  add_dependencies(test_gui_legacy_poll datapump_gui_boundary datapump_legacy_boundary)
  if(DATAPUMP_SANITIZERS AND NOT MSVC)
    target_compile_options(test_gui_legacy_poll PRIVATE -O1 -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(test_gui_legacy_poll PRIVATE -fsanitize=address,undefined)
  endif()
  add_test(NAME gui_legacy_poll COMMAND test_gui_legacy_poll)
  set_tests_properties(gui_legacy_poll PROPERTIES LABELS "gui")
  foreach(component if_opening codec cycle_feedback amateur_key public_security line_code marker_symbols waveform_labels compression attachment modem files session transfer telemetry ldpc qam acoustic acoustic_short ofdm_presence radio presets low_rate pilot_presence output_power simulation receive_pcm_queue capture_gain_policy ssb_inverse ssb_quiet)
    add_executable(test_fast_${component} tests/test_fast_${component}.cpp)
    target_link_libraries(test_fast_${component} PRIVATE datapump_fast datapump)
    add_test(NAME fast_${component} COMMAND test_fast_${component})
  endforeach()
  # This session fixture feeds a recorded full PCM waveform at real-time pace.
  # Heavy concurrent tests can starve capture long enough to overrun its bounded queue.
  set_tests_properties(fast_session PROPERTIES RUN_SERIAL TRUE)
  target_include_directories(test_fast_if_opening PRIVATE src src/fast)
  set_tests_properties(fast_if_opening PROPERTIES LABELS fast TIMEOUT 60)
  add_test(NAME fast_satellite_if COMMAND test_fast_session --satellite-if)
  set_tests_properties(fast_satellite_if PROPERTIES LABELS fast RUN_SERIAL TRUE TIMEOUT 120)
  add_test(NAME fast_exclusive_capture_gain COMMAND test_fast_session --exclusive-capture-gain)
  set_tests_properties(fast_exclusive_capture_gain PROPERTIES LABELS fast RUN_SERIAL TRUE TIMEOUT 100)
  add_test(NAME fast_exclusive_capture_weak_start COMMAND test_fast_session --exclusive-capture-weak-start)
  set_tests_properties(fast_exclusive_capture_weak_start PROPERTIES LABELS fast RUN_SERIAL TRUE TIMEOUT 100)
  add_test(NAME fast_exclusive_loopback_gain COMMAND test_fast_session --exclusive-loopback-gain)
  set_tests_properties(fast_exclusive_loopback_gain PROPERTIES LABELS fast RUN_SERIAL TRUE TIMEOUT 100)
  add_test(NAME fast_exclusive_high_start_gain COMMAND test_fast_session --exclusive-high-start-gain)
  set_tests_properties(fast_exclusive_high_start_gain PROPERTIES LABELS fast RUN_SERIAL TRUE TIMEOUT 100)
  add_test(NAME fast_exclusive_preamble_gain COMMAND test_fast_session --exclusive-preamble-gain)
  set_tests_properties(fast_exclusive_preamble_gain PROPERTIES LABELS fast RUN_SERIAL TRUE TIMEOUT 100)
  add_test(NAME fast_wire_preamble_gain_evidence COMMAND test_fast_modem --wire-preamble-gain-evidence)
  set_tests_properties(fast_wire_preamble_gain_evidence PROPERTIES LABELS fast TIMEOUT 100)
  set_tests_properties(fast_capture_gain_policy PROPERTIES LABELS fast)
  target_include_directories(test_fast_acoustic_short PRIVATE src)
  target_include_directories(test_fast_marker_symbols PRIVATE src/fast)
  target_include_directories(test_fast_waveform_labels PRIVATE src)
  include(tests/FastContracts.cmake)
  target_include_directories(test_fast_radio PRIVATE src)
  target_include_directories(test_fast_receive_pcm_queue PRIVATE src)
  target_include_directories(test_fast_simulation PRIVATE src)
  target_include_directories(test_fast_ssb_inverse PRIVATE src)
  target_include_directories(test_fast_ssb_quiet PRIVATE src)
  foreach(snr -6 -3 0 6 13)
    foreach(fixture flat_text keyed_attachment_no_spread)
      add_test(NAME fast_acoustic_short_snr_${snr}_${fixture}
        COMMAND test_fast_acoustic_short --snr=${snr} ${fixture})
    endforeach()
  endforeach()
  add_executable(fast_regression tools/fast_regression.cpp)
  target_link_libraries(fast_regression PRIVATE datapump_fast datapump)
  add_executable(fast_cable_probe EXCLUDE_FROM_ALL tools/fast_cable_probe.cpp)
  target_link_libraries(fast_cable_probe PRIVATE datapump_fast datapump)
  add_executable(fast_channel_probe tools/fast_channel_probe.cpp)
  target_include_directories(fast_channel_probe PRIVATE src)
  target_link_libraries(fast_channel_probe PRIVATE datapump_fast datapump)
  add_test(NAME fast_wire_generous_bulk COMMAND fast_channel_probe
    --channel wire --wire-expected generous:40 --spread none --encryption yes
    --base-oscillator crystal --shift-oscillator off
    --seed 7558 --waveform-epoch 1796574900 --source-bytes 262144
    --max-audio-seconds 85 --max-wall-seconds 65)
  set_tests_properties(fast_wire_generous_bulk PROPERTIES LABELS fast TIMEOUT 100)
  # End this fixture before the missing-terminal fallback can complete it.
  add_test(NAME fast_wire_generous_dense COMMAND fast_channel_probe
    --channel wire --wire-expected generous:50 --spread none --encryption yes
    --base-oscillator crystal --shift-oscillator off
    --seed 12467 --waveform-epoch 1796508521 --source-bytes 1048576
    --max-audio-seconds 105 --max-wall-seconds 85)
  set_tests_properties(fast_wire_generous_dense PROPERTIES LABELS fast TIMEOUT 120)
  add_test(NAME fast_wire_generous_bulk_44100 COMMAND fast_channel_probe
    --channel wire --wire-expected generous:40 --spread none --encryption yes --sample-rate 44100
    --base-oscillator crystal --shift-oscillator off
    --seed 12467 --waveform-epoch 1796574900 --source-bytes 262144
    --max-audio-seconds 85 --max-wall-seconds 90)
  add_test(NAME fast_wire_generous_dense_44100 COMMAND fast_channel_probe
    --channel wire --wire-expected generous:50 --spread none --encryption yes --sample-rate 44100
    --base-oscillator crystal --shift-oscillator off
    --seed 7558 --waveform-epoch 1796508521 --source-bytes 262144
    --max-audio-seconds 85 --max-wall-seconds 100)
  add_test(NAME fast_wire_generous_60_44100 COMMAND fast_channel_probe
    --channel wire --wire-expected generous:60 --spread none --encryption yes --sample-rate 44100
    --base-oscillator crystal --shift-oscillator off
    --seed 21573 --waveform-epoch 1796714807 --source-bytes 262144
    --max-audio-seconds 75 --max-wall-seconds 90)
  set_tests_properties(fast_wire_generous_bulk_44100 fast_wire_generous_dense_44100 fast_wire_generous_60_44100
    PROPERTIES LABELS fast TIMEOUT 120)
  add_test(NAME fast_wire_dense_marker_equalization
    COMMAND test_fast_modem --dense-wire-marker-equalization)
  add_test(NAME fast_wire_dense_dropout_recovery
    COMMAND test_fast_modem --dense-cable-dropout-recovery)
  add_test(NAME fast_wire_dense_terminal_fallback
    COMMAND test_fast_modem --dense-cable-terminal-fallback)
  set_tests_properties(fast_wire_dense_marker_equalization PROPERTIES LABELS fast TIMEOUT 60)
  set_tests_properties(fast_wire_dense_dropout_recovery fast_wire_dense_terminal_fallback
    PROPERTIES LABELS fast TIMEOUT 120)
  add_test(NAME fast_wire_generous_low_snr COMMAND fast_channel_probe
    --wire-frequency-loss --channel wire --wire-expected generous:0 --spread none --encryption yes
    --text fox --base-oscillator crystal --shift-oscillator off --margin 1 --seed 12467
    --waveform-epoch 1796579400 --max-audio-seconds 400 --max-wall-seconds 100)
  set_tests_properties(fast_wire_generous_low_snr PROPERTIES LABELS fast TIMEOUT 135)
  add_test(NAME fast_ssb_narrow_ofdm_acquisition COMMAND fast_channel_probe
    --channel ssb --ssb-expected generous:20 --spread hf-best --ssb-many-ray
    --ssb-filter ripple --ssb-filter-highpass-hz 410 --ssb-filter-lowpass-hz 2520
    --seed 12467 --source-bytes 2200
    --max-audio-seconds 240 --max-wall-seconds 45)
  set_tests_properties(fast_ssb_narrow_ofdm_acquisition PROPERTIES LABELS fast TIMEOUT 60)
  foreach(offset IN ITEMS 54 -54)
    add_test(NAME fast_ssb_narrow_carrier_${offset} COMMAND fast_channel_probe
      --channel ssb --ssb-expected generous:20 --spread hf-best --seed 8459 --text fox
      --ssb-capture-offset-hz 54 --ssb-audio-offset-hz ${offset} --expected-test-noise
      --max-audio-seconds 100 --max-wall-seconds 45)
    set_tests_properties(fast_ssb_narrow_carrier_${offset} PROPERTIES LABELS fast TIMEOUT 60)
    add_test(NAME fast_ssb_diffuse_compact_${offset} COMMAND fast_channel_probe
      --channel ssb --ssb-expected generous:0 --spread sub9-best --ssb-many-ray
      --ssb-filter nominal --ssb-capture-offset-hz 54 --ssb-audio-offset-hz ${offset}
      --base-oscillator crystal --shift-oscillator off --seed 417 --waveform-epoch 1796579400
      --text fox --encryption yes --max-audio-seconds 250 --max-wall-seconds 95)
    set_tests_properties(fast_ssb_diffuse_compact_${offset} PROPERTIES LABELS fast TIMEOUT 110)
  endforeach()
  add_test(NAME fast_ssb_narrow_ofdm_clock_drift COMMAND fast_channel_probe
    --channel ssb --ssb-expected generous:20 --spread ft8-disturbed --ssb-many-ray
    --ssb-filter tight --margin 1.12 --seed 60631 --source-bytes 65536
    --tx-gap-at 425.3 --tx-gap-seconds 3 --max-audio-seconds 1100 --max-wall-seconds 280)
  set_tests_properties(fast_ssb_narrow_ofdm_clock_drift PROPERTIES LABELS fast TIMEOUT 300)
  add_test(NAME fast_ssb_generous_eme_opening COMMAND fast_channel_probe
    --channel ssb --ssb-expected generous-baseline --spread eme-focused --ssb-many-ray
    --ssb-filter nominal --ssb-capture-offset-hz 54 --base-oscillator crystal --shift-oscillator off
    --seed 417 --waveform-epoch 1796579400 --text fox --encryption yes
    --max-audio-seconds 260 --max-wall-seconds 95)
  add_test(NAME fast_ssb_eme_carrier_diffuse_private COMMAND fast_channel_probe
    --channel ssb --ssb-expected generous:30 --spread eme-focused --ssb-capture-offset-hz 54
    --base-oscillator crystal --shift-oscillator off --noise-dbm-hz off
    --seed 6551 --waveform-epoch 1796684239 --text fox --encryption yes
    --max-audio-seconds 220 --max-wall-seconds 95)
  add_test(NAME fast_ssb_eme_carrier_diffuse_positive_edge COMMAND fast_channel_probe
    --channel ssb --ssb-expected generous:30 --spread eme-focused --ssb-capture-offset-hz 54 --ssb-audio-offset-hz 54
    --base-oscillator crystal --shift-oscillator off --noise-dbm-hz off
    --seed 1617 --waveform-epoch 1796682100 --text fox --encryption no
    --max-audio-seconds 220 --max-wall-seconds 95)
  add_test(NAME fast_ssb_eme_carrier_diffuse_negative_edge COMMAND fast_channel_probe
    --channel ssb --ssb-expected generous:30 --spread eme-focused --ssb-capture-offset-hz 54 --ssb-audio-offset-hz -54
    --base-oscillator crystal --shift-oscillator off --noise-dbm-hz off
    --seed 2049 --waveform-epoch 1796682111 --text fox --encryption no
    --max-audio-seconds 220 --max-wall-seconds 95)
  add_test(NAME fast_ssb_eme_nonce_after_marker_fade COMMAND fast_channel_probe
    --channel ssb --ssb-expected generous:30 --spread eme-focused --ssb-capture-offset-hz 54
    --base-oscillator crystal --shift-oscillator off --noise-dbm-hz off
    --seed 129 --waveform-epoch 1796482649 --text fox --encryption no
    --max-audio-seconds 220 --max-wall-seconds 95)
  add_test(NAME fast_ssb_eme_opening_fractional_timing COMMAND fast_channel_probe
    --channel ssb --ssb-expected 62 --spread eme-focused --ssb-capture-offset-hz 54
    --base-oscillator crystal --shift-oscillator off --noise-dbm-hz off
    --seed 979971313349685493 --waveform-epoch 17581534747139845785 --text fox --encryption no
    --max-audio-seconds 140 --max-wall-seconds 150)
  add_test(NAME fast_ssb_eme_extended_nonce COMMAND fast_channel_probe
    --channel ssb --ssb-expected 62 --spread eme-focused --ssb-capture-offset-hz 54
    --base-oscillator crystal --shift-oscillator off --noise-dbm-hz off
    --seed 13335610608375933864 --waveform-epoch 10926610347796313421 --text fox --encryption no
    --max-audio-seconds 140 --max-wall-seconds 150)
  add_test(NAME fast_ssb_compact_residual_carrier COMMAND fast_channel_probe
    --channel ssb --ssb-expected generous:10 --spread ft8-disturbed --ssb-capture-offset-hz 54
    --base-oscillator crystal --shift-oscillator off --noise-dbm-hz off
    --seed 7617919872688268055 --waveform-epoch 11682359840947655044 --text fox --encryption no
    --max-audio-seconds 130 --max-wall-seconds 150)
  add_test(NAME fast_ssb_eme_held_preamble COMMAND fast_channel_probe
    --channel ssb --ssb-expected generous:50 --spread eme-focused --ssb-capture-offset-hz 54
    --base-oscillator crystal --shift-oscillator off --noise-dbm-hz off
    --seed 3722052843579985481 --waveform-epoch 14962810351145068614 --text fox --encryption no
    --max-audio-seconds 200 --max-wall-seconds 150)
  set_tests_properties(fast_ssb_eme_opening_fractional_timing fast_ssb_eme_extended_nonce
    fast_ssb_compact_residual_carrier fast_ssb_eme_held_preamble
    PROPERTIES LABELS fast TIMEOUT 165)
  add_test(NAME fast_acoustic_bulk_fsk_diffuse_opening COMMAND fast_channel_probe
    --channel acoustic --acoustic-expected generous:20 --spread aurora-best
    --acoustic-many-ray --acoustic-frequency-loss --base-oscillator crystal --shift-oscillator off
    --seed 20262011 --waveform-epoch 1796579400 --text fox --encryption yes
    --max-audio-seconds 255 --max-wall-seconds 95)
  # Former private compact opening miss. The capture limit ends before
  # the missing-terminal fallback could approve this fixture.
  add_test(NAME fast_acoustic_bulk_compact_extended_nonce COMMAND fast_channel_probe
    --channel acoustic --acoustic-expected generous:0 --spread hf-midlatitude-moderate
    --acoustic-many-ray --acoustic-frequency-loss --base-oscillator crystal --shift-oscillator off
    --seed 417 --waveform-epoch 1796579400 --text fox --encryption yes
    --max-audio-seconds 225 --max-wall-seconds 95)
  add_test(NAME fast_acoustic_bulk_compact_burst_repair COMMAND fast_channel_probe
    --channel acoustic --acoustic-expected generous:0 --spread sub9-moderate
    --acoustic-many-ray --acoustic-frequency-loss --base-oscillator crystal --shift-oscillator off
    --seed 20262004 --waveform-epoch 1796579400 --text fox --encryption yes
    --max-audio-seconds 355 --max-wall-seconds 110)
  set_tests_properties(fast_ssb_generous_eme_opening fast_acoustic_bulk_fsk_diffuse_opening
    fast_acoustic_bulk_compact_extended_nonce fast_acoustic_bulk_compact_burst_repair
    fast_ssb_eme_carrier_diffuse_private fast_ssb_eme_carrier_diffuse_positive_edge
    fast_ssb_eme_carrier_diffuse_negative_edge fast_ssb_eme_nonce_after_marker_fade
    PROPERTIES LABELS fast TIMEOUT 110)
  set_tests_properties(fast_acoustic_bulk_compact_burst_repair PROPERTIES TIMEOUT 130)
  add_test(NAME fast_fm_direct_radio COMMAND fast_channel_probe
    --channel fm --fm-expected 62 --spread none --fm-link direct --fm-rf-cn-db 55 --fm-keyup-ms 300
    --fm-rf-offset-hz -450
    --seed 12467 --source-bytes 1200 --max-audio-seconds 120 --max-wall-seconds 30)
  add_test(NAME fast_fm_voice_repeater COMMAND fast_channel_probe
    --channel fm --fm-expected 62 --spread hf-best --fm-link repeater --fm-rf-cn-db 55 --fm-keyup-ms 350
    --fm-rf-offset-hz 450
    --seed 12467 --source-bytes 1200 --max-audio-seconds 120 --max-wall-seconds 30)
  set_tests_properties(fast_fm_direct_radio fast_fm_voice_repeater PROPERTIES LABELS fast TIMEOUT 45)
  add_test(NAME fast_fm_diffuse_acquisition COMMAND fast_channel_probe
    --channel fm --fm-expected generous:0 --spread hf-best --seed 1781 --text fox
    --max-audio-seconds 250 --max-wall-seconds 45)
  set_tests_properties(fast_fm_diffuse_acquisition PROPERTIES LABELS fast TIMEOUT 60)
  add_executable(acoustic_known_symbols EXCLUDE_FROM_ALL tools/acoustic_known_symbols.cpp)
  target_link_libraries(acoustic_known_symbols PRIVATE datapump_fast datapump)
  add_executable(fast_short_ldpc_compare EXCLUDE_FROM_ALL tools/fast_short_ldpc_compare.cpp)
  target_link_libraries(fast_short_ldpc_compare PRIVATE datapump_fast datapump)
  add_executable(fast_ldpc_benchmark EXCLUDE_FROM_ALL tools/fast_ldpc_benchmark.cpp)
  target_link_libraries(fast_ldpc_benchmark PRIVATE datapump_fast datapump)
  add_test(NAME fast_boundary COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_CURRENT_SOURCE_DIR}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/fast_boundary.cmake)
  add_executable(test_gui_fast tests/test_gui_fast.cpp)
  target_link_libraries(test_gui_fast PRIVATE datapump_gui_application datapump)
  add_test(NAME gui_fast COMMAND test_gui_fast)
  set_tests_properties(gui_fast PROPERTIES LABELS "gui")
  add_executable(test_gui_fast_live tests/test_gui_fast_live.cpp)
  target_link_libraries(test_gui_fast_live PRIVATE datapump_gui_application datapump)
  add_test(NAME gui_fast_live COMMAND test_gui_fast_live)
  add_test(NAME gui_fast_audio_reconfiguration COMMAND test_gui_fast_live --audio-reconfiguration)
  set_tests_properties(gui_fast_audio_reconfiguration PROPERTIES LABELS "gui;fast" TIMEOUT 60)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_test(NAME gui_fast_receive_time COMMAND test_gui_fast_live --receive-time-live-noise)
    add_test(NAME gui_fast_receive_time_short COMMAND test_gui_fast_live --receive-time-short-live-noise)
    add_test(NAME gui_fast_receive_time_public COMMAND test_gui_fast_live --receive-time-public-live-noise)
    add_test(NAME gui_fast_receive_time_public_revocation COMMAND test_gui_fast_live --receive-time-public-revocation)
    set_tests_properties(gui_fast_receive_time gui_fast_receive_time_short
      gui_fast_receive_time_public gui_fast_receive_time_public_revocation PROPERTIES
      LABELS "gui;fast" RUN_SERIAL TRUE TIMEOUT 150)
  endif()
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR WIN32)
    add_test(NAME gui_fast_receive_time_permission COMMAND test_gui_fast_live --receive-time-permission)
    set_tests_properties(gui_fast_receive_time_permission PROPERTIES LABELS "gui;fast" TIMEOUT 15)
  endif()
  add_test(NAME gui_fast_loopback COMMAND test_gui_fast_live --loopback)
  add_test(NAME gui_fast_keygen COMMAND test_gui_fast_live --keygen-staging)
  set_tests_properties(gui_fast_live PROPERTIES LABELS "gui")
  # The Bulk attachment alone uses about 174 seconds at real-time pace.
  # Leave time for the Short transfers and suite with their own deadlines.
  set_tests_properties(gui_fast_loopback PROPERTIES LABELS "gui;fast" TIMEOUT 300)
  # These tests feed sampled audio at real-time pace; parallel full-family
  # DSP tests can starve capture and create artificial overruns.
  set_tests_properties(gui_fast_live gui_fast_loopback PROPERTIES RUN_SERIAL TRUE)
  set_tests_properties(gui_fast_keygen PROPERTIES LABELS "gui;fast" TIMEOUT 90)
  add_test(NAME vendored_lzma_source COMMAND ${CMAKE_COMMAND}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/vendored_lzma.cmake)
  foreach(component crypto keyring stream_codec attachment compression_short
      compression_lzma runtime qr resampler clock_sync audio_provider_timing search_fft)
    add_executable(test_${component} tests/test_${component}.cpp)
    target_include_directories(test_${component} PRIVATE src tests)
    target_link_libraries(test_${component} PRIVATE datapump)
    if(component STREQUAL "search_fft")
      target_link_libraries(test_${component} PRIVATE datapump_fft)
    endif()
    add_test(NAME ${component} COMMAND test_${component})
    set_tests_properties(${component} PROPERTIES LABELS "contract;regular")
  endforeach()
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(test_local_access tests/test_local_access.cpp src/gui/local_access.cpp)
    target_include_directories(test_local_access PRIVATE include)
    target_compile_definitions(test_local_access PRIVATE DATAPUMP_LOCAL_ACCESS_TESTS=1)
    target_link_libraries(test_local_access PRIVATE Threads::Threads)
    add_test(NAME local_access COMMAND test_local_access)
    set_tests_properties(local_access PROPERTIES LABELS "contract;regular" TIMEOUT 25)
    add_executable(test_native_offline tests/test_native_offline.cpp)
    target_include_directories(test_native_offline PRIVATE src)
    target_link_libraries(test_native_offline PRIVATE datapump_native_offline Threads::Threads)
    add_test(NAME native_offline COMMAND test_native_offline)
    set_tests_properties(native_offline PROPERTIES LABELS "contract;regular" TIMEOUT 15)
  endif()
  foreach(component continuous_clock helper_carrier helper_metadata)
    add_executable(test_${component} EXCLUDE_FROM_ALL tests/test_${component}.cpp)
    target_include_directories(test_${component} PRIVATE src tools)
    target_link_libraries(test_${component} PRIVATE datapump_helper)
    add_test(NAME ${component} COMMAND test_${component})
    set_tests_properties(${component} PROPERTIES LABELS "contract" TIMEOUT 60)
  endforeach()
  add_executable(background_noise EXCLUDE_FROM_ALL tools/background-noise.cpp src/resampler.cpp)
  target_link_libraries(background_noise PRIVATE datapump_background_noise)
  add_executable(test_audio_output EXCLUDE_FROM_ALL tests/test_audio_output.cpp src/resampler.cpp)
  target_link_libraries(test_audio_output PRIVATE datapump_background_noise)
  add_test(NAME audio_output COMMAND test_audio_output)
  set_tests_properties(audio_output PROPERTIES LABELS "contract;frontends" TIMEOUT 30)
  add_executable(test_background_noise EXCLUDE_FROM_ALL tests/test_background_noise.cpp src/background_noise.cpp)
  target_include_directories(test_background_noise PRIVATE include)
  target_compile_definitions(test_background_noise PRIVATE DATAPUMP_BACKGROUND_NOISE_TESTING=1)
  target_link_libraries(test_background_noise PRIVATE OpenSSL::Crypto)
  add_dependencies(test_background_noise background_noise)
  add_test(NAME background_noise COMMAND test_background_noise)
  set_tests_properties(background_noise PROPERTIES LABELS "contract" TIMEOUT 30)
  add_executable(test_serpent EXCLUDE_FROM_ALL tests/test_serpent.cpp src/serpent.cpp)
  target_include_directories(test_serpent PRIVATE include)
  target_link_libraries(test_serpent PRIVATE OpenSSL::Crypto)
  add_test(NAME serpent COMMAND test_serpent)
  set_tests_properties(serpent PROPERTIES LABELS "contract" TIMEOUT 30)
  if(DATAPUMP_SANITIZERS AND NOT MSVC)
    foreach(_target test_background_noise test_serpent)
      target_compile_options(${_target} PRIVATE -O1 -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(${_target} PRIVATE -fsanitize=address,undefined)
    endforeach()
  endif()
  add_executable(test_gui_layout tests/test_gui_layout.cpp)
  add_test(NAME gui_layout COMMAND test_gui_layout)
  # These targets deliberately have no modem or toolkit include/link dependency.
  add_executable(test_gui_contract tests/test_gui_contract.cpp)
  target_include_directories(test_gui_contract PRIVATE src/gui)
  add_test(NAME gui_contract COMMAND test_gui_contract)
  add_executable(test_rev_event_pump tests/test_rev_event_pump.cpp)
  target_include_directories(test_rev_event_pump PRIVATE third_party/rev/external)
  if(WIN32)
    target_link_libraries(test_rev_event_pump PRIVATE user32)
  else()
    target_include_directories(test_rev_event_pump PRIVATE tests/rev_event_stub)
  endif()
  add_test(NAME rev_event_pump COMMAND test_rev_event_pump)
  set_tests_properties(rev_event_pump PROPERTIES LABELS gui TIMEOUT 10)
  # Compile the same canary with the adapter's actual application dependency.
  # This catches modem include paths leaking back through PUBLIC target usage.
  add_executable(test_gui_link_boundary tests/test_gui_contract.cpp)
  target_link_libraries(test_gui_link_boundary PRIVATE datapump_gui_application)
  add_test(NAME gui_link_boundary COMMAND test_gui_link_boundary)
  add_executable(test_document_layout tests/test_document_layout.cpp)
  target_include_directories(test_document_layout PRIVATE src/gui)
  add_test(NAME gui_document_layout COMMAND test_document_layout)
  add_executable(test_gui_interactions tests/test_gui_interactions.cpp)
  target_include_directories(test_gui_interactions PRIVATE src/gui)
  add_test(NAME gui_interactions COMMAND test_gui_interactions)
  add_executable(test_gui_services tests/test_gui_services.cpp)
  target_include_directories(test_gui_services PRIVATE src/gui)
  add_test(NAME gui_services COMMAND test_gui_services)
  add_executable(test_gui_bindings tests/test_gui_bindings.cpp)
  target_include_directories(test_gui_bindings PRIVATE src/gui)
  add_test(NAME gui_bindings COMMAND test_gui_bindings)
  add_executable(test_record_reconciliation tests/test_record_reconciliation.cpp)
  target_include_directories(test_record_reconciliation PRIVATE src/gui)
  add_test(NAME gui_record_reconciliation COMMAND test_record_reconciliation)
  add_executable(test_document_presentation tests/test_document_presentation.cpp)
  target_include_directories(test_document_presentation PRIVATE src/gui)
  add_test(NAME gui_document_presentation COMMAND test_document_presentation)
  add_executable(test_gui_chrome tests/test_gui_chrome.cpp)
  target_include_directories(test_gui_chrome PRIVATE src/gui)
  add_test(NAME gui_chrome COMMAND test_gui_chrome)
  add_executable(test_rev_utf8 tests/test_rev_utf8.cpp)
  add_test(NAME rev_utf8 COMMAND test_rev_utf8)
  add_executable(test_gui_bitmaps tests/test_gui_bitmaps.cpp)
  target_include_directories(test_gui_bitmaps PRIVATE src/gui)
  target_link_libraries(test_gui_bitmaps PRIVATE datapump_gui_application datapump)
  add_test(NAME gui_bitmaps COMMAND test_gui_bitmaps)
  add_executable(test_binary_editor tests/test_binary_editor.cpp)
  target_include_directories(test_binary_editor PRIVATE src/gui)
  target_link_libraries(test_binary_editor PRIVATE datapump)
  add_test(NAME gui_binary_editor COMMAND test_binary_editor)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(virtual_starter EXCLUDE_FROM_ALL tools/virtual_starter.cpp)
    target_link_libraries(virtual_starter PRIVATE datapump_gui_application datapump)
    set_target_properties(virtual_starter PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/virtual-tests/starter")
    foreach(_case audio archive flac gui legacy matrix_gui operating pass practice recording replay rig sample_clock satellite scene speaker transport)
      add_executable(test_virtual_${_case} tests/test_virtual_${_case}.cpp)
      target_compile_options(test_virtual_${_case} PRIVATE -UNDEBUG)
      target_link_libraries(test_virtual_${_case} PRIVATE datapump_gui_application
        datapump_satellite datapump_legacy datapump_legacy_ftx datapump_matrix datapump)
      set_target_properties(test_virtual_${_case} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/virtual-tests/${_case}")
      add_test(NAME virtual_${_case} COMMAND test_virtual_${_case})
      set_tests_properties(virtual_${_case} PROPERTIES LABELS "gui" TIMEOUT 35 SKIP_RETURN_CODE 77)
    endforeach()
    set_tests_properties(virtual_legacy PROPERTIES TIMEOUT 120
      PASS_REGULAR_EXPRESSION "Legacy guest psk31 decoded.*Legacy guest noise rejected.*Legacy guest ft8 decoded.*Legacy guest ft4 decoded.*Legacy host played"
      FAIL_REGULAR_EXPRESSION "Legacy virtual failure")
    target_sources(test_virtual_matrix_gui PRIVATE tests/virtual_satellite_elements.cpp)
    add_test(NAME virtual_matrix_gui_noise COMMAND test_virtual_matrix_gui)
    add_test(NAME virtual_matrix_acoustic COMMAND test_virtual_matrix_gui)
    add_test(NAME virtual_matrix_acoustic_noise COMMAND test_virtual_matrix_gui)
    set(_virtual_matrix_tests virtual_matrix_gui virtual_matrix_gui_noise
                              virtual_matrix_acoustic virtual_matrix_acoustic_noise)
    set_tests_properties(${_virtual_matrix_tests} PROPERTIES
      LABELS "gui;matrix" TIMEOUT 360 RUN_SERIAL TRUE SKIP_RETURN_CODE 77
      ENVIRONMENT "XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/virtual-tests/matrix_gui/data"
      FAIL_REGULAR_EXPRESSION "Matrix virtual failure")
    set_tests_properties(virtual_matrix_acoustic virtual_matrix_acoustic_noise PROPERTIES TIMEOUT 90)
    set_property(TEST virtual_matrix_acoustic virtual_matrix_acoustic_noise APPEND PROPERTY
      ENVIRONMENT "DATAPUMP_TEST_MATRIX_ACOUSTIC=1")
    set_property(TEST virtual_matrix_gui_noise virtual_matrix_acoustic_noise APPEND PROPERTY
      ENVIRONMENT "DATAPUMP_TEST_MATRIX_NOISE=1")
    # The opt-in Auto profile includes a 491.52 s word and the rest of its pass.
    set_tests_properties(virtual_matrix_gui PROPERTIES TIMEOUT 750)
    foreach(_case IN LISTS _virtual_matrix_tests)
      set(_expected "Matrix virtual guest decoded")
      if(_case MATCHES "_noise$")
        set(_expected "Matrix virtual guest rejected")
      endif()
      set_tests_properties(${_case} PROPERTIES PASS_REGULAR_EXPRESSION
        "${_expected}.*Matrix virtual host played|Matrix virtual host played.*${_expected}")
    endforeach()
    target_compile_definitions(test_virtual_gui PRIVATE
      SONATE_IF_ARCHIVE="${CMAKE_CURRENT_SOURCE_DIR}/_ref/satellites/SONATE-2/20270101-1105")
    add_test(NAME virtual_psk_gui COMMAND test_virtual_gui)
    set_tests_properties(virtual_psk_gui PROPERTIES LABELS "gui;legacy" TIMEOUT 75 RUN_SERIAL TRUE
      ENVIRONMENT "DATAPUMP_TEST_GUI_PSK31=1;XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/virtual-tests/gui/psk-data"
      PASS_REGULAR_EXPRESSION "PSK31 guest waterfall copied.*PSK31 host played"
      FAIL_REGULAR_EXPRESSION "PSK31 GUI failure")
    add_test(NAME virtual_tunnel_gui COMMAND test_virtual_gui)
    set_tests_properties(virtual_tunnel_gui PROPERTIES LABELS "gui;tunnel" TIMEOUT 480 RUN_SERIAL TRUE
      ENVIRONMENT "DATAPUMP_TEST_GUI_TUNNEL=1;XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/virtual-tests/gui/tunnel-data"
      PASS_REGULAR_EXPRESSION "Virtual GUI guest displayed the scheduled page.*Virtual GUI host completed playback"
      FAIL_REGULAR_EXPRESSION "Virtual GUI Tunnel failure")
    # These checks require specific historical passes and Doppler misses.
    target_sources(test_virtual_scene PRIVATE tests/virtual_satellite_elements.cpp)
    target_sources(test_virtual_practice PRIVATE tests/virtual_satellite_elements.cpp)
    set_tests_properties(virtual_operating PROPERTIES FAIL_REGULAR_EXPRESSION "virtual guest test failed")
    target_sources(test_virtual_satellite PRIVATE tests/virtual_satellite_elements.cpp)
    set_tests_properties(virtual_satellite virtual_scene virtual_practice PROPERTIES
      ENVIRONMENT "XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/virtual-tests/satellite/data")
    add_executable(test_virtual_tunnel tests/test_virtual_tunnel.cpp)
    target_include_directories(test_virtual_tunnel PRIVATE src)
    target_compile_options(test_virtual_tunnel PRIVATE -UNDEBUG)
    target_link_libraries(test_virtual_tunnel PRIVATE datapump_gui_application datapump_tunnel
      datapump_satellite datapump_legacy datapump_legacy_ftx datapump_matrix datapump)
    set_target_properties(test_virtual_tunnel PROPERTIES
      RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/virtual-tests/tunnel")
    add_test(NAME virtual_tunnel COMMAND test_virtual_tunnel)
    set_tests_properties(virtual_tunnel PROPERTIES LABELS "gui;tunnel" TIMEOUT 120
      ENVIRONMENT "XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/virtual-tests/tunnel/data"
      PASS_REGULAR_EXPRESSION "virtual Tunnel guest decoded the scheduled page"
      FAIL_REGULAR_EXPRESSION "virtual Tunnel guest failed|virtual Satellite Tunnel test failed")
    add_test(NAME virtual_tunnel_aged COMMAND test_virtual_tunnel)
    set_tests_properties(virtual_tunnel_aged PROPERTIES LABELS "gui;tunnel" TIMEOUT 120
      ENVIRONMENT "DATAPUMP_TEST_TUNNEL_AGED=1;XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/virtual-tests/tunnel/aged-data"
      PASS_REGULAR_EXPRESSION "Aged virtual guest received [0-9]+ strong positions without a page"
      FAIL_REGULAR_EXPRESSION "virtual Tunnel guest failed|virtual Satellite Tunnel test failed")
  endif()
  add_executable(test_gui_launch_command tests/test_gui_launch_command.cpp)
  target_link_libraries(test_gui_launch_command PRIVATE datapump_gui_application datapump)
  add_test(NAME gui_launch_command COMMAND test_gui_launch_command)
  add_executable(test_gui_overlay tests/test_gui_overlay.cpp)
  target_link_libraries(test_gui_overlay PRIVATE datapump_gui_application)
  add_test(NAME gui_overlay COMMAND test_gui_overlay)
  add_test(NAME gui_adapter_boundary COMMAND ${CMAKE_COMMAND}
    -DROOT=${CMAKE_CURRENT_SOURCE_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/gui_adapter_boundary.cmake)
  add_test(NAME gui_boundary_regression COMMAND ${CMAKE_COMMAND}
    -DROOT=${CMAKE_CURRENT_SOURCE_DIR} -DBINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/gui_boundary_regression.cmake)
  add_executable(test_gui_native tests/test_gui_native.cpp)
  target_include_directories(test_gui_native PRIVATE src/gui)
  target_link_libraries(test_gui_native PRIVATE datapump_gui_application datapump)
  add_test(NAME gui_native_policy COMMAND test_gui_native)
  if(DATAPUMP_BUILD_GUI AND DATAPUMP_GUI_BACKEND STREQUAL "rev")
    add_executable(test_rev_style tests/test_rev_style.cpp)
    set_target_properties(test_rev_style PROPERTIES CXX_STANDARD 23 CXX_SCAN_FOR_MODULES ON)
    target_link_libraries(test_rev_style PRIVATE datapump_rev)
    add_test(NAME rev_style COMMAND test_rev_style)
    set_tests_properties(rev_style PROPERTIES LABELS "gui")
    add_executable(test_rev_adapter tests/test_rev_adapter.cpp src/gui/rev_platform.cpp)
    set_target_properties(test_rev_adapter PROPERTIES CXX_STANDARD 23 CXX_SCAN_FOR_MODULES ON)
    target_link_libraries(test_rev_adapter PRIVATE datapump_gui_application datapump_rev)
    add_executable(test_rev_coordinates tests/test_rev_coordinates.cpp)
    set_target_properties(test_rev_coordinates PROPERTIES CXX_STANDARD 23 CXX_SCAN_FOR_MODULES ON)
    target_link_libraries(test_rev_coordinates PRIVATE datapump_rev ${CMAKE_DL_LIBS})
    add_executable(test_rev_platform tests/test_rev_platform.cpp src/gui/rev_platform.cpp)
    target_include_directories(test_rev_platform PRIVATE src/gui include)
    if(WIN32)
      target_link_libraries(test_rev_platform PRIVATE user32 shell32)
    else()
      target_link_libraries(test_rev_platform PRIVATE X11::X11)
    endif()
  endif()
  if(DATAPUMP_BUILD_GUI)
    add_test(NAME gui_self_check COMMAND datapump-gui --self-check)
    set_tests_properties(gui_self_check PROPERTIES LABELS "gui")
    if(DATAPUMP_TEST_NATIVE_GUI)
      set(GUI_SMOKE_TIMEOUT 300 CACHE STRING "Overall native GUI workflow allowance in seconds (10 to 1200)")
      include("${CMAKE_CURRENT_SOURCE_DIR}/tools/gui-smoke-timeout.cmake")
      add_test(NAME gui_workflow COMMAND datapump-gui --smoke-test --smoke-timeout "${GUI_SMOKE_TIMEOUT}")
      set_tests_properties(gui_workflow PROPERTIES LABELS "gui;native_gui"
        TIMEOUT "${GUI_SMOKE_PROCESS_TIMEOUT}" RUN_SERIAL TRUE)
      if(DATAPUMP_GUI_BACKEND STREQUAL "fltk")
        add_test(NAME gui_adapter_conformance COMMAND test_fltk_adapter)
        add_test(NAME gui_document_conformance COMMAND test_fltk_document)
        set_tests_properties(gui_document_conformance PROPERTIES LABELS "gui;native_gui" TIMEOUT 60 RUN_SERIAL TRUE)
      else()
        add_test(NAME gui_adapter_conformance COMMAND test_rev_adapter)
        add_test(NAME gui_platform_conformance COMMAND test_rev_platform)
        add_test(NAME gui_coordinates_1x COMMAND test_rev_coordinates 1)
        add_test(NAME gui_coordinates_2x COMMAND test_rev_coordinates 2)
        set_tests_properties(gui_platform_conformance gui_coordinates_1x gui_coordinates_2x
          PROPERTIES LABELS "gui;native_gui" TIMEOUT 90 RUN_SERIAL TRUE)
      endif()
      set_tests_properties(gui_adapter_conformance PROPERTIES LABELS "gui;native_gui" TIMEOUT 330 RUN_SERIAL TRUE)
    endif()
  endif()
  if(UNIX)
    add_library(alsa_stub SHARED tests/alsa_stub.cpp)
    set_target_properties(alsa_stub PROPERTIES OUTPUT_NAME asound SOVERSION 2
      LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/audio-test-lib")
    add_executable(test_alsa_audio tests/test_alsa_audio.cpp src/audio.cpp src/resampler.cpp)
    target_include_directories(test_alsa_audio PRIVATE include tests)
    target_compile_definitions(test_alsa_audio PRIVATE DATAPUMP_ALSA_STUB)
    target_link_libraries(test_alsa_audio PRIVATE alsa_stub datapump Threads::Threads ${CMAKE_DL_LIBS})
    add_test(NAME alsa_audio_contract COMMAND test_alsa_audio)
    add_test(NAME alsa_exclusive_default COMMAND test_alsa_audio --exclusive-default)
    set_tests_properties(alsa_exclusive_default PROPERTIES LABELS audio TIMEOUT 15)
    add_test(NAME alsa_interleave_playback COMMAND test_alsa_audio --interleave)
    add_test(NAME alsa_continuous_clock COMMAND test_alsa_audio --continuous-clock)
    set_tests_properties(alsa_continuous_clock PROPERTIES LABELS "contract;audio" TIMEOUT 30)
    add_executable(test_windows_audio tests/test_windows_audio.cpp src/audio.cpp src/resampler.cpp)
    target_link_libraries(test_windows_audio PRIVATE datapump_background_noise)
    target_include_directories(test_windows_audio PRIVATE tests/winmm_stub include)
    target_compile_definitions(test_windows_audio PRIVATE _WIN32)
    add_executable(test_fast_native_capture_alsa_contract
      tests/test_fast_native_capture_backend_contract.cpp
      src/audio.cpp src/resampler.cpp)
    target_include_directories(test_fast_native_capture_alsa_contract PRIVATE include tests)
    target_compile_definitions(test_fast_native_capture_alsa_contract PRIVATE DATAPUMP_ALSA_STUB)
    target_link_libraries(test_fast_native_capture_alsa_contract PRIVATE
      alsa_stub datapump Threads::Threads ${CMAKE_DL_LIBS})
    add_executable(test_fast_native_capture_windows_contract
      tests/test_fast_native_capture_backend_contract.cpp
      src/audio.cpp src/resampler.cpp)
    target_include_directories(test_fast_native_capture_windows_contract PRIVATE tests/winmm_stub include)
    target_compile_definitions(test_fast_native_capture_windows_contract PRIVATE _WIN32)
    target_link_libraries(test_fast_native_capture_windows_contract PRIVATE datapump_background_noise)
    add_test(NAME fast_native_capture_alsa_contract COMMAND test_fast_native_capture_alsa_contract)
    add_test(NAME fast_native_capture_windows_contract COMMAND test_fast_native_capture_windows_contract)
    set_tests_properties(fast_native_capture_alsa_contract fast_native_capture_windows_contract
      PROPERTIES LABELS "fast;audio" TIMEOUT 30)
    if(DATAPUMP_SANITIZERS AND NOT MSVC)
      foreach(audio_test test_windows_audio test_alsa_audio alsa_stub
          test_fast_native_capture_alsa_contract test_fast_native_capture_windows_contract)
        target_compile_options(${audio_test} PRIVATE -O1 -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(${audio_test} PRIVATE -fsanitize=address,undefined)
      endforeach()
    endif()
    add_test(NAME windows_audio_contract COMMAND test_windows_audio)
  endif()
  if(WIN32)
    add_executable(test_windows_wasapi_contract tests/test_windows_wasapi_contract.cpp)
    target_include_directories(test_windows_wasapi_contract PRIVATE include src)
    target_link_libraries(test_windows_wasapi_contract PRIVATE ole32 uuid Threads::Threads)
    add_test(NAME windows_wasapi_contract COMMAND test_windows_wasapi_contract)
    set_tests_properties(windows_wasapi_contract PROPERTIES LABELS "fast;audio" TIMEOUT 15)
  endif()
  add_executable(test_fast_wasapi_timing tests/test_fast_wasapi_timing.cpp)
  target_include_directories(test_fast_wasapi_timing PRIVATE include src)
  add_test(NAME fast_wasapi_timing COMMAND test_fast_wasapi_timing)
  set_tests_properties(fast_wasapi_timing PROPERTIES LABELS "fast;audio" TIMEOUT 15)
  # Broker exercises an injected capture provider; it does not open a device.
  # The production native and host audio objects each own their own broker.
  add_executable(test_audio_entropy EXCLUDE_FROM_ALL tests/test_audio_entropy.cpp src/audio_entropy.cpp)
  target_compile_definitions(test_audio_entropy PRIVATE DATAPUMP_AUDIO_ENTROPY_TESTING=1)
  target_link_libraries(test_audio_entropy PRIVATE datapump Threads::Threads)
  add_test(NAME audio_entropy COMMAND test_audio_entropy)
  set_tests_properties(audio_entropy PROPERTIES LABELS "regular;frontends" TIMEOUT 90)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # Run the real parent adapter against a test-only sibling helper. The
    # fixture cannot be selected by a production executable.
    set(_entropy_test_dir "${CMAKE_CURRENT_BINARY_DIR}/audio-entropy-adapter-test")
    add_executable(audio_entropy_fake_helper EXCLUDE_FROM_ALL tests/audio_entropy_fake_helper.cpp)
    set_target_properties(audio_entropy_fake_helper PROPERTIES
      OUTPUT_NAME datapump-audio-entropy RUNTIME_OUTPUT_DIRECTORY "${_entropy_test_dir}")
    add_executable(test_audio_entropy_process EXCLUDE_FROM_ALL
      tests/test_audio_entropy_process.cpp src/audio_entropy_process.cpp)
    target_include_directories(test_audio_entropy_process PRIVATE include src)
    target_link_libraries(test_audio_entropy_process PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
    # Intercept only this test executable's OS calls; production retains the
    # real syscall and entropy interfaces.
    target_link_options(test_audio_entropy_process PRIVATE "-Wl,--wrap=syscall,--wrap=getrandom")
    set_target_properties(test_audio_entropy_process PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${_entropy_test_dir}")
    add_dependencies(test_audio_entropy_process audio_entropy_fake_helper)
    add_test(NAME audio_entropy_process COMMAND test_audio_entropy_process)
    set_tests_properties(audio_entropy_process PROPERTIES LABELS "regular;frontends" TIMEOUT 60)
    # Exercise the production broker and process adapter together with a
    # separately located synthetic child; no production executable can select it.
    set(_entropy_e2e_dir "${CMAKE_CURRENT_BINARY_DIR}/audio-entropy-e2e-test")
    add_executable(audio_entropy_e2e_helper EXCLUDE_FROM_ALL tests/audio_entropy_e2e_helper.cpp)
    set_target_properties(audio_entropy_e2e_helper PROPERTIES
      OUTPUT_NAME datapump-audio-entropy RUNTIME_OUTPUT_DIRECTORY "${_entropy_e2e_dir}")
    add_executable(test_audio_entropy_e2e EXCLUDE_FROM_ALL tests/test_audio_entropy_e2e.cpp
      src/audio_entropy.cpp src/audio_entropy_process.cpp)
    target_compile_definitions(test_audio_entropy_e2e PRIVATE DATAPUMP_AUDIO_ENTROPY_PROCESS=1)
    target_include_directories(test_audio_entropy_e2e PRIVATE include src)
    target_link_libraries(test_audio_entropy_e2e PRIVATE datapump Threads::Threads ${CMAKE_DL_LIBS})
    set_target_properties(test_audio_entropy_e2e PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${_entropy_e2e_dir}")
    add_dependencies(test_audio_entropy_e2e audio_entropy_e2e_helper)
    add_test(NAME audio_entropy_e2e COMMAND test_audio_entropy_e2e)
    set_tests_properties(audio_entropy_e2e PROPERTIES LABELS "regular;frontends" TIMEOUT 60)
    # The helper's actual isolation filter runs over a synthetic capture
    # provider so process-creation restrictions are verified without hardware.
    add_executable(test_audio_entropy_helper_filter EXCLUDE_FROM_ALL
      src/audio_entropy_helper.cpp tests/audio_entropy_filter_capture_stub.cpp)
    target_include_directories(test_audio_entropy_helper_filter PRIVATE include src)
    target_link_libraries(test_audio_entropy_helper_filter PRIVATE datapump_native_offline Threads::Threads)
  endif()
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT BUILD_SHARED_LIBS)
    # Wrap only the test binary's OS RNG to exercise failures and round order.
    add_executable(test_keyfile_entropy EXCLUDE_FROM_ALL tests/test_keyfile_entropy.cpp)
    target_link_libraries(test_keyfile_entropy PRIVATE datapump)
    target_link_options(test_keyfile_entropy PRIVATE "-Wl,--wrap=getrandom")
    add_test(NAME keyfile_entropy COMMAND test_keyfile_entropy)
    set_tests_properties(keyfile_entropy PROPERTIES LABELS "regular" TIMEOUT 30)
  endif()
  find_package(Python3 QUIET COMPONENTS Interpreter)
  if(Python3_FOUND)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND TARGET datapump_audio_native)
      add_executable(audio_stream EXCLUDE_FROM_ALL tools/audio-stream.cpp)
      target_link_libraries(audio_stream PRIVATE datapump_audio_native datapump)
      add_test(NAME audio_stream COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_audio_stream.py $<TARGET_FILE:audio_stream>)
      add_custom_target(test_audio_stream DEPENDS audio_stream)
      set_tests_properties(audio_stream PROPERTIES LABELS "contract" TIMEOUT 30)
    endif()
    if(TARGET matrix_simulation)
      add_test(NAME matrix_simulation_replay COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_matrix_simulation_replay.py $<TARGET_FILE:matrix_simulation>)
      set_tests_properties(matrix_simulation_replay PROPERTIES RUN_SERIAL TRUE)
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
      add_test(NAME audio_entropy_helper_filter COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_audio_entropy_filter.py $<TARGET_FILE:test_audio_entropy_helper_filter>)
      set_tests_properties(audio_entropy_helper_filter PROPERTIES LABELS "regular;frontends" TIMEOUT 30)
    endif()
    if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
      add_test(NAME build_native_source_bundle COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_source_bundle.py)
      set_tests_properties(build_native_source_bundle PROPERTIES TIMEOUT 60
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()
    add_test(NAME background_noise_cli COMMAND ${Python3_EXECUTABLE}
      ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_background_noise_cli.py $<TARGET_FILE:background_noise>)
    add_custom_target(test_background_noise_cli DEPENDS background_noise)
    set_tests_properties(background_noise_cli PROPERTIES LABELS "contract" TIMEOUT 30)
    if(CMAKE_OBJDUMP AND CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$"
        AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64|aarch64|arm64)$"
        AND CMAKE_SIZEOF_VOID_P EQUAL 8
        AND NOT DATAPUMP_SANITIZERS)
      # Inspect the optimized C witness linked into its semantic test. This
      # check is compiler/architecture-specific, not a proof about every CPU.
      add_test(NAME build_speculation_codegen COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_speculation_codegen.py
        --objdump ${CMAKE_OBJDUMP} $<TARGET_FILE:test_speculation>)
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
      add_test(NAME build_ic7100_usb_access COMMAND ${Python3_EXECUTABLE} -B
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_ic7100_usb_access.py)
    endif()
    add_test(NAME build_wrapper COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_build_wrapper.py)
    add_test(NAME build_capacity COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_build_capacity.py)
    add_test(NAME build_wasm_sdk COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_wasm_sdk.py)
    add_test(NAME build_package_wasm COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_package_wasm.py)
    add_test(NAME build_preview COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_preview.py)
    set_tests_properties(build_wasm_sdk build_package_wasm build_preview PROPERTIES LABELS "web;build")
    set_tests_properties(build_preview PROPERTIES TIMEOUT 30)
    add_test(NAME build_gui_smoke_runner COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_gui_smoke_runner.py)
    add_test(NAME build_native_tests_runner COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_tests_runner.py)
    add_test(NAME build_ci_workflows COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_ci_workflows.py)
    add_test(NAME build_ci_tests COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_ci_tests.py)
    add_test(NAME build_resource_results COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_resource_results.py)
    add_test(NAME build_dependencies COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_build_dependencies.py)
    add_test(NAME build_release COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_release.py)
    add_test(NAME build_release_web COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_release_web.py)
    add_test(NAME build_wasm_sdk_release COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_wasm_sdk_release.py)
    add_test(NAME build_release_dependencies COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_release_dependencies.py)
    add_test(NAME build_certify_release COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_certify_release.py)
    add_test(NAME build_verify_latest_release COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_verify_latest_release.py)
    add_test(NAME build_windows_certification COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_windows_certification.py)
    add_test(NAME build_windows_base COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_windows_base.py)
    if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
      add_test(NAME build_native_sdl COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_native_sdl.py)
      add_test(NAME build_ci_apt COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_ci_apt.py)
      add_test(NAME build_arch_release COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_arch_release.py)
      add_test(NAME build_gentoo_sync COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_gentoo_sync.py)
      add_test(NAME build_distro_release COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_distro_release.py)
      add_test(NAME build_apt_release COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_apt_release.py)
      add_test(NAME build_release_rev_tools COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_release_rev_tools.py)
      add_test(NAME build_sdk_release COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_sdk_release.py)
      add_test(NAME build_source_sdk COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_source_sdk.py)
      add_test(NAME build_sdk_runtime COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_sdk_build.py)
      if(DATAPUMP_SDK_ROOT)
        set_tests_properties(build_source_sdk PROPERTIES ENVIRONMENT
          "DATAPUMP_TEST_CXX_COMPILER=${CMAKE_CXX_COMPILER};DATAPUMP_TEST_READELF=${CMAKE_READELF};DATAPUMP_TEST_PATCHELF=${DATAPUMP_SDK_ROOT}/bin/patchelf")
        set_tests_properties(build_sdk_runtime PROPERTIES ENVIRONMENT
          "DATAPUMP_TEST_C_COMPILER=${CMAKE_C_COMPILER};DATAPUMP_TEST_CXX_COMPILER=${CMAKE_CXX_COMPILER};DATAPUMP_TEST_OBJDUMP=${CMAKE_OBJDUMP};DATAPUMP_TEST_SYSROOT=${CMAKE_SYSROOT}")
      endif()
    endif()
    add_test(NAME fast_snr COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_fast_snr.py $<TARGET_FILE:fast_regression>)
    add_test(NAME fast_manual_cases COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_fast_manual_cases.py)
    set_tests_properties(fast_snr PROPERTIES LABELS "fast_regression")
    if(DATAPUMP_BUILD_CLI)
      add_test(NAME fast_cable_benchmark COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_fast_cable_benchmark.py $<TARGET_FILE:pump>)
      add_test(NAME fast_cli COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_fast_cli.py $<TARGET_FILE:pump>)
    endif()
  endif()
endif()
if(NOT DATAPUMP_BUILD_WASM)
  set(_datapump_mock_audio_tests test_tunnel_radio test_legacy_session test_legacy_satellite_if test_fast_session test_fast_telemetry
    test_gui_recovery test_gui_recovery_radio test_gui_legacy_live test_gui_fast_live test_gui_matrix_duplex test_satellite_live test_satellite_transceiver test_fast_native_session_rate_contract)
  set(_datapump_direct_audio_tests test_alsa_audio test_windows_audio
    test_fast_native_capture_alsa_contract test_fast_native_capture_windows_contract)
  get_property(_datapump_native_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
  foreach(_target IN LISTS _datapump_native_targets)
    get_target_property(_type ${_target} TYPE)
    get_target_property(_links ${_target} LINK_LIBRARIES)
    if(_target IN_LIST _datapump_mock_audio_tests)
      target_sources(${_target} PRIVATE src/audio_policy.cpp src/audio_entropy.cpp)
      if(WIN32 AND _target MATCHES "^(test_fast_session|test_gui_fast_live)$")
        target_compile_definitions(${_target} PRIVATE DATAPUMP_WINDOWS_WASAPI=1)
      endif()
    elseif(_target IN_LIST _datapump_direct_audio_tests)
      target_sources(${_target} PRIVATE src/audio_policy.cpp)
    elseif(_type STREQUAL "EXECUTABLE" AND
        ("datapump_gui_application" IN_LIST _links OR
         "datapump_terminal_ui" IN_LIST _links OR "datapump_framebuffer" IN_LIST _links OR
         _target MATCHES "^(pump|datapump-gui|datapump-tui|datapump-fb|test_gui_|test_fast_|test_legacy_|fast_|acoustic_)" OR
         _target MATCHES "^test_(binary_editor|inspection_page|gui_bitmaps)$"))
      target_link_libraries(${_target} PRIVATE datapump_audio_native)
      add_dependencies(${_target} datapump-audio-entropy)
    endif()
  endforeach()
  foreach(_target datapump_framebuffer datapump_terminal_ui)
    if(TARGET ${_target})
      target_link_libraries(${_target} PRIVATE datapump_audio_native)
      add_dependencies(${_target} datapump-audio-entropy)
    endif()
  endforeach()
endif()
include(cmake/WebFrontends.cmake)
add_custom_target(datapump-apps DEPENDS ${datapump_executables} ${datapump_app_dependencies})
if(DATAPUMP_BUILD_FRAMEBUFFER_LIBRARY)
  add_dependencies(datapump-apps datapump_framebuffer)
endif()
install(FILES README.md LICENSE DESTINATION share/doc/datapump)
option(DATAPUMP_INSTALL_VALIDATION_DATA "Include historical validation captures/logs in the installed bundle" OFF)
if(DATAPUMP_INSTALL_VALIDATION_DATA)
  install(DIRECTORY docs/ DESTINATION share/doc/datapump/docs)
else()
  install(DIRECTORY docs/ DESTINATION share/doc/datapump/docs PATTERN validation-data EXCLUDE)
endif()
install(FILES third_party/README.md third_party/FLTK-SOURCE.md DESTINATION share/doc/datapump/third_party)
install(FILES
  _ref/satellite/Astra-6.3/station-time-NOTICE.txt
  _ref/satellite/Astra-6.3/station-time-boundary-license.txt
  _ref/satellite/Astra-6.3/station-time-iana-license.txt
  DESTINATION share/doc/datapump/third_party/station-time)
# Distribute the data transformation alongside the notices as inert text.
install(FILES _ref/satellite/Astra-6.3/tools/station-time-data.py
  DESTINATION share/doc/datapump/third_party/station-time RENAME station-time-method.txt)
foreach(dependency qrcodegen xz ldpc rev build-support vkfft sgp4)
  file(GLOB _dependency_notices "third_party/${dependency}/*.md"
    "third_party/${dependency}/*LICENSE*" "third_party/${dependency}/COPYING*"
    "third_party/${dependency}/NOTICE" "third_party/${dependency}/UPSTREAM.json" "third_party/${dependency}/*.sha256"
    "third_party/${dependency}/debian-13-amd64.json")
  install(FILES ${_dependency_notices} DESTINATION share/doc/datapump/third_party/${dependency})
endforeach()
install(FILES third_party/fltk/COPYING DESTINATION share/doc/datapump/third_party/fltk)
install(FILES third_party/qrcodegen/LICENSE DESTINATION share/doc/datapump RENAME QR-LICENSE)
install(FILES third_party/xz/COPYING.0BSD DESTINATION share/doc/datapump RENAME XZ-LICENSE)
install(FILES third_party/xz/README.datapump.md DESTINATION share/doc/datapump RENAME XZ-SOURCE.md)
install(FILES third_party/ldpc/LICENSE DESTINATION share/doc/datapump RENAME LDPC-LICENSE)
install(FILES third_party/ldpc/WIFI-LICENSE DESTINATION share/doc/datapump RENAME LDPC-WIFI-LICENSE)
install(FILES third_party/botan/LICENSE DESTINATION share/doc/datapump RENAME BOTAN-LICENSE)
install(FILES third_party/ft8_lib/LICENSE DESTINATION share/doc/datapump RENAME FT8-LICENSE)
install(FILES third_party/ft8_lib/fft/LICENSE DESTINATION share/doc/datapump RENAME KISS-FFT-LICENSE)
install(FILES third_party/ft8_lib/fft/COPYING DESTINATION share/doc/datapump RENAME KISS-FFT-COPYING)
install(FILES third_party/sqisign/LICENSE DESTINATION share/doc/datapump RENAME SQISIGN-LICENSE)
install(FILES third_party/sqisign/NOTICE DESTINATION share/doc/datapump RENAME SQISIGN-NOTICE)
install(FILES third_party/fast-signatures/falcon1024/LICENSE DESTINATION share/doc/datapump RENAME FALCON-LICENSE)
install(FILES third_party/fast-signatures/ml-dsa/LICENSE DESTINATION share/doc/datapump RENAME ML-DSA-LICENSE)
install(FILES third_party/ldpc/README.md DESTINATION share/doc/datapump RENAME LDPC-SOURCE.md)
include(cmake/BuildInfo.cmake)
if(NOT DATAPUMP_BUILD_WASM AND datapump_executables)
  include(cmake/Portable.cmake)
  datapump_install_native(TARGETS ${datapump_executables})
endif()
if(BUILD_TESTING AND DATAPUMP_PORTABLE AND NOT DATAPUMP_BUILD_WASM)
  add_test(NAME packaging_support COMMAND ${CMAKE_COMMAND}
    -DBINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}/packaging-fixture
    -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/packaging_support.cmake)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND DATAPUMP_STATIC_GNU_RUNTIME)
    add_test(NAME packaging_cxx_runtime COMMAND ${CMAKE_COMMAND}
      -DBINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}/packaging-cxx-runtime
      -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
      -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/packaging_cxx_runtime.cmake)
  endif()
  if(NOT DATAPUMP_SANITIZERS)
    add_test(NAME native_relocation COMMAND ${CMAKE_COMMAND}
      -DBUILD_DIR=${CMAKE_CURRENT_BINARY_DIR} -DCONFIG=$<CONFIG>
      -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/package_native.cmake)
  endif()
endif()
if(BUILD_TESTING)
  if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND NOT DATAPUMP_BUILD_WASM)
    add_test(NAME sdk_packaging COMMAND ${CMAKE_COMMAND}
      -DBINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}/sdk-packaging-fixture
      -DC_COMPILER=${CMAKE_C_COMPILER} -DOBJDUMP=${CMAKE_OBJDUMP}
      -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/sdk_packaging.cmake)
    set_tests_properties(sdk_packaging PROPERTIES LABELS "build;packaging")
  endif()
  include(cmake/TestGroups.cmake)
endif()
set(CPACK_PACKAGE_NAME DataPump)
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
if(DATAPUMP_BUILD_WASM)
  set(CPACK_PACKAGE_FILE_NAME "DataPump-${PROJECT_VERSION}-wasm")
else()
  set(CPACK_PACKAGE_FILE_NAME "DataPump-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}-native")
endif()
if(DATAPUMP_BUILD_GUI)
  string(APPEND CPACK_PACKAGE_FILE_NAME "-${DATAPUMP_GUI_BACKEND}")
endif()
set(CPACK_PACKAGE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/releases")
set(CPACK_GENERATOR "TGZ;ZIP")
include(CPack)
