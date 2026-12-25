#pragma once
/***********************************************************************
 Amethyst-lib
  - CPU compute backend.  Portable fallback, and the reference that the
    GPU runtimes are tested against.

 Authors (c):
 2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "compute.h"

namespace amethyst::lib {

class ComputeCPU final : public ComputeBackend
{
  public:
    [[nodiscard]] auto runtime() const -> ComputeRuntime override { return ComputeRuntime::CPU; }
    [[nodiscard]] auto device_name() const -> std::string override { return "Host CPU"; }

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
    struct State
    {
        std::vector<Cartesian_Vector> position;
        std::vector<Cartesian_Vector> velocity;
    };

    /// k = dt * d(state)/dt
    void derivative(const State& state, double dt, bool gravity, State& k) const;

    ComputeLayout       layout_;
    std::vector<double> mass_;
    State               current_, k1_, k2_, k3_, k4_, tmp_;
    State               history_;
    std::vector<double> hist_distance_;
};

} // namespace amethyst::lib
