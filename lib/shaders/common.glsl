// Shared by all compute shaders.  Buffers are passed by address in push constants, so there
// are no descriptor sets.  The push constant blocks are mirrored in compute_vulkan.cpp.
#extension GL_EXT_buffer_reference : require
#extension GL_GOOGLE_include_directive : require

// 32 byte stride, same as Cartesian_Vector and OpenCL's double3.
//
// A simulation state (or RK4 delta) is a single array of 2*N vectors: positions in [0, N) and
// velocities in [N, 2N).
layout(buffer_reference, std430, buffer_reference_align = 32) buffer Vectors { dvec4 v[]; };
layout(buffer_reference, std430, buffer_reference_align = 8)  buffer Doubles { double v[]; };
layout(buffer_reference, std430, buffer_reference_align = 4)  buffer Floats  { float v[]; };
