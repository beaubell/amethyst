#ifndef _AMETHYST_LIB_VULKAN_HPP
#define _AMETHYST_LIB_VULKAN_HPP
/***********************************************************************
 Amethyst-lib
  - Vulkan instance/device ownership, shared by compute and graphics

 Requires Vulkan 1.3 (synchronization2, dynamic rendering and buffer
 device addresses).

 Authors (c):
 2020-2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#ifdef _WIN32
#define NOMINMAX
#endif

#include <vulkan/vulkan.h>

#include <cstdint>
#include <functional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace amethyst::lib {

std::string errorString(VkResult errorCode);
std::string physicalDeviceTypeString(VkPhysicalDeviceType type);

class VulkanError : public std::runtime_error
{
  public:
    VulkanError(VkResult code, const std::string& what) : std::runtime_error(what), code(code) {}
    const VkResult code;
};

/// Throws VulkanError unless result is VK_SUCCESS.
void vk_check(VkResult result, const char* what);


/// Buffer with its own memory allocation.  Host visible buffers stay mapped.
struct VulkanBuffer
{
    VkBuffer        buffer  = VK_NULL_HANDLE;
    VkDeviceMemory  memory  = VK_NULL_HANDLE;
    VkDeviceSize    size    = 0;
    VkDeviceAddress address = 0;        // Only with VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT
    void*           mapped  = nullptr;  // Only when host visible
};


class VulkanContext
{
  public:
    enum class Memory
    {
        Device,    // Fast for the GPU
        Upload,    // Host writes, sequentially
        Readback,  // Host reads
    };

    struct Options
    {
        /// Enable the Khronos validation layer, if it is installed.
        bool validation = false;

        /// Set these to be able to present.  The chosen queue will support graphics, compute and presentation.
        std::vector<const char*> instance_extensions;
        std::function<VkSurfaceKHR(VkInstance)> create_surface;
    };

    /// The device can be chosen by setting AMETHYST_VULKAN_DEVICE to part of its name.
    explicit VulkanContext(const Options& options);
    ~VulkanContext();

    VulkanContext(const VulkanContext&) = delete;
    VulkanContext& operator=(const VulkanContext&) = delete;

    [[nodiscard]] auto instance() const        -> VkInstance       { return instance_; }
    [[nodiscard]] auto physical_device() const -> VkPhysicalDevice { return gpu_; }
    [[nodiscard]] auto device() const          -> VkDevice         { return device_; }
    [[nodiscard]] auto queue() const           -> VkQueue          { return queue_; }
    [[nodiscard]] auto queue_family() const    -> std::uint32_t    { return queue_family_; }
    [[nodiscard]] auto surface() const         -> VkSurfaceKHR     { return surface_; }
    [[nodiscard]] auto properties() const      -> const VkPhysicalDeviceProperties& { return properties_; }
    [[nodiscard]] auto features() const        -> const VkPhysicalDeviceFeatures&   { return features_; }
    [[nodiscard]] auto has_float64() const     -> bool { return features_.shaderFloat64 == VK_TRUE; }

    /// Number of errors reported by the validation layer so far.
    [[nodiscard]] auto validation_errors() const -> unsigned int { return validation_errors_; }
    [[nodiscard]] auto validation_enabled() const -> bool { return messenger_ != VK_NULL_HANDLE; }

    auto create_buffer(VkDeviceSize size, VkBufferUsageFlags usage, Memory memory) const -> VulkanBuffer;
    void destroy_buffer(VulkanBuffer& buffer) const;

    /// Allocates memory for a resource.  Preferred properties are dropped if no memory type has them.
    auto allocate(const VkMemoryRequirements& requirements, VkMemoryPropertyFlags required,
                  VkMemoryPropertyFlags preferred, bool device_address = false) const -> VkDeviceMemory;

    auto create_shader(std::span<const std::uint32_t> spirv) const -> VkShaderModule;

    /// Record commands, submit them, and wait for completion.
    void submit(const std::function<void(VkCommandBuffer)>& record) const;

  private:
    void init_instance(const Options& options);
    void init_device();
    void destroy();

    static VKAPI_ATTR VkBool32 VKAPI_CALL
        debug_callback(VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT type,
                       const VkDebugUtilsMessengerCallbackDataEXT* data, void* user_data);

    VkInstance               instance_     = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT messenger_    = VK_NULL_HANDLE;
    VkSurfaceKHR             surface_      = VK_NULL_HANDLE;
    VkPhysicalDevice         gpu_          = VK_NULL_HANDLE;
    VkDevice                 device_       = VK_NULL_HANDLE;
    VkQueue                  queue_        = VK_NULL_HANDLE;
    std::uint32_t            queue_family_ = 0;
    VkCommandPool            command_pool_ = VK_NULL_HANDLE;

    VkPhysicalDeviceProperties       properties_ = {};
    VkPhysicalDeviceFeatures         features_   = {};
    VkPhysicalDeviceMemoryProperties memory_properties_ = {};

    unsigned int validation_errors_ = 0;
};

/// Full memory barrier between commands.
void vk_memory_barrier(VkCommandBuffer cmd,
                       VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access,
                       VkPipelineStageFlags2 dst_stage, VkAccessFlags2 dst_access);

} //  namespace amethyst::lib

#endif
