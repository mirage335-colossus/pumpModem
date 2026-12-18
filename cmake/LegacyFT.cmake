# Native FT8/FT4 protocol primitives. No demo, audio backend or duplicated
# operating application is included from the upstream source tree.
set(_legacy_ft_dir "${CMAKE_CURRENT_LIST_DIR}/../third_party/ft8_lib")
add_library(datapump_legacy_ftx STATIC EXCLUDE_FROM_ALL
  "${_legacy_ft_dir}/ft8/constants.c"
  "${_legacy_ft_dir}/ft8/crc.c"
  "${_legacy_ft_dir}/ft8/decode.c"
  "${_legacy_ft_dir}/ft8/encode.c"
  "${_legacy_ft_dir}/ft8/ldpc.c"
  "${_legacy_ft_dir}/ft8/message.c"
  "${_legacy_ft_dir}/ft8/text.c"
  "${_legacy_ft_dir}/fft/kiss_fft.c"
  "${_legacy_ft_dir}/fft/kiss_fftr.c")
target_compile_features(datapump_legacy_ftx PRIVATE c_std_11)
target_include_directories(datapump_legacy_ftx PUBLIC "${_legacy_ft_dir}")
if(NOT MSVC)
  target_link_libraries(datapump_legacy_ftx PRIVATE m)
endif()
