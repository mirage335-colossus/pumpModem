cmake_minimum_required(VERSION 3.21)
project(matrix_detector_mockup LANGUAGES CXX)

get_filename_component(repo_root "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
find_package(FLTK 1.4 CONFIG REQUIRED HINTS "${repo_root}/build/dev/third_party/fltk")
find_package(Threads REQUIRED)
find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)

add_executable(matrix-detector-mockup
    mockup.cpp
    blind-data-search.cpp
    blind-fsk-check.cpp
    blind-helper.cpp
    blind-source.cpp
    cover-cancellation.cpp
    cover-observers.cpp
    diffuse-cover-sweep.cpp
    soft-cover-check.cpp
    unassisted-link-check.cpp
    long-link-check.cpp
    helper-beacon.cpp
    noise-cover.cpp
    processing-telemetry.cpp
    radio-drive.cpp
    ../block-reception/block_reception.cpp
    ../block-reception/long-capture.cpp
    "${repo_root}/src/search_fft.cpp"
    "${repo_root}/src/resampler.cpp"
    "${repo_root}/src/helper_carrier.cpp"
    "${repo_root}/src/helper_metadata.cpp"
    "${repo_root}/src/crypto.cpp"
    "${repo_root}/src/serpent.cpp"
    "${repo_root}/src/execution_resources.cpp"
    "${repo_root}/src/gui/resource_monitor.cpp"
    "${repo_root}/src/execution.cpp")
target_compile_features(matrix-detector-mockup PRIVATE cxx_std_20)
target_compile_definitions(matrix-detector-mockup PRIVATE MATRIX_DETECTOR_MOCKUP)
target_include_directories(matrix-detector-mockup PRIVATE "${repo_root}/include" "${repo_root}/src")
target_link_libraries(matrix-detector-mockup PRIVATE fltk::fltk Threads::Threads OpenSSL::Crypto ${CMAKE_DL_LIBS})
if(WIN32)
    target_link_libraries(matrix-detector-mockup PRIVATE bcrypt advapi32 psapi)
endif()

enable_testing()
add_test(NAME matrix-detector-replay COMMAND matrix-detector-mockup --check)
add_test(NAME matrix-detector-simulation COMMAND matrix-detector-mockup --check-simulation)
add_test(NAME matrix-detector-blind-fsk COMMAND matrix-detector-mockup --check-blind-fsk)
add_test(NAME matrix-detector-noise-cover COMMAND matrix-detector-mockup --check-cover)
add_test(NAME matrix-detector-radio-power COMMAND matrix-detector-mockup --check-radio-power)
add_test(NAME matrix-detector-keyed-cover COMMAND matrix-detector-mockup --check-keyed-cover)
add_test(NAME matrix-detector-diffuse-cover COMMAND matrix-detector-mockup --check-diffuse-cover)
add_test(NAME matrix-detector-soft-cover COMMAND matrix-detector-mockup --check-soft-cover)
add_test(NAME matrix-detector-unassisted-link COMMAND matrix-detector-mockup --check-unassisted-link)
add_test(NAME matrix-detector-long-link COMMAND matrix-detector-mockup --check-long-fsk-link)
add_test(NAME matrix-detector-long-capture COMMAND matrix-detector-mockup --check-long-capture)
add_test(NAME matrix-detector-unassisted-arrival COMMAND matrix-detector-mockup --check-unassisted-arrival)
add_test(NAME matrix-detector-unassisted-clock COMMAND matrix-detector-mockup --check-unassisted-clock)
add_executable(matrix-playback-check playback-check.cpp)
target_compile_features(matrix-playback-check PRIVATE cxx_std_20)
add_test(NAME matrix-playback-timeline COMMAND matrix-playback-check)
