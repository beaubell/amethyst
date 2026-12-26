#pragma once
/***********************************************************************
 Amethyst-lib
  - Compute runtime abstraction

 A ComputeBackend owns the device side copy of the simulation state and
 knows how to advance it.  The interface sits at the level of whole
 simulation steps rather than buffers/kernels/events so that each runtime
 can schedule its own work: OpenCL chains events on an out-of-order queue,
 Vulkan records a whole stride into a command buffer.

 Authors (c):
 2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "vector.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace amethyst::lib {

class VulkanContext;

enum class ComputeRuntime
{
    Auto,    // CPU for small systems, otherwise the first usable of OpenCL, Vulkan, CPU
    CPU,
    OpenCL,
    Vulkan,
};

auto to_string(ComputeRuntime runtime) -> std::string;

/// Parse "auto", "cpu", "opencl" or "vulkan".  Throws std::invalid_argument.
auto compute_runtime_from_string(const std::string& name) -> ComputeRuntime;

/// Runtimes that were compiled in.  They may still be unusable on this machine.
auto compiled_compute_runtimes() -> std::vector<ComputeRuntime>;


struct ComputeLayout
{
    std::size_t objects     = 0;  // Total number of objects
    std::size_t significant = 0;  // Leading objects that exert gravity on the others
    std::size_t timesteps   = 0;  // Rows in the history buffer
};

/// Below this many pair interactions per evaluation the round trips to a GPU cost more than they save.
constexpr std::size_t GPU_MIN_INTERACTIONS = 20000;

struct StepParams
{
    double       dt      = 0.0;   // Seconds per step
    unsigned int count   = 1;     // Number of steps
    bool         gravity = true;
    bool         rk4     = true;  // 4th order Runge-Kutta, otherwise 1st order (Euler)
};

/// A quadrilateral sampled on a width x height grid.
struct PotentialPlane
{
    std::array<Cartesian_Vector, 4> corners;  // In order around the edge.  Row 0 runs from [0] to [1].
    std::uint32_t width  = 0;
    std::uint32_t height = 0;
};


class ComputeBackend
{
  public:
    virtual ~ComputeBackend() = default;

    ComputeBackend(const ComputeBackend&) = delete;
    ComputeBackend& operator=(const ComputeBackend&) = delete;

    [[nodiscard]] virtual auto runtime() const -> ComputeRuntime = 0;
    [[nodiscard]] virtual auto device_name() const -> std::string = 0;

    /// (Re)create device storage.  Contents are undefined until upload().
    virtual void allocate(const ComputeLayout& layout) = 0;

    /// All spans hold layout.objects elements, significant objects first.
    virtual void upload(std::span<const double> mass,
                        std::span<const Cartesian_Vector> position,
                        std::span<const Cartesian_Vector> velocity) = 0;
    virtual void download(std::span<Cartesian_Vector> position,
                          std::span<Cartesian_Vector> velocity) = 0;

    virtual void step(const StepParams& params) = 0;

    /// Copy the current state to a history row.  When rotate_ref is set, positions are rotated
    /// about z so that the referenced object lies on the +y axis.  Velocities are never rotated,
    /// so only rows stored without rotation can be restored.
    virtual void history_store(std::size_t index, std::optional<std::size_t> rotate_ref) = 0;
    virtual void history_restore(std::size_t index) = 0;

    /// Compute each object's distance from its own position in history row 0.
    virtual void history_fill_distance() = 0;

    /// Whole buffer transfers, timesteps x objects.
    virtual void history_write(std::span<const Cartesian_Vector> position,
                               std::span<const Cartesian_Vector> velocity) = 0;
    virtual void history_read(std::span<Cartesian_Vector> position,
                              std::span<Cartesian_Vector> velocity,
                              std::span<double> distance) = 0;

    /// Sum of G*m/r over every object, sampled at the center of each cell.  Row major.
    virtual void potential(const PotentialPlane& plane, std::span<float> out) = 0;

  protected:
    ComputeBackend() = default;
};


/// Create a backend.  With Auto, the size of the system decides if a GPU is worth it, unusable runtimes are skipped (and reported on stdout), otherwise
/// failure to initialize throws.  The layout is only a hint, allocate() must still be called.  Pass the renderer's context to have Vulkan compute share its device.
auto make_compute_backend(ComputeRuntime runtime, const ComputeLayout& layout = {}, std::shared_ptr<VulkanContext> shared = nullptr)
    -> std::unique_ptr<ComputeBackend>;

} // namespace amethyst::lib
