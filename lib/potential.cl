#pragma OPENCL EXTENSION cl_khr_fp64 : enable

// Gravitational constant, supplied by cl_loadkernel()
#ifndef BIG_G
#error BIG_G is not defined
#endif

// Gravitational potential magnitude, sum(G*m/r), at the center of each cell of a
// quadrilateral.  Corners are given in order around the edge.
__kernel void
potential(               uint      num_objects,
          const __global double*   masses,
          const __global double3*  obj_locations,
          const __global double3*  corners,
                __global float*    out
          )
{
  size_t width  = get_global_size(0);
  size_t height = get_global_size(1);
  size_t x = get_global_id(0);
  size_t y = get_global_id(1);

  double u = ((double)(x) + 0.5)/(double)(width);
  double v = ((double)(y) + 0.5)/(double)(height);

  double3 top_edge = corners[0]*(1.0 - u) + corners[1]*u;
  double3 bot_edge = corners[3]*(1.0 - u) + corners[2]*u;
  double3 pixel_location = top_edge*(1.0 - v) + bot_edge*v;

  double sum = 0.0;

  for (uint obj_i = 0; obj_i < num_objects; obj_i++)
  {
     sum += (BIG_G*masses[obj_i])/distance(obj_locations[obj_i], pixel_location);
  }

  out[y*width + x] = (float)(sum);
}
