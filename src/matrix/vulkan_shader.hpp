#pragma once

#include "triad_vulkan_core.hpp"

#include <glslang_c_interface.h>
#include <glslang/build_info.h>
#if __has_include(<glslang/Public/resource_limits_c.h>)
#include <glslang/Public/resource_limits_c.h>
#else
extern "C" const glslang_resource_t* glslang_default_resource();
#endif

#include <memory>
#include <string>
#include <string_view>

namespace datapump::matrix::detail {

inline auto compile_vulkan_shader(std::string_view source_view) {
    using datapump::triad::v3::VulkanBackendUnavailable;
    using datapump::triad::v3::receiver_detail::vulkan::Spirv;
    static const bool initialized = glslang_initialize_process() != 0;
    if (!initialized) throw VulkanBackendUnavailable("Matrix Vulkan shader compiler initialization failed");
    const auto messages = static_cast<glslang_messages_t>(GLSLANG_MSG_SPV_RULES_BIT | GLSLANG_MSG_VULKAN_RULES_BIT);
    glslang_input_t input{};
    input.language = GLSLANG_SOURCE_GLSL;
    input.stage = GLSLANG_STAGE_COMPUTE;
    input.client = GLSLANG_CLIENT_VULKAN;
    input.client_version = GLSLANG_TARGET_VULKAN_1_2;
    input.target_language = GLSLANG_TARGET_SPV;
    input.target_language_version = GLSLANG_TARGET_SPV_1_5;
    const std::string source(source_view);
    input.code = source.c_str();
    input.default_version = 450;
    input.default_profile = GLSLANG_NO_PROFILE;
    input.messages = messages;
    input.resource = glslang_default_resource();
    std::unique_ptr<glslang_shader_t, decltype(&glslang_shader_delete)> shader(
        glslang_shader_create(&input), glslang_shader_delete);
    if (!shader) throw VulkanBackendUnavailable("Matrix Vulkan shader object creation failed");
    if (!glslang_shader_preprocess(shader.get(), &input) || !glslang_shader_parse(shader.get(), &input))
        throw VulkanBackendUnavailable(std::string("Matrix Vulkan shader compile failed: ") +
                                       glslang_shader_get_info_log(shader.get()));
    std::unique_ptr<glslang_program_t, decltype(&glslang_program_delete)> program(
        glslang_program_create(), glslang_program_delete);
    if (!program) throw VulkanBackendUnavailable("Matrix Vulkan shader program creation failed");
    glslang_program_add_shader(program.get(), shader.get());
    if (!glslang_program_link(program.get(), messages))
        throw VulkanBackendUnavailable(std::string("Matrix Vulkan shader link failed: ") +
                                       glslang_program_get_info_log(program.get()));
    glslang_program_SPIRV_generate(program.get(), GLSLANG_STAGE_COMPUTE);
    const auto count = glslang_program_SPIRV_get_size(program.get());
    if (!count || count > 1024 * 1024)
        throw VulkanBackendUnavailable("Matrix Vulkan SPIR-V exceeds its bound");
    Spirv binary(count);
    glslang_program_SPIRV_get(program.get(), binary.data());
    return binary;
}

} // namespace datapump::matrix::detail
