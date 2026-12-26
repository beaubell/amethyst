/***********************************************************************
 Amethyst-GL
  - Vulkan 1.3 graphics runtime

 Authors (c):
 2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "renderer_vk.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <algorithm>
#include <bit>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace amethyst::client {

using lib::vk_check;
using lib::VulkanContext;

namespace {

constexpr VkFormat COLOR_FORMAT = VK_FORMAT_R8G8B8A8_UNORM;
constexpr VkFormat DEPTH_FORMAT = VK_FORMAT_D32_SFLOAT;

constexpr VkDeviceSize CHUNK_SIZE = 1 << 20;

const std::uint32_t stars_vert[]    = {
#include "baseline.vert.inc"
};
const std::uint32_t stars_frag[]    = {
#include "baseline.frag.inc"
};
const std::uint32_t lines_vert[]    = {
#include "hud.vert.inc"
};
const std::uint32_t lines_frag[]    = {
#include "hud.frag.inc"
};
const std::uint32_t model_vert[]    = {
#include "model.vert.inc"
};
const std::uint32_t model_frag[]    = {
#include "model.frag.inc"
};
const std::uint32_t flat_vert[]     = {
#include "ui.vert.inc"
};
const std::uint32_t flat_frag[]     = {
#include "ui.frag.inc"
};
const std::uint32_t text_vert[]     = {
#include "uifont.vert.inc"
};
const std::uint32_t text_frag[]     = {
#include "uifont.frag.inc"
};
const std::uint32_t colormap_vert[] = {
#include "fixed.vert.inc"
};
const std::uint32_t colormap_frag[] = {
#include "colorizer.frag.inc"
};

auto shader_code(Pipeline pipeline) -> std::pair<std::span<const std::uint32_t>, std::span<const std::uint32_t>>
{
    switch (pipeline)
    {
        case Pipeline::Stars:    return {stars_vert, stars_frag};
        case Pipeline::Lines:    return {lines_vert, lines_frag};
        case Pipeline::Model:    return {model_vert, model_frag};
        case Pipeline::Flat:     return {flat_vert, flat_frag};
        case Pipeline::Text:     return {text_vert, text_frag};
        case Pipeline::Colormap: return {colormap_vert, colormap_frag};
    }
    throw std::invalid_argument("Unknown pipeline");
}

auto vk_topology(Topology topology) -> VkPrimitiveTopology
{
    switch (topology)
    {
        case Topology::Points:        return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
        case Topology::Lines:         return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
        case Topology::LineStrip:     return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
        case Topology::Triangles:     return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        case Topology::TriangleStrip: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    }
    throw std::invalid_argument("Unknown topology");
}

auto vk_attribute_format(unsigned int floats) -> VkFormat
{
    switch (floats)
    {
        case 2:  return VK_FORMAT_R32G32_SFLOAT;
        case 3:  return VK_FORMAT_R32G32B32_SFLOAT;
        case 4:  return VK_FORMAT_R32G32B32A32_SFLOAT;
        default: throw std::invalid_argument("Unknown vertex attribute size");
    }
}

/// OpenGL's -w (near) to w (far) becomes w (near) to 0 (far).  The y axis is flipped by the viewport.
auto clip_matrix() -> glm::dmat4
{
    glm::dmat4 clip(1.0);
    clip[2][2] = -0.5;
    clip[3][2] = 0.5;
    return clip;
}

struct Usage
{
    VkImageLayout         layout;
    VkPipelineStageFlags2 stage;
    VkAccessFlags2        access;
};

constexpr Usage DISCARDED     = {VK_IMAGE_LAYOUT_UNDEFINED, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE};
constexpr Usage COPY_SOURCE   = {VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT};
constexpr Usage COPY_TARGET   = {VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT};
constexpr Usage SAMPLED       = {VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT};
constexpr Usage PRESENTED     = {VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE};
constexpr Usage COLOR_TARGET  = {VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                                 VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT};
constexpr Usage DEPTH_TARGET  = {VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                                 VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                                 VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT};

void transition(VkCommandBuffer cmd, VkImage image, const Usage& from, const Usage& to,
                VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT, std::uint32_t level = 0,
                std::uint32_t levels = VK_REMAINING_MIP_LEVELS)
{
    VkImageMemoryBarrier2 barrier = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    barrier.srcStageMask        = from.stage;
    barrier.srcAccessMask       = from.access;
    barrier.dstStageMask        = to.stage;
    barrier.dstAccessMask       = to.access;
    barrier.oldLayout           = from.layout;
    barrier.newLayout           = to.layout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image               = image;
    barrier.subresourceRange    = {aspect, level, levels, 0, 1};

    VkDependencyInfo info = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    info.imageMemoryBarrierCount = 1;
    info.pImageMemoryBarriers    = &barrier;
    vkCmdPipelineBarrier2(cmd, &info);
}


struct MeshVK final : public Mesh
{
    explicit MeshVK(RendererVK& owner) : Mesh(owner), renderer(owner) {}
    ~MeshVK() override { dispose(); }

    void release() override
    {
        renderer.defer([&context = renderer.context(), buffer = buffer]() mutable { context.destroy_buffer(buffer); });
    }

    RendererVK&               renderer;
    lib::VulkanBuffer         buffer;
    std::vector<VkDeviceSize> offsets;
    std::uint32_t             count = 0;
};

struct TextureVK final : public Texture
{
    explicit TextureVK(RendererVK& owner) : Texture(owner), renderer(owner) {}
    ~TextureVK() override { dispose(); }

    void release() override
    {
        renderer.defer([&renderer = renderer, image = image, sampler = sampler, pool = pool]() mutable
        {
            vkDestroyDescriptorPool(renderer.context().device(), pool, nullptr);
            vkDestroySampler(renderer.context().device(), sampler, nullptr);
            renderer.destroy_image(image);
        });
    }

    RendererVK&       renderer;
    RendererVK::Image image;
    VkSampler         sampler = VK_NULL_HANDLE;
    VkDescriptorPool  pool    = VK_NULL_HANDLE;
    VkDescriptorSet   set     = VK_NULL_HANDLE;
};

/// A pool with a single set
auto create_descriptor(VkDevice device, VkDescriptorSetLayout layout, VkDescriptorType type)
    -> std::pair<VkDescriptorPool, VkDescriptorSet>
{
    const VkDescriptorPoolSize size = {type, 1};

    VkDescriptorPoolCreateInfo pool_info = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool_info.maxSets       = 1;
    pool_info.poolSizeCount = 1;
    pool_info.pPoolSizes    = &size;

    std::pair<VkDescriptorPool, VkDescriptorSet> result = {};
    vk_check(vkCreateDescriptorPool(device, &pool_info, nullptr, &result.first), "vkCreateDescriptorPool");

    VkDescriptorSetAllocateInfo set_info = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    set_info.descriptorPool     = result.first;
    set_info.descriptorSetCount = 1;
    set_info.pSetLayouts        = &layout;
    vk_check(vkAllocateDescriptorSets(device, &set_info, &result.second), "vkAllocateDescriptorSets");
    return result;
}

} // namespace


RendererVK::RendererVK(const std::string& title, unsigned int width, unsigned int height)
 : Renderer(clip_matrix())
{
    // The destructor doesn't run if we throw.
    try
    {
        window_ = SDL_CreateWindow(title.c_str(), static_cast<int>(width), static_cast<int>(height), SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE);
        if (!window_)
            throw std::runtime_error(std::string("Couldn't open a Vulkan window: ") + SDL_GetError());
        init();
    }
    catch (...)
    {
        destroy();
        throw;
    }
}


RendererVK::~RendererVK()
{
    destroy();
}


void RendererVK::init()
{
    Uint32 extension_count = 0;
    const char* const* extensions = SDL_Vulkan_GetInstanceExtensions(&extension_count);
    if (!extensions)
        throw std::runtime_error(std::string("Can't present with Vulkan: ") + SDL_GetError());

    const char* validation = std::getenv("AMETHYST_VULKAN_VALIDATION");

    VulkanContext::Options options;
    options.validation = validation && std::strcmp(validation, "0") != 0;
    options.instance_extensions.assign(extensions, extensions + extension_count);
    options.create_surface = [this](VkInstance instance)
    {
        VkSurfaceKHR surface = VK_NULL_HANDLE;
        if (!SDL_Vulkan_CreateSurface(window_, instance, nullptr, &surface))
            throw std::runtime_error(std::string("Couldn't create a Vulkan surface: ") + SDL_GetError());
        return surface;
    };
    context_ = std::make_shared<VulkanContext>(options);

    const VkDevice device = context_->device();

    const auto create_layout = [device](VkDescriptorType type, VkShaderStageFlags stages)
    {
        VkDescriptorSetLayoutBinding binding = {};
        binding.descriptorType  = type;
        binding.descriptorCount = 1;
        binding.stageFlags      = stages;

        VkDescriptorSetLayoutCreateInfo info = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        info.bindingCount = 1;
        info.pBindings    = &binding;

        VkDescriptorSetLayout layout = VK_NULL_HANDLE;
        vk_check(vkCreateDescriptorSetLayout(device, &info, nullptr, &layout), "vkCreateDescriptorSetLayout");
        return layout;
    };
    uniform_layout_ = create_layout(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT);
    texture_layout_ = create_layout(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT);

    const std::array layouts = {uniform_layout_, texture_layout_};
    VkPipelineLayoutCreateInfo layout_info = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layout_info.setLayoutCount = static_cast<std::uint32_t>(layouts.size());
    layout_info.pSetLayouts    = layouts.data();
    vk_check(vkCreatePipelineLayout(device, &layout_info, nullptr, &pipeline_layout_), "vkCreatePipelineLayout");

    for (auto& frame : frames_)
        create_frame(frame);

    const std::uint32_t pixel = 0xffffffff;
    white_ = create_texture(TextureFormat::RGBA8, 1, 1, &pixel, false);

    create_swapchain();
}


void RendererVK::destroy()
{
    if (context_)
    {
        const VkDevice device = context_->device();
        vkDeviceWaitIdle(device);

        white_.reset();
        release_resources();
        destroy_swapchain();

        for (auto& frame : frames_)
        {
            for (const auto& destroy : frame.garbage)
                destroy();
            for (auto& chunk : frame.chunks)
            {
                context_->destroy_buffer(chunk.buffer);
                vkDestroyDescriptorPool(device, chunk.pool, nullptr);
            }
            vkDestroySemaphore(device, frame.acquired, nullptr);
            vkDestroyFence(device, frame.fence, nullptr);
            vkDestroyCommandPool(device, frame.pool, nullptr);
        }

        for (const auto& [key, pipeline] : pipelines_)
            vkDestroyPipeline(device, pipeline, nullptr);
        vkDestroyPipelineLayout(device, pipeline_layout_, nullptr);
        vkDestroyDescriptorSetLayout(device, texture_layout_, nullptr);
        vkDestroyDescriptorSetLayout(device, uniform_layout_, nullptr);

        // Compute must have let go of it by now, since the surface has to be destroyed before the window
        context_.reset();
    }

    if (window_)
        SDL_DestroyWindow(window_);
}


void RendererVK::create_frame(Frame& frame)
{
    const VkDevice device = context_->device();

    VkCommandPoolCreateInfo pool_info = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pool_info.flags            = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pool_info.queueFamilyIndex = context_->queue_family();
    vk_check(vkCreateCommandPool(device, &pool_info, nullptr, &frame.pool), "vkCreateCommandPool");

    VkCommandBufferAllocateInfo cmd_info = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cmd_info.commandPool        = frame.pool;
    cmd_info.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmd_info.commandBufferCount = 1;
    vk_check(vkAllocateCommandBuffers(device, &cmd_info, &frame.cmd), "vkAllocateCommandBuffers");

    VkFenceCreateInfo fence_info = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fence_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    vk_check(vkCreateFence(device, &fence_info, nullptr, &frame.fence), "vkCreateFence");

    VkSemaphoreCreateInfo semaphore_info = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    vk_check(vkCreateSemaphore(device, &semaphore_info, nullptr, &frame.acquired), "vkCreateSemaphore");
}


auto RendererVK::create_image(VkFormat format, unsigned int width, unsigned int height, std::uint32_t levels,
                              VkImageUsageFlags usage, VkImageAspectFlags aspect) const -> Image
{
    const VkDevice device = context_->device();
    Image result;

    try
    {
        VkImageCreateInfo info = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        info.imageType     = VK_IMAGE_TYPE_2D;
        info.format        = format;
        info.extent        = {width, height, 1};
        info.mipLevels     = levels;
        info.arrayLayers   = 1;
        info.samples       = VK_SAMPLE_COUNT_1_BIT;
        info.tiling        = VK_IMAGE_TILING_OPTIMAL;
        info.usage         = usage;
        info.sharingMode   = VK_SHARING_MODE_EXCLUSIVE;
        info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        vk_check(vkCreateImage(device, &info, nullptr, &result.image), "vkCreateImage");

        VkMemoryRequirements requirements;
        vkGetImageMemoryRequirements(device, result.image, &requirements);
        result.memory = context_->allocate(requirements, 0, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        vk_check(vkBindImageMemory(device, result.image, result.memory, 0), "vkBindImageMemory");

        VkImageViewCreateInfo view_info = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view_info.image            = result.image;
        view_info.viewType         = VK_IMAGE_VIEW_TYPE_2D;
        view_info.format           = format;
        view_info.subresourceRange = {aspect, 0, levels, 0, 1};
        vk_check(vkCreateImageView(device, &view_info, nullptr, &result.view), "vkCreateImageView");
    }
    catch (...)
    {
        destroy_image(result);
        throw;
    }
    return result;
}


void RendererVK::destroy_image(Image& image) const
{
    vkDestroyImageView(context_->device(), image.view, nullptr);
    vkDestroyImage(context_->device(), image.image, nullptr);
    vkFreeMemory(context_->device(), image.memory, nullptr);
    image = {};
}


void RendererVK::defer(std::function<void()> destroy)
{
    // The current frame is the last that may use it, and its slot is only reused once that's finished
    frames_[frame_].garbage.push_back(std::move(destroy));
}


void RendererVK::create_swapchain()
{
    const VkDevice device = context_->device();
    vkDeviceWaitIdle(device);

    VkSurfaceCapabilitiesKHR surface = {};
    vk_check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(context_->physical_device(), context_->surface(), &surface),
             "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
    if (!(surface.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT))
        throw std::runtime_error("Vulkan: Can't copy to this window");

    VkExtent2D extent = surface.currentExtent;
    if (extent.width == UINT32_MAX)  // Then the window takes the size of what we present
    {
        int width = 0, height = 0;
        SDL_GetWindowSizeInPixels(window_, &width, &height);
        extent.width  = std::clamp(static_cast<std::uint32_t>(width), surface.minImageExtent.width, surface.maxImageExtent.width);
        extent.height = std::clamp(static_cast<std::uint32_t>(height), surface.minImageExtent.height, surface.maxImageExtent.height);
    }

    if (extent.width == 0 || extent.height == 0)  // Minimized, try again later
    {
        destroy_swapchain();
        return;
    }

    std::uint32_t count = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(context_->physical_device(), context_->surface(), &count, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(count);
    vkGetPhysicalDeviceSurfaceFormatsKHR(context_->physical_device(), context_->surface(), &count, formats.data());
    if (formats.empty())
        throw std::runtime_error("Vulkan: The window has no usable formats");

    // The shaders output display values, like with OpenGL, so avoid formats that convert
    const auto unorm = std::ranges::find_if(formats, [](const VkSurfaceFormatKHR& format)
    {
        return (format.format == VK_FORMAT_B8G8R8A8_UNORM || format.format == VK_FORMAT_R8G8B8A8_UNORM) &&
               format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    });
    const VkSurfaceFormatKHR format = (unorm != formats.end()) ? *unorm : formats.front();

    const auto lowest_bit = [](VkCompositeAlphaFlagsKHR flags) { return static_cast<VkCompositeAlphaFlagBitsKHR>(flags & (~flags + 1)); };

    VkSwapchainCreateInfoKHR info = {VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    info.surface          = context_->surface();
    info.minImageCount    = surface.minImageCount + 1;
    if (surface.maxImageCount > 0)
        info.minImageCount = std::min(info.minImageCount, surface.maxImageCount);
    info.imageFormat      = format.format;
    info.imageColorSpace  = format.colorSpace;
    info.imageExtent      = extent;
    info.imageArrayLayers = 1;
    info.imageUsage       = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.preTransform     = surface.currentTransform;
    info.compositeAlpha   = (surface.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)
                                ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR : lowest_bit(surface.supportedCompositeAlpha);
    info.presentMode      = VK_PRESENT_MODE_FIFO_KHR;  // Always available
    info.clipped          = VK_TRUE;
    info.oldSwapchain     = swapchain_;

    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    const VkResult result = vkCreateSwapchainKHR(device, &info, nullptr, &swapchain);
    destroy_swapchain();
    vk_check(result, "vkCreateSwapchainKHR");
    swapchain_ = swapchain;
    extent_    = extent;

    vk_check(vkGetSwapchainImagesKHR(device, swapchain_, &count, nullptr), "vkGetSwapchainImagesKHR");
    images_.resize(count);
    vk_check(vkGetSwapchainImagesKHR(device, swapchain_, &count, images_.data()), "vkGetSwapchainImagesKHR");

    rendered_.resize(count);
    for (auto& semaphore : rendered_)
    {
        VkSemaphoreCreateInfo semaphore_info = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        vk_check(vkCreateSemaphore(device, &semaphore_info, nullptr, &semaphore), "vkCreateSemaphore");
    }

    for (auto& eye : eyes_)
    {
        eye.color = create_image(COLOR_FORMAT, extent.width, extent.height, 1,
                                 VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
        eye.depth = create_image(DEPTH_FORMAT, extent.width, extent.height, 1,
                                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    }
    outdated_ = false;
}


void RendererVK::destroy_swapchain()
{
    const VkDevice device = context_->device();

    for (auto& eye : eyes_)
    {
        destroy_image(eye.color);
        destroy_image(eye.depth);
    }
    for (const auto semaphore : rendered_)
        vkDestroySemaphore(device, semaphore, nullptr);
    rendered_.clear();
    images_.clear();

    vkDestroySwapchainKHR(device, swapchain_, nullptr);
    swapchain_ = VK_NULL_HANDLE;
    outdated_  = true;
}


void RendererVK::resize(unsigned int /*width*/, unsigned int /*height*/)
{
    outdated_ = true;
}


auto RendererVK::pipeline(Pipeline which, Topology topology) -> VkPipeline
{
    VkPipeline& result = pipelines_[{which, topology}];
    if (result)
        return result;

    const VkDevice device = context_->device();
    const PipelineInfo& pipeline = pipeline_info(which);
    const auto [vert, frag] = shader_code(which);

    std::array<VkPipelineShaderStageCreateInfo, 2> stages = {};
    for (auto& stage : stages)
    {
        stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stage.pName = "main";
    }
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;

    std::vector<VkVertexInputBindingDescription>   bindings;
    std::vector<VkVertexInputAttributeDescription> attributes;
    for (std::uint32_t i = 0; i < pipeline.attributes.size(); i++)
    {
        const unsigned int floats = pipeline.attributes[i];
        bindings.push_back({i, static_cast<std::uint32_t>(floats*sizeof(float)), VK_VERTEX_INPUT_RATE_VERTEX});
        attributes.push_back({i, i, vk_attribute_format(floats), 0});
    }
    VkPipelineVertexInputStateCreateInfo vertex_input = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vertex_input.vertexBindingDescriptionCount   = static_cast<std::uint32_t>(bindings.size());
    vertex_input.pVertexBindingDescriptions      = bindings.data();
    vertex_input.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(attributes.size());
    vertex_input.pVertexAttributeDescriptions    = attributes.data();

    VkPipelineInputAssemblyStateCreateInfo input_assembly = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    input_assembly.topology = vk_topology(topology);

    VkPipelineViewportStateCreateInfo viewport = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = 1;
    viewport.scissorCount  = 1;

    VkPipelineRasterizationStateCreateInfo rasterization = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rasterization.polygonMode = VK_POLYGON_MODE_FILL;
    rasterization.cullMode    = pipeline.cull ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE;
    rasterization.frontFace   = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterization.lineWidth   = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisample = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo depth = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    depth.depthTestEnable  = pipeline.depth;
    depth.depthWriteEnable = pipeline.depth;
    depth.depthCompareOp   = VK_COMPARE_OP_GREATER_OR_EQUAL;  // Reversed

    VkPipelineColorBlendAttachmentState blend_attachment = {};
    blend_attachment.blendEnable         = pipeline.blend;
    blend_attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blend_attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend_attachment.colorBlendOp        = VK_BLEND_OP_ADD;
    blend_attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blend_attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend_attachment.alphaBlendOp        = VK_BLEND_OP_ADD;
    blend_attachment.colorWriteMask      = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

    VkPipelineColorBlendStateCreateInfo blend = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blend.attachmentCount = 1;
    blend.pAttachments    = &blend_attachment;

    const std::array dynamic_states = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = static_cast<std::uint32_t>(dynamic_states.size());
    dynamic.pDynamicStates    = dynamic_states.data();

    VkPipelineRenderingCreateInfo rendering = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rendering.colorAttachmentCount    = 1;
    rendering.pColorAttachmentFormats = &COLOR_FORMAT;
    rendering.depthAttachmentFormat   = DEPTH_FORMAT;

    VkGraphicsPipelineCreateInfo info = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.pNext               = &rendering;
    info.stageCount          = static_cast<std::uint32_t>(stages.size());
    info.pStages             = stages.data();
    info.pVertexInputState   = &vertex_input;
    info.pInputAssemblyState = &input_assembly;
    info.pViewportState      = &viewport;
    info.pRasterizationState = &rasterization;
    info.pMultisampleState   = &multisample;
    info.pDepthStencilState  = &depth;
    info.pColorBlendState    = &blend;
    info.pDynamicState       = &dynamic;
    info.layout              = pipeline_layout_;

    stages[0].module = context_->create_shader(vert);
    VkResult status = VK_SUCCESS;
    try
    {
        stages[1].module = context_->create_shader(frag);
        status = vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &result);
    }
    catch (...)
    {
        vkDestroyShaderModule(device, stages[0].module, nullptr);
        throw;
    }
    vkDestroyShaderModule(device, stages[0].module, nullptr);
    vkDestroyShaderModule(device, stages[1].module, nullptr);
    vk_check(status, "vkCreateGraphicsPipelines");
    return result;
}


auto RendererVK::create_mesh(Pipeline pipeline, std::initializer_list<VertexStream> streams) -> std::unique_ptr<Mesh>
{
    auto mesh = std::make_unique<MeshVK>(*this);
    mesh->count = vertex_count(pipeline, streams);

    VkDeviceSize size = 0;
    for (const auto& stream : streams)
    {
        mesh->offsets.push_back(size);
        size += stream.bytes();
    }

    mesh->buffer = context_->create_buffer(size, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                           VulkanContext::Memory::Device);

    auto staging = context_->create_buffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VulkanContext::Memory::Upload);
    try
    {
        for (std::size_t i = 0; const auto& stream : streams)
            if (stream.floats > 0)
                std::memcpy(static_cast<std::byte*>(staging.mapped) + mesh->offsets[i++], stream.data, stream.bytes());

        context_->submit([&](VkCommandBuffer cmd)
        {
            const VkBufferCopy region = {0, 0, staging.size};
            vkCmdCopyBuffer(cmd, staging.buffer, mesh->buffer.buffer, 1, &region);
            lib::vk_memory_barrier(cmd, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                   VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT, VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT);
        });
    }
    catch (...)
    {
        context_->destroy_buffer(staging);
        throw;
    }
    context_->destroy_buffer(staging);
    return mesh;
}


auto RendererVK::create_texture(TextureFormat format, unsigned int width, unsigned int height,
                                const void* data, bool mipmaps) -> std::unique_ptr<Texture>
{
    VkFormat    vk_format = VK_FORMAT_UNDEFINED;
    std::size_t pixel     = 0;
    switch (format)
    {
        case TextureFormat::R8:    vk_format = VK_FORMAT_R8_UNORM;       pixel = 1; break;
        case TextureFormat::RGBA8: vk_format = VK_FORMAT_R8G8B8A8_UNORM; pixel = 4; break;
        case TextureFormat::R32F:  vk_format = VK_FORMAT_R32_SFLOAT;     pixel = 4; break;
    }

    const std::uint32_t levels = mipmaps ? static_cast<std::uint32_t>(std::bit_width(std::max(width, height))) : 1;
    const VkDevice device = context_->device();

    auto texture = std::make_unique<TextureVK>(*this);
    texture->image = create_image(vk_format, width, height, levels,
                                  VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                                  VK_IMAGE_ASPECT_COLOR_BIT);

    auto staging = context_->create_buffer(pixel*width*height, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VulkanContext::Memory::Upload);
    try
    {
        std::memcpy(staging.mapped, data, pixel*width*height);

        context_->submit([&](VkCommandBuffer cmd)
        {
            const VkImage image = texture->image.image;
            transition(cmd, image, DISCARDED, COPY_TARGET);

            VkBufferImageCopy region = {};
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.imageExtent      = {width, height, 1};
            vkCmdCopyBufferToImage(cmd, staging.buffer, image, COPY_TARGET.layout, 1, &region);

            // Make each level from the one before it
            for (std::uint32_t level = 1; level < levels; level++)
            {
                transition(cmd, image, COPY_TARGET, COPY_SOURCE, VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 1);

                VkImageBlit blit = {};
                blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 0, 1};
                blit.srcOffsets[1]  = {static_cast<std::int32_t>(std::max(width >> (level - 1), 1u)),
                                       static_cast<std::int32_t>(std::max(height >> (level - 1), 1u)), 1};
                blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1};
                blit.dstOffsets[1]  = {static_cast<std::int32_t>(std::max(width >> level, 1u)),
                                       static_cast<std::int32_t>(std::max(height >> level, 1u)), 1};
                vkCmdBlitImage(cmd, image, COPY_SOURCE.layout, image, COPY_TARGET.layout, 1, &blit, VK_FILTER_LINEAR);
            }

            if (levels > 1)
                transition(cmd, image, COPY_SOURCE, SAMPLED, VK_IMAGE_ASPECT_COLOR_BIT, 0, levels - 1);
            transition(cmd, image, COPY_TARGET, SAMPLED, VK_IMAGE_ASPECT_COLOR_BIT, levels - 1, 1);
        });
    }
    catch (...)
    {
        context_->destroy_buffer(staging);
        throw;
    }
    context_->destroy_buffer(staging);

    const VkFilter filter = (format == TextureFormat::R32F) ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    VkSamplerCreateInfo sampler_info = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler_info.magFilter    = filter;
    sampler_info.minFilter    = filter;
    sampler_info.mipmapMode   = mipmaps ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_info.maxLod       = VK_LOD_CLAMP_NONE;
    vk_check(vkCreateSampler(device, &sampler_info, nullptr, &texture->sampler), "vkCreateSampler");

    std::tie(texture->pool, texture->set) = create_descriptor(device, texture_layout_, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);

    const VkDescriptorImageInfo image_info = {texture->sampler, texture->image.view, SAMPLED.layout};
    VkWriteDescriptorSet write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet          = texture->set;
    write.descriptorCount = 1;
    write.descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo      = &image_info;
    vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
    return texture;
}


auto RendererVK::allocate(VkDeviceSize size, VkDeviceSize alignment) -> Allocation
{
    Frame& frame = frames_[frame_];

    const auto fits = [&](const Chunk& chunk)
    {
        const VkDeviceSize offset = (chunk.used + alignment - 1)/alignment*alignment;
        // Leave room for a whole uniform block, because descriptors always cover the maximum size
        return offset + std::max<VkDeviceSize>(size, MAX_UNIFORM_SIZE) <= chunk.buffer.size;
    };

    while (frame.chunk < frame.chunks.size() && !fits(frame.chunks[frame.chunk]))
        frame.chunk++;

    if (frame.chunk == frame.chunks.size())
    {
        Chunk& chunk = frame.chunks.emplace_back();
        chunk.buffer = context_->create_buffer(std::max(CHUNK_SIZE, size + MAX_UNIFORM_SIZE),
                                               VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                               VulkanContext::Memory::Upload);
        std::tie(chunk.pool, chunk.set) = create_descriptor(context_->device(), uniform_layout_, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC);

        const VkDescriptorBufferInfo buffer_info = {chunk.buffer.buffer, 0, MAX_UNIFORM_SIZE};
        VkWriteDescriptorSet write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet          = chunk.set;
        write.descriptorCount = 1;
        write.descriptorType  = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
        write.pBufferInfo     = &buffer_info;
        vkUpdateDescriptorSets(context_->device(), 1, &write, 0, nullptr);
    }

    Chunk& chunk = frame.chunks[frame.chunk];
    const VkDeviceSize offset = (chunk.used + alignment - 1)/alignment*alignment;
    chunk.used = offset + size;
    return {&chunk, offset};
}


void RendererVK::begin_commands(Frame& frame)
{
    for (const auto& destroy : frame.garbage)
        destroy();
    frame.garbage.clear();
    for (auto& chunk : frame.chunks)
        chunk.used = 0;
    frame.chunk = 0;

    vk_check(vkResetCommandPool(context_->device(), frame.pool, 0), "vkResetCommandPool");

    VkCommandBufferBeginInfo info = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vk_check(vkBeginCommandBuffer(frame.cmd, &info), "vkBeginCommandBuffer");
}


auto RendererVK::begin_frame() -> bool
{
    const VkDevice device = context_->device();

    if (outdated_)
        create_swapchain();
    if (!swapchain_)
    {
        SDL_Delay(10);  // Nothing else is going to slow us down
        return false;
    }

    const std::size_t next = (frame_ + 1) % FRAMES;
    vk_check(vkWaitForFences(device, 1, &frames_[next].fence, VK_TRUE, UINT64_MAX), "vkWaitForFences");

    const VkResult result = vkAcquireNextImageKHR(device, swapchain_, UINT64_MAX, frames_[next].acquired, VK_NULL_HANDLE, &image_);
    if (result == VK_ERROR_OUT_OF_DATE_KHR)
    {
        outdated_ = true;
        return false;
    }
    if (result == VK_SUBOPTIMAL_KHR)
        outdated_ = true;  // Still usable, so replace it after this frame
    else
        vk_check(result, "vkAcquireNextImageKHR");

    frame_ = next;
    begin_commands(frames_[frame_]);
    return true;
}


void RendererVK::begin_eye(unsigned int eye)
{
    end_eye();

    const VkCommandBuffer cmd = frames_[frame_].cmd;
    const EyeTarget& target = eyes_.at(eye);

    // The previous frame may still be using these, which the stages of the old usage wait for
    transition(cmd, target.color.image, {VK_IMAGE_LAYOUT_UNDEFINED, COPY_SOURCE.stage, VK_ACCESS_2_NONE}, COLOR_TARGET);
    transition(cmd, target.depth.image, {VK_IMAGE_LAYOUT_UNDEFINED, DEPTH_TARGET.stage, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT},
               DEPTH_TARGET, VK_IMAGE_ASPECT_DEPTH_BIT);

    VkRenderingAttachmentInfo color = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView        = target.color.view;
    color.imageLayout      = COLOR_TARGET.layout;
    color.loadOp           = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp          = VK_ATTACHMENT_STORE_OP_STORE;
    color.clearValue.color = {{0.0f, 0.0f, 0.0f, 1.0f}};

    VkRenderingAttachmentInfo depth = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depth.imageView   = target.depth.view;
    depth.imageLayout = DEPTH_TARGET.layout;
    depth.loadOp      = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth.storeOp     = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depth.clearValue.depthStencil = {0.0f, 0};  // Infinitely far away

    VkRenderingInfo info = {VK_STRUCTURE_TYPE_RENDERING_INFO};
    info.renderArea           = {{0, 0}, extent_};
    info.layerCount           = 1;
    info.colorAttachmentCount = 1;
    info.pColorAttachments    = &color;
    info.pDepthAttachment     = &depth;
    vkCmdBeginRendering(cmd, &info);
    eye_ = eye;

    // A negative height makes y point up, like OpenGL
    const VkViewport viewport = {0.0f, static_cast<float>(extent_.height), static_cast<float>(extent_.width),
                                 -static_cast<float>(extent_.height), 0.0f, 1.0f};
    const VkRect2D scissor = {{0, 0}, extent_};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
}


void RendererVK::end_eye()
{
    if (!eye_)
        return;

    const VkCommandBuffer cmd = frames_[frame_].cmd;
    vkCmdEndRendering(cmd);
    transition(cmd, eyes_[*eye_].color.image, COLOR_TARGET, COPY_SOURCE);
    eye_.reset();
}


void RendererVK::bind(Pipeline which, Topology topology, std::span<const std::byte> uniforms, const Texture* texture)
{
    const VkCommandBuffer cmd = frames_[frame_].cmd;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline(which, topology));

    const auto alignment = std::max<VkDeviceSize>(context_->properties().limits.minUniformBufferOffsetAlignment, 16);
    const auto [chunk, offset] = allocate(uniforms.size(), alignment);
    std::memcpy(static_cast<std::byte*>(chunk->buffer.mapped) + offset, uniforms.data(), uniforms.size());

    const auto* vk_texture = static_cast<const TextureVK*>(texture ? texture : white_.get());
    const std::array sets = {chunk->set, vk_texture->set};
    const auto dynamic_offset = static_cast<std::uint32_t>(offset);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_layout_, 0,
                            pipeline_info(which).textured ? 2 : 1, sets.data(), 1, &dynamic_offset);
}


void RendererVK::draw_mesh(Pipeline pipeline, Topology topology, const Mesh& mesh, std::span<const std::byte> uniforms,
                           const Texture* texture)
{
    const auto& vk_mesh = static_cast<const MeshVK&>(mesh);
    if (vk_mesh.count == 0)
        return;

    const VkCommandBuffer cmd = frames_[frame_].cmd;
    bind(pipeline, topology, uniforms, texture);

    const std::vector<VkBuffer> buffers(vk_mesh.offsets.size(), vk_mesh.buffer.buffer);
    vkCmdBindVertexBuffers(cmd, 0, static_cast<std::uint32_t>(buffers.size()), buffers.data(), vk_mesh.offsets.data());
    vkCmdDraw(cmd, vk_mesh.count, 1, 0, 0);
}


void RendererVK::draw_streams(Pipeline pipeline, Topology topology, std::span<const VertexStream> streams,
                              std::span<const std::byte> uniforms, const Texture* texture)
{
    const std::uint32_t count = vertex_count(pipeline, streams);
    if (count == 0)
        return;

    const VkCommandBuffer cmd = frames_[frame_].cmd;
    bind(pipeline, topology, uniforms, texture);

    for (std::uint32_t i = 0; i < streams.size(); i++)
    {
        const auto [chunk, offset] = allocate(streams[i].bytes(), sizeof(float));
        std::memcpy(static_cast<std::byte*>(chunk->buffer.mapped) + offset, streams[i].data, streams[i].bytes());
        vkCmdBindVertexBuffers(cmd, i, 1, &chunk->buffer.buffer, &offset);
    }
    vkCmdDraw(cmd, count, 1, 0, 0);
}


/// Copy the eyes to an image the size of the window, which must be in the layout of COPY_TARGET.
void RendererVK::compose(VkCommandBuffer cmd, VkImage target, bool stereo) const
{
    const auto width  = static_cast<std::int32_t>(extent_.width);
    const auto height = static_cast<std::int32_t>(extent_.height);

    for (std::int32_t eye = 0; eye < (stereo ? 2 : 1); eye++)
    {
        VkImageBlit blit = {};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.srcOffsets[1]  = {width, height, 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.dstOffsets[0]  = {0, stereo ? eye*height/2 : 0, 0};
        blit.dstOffsets[1]  = {width, stereo ? (eye + 1)*height/2 : height, 1};
        vkCmdBlitImage(cmd, eyes_[static_cast<std::size_t>(eye)].color.image, COPY_SOURCE.layout, target, COPY_TARGET.layout, 1, &blit,
                       stereo ? VK_FILTER_LINEAR : VK_FILTER_NEAREST);
    }
}


void RendererVK::end_frame(bool stereo, Screenshot* screenshot)
{
    const VkDevice device = context_->device();
    Frame& frame = frames_[frame_];
    end_eye();

    // The semaphore is waited for at this stage, so the image isn't touched before then
    transition(frame.cmd, images_[image_], {VK_IMAGE_LAYOUT_UNDEFINED, COPY_TARGET.stage, VK_ACCESS_2_NONE}, COPY_TARGET);
    compose(frame.cmd, images_[image_], stereo);
    transition(frame.cmd, images_[image_], COPY_TARGET, PRESENTED);

    // Window images can't always be read, so compose the screenshot separately
    Image capture;
    lib::VulkanBuffer pixels;
    if (screenshot)
    {
        capture = create_image(COLOR_FORMAT, extent_.width, extent_.height, 1,
                               VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                               VK_IMAGE_ASPECT_COLOR_BIT);
        pixels = context_->create_buffer(VkDeviceSize{extent_.width}*extent_.height*4, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                         VulkanContext::Memory::Readback);

        transition(frame.cmd, capture.image, DISCARDED, COPY_TARGET);
        compose(frame.cmd, capture.image, stereo);
        transition(frame.cmd, capture.image, COPY_TARGET, COPY_SOURCE);

        VkBufferImageCopy region = {};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent      = {extent_.width, extent_.height, 1};
        vkCmdCopyImageToBuffer(frame.cmd, capture.image, COPY_SOURCE.layout, pixels.buffer, 1, &region);
        lib::vk_memory_barrier(frame.cmd, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                               VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT);
    }

    vk_check(vkEndCommandBuffer(frame.cmd), "vkEndCommandBuffer");

    VkSemaphoreSubmitInfo wait = {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    wait.semaphore = frame.acquired;
    wait.stageMask = COPY_TARGET.stage;

    VkSemaphoreSubmitInfo signal = {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    signal.semaphore = rendered_[image_];
    signal.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;

    VkCommandBufferSubmitInfo cmd_info = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
    cmd_info.commandBuffer = frame.cmd;

    VkSubmitInfo2 submit = {VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    submit.waitSemaphoreInfoCount   = 1;
    submit.pWaitSemaphoreInfos      = &wait;
    submit.commandBufferInfoCount   = 1;
    submit.pCommandBufferInfos      = &cmd_info;
    submit.signalSemaphoreInfoCount = 1;
    submit.pSignalSemaphoreInfos    = &signal;

    vk_check(vkResetFences(device, 1, &frame.fence), "vkResetFences");
    vk_check(vkQueueSubmit2(context_->queue(), 1, &submit, frame.fence), "vkQueueSubmit2");

    VkPresentInfoKHR present = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores    = &rendered_[image_];
    present.swapchainCount     = 1;
    present.pSwapchains        = &swapchain_;
    present.pImageIndices      = &image_;

    const VkResult result = vkQueuePresentKHR(context_->queue(), &present);
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR)
        outdated_ = true;
    else
        vk_check(result, "vkQueuePresentKHR");

    if (screenshot)
    {
        vk_check(vkWaitForFences(device, 1, &frame.fence, VK_TRUE, UINT64_MAX), "vkWaitForFences");
        const auto* bytes = static_cast<const std::uint8_t*>(pixels.mapped);
        screenshot->width  = extent_.width;
        screenshot->height = extent_.height;
        screenshot->rgba.assign(bytes, bytes + std::size_t{extent_.width}*extent_.height*4);
        context_->destroy_buffer(pixels);
        destroy_image(capture);
    }
}

} // namespace amethyst::client
