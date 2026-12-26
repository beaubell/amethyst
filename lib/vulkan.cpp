/***********************************************************************
 Amethyst-lib
  - Vulkan instance/device ownership, shared by compute and graphics

 Authors (c):
 2020-2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "vulkan.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <optional>

namespace amethyst::lib {

static const char* const VALIDATION_LAYER = "VK_LAYER_KHRONOS_validation";

std::string errorString(VkResult errorCode)
{
    switch (errorCode)
    {
        #define STR(r) case VK_ ##r: return #r
        STR(SUCCESS);
        STR(NOT_READY);
        STR(TIMEOUT);
        STR(EVENT_SET);
        STR(EVENT_RESET);
        STR(INCOMPLETE);
        STR(ERROR_OUT_OF_HOST_MEMORY);
        STR(ERROR_OUT_OF_DEVICE_MEMORY);
        STR(ERROR_INITIALIZATION_FAILED);
        STR(ERROR_DEVICE_LOST);
        STR(ERROR_MEMORY_MAP_FAILED);
        STR(ERROR_LAYER_NOT_PRESENT);
        STR(ERROR_EXTENSION_NOT_PRESENT);
        STR(ERROR_FEATURE_NOT_PRESENT);
        STR(ERROR_INCOMPATIBLE_DRIVER);
        STR(ERROR_TOO_MANY_OBJECTS);
        STR(ERROR_FORMAT_NOT_SUPPORTED);
        STR(ERROR_SURFACE_LOST_KHR);
        STR(ERROR_NATIVE_WINDOW_IN_USE_KHR);
        STR(SUBOPTIMAL_KHR);
        STR(ERROR_OUT_OF_DATE_KHR);
        STR(ERROR_INCOMPATIBLE_DISPLAY_KHR);
        STR(ERROR_VALIDATION_FAILED_EXT);
        STR(ERROR_INVALID_SHADER_NV);
        STR(ERROR_OUT_OF_POOL_MEMORY);
        STR(ERROR_FRAGMENTED_POOL);
        STR(ERROR_UNKNOWN);
        #undef STR
        default:
            return "UNKNOWN_ERROR";
    }
}

std::string physicalDeviceTypeString(VkPhysicalDeviceType type)
{
    switch (type)
    {
        #define STR(r) case VK_PHYSICAL_DEVICE_TYPE_ ##r: return #r
        STR(OTHER);
        STR(INTEGRATED_GPU);
        STR(DISCRETE_GPU);
        STR(VIRTUAL_GPU);
        STR(CPU);
        #undef STR
        default: return "UNKNOWN_DEVICE_TYPE";
    }
}


void vk_check(VkResult result, const char* what)
{
    if (result != VK_SUCCESS)
        throw VulkanError(result, std::string("Vulkan: ") + what + " failed: " + errorString(result));
}


VulkanContext::VulkanContext(const Options& options)
{
    // The destructor doesn't run if we throw.
    try
    {
        init_instance(options);
        if (options.create_surface)
            surface_ = options.create_surface(instance_);
        init_device();
    }
    catch (...)
    {
        destroy();
        throw;
    }
}


VulkanContext::~VulkanContext()
{
    destroy();
}


void VulkanContext::destroy()
{
    if (device_)
    {
        vkDeviceWaitIdle(device_);
        vkDestroyCommandPool(device_, command_pool_, nullptr);
        vkDestroyDevice(device_, nullptr);
        device_ = VK_NULL_HANDLE;
    }

    if (instance_)
    {
        if (surface_)
            vkDestroySurfaceKHR(instance_, surface_, nullptr);

        if (messenger_)
        {
            const auto destroy_messenger = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
                vkGetInstanceProcAddr(instance_, "vkDestroyDebugUtilsMessengerEXT"));
            destroy_messenger(instance_, messenger_, nullptr);
        }

        vkDestroyInstance(instance_, nullptr);
        instance_ = VK_NULL_HANDLE;
    }
}


void VulkanContext::init_instance(const Options& options)
{
    // The loader itself may predate the version we need.
    std::uint32_t version = VK_API_VERSION_1_0;
    vkEnumerateInstanceVersion(&version);
    if (version < VK_API_VERSION_1_3)
        throw std::runtime_error("Vulkan 1.3 is required, but the installed loader is older");

    std::vector<const char*> layers;
    std::vector<const char*> extensions = options.instance_extensions;

    if (options.validation)
    {
        std::uint32_t count = 0;
        vkEnumerateInstanceLayerProperties(&count, nullptr);
        std::vector<VkLayerProperties> available(count);
        vkEnumerateInstanceLayerProperties(&count, available.data());

        if (std::ranges::any_of(available, [](const auto& layer) { return std::strcmp(layer.layerName, VALIDATION_LAYER) == 0; }))
        {
            layers.push_back(VALIDATION_LAYER);
            extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        }
        else
            std::cout << "Vulkan: Validation requested, but " << VALIDATION_LAYER << " is not installed." << std::endl;
    }

    VkApplicationInfo app_info = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app_info.pApplicationName   = "Amethyst";
    app_info.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    app_info.pEngineName        = "Amethyst";
    app_info.engineVersion      = VK_MAKE_VERSION(0, 1, 0);
    app_info.apiVersion         = VK_API_VERSION_1_3;

    VkDebugUtilsMessengerCreateInfoEXT debug_info = {VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
    debug_info.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    debug_info.messageType     = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                                 VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    debug_info.pfnUserCallback = debug_callback;
    debug_info.pUserData       = this;

    VkInstanceCreateInfo create_info = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    create_info.pApplicationInfo        = &app_info;
    create_info.enabledLayerCount       = static_cast<std::uint32_t>(layers.size());
    create_info.ppEnabledLayerNames     = layers.data();
    create_info.enabledExtensionCount   = static_cast<std::uint32_t>(extensions.size());
    create_info.ppEnabledExtensionNames = extensions.data();
    if (!layers.empty())
        create_info.pNext = &debug_info;  // Covers instance creation and destruction

    vk_check(vkCreateInstance(&create_info, nullptr, &instance_), "vkCreateInstance");

    if (!layers.empty())
    {
        const auto create_messenger = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(instance_, "vkCreateDebugUtilsMessengerEXT"));
        vk_check(create_messenger(instance_, &debug_info, nullptr, &messenger_), "vkCreateDebugUtilsMessengerEXT");
    }
}


void VulkanContext::init_device()
{
    std::uint32_t device_count = 0;
    vkEnumeratePhysicalDevices(instance_, &device_count, nullptr);
    std::vector<VkPhysicalDevice> devices(device_count);
    vkEnumeratePhysicalDevices(instance_, &device_count, devices.data());

    const char* wanted = std::getenv("AMETHYST_VULKAN_DEVICE");

    // With a surface we need one queue that can do everything.  Without one, prefer a compute only
    // family so that long simulation runs don't stall the desktop.
    const auto find_queue_family = [this](VkPhysicalDevice device) -> std::optional<std::uint32_t>
    {
        std::uint32_t count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(device, &count, nullptr);
        std::vector<VkQueueFamilyProperties> families(count);
        vkGetPhysicalDeviceQueueFamilyProperties(device, &count, families.data());

        std::optional<std::uint32_t> found;
        for (std::uint32_t i = 0; i < count; i++)
        {
            const bool compute  = families[i].queueFlags & VK_QUEUE_COMPUTE_BIT;
            const bool graphics = families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT;
            if (!compute)
                continue;

            if (surface_)
            {
                VkBool32 present = VK_FALSE;
                vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface_, &present);
                if (graphics && present)
                    return i;
            }
            else if (!graphics)
                return i;
            else if (!found)
                found = i;
        }
        return found;
    };

    const auto has_extension = [](VkPhysicalDevice device, const char* name)
    {
        std::uint32_t count = 0;
        vkEnumerateDeviceExtensionProperties(device, nullptr, &count, nullptr);
        std::vector<VkExtensionProperties> extensions(count);
        vkEnumerateDeviceExtensionProperties(device, nullptr, &count, extensions.data());
        return std::ranges::any_of(extensions, [&](const auto& ext) { return std::strcmp(ext.extensionName, name) == 0; });
    };

    int best_score = -1;
    for (VkPhysicalDevice device : devices)
    {
        VkPhysicalDeviceProperties properties;
        VkPhysicalDeviceFeatures   features;
        vkGetPhysicalDeviceProperties(device, &properties);
        vkGetPhysicalDeviceFeatures(device, &features);

        const auto family = find_queue_family(device);
        const bool usable = family && properties.apiVersion >= VK_API_VERSION_1_3 &&
                            (!surface_ || has_extension(device, VK_KHR_SWAPCHAIN_EXTENSION_NAME));

        int score = 0;
        switch (properties.deviceType)
        {
            case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:   score = 4; break;
            case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: score = 3; break;
            case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:    score = 2; break;
            default:                                     score = 1; break;
        }
        if (features.shaderFloat64)  // Needed to compute, so worth more than being a faster kind of device
            score += 10;

        std::cout << "Vulkan: Device " << properties.deviceName << " (" << physicalDeviceTypeString(properties.deviceType)
                  << "), double precision: " << (features.shaderFloat64 ? "yes" : "no")
                  << (usable ? "" : ", not usable") << std::endl;

        if (wanted && *wanted && !std::strstr(properties.deviceName, wanted))
            continue;

        if (usable && score > best_score)
        {
            best_score    = score;
            gpu_          = device;
            queue_family_ = *family;
            properties_   = properties;
            features_     = features;
        }
    }

    if (!gpu_)
        throw std::runtime_error((wanted && *wanted) ? "No usable Vulkan 1.3 device matches AMETHYST_VULKAN_DEVICE=" + std::string(wanted)
                                                     : "No usable Vulkan 1.3 device found");

    vkGetPhysicalDeviceMemoryProperties(gpu_, &memory_properties_);

    std::cout << "Vulkan: Using " << properties_.deviceName << std::endl;

    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queue_info = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    queue_info.queueFamilyIndex = queue_family_;
    queue_info.queueCount       = 1;
    queue_info.pQueuePriorities = &priority;

    // Every 1.3 device supports these
    VkPhysicalDeviceVulkan13Features features13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    features13.synchronization2 = VK_TRUE;
    features13.dynamicRendering = VK_TRUE;

    VkPhysicalDeviceVulkan12Features features12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    features12.pNext = &features13;
    features12.bufferDeviceAddress = VK_TRUE;

    VkPhysicalDeviceFeatures2 enabled = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    enabled.pNext = &features12;
    enabled.features.shaderFloat64 = features_.shaderFloat64;
    enabled.features.largePoints   = features_.largePoints;

    std::vector<const char*> extensions;
    if (surface_)
        extensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);

    VkDeviceCreateInfo create_info = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    create_info.pNext                   = &enabled;
    create_info.queueCreateInfoCount    = 1;
    create_info.pQueueCreateInfos       = &queue_info;
    create_info.enabledExtensionCount   = static_cast<std::uint32_t>(extensions.size());
    create_info.ppEnabledExtensionNames = extensions.data();
    vk_check(vkCreateDevice(gpu_, &create_info, nullptr, &device_), "vkCreateDevice");

    vkGetDeviceQueue(device_, queue_family_, 0, &queue_);

    VkCommandPoolCreateInfo pool_info = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pool_info.flags            = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pool_info.queueFamilyIndex = queue_family_;
    vk_check(vkCreateCommandPool(device_, &pool_info, nullptr, &command_pool_), "vkCreateCommandPool");
}


auto VulkanContext::allocate(const VkMemoryRequirements& requirements, VkMemoryPropertyFlags required,
                             VkMemoryPropertyFlags preferred, bool device_address) const -> VkDeviceMemory
{
    std::optional<std::uint32_t> type;
    for (const VkMemoryPropertyFlags flags : {required | preferred, required})
    {
        for (std::uint32_t i = 0; i < memory_properties_.memoryTypeCount && !type; i++)
            if ((requirements.memoryTypeBits & (1u << i)) && (memory_properties_.memoryTypes[i].propertyFlags & flags) == flags)
                type = i;
    }
    if (!type)
        throw std::runtime_error("Vulkan: No suitable memory type");

    VkMemoryAllocateFlagsInfo flags_info = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO};
    flags_info.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;

    VkMemoryAllocateInfo info = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    info.pNext           = device_address ? &flags_info : nullptr;
    info.allocationSize  = requirements.size;
    info.memoryTypeIndex = *type;

    VkDeviceMemory memory = VK_NULL_HANDLE;
    vk_check(vkAllocateMemory(device_, &info, nullptr, &memory), "vkAllocateMemory");
    return memory;
}


auto VulkanContext::create_buffer(VkDeviceSize size, VkBufferUsageFlags usage, Memory memory) const -> VulkanBuffer
{
    const bool device_address = usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;

    VulkanBuffer result;
    result.size = std::max<VkDeviceSize>(size, 16);  // Zero sized buffers are not allowed

    try
    {
        VkBufferCreateInfo info = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size        = result.size;
        info.usage       = usage;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        vk_check(vkCreateBuffer(device_, &info, nullptr, &result.buffer), "vkCreateBuffer");

        VkMemoryRequirements requirements;
        vkGetBufferMemoryRequirements(device_, result.buffer, &requirements);

        constexpr VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        switch (memory)
        {
            case Memory::Device:
                result.memory = allocate(requirements, 0, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, device_address);
                break;
            case Memory::Upload:
                result.memory = allocate(requirements, host, 0, device_address);
                break;
            case Memory::Readback:
                result.memory = allocate(requirements, host, VK_MEMORY_PROPERTY_HOST_CACHED_BIT, device_address);
                break;
        }
        vk_check(vkBindBufferMemory(device_, result.buffer, result.memory, 0), "vkBindBufferMemory");

        if (memory != Memory::Device)
            vk_check(vkMapMemory(device_, result.memory, 0, VK_WHOLE_SIZE, 0, &result.mapped), "vkMapMemory");

        if (device_address)
        {
            VkBufferDeviceAddressInfo address_info = {VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};
            address_info.buffer = result.buffer;
            result.address = vkGetBufferDeviceAddress(device_, &address_info);
        }
    }
    catch (...)
    {
        destroy_buffer(result);
        throw;
    }
    return result;
}


void VulkanContext::destroy_buffer(VulkanBuffer& buffer) const
{
    vkDestroyBuffer(device_, buffer.buffer, nullptr);
    vkFreeMemory(device_, buffer.memory, nullptr);  // Also unmaps
    buffer = {};
}


auto VulkanContext::create_shader(std::span<const std::uint32_t> spirv) const -> VkShaderModule
{
    VkShaderModuleCreateInfo info = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = spirv.size_bytes();
    info.pCode    = spirv.data();

    VkShaderModule shader = VK_NULL_HANDLE;
    vk_check(vkCreateShaderModule(device_, &info, nullptr, &shader), "vkCreateShaderModule");
    return shader;
}


void VulkanContext::submit(const std::function<void(VkCommandBuffer)>& record) const
{
    VkCommandBufferAllocateInfo alloc_info = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    alloc_info.commandPool        = command_pool_;
    alloc_info.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    alloc_info.commandBufferCount = 1;

    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkFence       fence = VK_NULL_HANDLE;
    vk_check(vkAllocateCommandBuffers(device_, &alloc_info, &cmd), "vkAllocateCommandBuffers");

    try
    {
        VkCommandBufferBeginInfo begin_info = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vk_check(vkBeginCommandBuffer(cmd, &begin_info), "vkBeginCommandBuffer");
        record(cmd);
        vk_check(vkEndCommandBuffer(cmd), "vkEndCommandBuffer");

        VkFenceCreateInfo fence_info = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        vk_check(vkCreateFence(device_, &fence_info, nullptr, &fence), "vkCreateFence");

        VkCommandBufferSubmitInfo cmd_info = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
        cmd_info.commandBuffer = cmd;
        VkSubmitInfo2 submit_info = {VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
        submit_info.commandBufferInfoCount = 1;
        submit_info.pCommandBufferInfos    = &cmd_info;
        vk_check(vkQueueSubmit2(queue_, 1, &submit_info, fence), "vkQueueSubmit2");
        vk_check(vkWaitForFences(device_, 1, &fence, VK_TRUE, UINT64_MAX), "vkWaitForFences");
    }
    catch (...)
    {
        vkDestroyFence(device_, fence, nullptr);
        vkFreeCommandBuffers(device_, command_pool_, 1, &cmd);
        throw;
    }

    vkDestroyFence(device_, fence, nullptr);
    vkFreeCommandBuffers(device_, command_pool_, 1, &cmd);
}


VKAPI_ATTR VkBool32 VKAPI_CALL
VulkanContext::debug_callback(VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT type,
                              const VkDebugUtilsMessengerCallbackDataEXT* data, void* user_data)
{
    const bool error = severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;

    if (error && (type & VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT))
        static_cast<VulkanContext*>(user_data)->validation_errors_++;

    std::cout << "Vulkan " << (error ? "ERROR: " : "WARNING: ") << data->pMessage << std::endl;
    return VK_FALSE;
}


void vk_memory_barrier(VkCommandBuffer cmd,
                       VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access,
                       VkPipelineStageFlags2 dst_stage, VkAccessFlags2 dst_access)
{
    VkMemoryBarrier2 barrier = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    barrier.srcStageMask  = src_stage;
    barrier.srcAccessMask = src_access;
    barrier.dstStageMask  = dst_stage;
    barrier.dstAccessMask = dst_access;

    VkDependencyInfo info = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    info.memoryBarrierCount = 1;
    info.pMemoryBarriers    = &barrier;
    vkCmdPipelineBarrier2(cmd, &info);
}

} // namespace amethyst::lib
