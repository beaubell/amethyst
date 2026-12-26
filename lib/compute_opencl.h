#pragma once
/***********************************************************************
 Amethyst-lib
  - OpenCL compute backend

 Authors (c):
 2004-2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "cl.h"
#include "compute.h"
#include "object_group.h"

namespace amethyst::lib {

class ComputeOpenCL final : public ComputeBackend
{
  public:
    ComputeOpenCL();

    [[nodiscard]] auto runtime() const -> ComputeRuntime override { return ComputeRuntime::OpenCL; }
    [[nodiscard]] auto device_name() const -> std::string override;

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
    using Events = std::vector<cl::Event>;

    // Each stage waits on the events of the previous one, and returns its own.
    auto iterate(const StepParams& params, const Events& wait) -> Events;
    auto rk4_gravk(const StepParams& params, Object_Group& old, Object_Group& k, const Events& wait) -> Events;
    auto rk4_scalesum(double scale, bool velocity, Object_Group& orig, Object_Group& k, Object_Group& out, const Events& wait) -> Events;
    auto rk4_finalsum(Object_Group& orig, Object_Group& out, const Events& wait) -> Events;

    void enqueue(cl::Kernel& kernel, const cl::NDRange& range, const Events& wait, Events& events);

    ComputeLayout    layout_;
    cl::CommandQueue queue_;

    cl::Buffer   mass_;
    cl::Buffer   expanded_acceleration_;
    Object_Group current_, k1_, k2_, k3_, k4_, tmp_;

    cl::Buffer hist_location_;
    cl::Buffer hist_velocity_;
    cl::Buffer hist_distance_;

    cl::Kernel kern_sum_, kern_grav_, kern_scale_, kern_copy3d_, kern_copyrot_;
    cl::Kernel kern_scalesum_, kern_finalsum_, kern_reductionscale_, kern_dist_, kern_potential_;
};

} // namespace amethyst::lib
