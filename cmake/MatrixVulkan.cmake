# Matrix GPU scoring reuses the generic Vulkan device, workspace, queue and
# descriptor primitives from the native Vulkan runtime. Its DSP and shaders
# remain Matrix-owned.
function(datapump_enable_matrix_vulkan target)
  if(NOT TARGET datapump_triad_vulkan)
    message(FATAL_ERROR "Matrix Vulkan scoring requires the native Vulkan runtime target")
  endif()
  target_include_directories(${target} PRIVATE src)
  target_include_directories(${target} SYSTEM PRIVATE
    "${_triad_vkfft_root}/vkFFT" "${DATAPUMP_GLSLANG_C_INCLUDE_DIR}" "${DATAPUMP_VULKAN_INCLUDE_DIR}")
  target_compile_definitions(${target} PRIVATE DATAPUMP_MATRIX_VULKAN=1)
  target_compile_definitions(${target} PRIVATE VKFFT_BACKEND=0)
  target_link_libraries(${target} PRIVATE datapump_triad_vulkan
    glslang::glslang glslang::SPIRV glslang::glslang-default-resource-limits)
endfunction()
