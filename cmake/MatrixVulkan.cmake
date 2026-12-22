# Share the native Vulkan device, workspace, queue and shader compiler.
# Each modem owns its search geometry, shader and decoder.
function(datapump_enable_vulkan_compute target feature)
  if(NOT TARGET datapump_vulkan)
    message(FATAL_ERROR "Vulkan compute requires the native Vulkan runtime target")
  endif()
  target_include_directories(${target} PRIVATE src)
  target_include_directories(${target} SYSTEM PRIVATE
    "${_triad_vkfft_root}/vkFFT" "${DATAPUMP_GLSLANG_C_INCLUDE_DIR}" "${DATAPUMP_VULKAN_INCLUDE_DIR}")
  target_compile_definitions(${target} PRIVATE ${feature}=1)
  target_compile_definitions(${target} PRIVATE VKFFT_BACKEND=0)
  target_link_libraries(${target} PRIVATE datapump_vulkan
    glslang::glslang glslang::SPIRV glslang::glslang-default-resource-limits)
endfunction()
