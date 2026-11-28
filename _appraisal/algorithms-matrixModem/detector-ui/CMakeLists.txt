cmake_minimum_required(VERSION 3.21)
project(matrix_detector_mockup LANGUAGES CXX)

get_filename_component(repo_root "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
find_package(FLTK 1.4 CONFIG REQUIRED HINTS "${repo_root}/build/dev/third_party/fltk")

add_executable(matrix-detector-mockup
    mockup.cpp
    ../block-reception/block_reception.cpp
    "${repo_root}/src/search_fft.cpp")
target_compile_features(matrix-detector-mockup PRIVATE cxx_std_20)
target_compile_definitions(matrix-detector-mockup PRIVATE MATRIX_DETECTOR_MOCKUP)
target_include_directories(matrix-detector-mockup PRIVATE "${repo_root}/include" "${repo_root}/src")
target_link_libraries(matrix-detector-mockup PRIVATE fltk::fltk)

enable_testing()
add_test(NAME matrix-detector-replay COMMAND matrix-detector-mockup --check)
