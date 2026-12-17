#include "vulkan_core.hpp"

#include <glslang_c_interface.h>
#include <glslang/build_info.h>
#if __has_include(<glslang/Public/resource_limits_c.h>)
#include <glslang/Public/resource_limits_c.h>
#else
// glslang 11.8 (Ubuntu 22.04) installs the resource-limits library
// but leaves this C declaration in its StandAlone source directory.
extern "C" const glslang_resource_t* glslang_default_resource();
#endif

#include <complex>
#include <cstdlib>
#include <sstream>

namespace datapump::gpu::vulkan {

#if defined(VK_KHR_cooperative_matrix)
namespace {

bool supports_tensor_matrix(VkInstance instance, VkPhysicalDevice physical) {
    std::uint32_t extension_count = 0;
    if (vkEnumerateDeviceExtensionProperties(physical, nullptr, &extension_count, nullptr) != VK_SUCCESS)
        return false;
    std::vector<VkExtensionProperties> extensions(extension_count);
    if (vkEnumerateDeviceExtensionProperties(physical, nullptr, &extension_count, extensions.data()) != VK_SUCCESS ||
        std::ranges::none_of(extensions, [](const auto& extension) {
            return std::string_view(extension.extensionName) == VK_KHR_COOPERATIVE_MATRIX_EXTENSION_NAME;
        }))
        return false;
    VkPhysicalDeviceCooperativeMatrixFeaturesKHR matrix{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_MATRIX_FEATURES_KHR};
    VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    features.pNext = &matrix;
    vkGetPhysicalDeviceFeatures2(physical, &features);
    if (!matrix.cooperativeMatrix) return false;
    VkPhysicalDeviceCooperativeMatrixPropertiesKHR matrix_props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_MATRIX_PROPERTIES_KHR};
    VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    props.pNext = &matrix_props;
    vkGetPhysicalDeviceProperties2(physical, &props);
    if (!(matrix_props.cooperativeMatrixSupportedStages & VK_SHADER_STAGE_COMPUTE_BIT)) return false;
    const auto query = reinterpret_cast<PFN_vkGetPhysicalDeviceCooperativeMatrixPropertiesKHR>(
        vkGetInstanceProcAddr(instance, "vkGetPhysicalDeviceCooperativeMatrixPropertiesKHR"));
    std::uint32_t count = 0;
    if (!query || query(physical, &count, nullptr) != VK_SUCCESS || !count) return false;
    std::vector<VkCooperativeMatrixPropertiesKHR> shapes(count, {VK_STRUCTURE_TYPE_COOPERATIVE_MATRIX_PROPERTIES_KHR});
    if (query(physical, &count, shapes.data()) != VK_SUCCESS) return false;
    return std::ranges::any_of(std::span(shapes).first(count), [](const auto& shape) {
        return shape.scope == VK_SCOPE_SUBGROUP_KHR && shape.MSize == 16 && shape.NSize == 16 &&
            shape.KSize == 16 && shape.AType == VK_COMPONENT_TYPE_FLOAT16_KHR &&
            shape.BType == VK_COMPONENT_TYPE_FLOAT16_KHR && shape.CType == VK_COMPONENT_TYPE_FLOAT32_KHR &&
            shape.ResultType == VK_COMPONENT_TYPE_FLOAT32_KHR && !shape.saturatingAccumulation;
    });
}

} // namespace
#endif

void Shared::initialize(bool automatic_device) {
    loader::initialize();
    static const bool compiler_ready = glslang_initialize_process() != 0;
    if (!compiler_ready)
        throw VulkanBackendUnavailable("Vulkan GLSL compiler initialization failed");
    VkApplicationInfo application{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    application.pApplicationName = "datapump-native-receiver";
    application.apiVersion = VK_API_VERSION_1_2;
    VkInstanceCreateInfo create{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    create.pApplicationInfo = &application;
    const auto status = vkCreateInstance(&create, nullptr, &instance);
    if (status != VK_SUCCESS)
        throw VulkanBackendUnavailable("Vulkan 1.2 instance initialization failed (" + std::to_string(status) + ")");
    std::uint32_t devices = 0;
    const auto enumerate = [&](VkPhysicalDevice* output) {
        const auto result = vkEnumeratePhysicalDevices(instance, &devices, output);
        if (result != VK_SUCCESS)
            throw VulkanBackendUnavailable("Vulkan device enumeration failed (" + std::to_string(result) + ")");
    };
    enumerate(nullptr);
    std::vector<VkPhysicalDevice> available(devices);
    if (devices) enumerate(available.data());
    if (!automatic_device) {
        if (options.device_index >= devices)
            throw VulkanBackendUnavailable("requested Vulkan physical device is unavailable");
        initialize_device(available[options.device_index]);
        return;
    }
    struct Candidate {
        std::uint32_t index;
        bool discrete;
        VkDeviceSize local_bytes;
    };
    std::vector<Candidate> candidates;
    for (std::uint32_t i = 0; i < devices; ++i) {
        VkPhysicalDeviceProperties device_properties{};
        vkGetPhysicalDeviceProperties(available[i], &device_properties);
        const bool discrete = device_properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
        if (discrete || device_properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) {
            VkPhysicalDeviceMemoryProperties device_memory{};
            vkGetPhysicalDeviceMemoryProperties(available[i], &device_memory);
            candidates.push_back({i, discrete, device_local_bytes(device_memory)});
        }
    }
    // Prefer a discrete GPU for backlog throughput. Within a device class
    // prefer more local memory for broader resident template banks.
    std::stable_sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
        return std::tie(a.discrete, a.local_bytes) > std::tie(b.discrete, b.local_bytes);
    });
    std::string failures;
    for (const auto& candidate : candidates) {
        options.device_index = candidate.index;
        try {
            initialize_device(available[candidate.index]);
            if (!failures.empty()) total.selection_reason = "Higher-ranked Vulkan candidates unavailable" + failures;
            return;
        } catch (const VulkanBackendUnavailable& unavailable) {
            failures += "; " + std::string(properties.deviceName) + ": " + unavailable.what();
        }
    }
    throw VulkanBackendUnavailable("No compatible physical Vulkan GPU" + failures);
}

void Shared::initialize_device(VkPhysicalDevice selected) {
    physical = selected;
    tensor_matrix = false;
    VkPhysicalDeviceSubgroupProperties subgroup{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES};
    VkPhysicalDeviceDriverProperties driver{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
    VkPhysicalDeviceMaintenance3Properties allocation{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAINTENANCE_3_PROPERTIES};
    VkPhysicalDeviceIDProperties identity{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
    subgroup.pNext = &driver;
    driver.pNext = &allocation;
    allocation.pNext = &identity;
    VkPhysicalDeviceShaderIntegerDotProductProperties dot{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_INTEGER_DOT_PRODUCT_PROPERTIES};
    VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    props.pNext = &subgroup;
    vkGetPhysicalDeviceProperties2(physical, &props);
    properties = props.properties;
    maximum_allocation_size = allocation.maxMemoryAllocationSize;
    if (properties.deviceType != VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU &&
        properties.deviceType != VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)
        throw VulkanBackendUnavailable("requested Vulkan device is not a physical integrated or discrete GPU");
    if (properties.apiVersion < VK_API_VERSION_1_2)
        throw VulkanBackendUnavailable("Vulkan requires physical-device Vulkan 1.2");
    if (properties.limits.maxComputeWorkGroupInvocations < 256 || properties.limits.maxComputeWorkGroupSize[0] < 256)
        throw VulkanBackendUnavailable("Vulkan requires 256-lane compute workgroups");
    if (properties.apiVersion >= VK_API_VERSION_1_3) {
        props.pNext = &dot;
        vkGetPhysicalDeviceProperties2(physical, &props);
    }
    VkPhysicalDeviceVulkan12Features twelve{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    VkPhysicalDeviceVulkan11Features eleven{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};
    eleven.pNext = &twelve;
    VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    features.pNext = &eleven;
    vkGetPhysicalDeviceFeatures2(physical, &features);
    host_scoring = options.force_host_scoring || !features.features.shaderFloat64 || !features.features.shaderInt64;
    vkGetPhysicalDeviceMemoryProperties(physical, &memory);
    const auto local_bytes = device_local_bytes(memory);
    if ((!automatic_workspace && options.workspace_bytes > local_bytes) || local_bytes > SIZE_MAX)
        throw VulkanBackendUnavailable("Vulkan workspace exceeds the physical device heap or host address range");
    constexpr auto coherent = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    const auto types = std::span(memory.memoryTypes).first(memory.memoryTypeCount);
    if (!std::ranges::any_of(types, [=](const VkMemoryType& type) {
            return (type.propertyFlags & coherent) == coherent;
        }))
        throw VulkanBackendUnavailable("Vulkan requires host-visible coherent compute memory");
    if (automatic_workspace) initialize_workspace();
    std::uint32_t families = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &families, nullptr);
    std::vector<VkQueueFamilyProperties> queues(families);
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &families, queues.data());
    family = families;
    for (std::uint32_t i = 0; i < families; ++i)
        if (queues[i].queueCount && (queues[i].queueFlags & VK_QUEUE_COMPUTE_BIT) &&
            (family == families || !(queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT))) {
            family = i;
            if (!(queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) break;
        }
    if (family == families) throw VulkanBackendUnavailable("Vulkan device has no compute queue");
    timestamp_bits = queues[family].timestampValidBits;
    const float priority = 1;
    VkDeviceQueueCreateInfo queue_info{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    queue_info.queueFamilyIndex = family; queue_info.queueCount = 1; queue_info.pQueuePriorities = &priority;
    VkPhysicalDeviceFeatures enabled{};
    enabled.shaderFloat64 = enabled.shaderInt64 = host_scoring ? VK_FALSE : VK_TRUE;
    VkDeviceCreateInfo info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    info.queueCreateInfoCount = 1; info.pQueueCreateInfos = &queue_info; info.pEnabledFeatures = &enabled;
    VkPhysicalDeviceVulkan11Features enable_eleven{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};
    const bool subgroup_compute = (subgroup.supportedStages & VK_SHADER_STAGE_COMPUTE_BIT) &&
        (subgroup.supportedOperations & VK_SUBGROUP_FEATURE_ARITHMETIC_BIT) &&
        (subgroup.supportedOperations & VK_SUBGROUP_FEATURE_BASIC_BIT);
    VkPhysicalDeviceVulkan12Features enable_twelve{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
#if defined(VK_KHR_cooperative_matrix)
    const auto base_info = info;
    const auto base_float16 = enable_twelve.shaderFloat16;
    const auto base_twelve = enable_eleven.pNext;
    VkPhysicalDeviceCooperativeMatrixFeaturesKHR enable_matrix{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_MATRIX_FEATURES_KHR};
    const char* matrix_extension = VK_KHR_COOPERATIVE_MATRIX_EXTENSION_NAME;
    tensor_matrix = request_tensor_matrix && subgroup_compute && subgroup.subgroupSize == 32 &&
        properties.limits.maxComputeSharedMemorySize >= 26 * 1024 && twelve.shaderFloat16 &&
        twelve.vulkanMemoryModel && supports_tensor_matrix(instance, physical);
    if (tensor_matrix) {
        enable_matrix.cooperativeMatrix = VK_TRUE;
        enable_twelve.shaderFloat16 = VK_TRUE;
        enable_twelve.vulkanMemoryModel = VK_TRUE;
        enable_twelve.pNext = &enable_matrix;
        enable_eleven.pNext = &enable_twelve;
        info.pNext = &enable_eleven;
        info.enabledExtensionCount = 1;
        info.ppEnabledExtensionNames = &matrix_extension;
    }
#endif
    VkDevice created = VK_NULL_HANDLE;
    auto status = vkCreateDevice(physical, &info, nullptr, &created);
#if defined(VK_KHR_cooperative_matrix)
    if (status != VK_SUCCESS && tensor_matrix) {
        // An optional matrix route should not cost this adapter its FFT route.
        tensor_matrix = false;
        enable_eleven.pNext = base_twelve;
        enable_twelve.pNext = nullptr;
        enable_twelve.shaderFloat16 = base_float16;
        enable_twelve.vulkanMemoryModel = VK_FALSE;
        status = vkCreateDevice(physical, &base_info, nullptr, &created);
    }
#endif
    if (status != VK_SUCCESS)
        throw VulkanBackendUnavailable("Vulkan device initialization failed (" + std::to_string(status) + ")");
    device = created;
    vkGetDeviceQueue(device, family, 0, &queue);
    total.device = "vulkan:" + std::to_string(options.device_index);
    total.device_name = properties.deviceName;
    total.device_uuid.emplace();
    std::copy_n(identity.deviceUUID,total.device_uuid->size(),total.device_uuid->begin());
    total.library_version = "VkFFT " + std::to_string(VkFFTGetVersion()) + "; glslang " +
        std::to_string(GLSLANG_VERSION_MAJOR) + "." + std::to_string(GLSLANG_VERSION_MINOR) + "." +
        std::to_string(GLSLANG_VERSION_PATCH) + GLSLANG_VERSION_FLAVOR;
    total.unified_memory = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
    total.host_cache_limit_bytes = cache.serialized_bytes;
    // Physical heap capacity is descriptive, not permission to consume it.
    // Host DSP admission separately charges the complete session ceiling.
    total.total_device_bytes = static_cast<std::size_t>(local_bytes);
}

std::unique_ptr<FftPlan> Context::make_plan(std::size_t rows, std::size_t batches, bool inverse, Buffer& data,
                                            Buffer& temporary, std::stop_token stop, bool lut, bool fp64) {
    cancelled(stop);
    require(rows && std::has_single_bit(rows) && batches, "Vulkan FFT requires bounded power-of-two rows");
    require(!lut || !half_storage, "VkFFT twiddle tables serve FP32 storage only");
    // GLSL has no FP64 sin/cos: an FP64 plan needs its quoted FP64 tables.
    require(!fp64 || lut, "VkFFT FP64 plans require host-computed twiddle tables");
    const auto key = std::tuple(rows, batches, inverse, half_storage, lut, fp64);
    auto result = std::make_unique<FftPlan>();
    if (lut) {
        const auto tables = lut_quote(*shared, rows, fp64);
        if (!tables) throw ReceiverWorkspaceError("VkFFT twiddle tables exceed device buffer bounds");
        charge_external(*tables);
        result->lut_owner = this;
        result->lut_charge = *tables;
    }
    VkFFTConfiguration config{};
    config.FFTdim = 1; config.size[0] = rows; config.numberBatches = batches;
    config.physicalDevice = &shared->physical; config.device = &shared->device;
    config.queue = &shared->queue; config.commandPool = &pool; config.fence = &fence;
    config.isCompilerInitialized = 1;
    config.makeForwardPlanOnly = inverse ? 0 : 1;
    config.makeInversePlanOnly = inverse ? 1 : 0;
    config.normalize = 1;
    // Twiddle tables are computed in FP64 on the host and rounded once,
    // as the native FloatPlan does. Without them VkFFT evaluates FP32
    // sin/cos in the shader.
    config.useLUT = config.useLUT_4step = lut ? 1 : -1;
    config.userTempBuffer = 1;
    config.halfPrecision = half_storage;
    config.doublePrecision = fp64 ? 1 : 0;
    result->data_bytes = mul(mul(rows, batches), fp64 ? sizeof(DoubleComplex) : fft_element_bytes());
    result->temporary_bytes = mul(mul(rows, batches), fp64 ? sizeof(DoubleComplex) : sizeof(FloatComplex));
    require(data.bytes >= result->data_bytes && temporary.bytes >= result->temporary_bytes,
            "Vulkan FFT buffers are smaller than their public geometry");
    result->data_handles[0] = data.handle; result->temporary_handles[0] = temporary.handle;
    config.buffer = &result->data_handles[0]; config.tempBuffer = &result->temporary_handles[0];
    config.bufferSize = &result->data_bytes; config.tempBufferSize = &result->temporary_bytes;
    config.maxCodeLength = 1'048'576;
    auto binary = shared->cached_fft(key);
    std::unique_lock compile_lock(shared->fft_compile_mutex, std::defer_lock);
    if (!binary) {
        // Only cold misses serialize. Warm lookups/loads retain an immutable
        // byte pin and never hold the cache mutex during driver compilation.
        compile_lock.lock();
        cancelled(stop);
        binary = shared->cached_fft(key);
        if (binary) compile_lock.unlock();
    }
    const bool cache_hit = static_cast<bool>(binary);
    if (cache_hit) {
        config.loadApplicationFromString = 1;
        config.loadApplicationString = binary->bytes.get();
    } else config.saveApplicationToString = 1;
    cancelled(stop);
    const auto began = Clock::now();
    VkFFTResult status;
    if (lut) {
        // VkFFT uploads the tables through this session's pool and fence
        // on the shared queue, which Vulkan requires to be externally
        // synchronized. No submission of this session is pending.
        check(vkResetFences(shared->device, 1, &fence), "fence reset");
        std::lock_guard lock(shared->queue_mutex);
        status = initializeVkFFT(&result->app, config);
    } else status = initializeVkFFT(&result->app, config);
    // VkFFT 1.3.4 power-of-two append/destruction do not use the borrowed
    // serialization. Detach it before releasing the immutable cache pin.
    result->app.configuration.loadApplicationString = nullptr;
    result->app.configuration.loadApplicationFromString = 0;
    binary.reset();
    if (status != VKFFT_SUCCESS) {
        deleteVkFFT(&result->app);
        std::string message = std::string("VkFFT plan failed: ") + getVkFFTErrorString(status);
        if (status >= VKFFT_ERROR_UNSUPPORTED_RADIX && status <= VKFFT_ERROR_UNSUPPORTED_FFT_OMIT)
            throw VkFftUnsupported(std::move(message));
        // VkFFT allocates twiddle tables and their staging itself. Memory
        // exhaustion there is a workspace shortfall, like Buffer's, so the
        // segmented session takes its reported native fallback.
        if (lut && (status == VKFFT_ERROR_FAILED_TO_ALLOCATE_MEMORY ||
                    status == VKFFT_ERROR_FAILED_TO_CREATE_BUFFER || status == VKFFT_ERROR_MALLOC_FAILED))
            throw ReceiverWorkspaceError(std::move(message));
        throw Error(std::move(message));
    }
    result->initialized = true;
    Receipt compiled;
    compiled.vulkan_fft_plan_seconds = std::chrono::duration<double>(Clock::now() - began).count();
    if (cache_hit) compiled.vulkan_fft_cache_hits = 1;
    else {
        compiled.vulkan_fft_cache_misses = 1;
        if (result->app.applicationStringSize <= shared->cache.serialized_bytes)
            shared->cache_fft(key, result->app.saveApplicationString,
                              static_cast<std::size_t>(result->app.applicationStringSize));
        // VkFFT uses malloc/calloc here. Keep its save flag set so the
        // private plan still frees retained axis binaries at destruction.
        std::free(result->app.saveApplicationString);
        result->app.saveApplicationString = nullptr;
        compile_lock.unlock();
    }
    account(compiled);
    require(!result->app.configuration.allocateTempBuffer &&
            (lut || (result->app.configuration.useLUT != 1 && result->app.configuration.useLUT_4step != 1)),
            "VkFFT allocated unreserved auxiliary storage");
    if (lut) {
        // The reservation covers every table VkFFT allocated.
        std::size_t tables = 0;
        for (const auto* plan : {result->app.localFFTPlan, result->app.localFFTPlan_inverse}) {
            if (!plan) continue;
            require(plan->numAxisUploads[0] <= max_lut_uploads, "VkFFT exceeded its quoted table uploads");
            for (pfUINT upload = 0; upload < plan->numAxisUploads[0]; ++upload) {
                const auto& axis = plan->axes[0][upload];
                require(axis.bufferLUTSize <= lut_upload_bytes(rows, fp64), "VkFFT table exceeds its quote");
                if (!axis.referenceLUT) tables = add(tables, static_cast<std::size_t>(axis.bufferLUTSize));
            }
        }
        require(tables <= mul(max_lut_uploads, lut_upload_bytes(rows, fp64)), "VkFFT tables exceed their quote");
    }
    return result;
}

void Context::record_append(FftPlan& p, bool inverse) {
    VkFFTLaunchParams launch{};
    launch.commandBuffer = &command;
    launch.buffer = launch.inputBuffer = launch.outputBuffer = &p.data_handles[p.handle_slot];
    launch.tempBuffer = &p.temporary_handles[p.handle_slot];
    const auto status = VkFFTAppend(&p.app, inverse ? 1 : -1, &launch);
    if (status != VKFFT_SUCCESS) throw Error(std::string("VkFFT append failed: ") + getVkFFTErrorString(status));
    compute_barrier();
}

void Context::append(FftPlan& p, std::size_t rows, std::size_t batches, bool inverse, FftWork& work) {
    record_append(p, inverse);
    const auto samples = mul(rows, batches);
    count(inverse ? work.inverse_ffts : work.forward_ffts, batches);
    count(work.fft_rows, samples); count(work.fft_row_stages, mul(samples, std::bit_width(rows - 1)));
}

FftPlan::~FftPlan() {
    if (initialized) deleteVkFFT(&app);
    if (lut_owner) lut_owner->uncharge_external(lut_charge);
}

Buffer::Buffer(Context& context, std::size_t size, bool host_reads, MappedAllocation policy)
    : owner(&context), bytes(size) {
    require(size, "Vulkan buffer must be nonempty");
    if (size > context.shared->properties.limits.maxStorageBufferRange)
        throw ReceiverWorkspaceError("Vulkan buffer exceeds maxStorageBufferRange");
    auto& shared = *context.shared;
    try {
        const auto info = storage_buffer(size);
        check(vkCreateBuffer(shared.device, &info, nullptr, &handle), "buffer creation");
        VkMemoryRequirements requirements{};
        vkGetBufferMemoryRequirements(shared.device, handle, &requirements);
        if (requirements.size > shared.maximum_allocation_size ||
            requirements.size > context.allocation_limit - std::min(context.allocated, context.allocation_limit))
            throw ReceiverWorkspaceError("Vulkan operation exceeds its session allocation ceiling");
        auto remaining_types = requirements.memoryTypeBits;
        if (policy == MappedAllocation::retry_compatible) {
            // These are ordinary mapped allocations on a device without
            // deviceCoherentMemory or any extension-specific heap feature.
            constexpr auto ordinary_heaps = VK_MEMORY_HEAP_DEVICE_LOCAL_BIT | VK_MEMORY_HEAP_MULTI_INSTANCE_BIT;
            for (std::uint32_t index = 0; index < shared.memory.memoryTypeCount; ++index) {
                const auto& entry = shared.memory.memoryTypes[index];
                const auto& heap = shared.memory.memoryHeaps[entry.heapIndex];
                if (requirements.size > heap.size || (heap.flags & ~ordinary_heaps) ||
                    (entry.propertyFlags & VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD))
                    remaining_types &= ~(std::uint32_t{1} << index);
            }
        }
        auto type = shared.memory_type(remaining_types, host_reads);
        if (type == shared.memory.memoryTypeCount) {
            if (policy == MappedAllocation::retry_compatible &&
                shared.memory_type(requirements.memoryTypeBits, host_reads) != type)
                throw ReceiverWorkspaceError("Vulkan requires a compatible mapped heap that can allocate " +
                    std::to_string(requirements.size) + " bytes");
            throw VulkanBackendUnavailable("Vulkan requires bounded host-visible coherent compute memory");
        }
        // Reserve the actual Vulkan allocation extent before allocating it.
        const auto next_allocated = add(context.allocated, requirements.size);
        const auto next_peak = std::max(context.peak_allocated, next_allocated);
        shared.charge(requirements.size, next_peak);
        charged = requirements.size;
        context.allocated = next_allocated; context.peak_allocated = next_peak;
        VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        allocation.allocationSize = requirements.size;
        for (;;) {
            allocation.memoryTypeIndex = type;
            VkDeviceMemory candidate = VK_NULL_HANDLE;
            auto status = vkAllocateMemory(shared.device, &allocation, nullptr, &candidate);
            const bool allocated = status == VK_SUCCESS;
            if (allocated) {
                if (policy == MappedAllocation::preferred_only) {
                    memory = candidate;
                    break;
                }
                // Map before binding: a buffer cannot rebind to a different
                // allocation if mapping its preferred candidate fails.
                void* candidate_mapping = nullptr;
                status = vkMapMemory(shared.device, candidate, 0, size, 0, &candidate_mapping);
                if (status == VK_SUCCESS) {
                    memory = candidate;
                    mapped = candidate_mapping;
                    break;
                }
                vkFreeMemory(shared.device, candidate, nullptr);
            }
            const auto stage = allocated ? "memory mapping" : "memory allocation";
            if (status != VK_ERROR_OUT_OF_HOST_MEMORY && status != VK_ERROR_OUT_OF_DEVICE_MEMORY &&
                !(allocated && status == VK_ERROR_MEMORY_MAP_FAILED))
                check(status, stage);

            const auto message = [&] {
                return "Vulkan buffer " + std::string(stage) + " exhausted available workspace (" +
                    std::to_string(status) + ")";
            };
            if (policy == MappedAllocation::preferred_only) throw ReceiverWorkspaceError(message());
            // Keep the single workspace charge and the context's allowed
            // heaps while retrying with another compatible memory type.
            auto& rejected = allocated ? mapping_rejected : allocation_rejected;
            const auto bit = std::uint32_t{1} << type;
            const auto& entry = shared.memory.memoryTypes[type];
            ++rejected.count;
            rejected.type_mask |= bit;
            rejected.heap_mask |= std::uint32_t{1} << entry.heapIndex;
            if (entry.propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) rejected.device_local_type_mask |= bit;
            rejected.result_mask |= std::uint32_t{1} << -static_cast<int>(status);
            remaining_types &= ~bit;
            type = shared.memory_type(remaining_types, host_reads);
            if (type == shared.memory.memoryTypeCount) {
                std::ostringstream detail;
                detail << message() << " for " << requirements.size << " bytes after trying memory types";
                auto attempted = allocation_rejected.type_mask | mapping_rejected.type_mask;
                while (attempted) {
                    const auto index = std::countr_zero(attempted);
                    const auto& failed = shared.memory.memoryTypes[index];
                    const auto mask = std::uint32_t{1} << index;
                    detail << ' ' << index << " (heap " << failed.heapIndex << ", flags 0x" << std::hex
                           << failed.propertyFlags << std::dec << ", "
                           << (mapping_rejected.type_mask & mask ? "map" : "allocate") << ')';
                    attempted &= ~mask;
                }
                throw MappedMemoryPressure(detail.str());
            }
        }
        memory_type_index = type;
        memory_heap_index = shared.memory.memoryTypes[type].heapIndex;
        memory_type_flags = shared.memory.memoryTypes[type].propertyFlags;
        check(vkBindBufferMemory(shared.device, handle, memory, 0), "buffer binding");
        if (policy == MappedAllocation::preferred_only)
            check(vkMapMemory(shared.device, memory, 0, size, 0, &mapped), "memory mapping");
    } catch (...) {
        if (mapped) vkUnmapMemory(shared.device, memory);
        if (handle) vkDestroyBuffer(shared.device, handle, nullptr);
        if (memory) vkFreeMemory(shared.device, memory, nullptr);
        if (charged) { context.allocated -= charged; shared.uncharge(charged); }
        throw;
    }
}
Buffer::~Buffer() {
    if (!owner) return;
    auto& shared = *owner->shared;
    if (mapped) vkUnmapMemory(shared.device, memory);
    if (handle) vkDestroyBuffer(shared.device, handle, nullptr);
    if (memory) vkFreeMemory(shared.device, memory, nullptr);
    owner->allocated -= charged; shared.uncharge(charged);
}

Pipeline::Pipeline(Context& context, const Spirv& spirv, std::uint32_t inputs, std::uint32_t push)
    : device(context.shared->device), bindings(inputs), push_bytes(push) {
    VkShaderModule module = VK_NULL_HANDLE;
    try {
        VkShaderModuleCreateInfo shader_info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        shader_info.codeSize = spirv.size() * sizeof(unsigned int); shader_info.pCode = spirv.data();
        check(vkCreateShaderModule(device, &shader_info, nullptr, &module), "shader module creation");
        require(inputs <= maximum_bindings, "Vulkan pipeline exceeds its binding limit");
        std::array<VkDescriptorSetLayoutBinding, maximum_bindings> binding{};
        for (std::uint32_t i = 0; i < inputs; ++i)
            binding[i] = {i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        VkDescriptorSetLayoutCreateInfo descriptor_info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        descriptor_info.bindingCount = inputs; descriptor_info.pBindings = binding.data();
        check(vkCreateDescriptorSetLayout(device, &descriptor_info, nullptr, &descriptors), "descriptor layout creation");
        VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, push};
        VkPipelineLayoutCreateInfo layout_info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layout_info.setLayoutCount = 1; layout_info.pSetLayouts = &descriptors;
        layout_info.pushConstantRangeCount = 1; layout_info.pPushConstantRanges = &range;
        check(vkCreatePipelineLayout(device, &layout_info, nullptr, &layout), "pipeline layout creation");
        VkComputePipelineCreateInfo pipeline_info{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        pipeline_info.layout = layout;
        pipeline_info.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        pipeline_info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT; pipeline_info.stage.module = module;
        pipeline_info.stage.pName = "main";
        check(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pipeline_info, nullptr, &pipeline), "compute pipeline creation");
        VkDescriptorSetAllocateInfo allocation{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        allocation.descriptorPool = context.descriptors; allocation.descriptorSetCount = 1; allocation.pSetLayouts = &descriptors;
        check(vkAllocateDescriptorSets(device, &allocation, &set), "descriptor set allocation");
    } catch (...) {
        if (module) vkDestroyShaderModule(device, module, nullptr);
        if (pipeline) vkDestroyPipeline(device, pipeline, nullptr);
        if (layout) vkDestroyPipelineLayout(device, layout, nullptr);
        if (descriptors) vkDestroyDescriptorSetLayout(device, descriptors, nullptr);
        throw;
    }
    vkDestroyShaderModule(device, module, nullptr);
}

} // namespace datapump::gpu::vulkan
