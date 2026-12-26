#version 330
#extension GL_ARB_separate_shader_objects : enable
#extension GL_ARB_shading_language_420pack : enable

// Built for both OpenGL and Vulkan.  The uniforms match StarUniforms in renderer.h.

layout(location = 0) in vec4 Color;

layout(location = 0) out vec4 outputF;

void main()
{
    outputF = Color;
}
