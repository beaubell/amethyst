#ifndef AMETHYST_LIB_CL_H
#define AMETHYST_LIB_CL_H

#include "resource.h"

// OpenCL Resources outside of namespace
DECLARE_RESOURCE(lib_histdist_cl);
DECLARE_RESOURCE(lib_potential_cl);
DECLARE_RESOURCE(lib_rk4_copy3d_cl);
DECLARE_RESOURCE(lib_rk4_copyrot_cl);
DECLARE_RESOURCE(lib_rk4_finalsum_cl);
DECLARE_RESOURCE(lib_rk4_grav_cl);
DECLARE_RESOURCE(lib_rk4_reductionscale_cl);
DECLARE_RESOURCE(lib_rk4_scale_cl);
DECLARE_RESOURCE(lib_rk4_scalesum_cl);
DECLARE_RESOURCE(lib_rk4_sum_cl);

#ifdef AMETHYST_HAVE_OPENCL

#include <cstddef>
#include <vector>

#define CL_HPP_ENABLE_EXCEPTIONS yup
#define CL_TARGET_OPENCL_VERSION 120
#define CL_HPP_MINIMUM_OPENCL_VERSION 120
#define CL_HPP_TARGET_OPENCL_VERSION 120
#include <CL/opencl.hpp>

namespace amethyst::lib {

extern cl::Context amethyst_cl_context;
extern std::vector<cl::Device> cl_devices;

/// Create the global context on the best device that supports double precision, preferring GPUs.
/// Does nothing if already initialized.  Throws std::runtime_error if there is no such device.
void cl_init();
const char* oclErrorString(cl_int error);
cl::Kernel cl_loadkernel(const Resource& res, const std::string &mainfn);


}
#endif // AMETHYST_HAVE_OPENCL
#endif //AMETHYST_LIB_CL_H
