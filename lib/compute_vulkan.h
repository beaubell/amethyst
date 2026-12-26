#pragma once
/***********************************************************************
 Amethyst-lib
  - Vulkan compute backend

 Authors (c):
 2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "compute.h"
#include "vulkan.hpp"

namespace amethyst::lib {

class ComputeVulkan final : public ComputeBackend
{
  public:
    /// Creates its own headless context if none is given.
    explicit ComputeVulkan(std::shared_ptr<VulkanContext> context = nullptr);
    ~ComputeVulkan() override;

    [[nodiscard]] auto runtime() const -> ComputeRuntime override { return ComputeRuntime::Vulkan; }
    [[nodiscard]] auto device_name() const -> std::string override { return context_->properties().deviceName; }
    [[nodiscard]] auto context() const -> const VulkanContext& { return *context_; }

    void allocate(const ComputeLayout& layout) override;
    void upload(std::span<const double> mass,
                std::span<const Cartesian_Vector> position,
                std::span<const Cartesian_Vector> velocity) override;
    void download(std::span<Cartesian_Vector> position, std::span<Cartesian_Vector> velocity) override;
    void step(const StepParams& params) override;

    void history_store(std::size_t index, std::optional<std::size_t> rotate_ref) override;
    void history_restore(std::size_t index) override;
    void history_fill_distance() override;
    void history_write(std::span<const Cartesian_Vector> position,
                       std::span<const Cartesian_Vector> velocity) override;
    void history_read(std::span<Cartesian_Vector> position,
                      std::span<Cartesian_Vector> velocity,
                      std::span<double> distance) override;

    void potential(const PotentialPlane& plane, std::span<float> out) override;

  private:
    struct Kernel
    {
        VkPipelineLayout layout   = VK_NULL_HANDLE;
        VkPipeline       pipeline = VK_NULL_HANDLE;
    };

    auto create_kernel(std::span<const std::uint32_t> spirv, std::size_t push_size) -> Kernel;
    void release_buffers();
    void release();

    auto device_buffer(VkDeviceSize size) -> VulkanBuffer;

    /// Copy between host memory and a device buffer, through a temporary staging buffer.
    void write(const VulkanBuffer& buffer, VkDeviceSize offset, std::span<const std::byte> data);
    void read(const VulkanBuffer& buffer, VkDeviceSize offset, std::span<std::byte> data);

    void record_step(VkCommandBuffer cmd, const StepParams& params) const;

    std::shared_ptr<VulkanContext> context_;
    ComputeLayout                  layout_;

    Kernel deriv_, sum_, final_, hist_store_, hist_dist_, potential_;

    // Positions followed by velocities, see shaders/common.glsl
    VulkanBuffer current_, k1_, k2_, k3_, k4_, tmp_;
    VulkanBuffer mass_;
    VulkanBuffer hist_position_, hist_velocity_, hist_distance_;
};

} // namespace amethyst::lib
