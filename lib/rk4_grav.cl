#pragma OPENCL EXTENSION cl_khr_fp64 : enable

// Gravitational constant, supplied by cl_loadkernel()
#ifndef BIG_G
#error BIG_G is not defined
#endif

__kernel void
rk4_grav(const __global double*   masses,
         const __global double3*  obj_locations,
               __global double3*  obj_acceleration_exp
         )
{
  double BigG = BIG_G;

  size_t num_objects = get_global_size(0);
  size_t sig_objects = get_global_size(1);
  int obj1 = get_global_id(0); //object being worked
  int obj2 = get_global_id(1); //object effecting first object (I just read it's data)

  // Skip over current object
  if(obj2 != obj1)
  {
    double3 diff_vector = obj_locations[obj2] - obj_locations[obj1];
    double  dist2 = dot(diff_vector, diff_vector);

    // Some drivers (Mesa on AMD) only get double precision roots and division right to about
    // single precision.  A Newton-Raphson step restores the rest using multiplication alone,
    // and does no harm when the root was good to begin with.
    double rdist = rsqrt(dist2);
    rdist = rdist*(1.5 - 0.5*dist2*rdist*rdist);

    double3 force_vector = diff_vector * (BigG*masses[obj2]*rdist*rdist*rdist);

    obj_acceleration_exp[(sig_objects)*obj1 + obj2] = force_vector;
  }
  else
  {
    obj_acceleration_exp[(sig_objects)*obj1 + obj2] = (double3)(0.0, 0.0, 0.0);
  }
}
