#version 330
#extension GL_ARB_separate_shader_objects : enable
#extension GL_ARB_shading_language_420pack : enable

// Built for both OpenGL and Vulkan.  The uniforms match StarUniforms in renderer.h.

#ifdef VULKAN
layout(std140, set = 0, binding = 0)
#else
layout(std140)
#endif
uniform Draw {
    mat4 mvp;
};

layout(location = 0) in vec4 positionData;
layout(location = 1) in vec4 colorData;

layout(location = 0) out vec4 Color;

void main()
{
    Color = colorData;
    gl_Position = mvp * positionData;
    gl_PointSize = 2.0;  // OpenGL uses glPointSize() instead
}
