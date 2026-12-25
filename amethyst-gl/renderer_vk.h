#pragma once
/***********************************************************************
 Amethyst-GL
  - Vulkan 1.3 graphics runtime

 Each eye is drawn to its own image, which are then copied to the window.
 Depth is reversed (near is 1, infinity is 0), so that floating point
 depth keeps its precision over the enormous range of the camera.

 Authors (c):
 2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "renderer.h"

#include "lib/vulkan.hpp"

#include <array>
#include <functional>
#include <map>
#include <optional>

namespace amethyst::client {

class RendererVK final : public Renderer
{
  public:
    RendererVK(const std::string& title, unsigned int width, unsigned int height);
    ~RendererVK() override;

    [[nodiscard]] auto runtime() const -> GraphicsRuntime override { return GraphicsRuntime::Vulkan; }
    [[nodiscard]] auto device_name() const -> std::string override { return context_->properties().deviceName; }
    [[nodiscard]] auto window() const -> SDL_Window* override { return window_; }
    [[nodiscard]] auto vulkan_context() const -> std::shared_ptr<lib::VulkanContext> override { return context_; }

    auto create_mesh(Pipeline pipeline, std::initializer_list<VertexStream> streams) -> std::unique_ptr<Mesh> override;
    auto create_texture(TextureFormat format, unsigned int width, unsigned int height,
                        const void* data, bool mipmaps) -> std::unique_ptr<Texture> override;

    void resize(unsigned int width, unsigned int height) override;
    auto begin_frame() -> bool override;
    void begin_eye(unsigned int eye) override;
    void end_frame(bool stereo, Screenshot* screenshot) override;

    /// Destroy something once the GPU can no longer be using it.
    void defer(std::function<void()> destroy);
    [[nodiscard]] auto context() const -> lib::VulkanContext& { return *context_; }

    struct Image
    {
        VkImage        image  = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView    view   = VK_NULL_HANDLE;
    };
    void destroy_image(Image& image) const;

  protected:
    void draw_mesh(Pipeline pipeline, Topology topology, const Mesh& mesh, std::span<const std::byte> uniforms,
                   const Texture* texture) override;
    void draw_streams(Pipeline pipeline, Topology topology, std::span<const VertexStream> streams,
                      std::span<const std::byte> uniforms, const Texture* texture) override;

  private:
    /// Memory for the vertices and uniforms of one frame, filled from the start
    struct Chunk
    {
        lib::VulkanBuffer buffer;
        VkDescriptorPool  pool = VK_NULL_HANDLE;
        VkDescriptorSet   set  = VK_NULL_HANDLE;
        VkDeviceSize      used = 0;
    };

    struct Frame
    {
        VkCommandPool   pool     = VK_NULL_HANDLE;
        VkCommandBuffer cmd      = VK_NULL_HANDLE;
        VkFence         fence    = VK_NULL_HANDLE;  // Signaled when the GPU finished it
        VkSemaphore     acquired = VK_NULL_HANDLE;
        std::vector<Chunk> chunks;
        std::size_t        chunk = 0;
        std::vector<std::function<void()>> garbage;
    };

    struct EyeTarget
    {
        Image color;
        Image depth;
    };

    struct Allocation
    {
        const Chunk* chunk;
        VkDeviceSize offset;
    };

    void init();
    void destroy();

    void create_frame(Frame& frame);
    auto create_image(VkFormat format, unsigned int width, unsigned int height, std::uint32_t levels,
                      VkImageUsageFlags usage, VkImageAspectFlags aspect) const -> Image;
    void create_swapchain();
    void destroy_swapchain();
    auto pipeline(Pipeline pipeline, Topology topology) -> VkPipeline;

    void begin_commands(Frame& frame);
    void end_eye();
    void compose(VkCommandBuffer cmd, VkImage target, bool stereo) const;

    auto allocate(VkDeviceSize size, VkDeviceSize alignment) -> Allocation;
    void bind(Pipeline pipeline, Topology topology, std::span<const std::byte> uniforms, const Texture* texture);

    static constexpr std::size_t FRAMES = 2;  // In flight at the same time

    SDL_Window* window_ = nullptr;
    std::shared_ptr<lib::VulkanContext> context_;

    std::array<Frame, FRAMES> frames_;
    std::size_t               frame_ = 0;

    VkDescriptorSetLayout uniform_layout_  = VK_NULL_HANDLE;
    VkDescriptorSetLayout texture_layout_  = VK_NULL_HANDLE;
    VkPipelineLayout      pipeline_layout_ = VK_NULL_HANDLE;
    std::map<std::pair<Pipeline, Topology>, VkPipeline> pipelines_;

    // Everything that depends on the size of the window
    VkSwapchainKHR           swapchain_ = VK_NULL_HANDLE;
    VkExtent2D               extent_    = {};
    std::vector<VkImage>     images_;
    std::vector<VkSemaphore> rendered_;  // One per image, since presentation doesn't signal a fence
    std::array<EyeTarget, 2> eyes_;
    std::uint32_t            image_     = 0;
    bool                     outdated_  = true;

    std::optional<unsigned int> eye_;    // Being drawn to
    std::unique_ptr<Texture>    white_;  // For models without a texture
};

} // namespace amethyst::client
