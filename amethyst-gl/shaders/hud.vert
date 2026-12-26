#version 330
#extension GL_ARB_separate_shader_objects : enable
#extension GL_ARB_shading_language_420pack : enable

// Built for both OpenGL and Vulkan.  The uniforms match LineUniforms in renderer.h.

#ifdef VULKAN
layout(std140, set = 0, binding = 0)
#else
layout(std140)
#endif
uniform Draw {
    mat4  mvp;
    vec4  fogColor;
    float fogStart;
    float fogEnd;
};

layout(location = 0) in vec3 vertexLocation;
layout(location = 1) in vec3 vertexColor;

layout(location = 0) out vec3 vertcol;

void main()
{
    gl_Position = mvp * vec4(vertexLocation, 1.0);
    vertcol = vertexColor;
}
