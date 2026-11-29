cmake_minimum_required(VERSION 3.21)
project(matrix_detector_mockup LANGUAGES CXX)

get_filename_component(repo_root "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
find_package(FLTK 1.4 CONFIG REQUIRED HINTS "${repo_root}/build/dev/third_party/fltk")
find_package(Threads REQUIRED)
find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)

set(MATRIX_VULKAN AUTO CACHE STRING "Build the Matrix Vulkan word search (AUTO, ON, or OFF)")
set_property(CACHE MATRIX_VULKAN PROPERTY STRINGS AUTO ON OFF)
if(NOT MATRIX_VULKAN MATCHES "^(AUTO|ON|OFF)$")
    message(FATAL_ERROR "MATRIX_VULKAN must be AUTO, ON, or OFF")
endif()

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
    word-search.cpp
    word-search-check.cpp
    word-search-vulkan.cpp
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
    "${repo_root}/src/execution.cpp"
    "${repo_root}/src/triad_receiver_executor.cpp")
target_compile_features(matrix-detector-mockup PRIVATE cxx_std_20)
target_compile_definitions(matrix-detector-mockup PRIVATE MATRIX_DETECTOR_MOCKUP)
target_include_directories(matrix-detector-mockup PRIVATE "${repo_root}/include" "${repo_root}/src")
target_link_libraries(matrix-detector-mockup PRIVATE fltk::fltk Threads::Threads OpenSSL::Crypto ${CMAKE_DL_LIBS})
if(WIN32)
    target_link_libraries(matrix-detector-mockup PRIVATE bcrypt advapi32 psapi)
endif()

function(configure_matrix_vulkan)
    if(MATRIX_VULKAN STREQUAL "OFF")
        message(STATUS "Matrix Vulkan word search disabled")
        return()
    endif()
    if(NOT CMAKE_SYSTEM_NAME MATCHES "^(Linux|Windows)$")
        if(MATRIX_VULKAN STREQUAL "ON")
            message(FATAL_ERROR "Matrix Vulkan word search requires native Linux or Windows")
        endif()
        return()
    endif()

    if(NOT CMAKE_CROSSCOMPILING AND DEFINED ENV{VULKAN_SDK})
        set(vulkan_sdk "$ENV{VULKAN_SDK}")
        list(APPEND CMAKE_PREFIX_PATH "${vulkan_sdk}")
    endif()
    if(NOT CMAKE_CROSSCOMPILING AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND
       CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
        set(local_prefix "${repo_root}/third_party/build-support/cache/vulkan-native/usr-prefix/usr")
        if(EXISTS "${local_prefix}/include/vulkan/vulkan.h")
            list(APPEND CMAKE_PREFIX_PATH "${local_prefix}")
        endif()
    endif()
    find_path(MATRIX_VULKAN_HEADERS vulkan/vulkan.h
        HINTS "${local_prefix}" "${vulkan_sdk}" PATH_SUFFIXES include Include)
    find_path(MATRIX_GLSLANG_C_HEADERS glslang_c_interface.h
        HINTS "${local_prefix}" "${vulkan_sdk}"
        PATH_SUFFIXES include/glslang/Include Include/glslang/Include glslang/Include)
    find_program(MATRIX_GLSLANG_VALIDATOR NAMES glslangValidator glslang
        HINTS "${local_prefix}/bin" "${vulkan_sdk}/bin" "${vulkan_sdk}/Bin")
    if(MATRIX_VULKAN_HEADERS AND MATRIX_GLSLANG_C_HEADERS AND MATRIX_GLSLANG_VALIDATOR)
        find_package(SPIRV-Tools CONFIG QUIET)
        find_package(SPIRV-Tools-opt CONFIG QUIET)
        find_package(SPIRV-Tools-link CONFIG QUIET)
        find_package(glslang CONFIG QUIET)
    endif()

    set(missing "")
    foreach(dependency MATRIX_VULKAN_HEADERS MATRIX_GLSLANG_C_HEADERS MATRIX_GLSLANG_VALIDATOR)
        if(NOT ${dependency})
            list(APPEND missing "${dependency}")
        endif()
    endforeach()
    if(NOT TARGET SPIRV-Tools AND TARGET SPIRV-Tools-static)
        add_library(SPIRV-Tools ALIAS SPIRV-Tools-static)
    endif()
    foreach(dependency glslang::glslang glslang::SPIRV glslang::glslang-default-resource-limits
                       SPIRV-Tools SPIRV-Tools-opt SPIRV-Tools-link)
        if(NOT TARGET ${dependency})
            list(APPEND missing "${dependency}")
        endif()
    endforeach()
    if(missing)
        if(MATRIX_VULKAN STREQUAL "ON")
            message(FATAL_ERROR "Matrix Vulkan build dependencies unavailable: ${missing}")
        endif()
        message(STATUS "Matrix Vulkan word search unavailable: ${missing}")
        return()
    endif()

    set(shader "${CMAKE_CURRENT_SOURCE_DIR}/word-search.comp")
    set(spirv "${CMAKE_CURRENT_BINARY_DIR}/matrix-word-search-spirv.hpp")
    add_custom_command(OUTPUT "${spirv}"
        COMMAND "${MATRIX_GLSLANG_VALIDATOR}" --target-env vulkan1.2 -Os
            --vn matrix_gather_spirv -o "${spirv}" "${shader}"
        DEPENDS "${shader}" VERBATIM)
    target_sources(matrix-detector-mockup PRIVATE "${spirv}"
        "${repo_root}/src/triad_vulkan_core.cpp" "${repo_root}/src/triad_vulkan_loader.cpp")
    target_compile_definitions(matrix-detector-mockup PRIVATE MATRIX_HAVE_VULKAN=1 VKFFT_BACKEND=0)
    target_include_directories(matrix-detector-mockup PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_include_directories(matrix-detector-mockup SYSTEM PRIVATE "${MATRIX_VULKAN_HEADERS}"
        "${MATRIX_GLSLANG_C_HEADERS}" "${repo_root}/third_party/vkfft/vkFFT")
    target_link_libraries(matrix-detector-mockup PRIVATE glslang::glslang glslang::SPIRV
        glslang::glslang-default-resource-limits)
    message(STATUS "Matrix Vulkan word search enabled (physical devices selected at runtime)")
endfunction()
configure_matrix_vulkan()

if(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    set_source_files_properties(word-search.cpp PROPERTIES COMPILE_OPTIONS "-ffp-contract=off;-fno-fast-math")
elseif(MSVC)
    set_source_files_properties(word-search.cpp PROPERTIES COMPILE_OPTIONS "/fp:strict")
endif()

enable_testing()
add_test(NAME matrix-detector-replay COMMAND matrix-detector-mockup --check)
add_test(NAME matrix-detector-simulation COMMAND matrix-detector-mockup --check-simulation)
add_test(NAME matrix-detector-blind-fsk COMMAND matrix-detector-mockup --check-blind-fsk)
add_test(NAME matrix-detector-word-search COMMAND matrix-detector-mockup --check-word-search)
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
