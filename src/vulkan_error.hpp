#pragma once

#include "datapump/types.hpp"

namespace datapump::gpu::vulkan {
struct VulkanBackendUnavailable : Error { using Error::Error; };
struct ReceiverWorkspaceError : Error { using Error::Error; };
} // namespace datapump::gpu::vulkan
