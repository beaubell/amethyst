#include "cl.h"
#include "physics.h"
#include "resource.h"

#include <iostream>
#include <sstream>
#include <stdexcept>

bool Amethyst_Verbose = true;

namespace amethyst::lib {

/// Constants
static const std::string SectionName("Amethyst OpenCL");

/// OpenCL Global State
std::vector<cl::Device> cl_devices;
cl::Context amethyst_cl_context;


void cl_init()
{
    if (amethyst_cl_context())
        return;

    std::vector<cl::Platform> platforms;
    try
    {
        cl::Platform::get(&platforms);
    }
    catch (const cl::Error&)
    {
        // The ICD loader reports having no platforms as an error (CL_PLATFORM_NOT_FOUND_KHR).
    }

    std::cout << SectionName << ": # OpenCL of platforms detected: " << platforms.size() << std::endl;

    // The simulation is entirely double precision, so a device without it is of no use.
    cl::Device best;
    bool       best_is_gpu = false;
    unsigned int rejected  = 0;

    for (const auto& platform : platforms)
    {
        if (Amethyst_Verbose)
            std::cout << SectionName << ": Platform " << platform.getInfo<CL_PLATFORM_NAME>()
                      << " (" << platform.getInfo<CL_PLATFORM_VENDOR>() << ") "
                      << platform.getInfo<CL_PLATFORM_VERSION>() << std::endl;

        std::vector<cl::Device> devices;
        try
        {
            platform.getDevices(CL_DEVICE_TYPE_ALL, &devices);
        }
        catch (const cl::Error&)
        {
            continue;  // CL_DEVICE_NOT_FOUND
        }

        for (const auto& device : devices)
        {
            const bool fp64 = device.getInfo<CL_DEVICE_DOUBLE_FP_CONFIG>() != 0;
            const bool gpu  = (device.getInfo<CL_DEVICE_TYPE>() & CL_DEVICE_TYPE_GPU) != 0;

            if (Amethyst_Verbose)
                std::cout << SectionName << ":   Device " << device.getInfo<CL_DEVICE_NAME>()
                          << ", compute units: " << device.getInfo<CL_DEVICE_MAX_COMPUTE_UNITS>()
                          << ", double precision: " << (fp64 ? "yes" : "no") << std::endl;

            if (!fp64)
            {
                rejected++;
                continue;
            }

            if (!best() || (gpu && !best_is_gpu))
            {
                best = device;
                best_is_gpu = gpu;
            }
        }
    }

    if (!best())
        throw std::runtime_error(rejected ? "No OpenCL device supports double precision (Mesa rusticl needs RUSTICL_FEATURES=fp64)"
                                          : "No OpenCL devices found (Mesa rusticl needs RUSTICL_ENABLE=<driver>)");

    amethyst_cl_context = cl::Context(best);
    cl_devices = {best};

    std::cout << SectionName << ": Using " << best.getInfo<CL_DEVICE_NAME>() << std::endl;
}

// Helper function to get error string
// *********************************************************************
const char* oclErrorString(cl_int error)
{
    static const char* errorString[] = {
      "CL_SUCCESS",
      "CL_DEVICE_NOT_FOUND",
      "CL_DEVICE_NOT_AVAILABLE",
      "CL_COMPILER_NOT_AVAILABLE",
      "CL_MEM_OBJECT_ALLOCATION_FAILURE",
      "CL_OUT_OF_RESOURCES",
      "CL_OUT_OF_HOST_MEMORY",
      "CL_PROFILING_INFO_NOT_AVAILABLE",
      "CL_MEM_COPY_OVERLAP",
      "CL_IMAGE_FORMAT_MISMATCH",
      "CL_IMAGE_FORMAT_NOT_SUPPORTED",
      "CL_BUILD_PROGRAM_FAILURE",
      "CL_MAP_FAILURE",
      "",
      "",
      "",
      "",
      "",
      "",
      "",
      "",
      "",
      "",
      "",
      "",
      "",
      "",
      "",
      "",
      "",
      "CL_INVALID_VALUE",
      "CL_INVALID_DEVICE_TYPE",
      "CL_INVALID_PLATFORM",
      "CL_INVALID_DEVICE",
      "CL_INVALID_CONTEXT",
      "CL_INVALID_QUEUE_PROPERTIES",
      "CL_INVALID_COMMAND_QUEUE",
      "CL_INVALID_HOST_PTR",
      "CL_INVALID_MEM_OBJECT",
      "CL_INVALID_IMAGE_FORMAT_DESCRIPTOR",
      "CL_INVALID_IMAGE_SIZE",
      "CL_INVALID_SAMPLER",
      "CL_INVALID_BINARY",
      "CL_INVALID_BUILD_OPTIONS",
      "CL_INVALID_PROGRAM",
      "CL_INVALID_PROGRAM_EXECUTABLE",
      "CL_INVALID_KERNEL_NAME",
      "CL_INVALID_KERNEL_DEFINITION",
      "CL_INVALID_KERNEL",
      "CL_INVALID_ARG_INDEX",
      "CL_INVALID_ARG_VALUE",
      "CL_INVALID_ARG_SIZE",
      "CL_INVALID_KERNEL_ARGS",
      "CL_INVALID_WORK_DIMENSION",
      "CL_INVALID_WORK_GROUP_SIZE",
      "CL_INVALID_WORK_ITEM_SIZE",
      "CL_INVALID_GLOBAL_OFFSET",
      "CL_INVALID_EVENT_WAIT_LIST",
      "CL_INVALID_EVENT",
      "CL_INVALID_OPERATION",
      "CL_INVALID_GL_OBJECT",
      "CL_INVALID_BUFFER_SIZE",
      "CL_INVALID_MIP_LEVEL",
      "CL_INVALID_GLOBAL_WORK_SIZE",
    };

    const int errorCount = sizeof(errorString) / sizeof(errorString[0]);

    const int index = -error;

    return (index >= 0 && index < errorCount) ? errorString[index] : "";

}


cl::Kernel cl_loadkernel ( const Resource& res, const std::string& mainfn )
{
  cl::Program program(amethyst_cl_context, res.to_str());

  // The kernels must integrate with the same constant that the library places orbits with.
  std::ostringstream options;
  options.precision(17);
  options << "-DBIG_G=" << std::scientific << G;

  try {
    program.build(cl_devices, options.str().c_str());
  }
  catch(const cl::Error&)
  {
    throw std::runtime_error("Failed to build " + res.name() + ": " + program.getBuildInfo<CL_PROGRAM_BUILD_LOG>(cl_devices[0]));
  }

  const auto log = program.getBuildInfo<CL_PROGRAM_BUILD_LOG>(cl_devices[0]);
  if (log.find_first_not_of(" \n\t\0") != std::string::npos)
    std::cout << SectionName << ": " << res.name() << ": " << log << std::endl;

  return {program, mainfn.c_str()};
}

} // Namespace amethyst::lib
