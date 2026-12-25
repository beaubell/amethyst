/***********************************************************************
 Amethyst-lib
  - Compute runtime selection

 Authors (c):
 2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "compute.h"
#include "compute_cpu.h"

#ifdef AMETHYST_HAVE_OPENCL
#include "compute_opencl.h"
#endif
#ifdef AMETHYST_HAVE_VULKAN
#include "compute_vulkan.h"
#endif

#include <iostream>
#include <stdexcept>

namespace amethyst::lib {

auto to_string(ComputeRuntime runtime) -> std::string
{
    switch (runtime)
    {
        case ComputeRuntime::Auto:   return "auto";
        case ComputeRuntime::CPU:    return "cpu";
        case ComputeRuntime::OpenCL: return "opencl";
        case ComputeRuntime::Vulkan: return "vulkan";
    }
    return "unknown";
}


auto compute_runtime_from_string(const std::string& name) -> ComputeRuntime
{
    for (auto runtime : {ComputeRuntime::Auto, ComputeRuntime::CPU, ComputeRuntime::OpenCL, ComputeRuntime::Vulkan})
        if (name == to_string(runtime))
            return runtime;

    throw std::invalid_argument("Unknown compute runtime \"" + name + "\", expected auto, cpu, opencl or vulkan");
}


auto compiled_compute_runtimes() -> std::vector<ComputeRuntime>
{
    return {
#ifdef AMETHYST_HAVE_OPENCL
        ComputeRuntime::OpenCL,
#endif
#ifdef AMETHYST_HAVE_VULKAN
        ComputeRuntime::Vulkan,
#endif
        ComputeRuntime::CPU,
    };
}


auto make_compute_backend(ComputeRuntime runtime, const ComputeLayout& layout, [[maybe_unused]] std::shared_ptr<VulkanContext> shared)
    -> std::unique_ptr<ComputeBackend>
{
    switch (runtime)
    {
        case ComputeRuntime::Auto:
            if (layout.objects * layout.significant < GPU_MIN_INTERACTIONS)
                return make_compute_backend(ComputeRuntime::CPU);

            for (auto candidate : compiled_compute_runtimes())
            {
                try
                {
                    return make_compute_backend(candidate, layout, shared);
                }
                catch (const std::exception& ex)
                {
                    std::cout << "Compute: " << to_string(candidate) << " is not usable: " << ex.what() << std::endl;
                }
            }
            break;

        case ComputeRuntime::CPU:
            return std::make_unique<ComputeCPU>();

        case ComputeRuntime::OpenCL:
#ifdef AMETHYST_HAVE_OPENCL
            return std::make_unique<ComputeOpenCL>();
#else
            break;
#endif

        case ComputeRuntime::Vulkan:
#ifdef AMETHYST_HAVE_VULKAN
            return std::make_unique<ComputeVulkan>(std::move(shared));
#else
            break;
#endif
    }

    throw std::runtime_error("Compute runtime \"" + to_string(runtime) + "\" is not available in this build");
}

} // namespace amethyst::lib
