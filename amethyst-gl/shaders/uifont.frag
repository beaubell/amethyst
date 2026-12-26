#version 330
#extension GL_ARB_separate_shader_objects : enable
#extension GL_ARB_shading_language_420pack : enable

// Built for both OpenGL and Vulkan.  The uniforms match FlatUniforms in renderer.h.

#ifdef VULKAN
layout(std140, set = 0, binding = 0)
#else
layout(std140)
#endif
uniform Draw {
    mat4 mvp;
    vec4 color;
};

#ifdef VULKAN
layout(set = 1, binding = 0)
#endif
uniform sampler2D baseTex;

layout(location = 0) in vec2 Texcoord;

layout(location = 0) out vec4 outputF;

void main()
{
    outputF = vec4(color.rgb, texture(baseTex, Texcoord).r * color.a);
}
