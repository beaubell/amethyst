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

layout(location = 0) in vec2 vertexData;
layout(location = 1) in vec2 texcoordData;

layout(location = 0) out vec2 Texcoord;

void main()
{
    Texcoord = texcoordData;
    gl_Position = mvp * vec4(vertexData, 0.0, 1.0);
}
