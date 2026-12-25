/***********************************************************************
 Amethyst-lib
  - OpenCL compute backend

 Authors (c):
 2004-2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "compute_opencl.h"

namespace amethyst::lib {

ComputeOpenCL::ComputeOpenCL()
{
    cl_init();

    const std::string searchpath; // TODO

    kern_sum_            = cl_loadkernel(LOAD_RESOURCE(lib_rk4_sum_cl, searchpath, "rk4_sum.cl"), "rk4_sum");
    kern_grav_           = cl_loadkernel(LOAD_RESOURCE(lib_rk4_grav_cl, searchpath, "rk4_grav.cl"), "rk4_grav");
    kern_scale_          = cl_loadkernel(LOAD_RESOURCE(lib_rk4_scale_cl, searchpath, "rk4_scale.cl"), "rk4_scale");
    kern_copy3d_         = cl_loadkernel(LOAD_RESOURCE(lib_rk4_copy3d_cl, searchpath, "rk4_copy3d.cl"), "rk4_copy3d");
    kern_copyrot_        = cl_loadkernel(LOAD_RESOURCE(lib_rk4_copyrot_cl, searchpath, "rk4_copyrot.cl"), "rk4_copyrot");
    kern_scalesum_       = cl_loadkernel(LOAD_RESOURCE(lib_rk4_scalesum_cl, searchpath, "rk4_scalesum.cl"), "rk4_scalesum");
    kern_finalsum_       = cl_loadkernel(LOAD_RESOURCE(lib_rk4_finalsum_cl, searchpath, "rk4_finalsum.cl"), "rk4_finalsum");
    kern_reductionscale_ = cl_loadkernel(LOAD_RESOURCE(lib_rk4_reductionscale_cl, searchpath, "rk4_reductionscale.cl"), "rk4_reductionscale");
    kern_dist_           = cl_loadkernel(LOAD_RESOURCE(lib_histdist_cl, searchpath, "histdist.cl"), "histdist");
    kern_potential_      = cl_loadkernel(LOAD_RESOURCE(lib_potential_cl, searchpath, "potential.cl"), "potential");

    queue_ = cl::CommandQueue(amethyst_cl_context, cl_devices[0], cl::QueueProperties::OutOfOrder);
}


auto ComputeOpenCL::device_name() const -> std::string
{
    return cl_devices[0].getInfo<CL_DEVICE_NAME>();
}


void ComputeOpenCL::allocate(const ComputeLayout& layout)
{
    layout_ = layout;

    const std::size_t insignificant = layout.objects - layout.significant;
    for (Object_Group* group : {&current_, &k1_, &k2_, &k3_, &k4_, &tmp_})
        group->set_size(layout.significant, insignificant);

    // Zero sized buffers are not allowed, which happens when nothing is massive enough to be significant.
    const auto buffer = [](std::size_t size) { return cl::Buffer(amethyst_cl_context, CL_MEM_READ_WRITE, std::max<std::size_t>(size, 1)); };

    mass_                  = buffer(sizeof(double)*layout.objects);
    expanded_acceleration_ = buffer(sizeof(Cartesian_Vector)*layout.objects*layout.significant);
    hist_location_         = buffer(sizeof(Cartesian_Vector)*layout.objects*layout.timesteps);
    hist_velocity_         = buffer(sizeof(Cartesian_Vector)*layout.objects*layout.timesteps);
    hist_distance_         = buffer(sizeof(double)*layout.objects*layout.timesteps);
}


void ComputeOpenCL::upload(std::span<const double> mass,
                           std::span<const Cartesian_Vector> position,
                           std::span<const Cartesian_Vector> velocity)
{
    queue_.enqueueWriteBuffer(mass_, CL_TRUE, 0, mass.size_bytes(), mass.data());
    queue_.enqueueWriteBuffer(current_.location, CL_TRUE, 0, position.size_bytes(), position.data());
    queue_.enqueueWriteBuffer(current_.velocity, CL_TRUE, 0, velocity.size_bytes(), velocity.data());
}


void ComputeOpenCL::download(std::span<Cartesian_Vector> position, std::span<Cartesian_Vector> velocity)
{
    queue_.enqueueReadBuffer(current_.location, CL_TRUE, 0, position.size_bytes(), position.data());
    queue_.enqueueReadBuffer(current_.velocity, CL_TRUE, 0, velocity.size_bytes(), velocity.data());
}


void ComputeOpenCL::enqueue(cl::Kernel& kernel, const cl::NDRange& range, const Events& wait, Events& events)
{
    cl::Event event;
    queue_.enqueueNDRangeKernel(kernel, cl::NullRange, range, cl::NullRange, &wait, &event);
    events.push_back(event);
}


void ComputeOpenCL::step(const StepParams& params)
{
    Events events;
    for (unsigned int i = 0; i < params.count; i++)
        events = iterate(params, events);

    queue_.finish();
}


auto ComputeOpenCL::iterate(const StepParams& params, const Events& wait) -> Events
{
    /// Make K1
    Events events = rk4_gravk(params, current_, k1_, wait);

    // Without gravity velocity is constant and a single stage is exact.  The remaining stages
    // must not run, since rk4_gravk() leaves the velocity deltas they would sum untouched.
    if (!params.rk4 || !params.gravity)
        return rk4_scalesum(1.0, params.gravity, current_, k1_, current_, events);

    /// Make K2
    events = rk4_scalesum(0.5, true, current_, k1_, tmp_, events);
    events = rk4_gravk(params, tmp_, k2_, events);

    /// Make K3
    events = rk4_scalesum(0.5, true, current_, k2_, tmp_, events);
    events = rk4_gravk(params, tmp_, k3_, events);

    /// Make K4
    events = rk4_scalesum(1.0, true, current_, k3_, tmp_, events);
    events = rk4_gravk(params, tmp_, k4_, events);

    /// Sum it all together!
    return rk4_finalsum(current_, current_, events);
}


// Performs an N-body gravitational acceleration pass as well as a time step.
auto ComputeOpenCL::rk4_gravk(const StepParams& params, Object_Group& old, Object_Group& k, const Events& wait) -> Events
{
    Events events;

    if (params.gravity)
    {
        Events grav_events;

        // [A] Run Gravity Calculation To Find Accelerations
        if (layout_.significant > 0)
        {
            kern_grav_.setArg(0, mass_);
            kern_grav_.setArg(1, old.location);
            kern_grav_.setArg(2, expanded_acceleration_);
            enqueue(kern_grav_, cl::NDRange(layout_.objects, layout_.significant), wait, grav_events);
        }
        else
            grav_events = wait;

        // [B] Reduce(sum) expanded accelerations for each object and scale by time to determine change in velocity
        kern_reductionscale_.setArg(0, static_cast<cl_uint>(layout_.significant));
        kern_reductionscale_.setArg(1, expanded_acceleration_);
        kern_reductionscale_.setArg(2, params.dt);
        kern_reductionscale_.setArg(3, k.velocity);
        enqueue(kern_reductionscale_, cl::NDRange(layout_.objects), grav_events, events);
    }

    // [C] Scale velocity by time to get change in position
    kern_scale_.setArg(0, old.velocity);
    kern_scale_.setArg(1, params.dt);
    kern_scale_.setArg(2, k.location);
    enqueue(kern_scale_, cl::NDRange(layout_.objects), wait, events);

    return events;
}


// out = orig + k*scale
auto ComputeOpenCL::rk4_scalesum(double scale, bool velocity, Object_Group& orig, Object_Group& k, Object_Group& out, const Events& wait) -> Events
{
    Events events;

    const auto run = [&](const cl::Buffer& orig_buf, const cl::Buffer& k_buf, const cl::Buffer& out_buf)
    {
        cl::Kernel& kernel = (scale != 1.0) ? kern_scalesum_ : kern_sum_;
        cl_uint arg = 0;
        kernel.setArg(arg++, orig_buf);
        kernel.setArg(arg++, k_buf);
        if (scale != 1.0)
            kernel.setArg(arg++, scale);
        kernel.setArg(arg++, out_buf);
        enqueue(kernel, cl::NDRange(layout_.objects), wait, events);
    };

    if (velocity)
        run(orig.velocity, k.velocity, out.velocity);
    run(orig.location, k.location, out.location);

    return events;
}


// Performs the final weighted average of the RK4 algorithm
auto ComputeOpenCL::rk4_finalsum(Object_Group& orig, Object_Group& out, const Events& wait) -> Events
{
    Events events;

    kern_finalsum_.setArg(0, orig.velocity);
    kern_finalsum_.setArg(1, k1_.velocity);
    kern_finalsum_.setArg(2, k2_.velocity);
    kern_finalsum_.setArg(3, k3_.velocity);
    kern_finalsum_.setArg(4, k4_.velocity);
    kern_finalsum_.setArg(5, out.velocity);
    enqueue(kern_finalsum_, cl::NDRange(layout_.objects), wait, events);

    kern_finalsum_.setArg(0, orig.location);
    kern_finalsum_.setArg(1, k1_.location);
    kern_finalsum_.setArg(2, k2_.location);
    kern_finalsum_.setArg(3, k3_.location);
    kern_finalsum_.setArg(4, k4_.location);
    kern_finalsum_.setArg(5, out.location);
    enqueue(kern_finalsum_, cl::NDRange(layout_.objects), wait, events);

    return events;
}


void ComputeOpenCL::history_store(std::size_t index, std::optional<std::size_t> rotate_ref)
{
    const auto row = static_cast<cl_uint>(index);
    Events events;

    if (rotate_ref)
    {
        kern_copyrot_.setArg(0, current_.location);
        kern_copyrot_.setArg(1, cl_uint{0});
        kern_copyrot_.setArg(2, static_cast<cl_uint>(*rotate_ref));
        kern_copyrot_.setArg(3, hist_location_);
        kern_copyrot_.setArg(4, row);
        enqueue(kern_copyrot_, cl::NDRange(layout_.objects), {}, events);
    }
    else
    {
        kern_copy3d_.setArg(0, current_.location);
        kern_copy3d_.setArg(1, cl_uint{0});
        kern_copy3d_.setArg(2, hist_location_);
        kern_copy3d_.setArg(3, row);
        enqueue(kern_copy3d_, cl::NDRange(layout_.objects), {}, events);
    }

    kern_copy3d_.setArg(0, current_.velocity);
    kern_copy3d_.setArg(1, cl_uint{0});
    kern_copy3d_.setArg(2, hist_velocity_);
    kern_copy3d_.setArg(3, row);
    enqueue(kern_copy3d_, cl::NDRange(layout_.objects), {}, events);

    queue_.finish();
}


void ComputeOpenCL::history_restore(std::size_t index)
{
    const auto row = static_cast<cl_uint>(index);
    Events events;

    kern_copy3d_.setArg(0, hist_location_);
    kern_copy3d_.setArg(1, row);
    kern_copy3d_.setArg(2, current_.location);
    kern_copy3d_.setArg(3, cl_uint{0});
    enqueue(kern_copy3d_, cl::NDRange(layout_.objects), {}, events);

    kern_copy3d_.setArg(0, hist_velocity_);
    kern_copy3d_.setArg(1, row);
    kern_copy3d_.setArg(2, current_.velocity);
    kern_copy3d_.setArg(3, cl_uint{0});
    enqueue(kern_copy3d_, cl::NDRange(layout_.objects), {}, events);

    queue_.finish();
}


void ComputeOpenCL::history_fill_distance()
{
    Events events;
    kern_dist_.setArg(0, hist_location_);
    kern_dist_.setArg(1, cl_uint{0});  // Unused by the kernel
    kern_dist_.setArg(2, hist_distance_);
    enqueue(kern_dist_, cl::NDRange(layout_.objects, layout_.timesteps), {}, events);
    queue_.finish();
}


void ComputeOpenCL::history_write(std::span<const Cartesian_Vector> position, std::span<const Cartesian_Vector> velocity)
{
    queue_.enqueueWriteBuffer(hist_location_, CL_TRUE, 0, position.size_bytes(), position.data());
    queue_.enqueueWriteBuffer(hist_velocity_, CL_TRUE, 0, velocity.size_bytes(), velocity.data());
}


void ComputeOpenCL::history_read(std::span<Cartesian_Vector> position,
                                 std::span<Cartesian_Vector> velocity,
                                 std::span<double> distance)
{
    queue_.enqueueReadBuffer(hist_location_, CL_TRUE, 0, position.size_bytes(), position.data());
    queue_.enqueueReadBuffer(hist_velocity_, CL_TRUE, 0, velocity.size_bytes(), velocity.data());
    queue_.enqueueReadBuffer(hist_distance_, CL_TRUE, 0, distance.size_bytes(), distance.data());
}


void ComputeOpenCL::potential(const PotentialPlane& plane, std::span<float> out)
{
    const cl::Buffer corners(amethyst_cl_context, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                             sizeof(plane.corners), const_cast<Cartesian_Vector*>(plane.corners.data()));
    const cl::Buffer result(amethyst_cl_context, CL_MEM_WRITE_ONLY, out.size_bytes());

    Events events;
    kern_potential_.setArg(0, static_cast<cl_uint>(layout_.objects));
    kern_potential_.setArg(1, mass_);
    kern_potential_.setArg(2, current_.location);
    kern_potential_.setArg(3, corners);
    kern_potential_.setArg(4, result);
    enqueue(kern_potential_, cl::NDRange(plane.width, plane.height), {}, events);

    queue_.enqueueReadBuffer(result, CL_TRUE, 0, out.size_bytes(), out.data(), &events);
}

} // namespace amethyst::lib
