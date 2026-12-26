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

layout(location = 0) in vec3 vertcol;

layout(location = 0) out vec4 outputF;

void main()
{
    // With a perspective projection this is the distance along the view direction.  Interpolating the
    // distance itself is too inaccurate, because lines can be far longer than the part that is visible.
    float dist = 1.0/gl_FragCoord.w;
    float fogFactor = (fogEnd - dist)/(fogEnd - fogStart);
    fogFactor = clamp( fogFactor, 0.0, 1.0 );

    outputF = mix(fogColor, vec4(vertcol, 1.0), fogFactor);
}
