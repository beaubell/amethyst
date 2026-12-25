#version 330
#extension GL_ARB_separate_shader_objects : enable
#extension GL_ARB_shading_language_420pack : enable

// Built for both OpenGL and Vulkan.  The uniforms match ColormapUniforms in renderer.h.

#ifdef VULKAN
layout(std140, set = 0, binding = 0)
#else
layout(std140)
#endif
uniform Draw {
    mat4  mvp;
    float data_min;
    float data_max;
};

#ifdef VULKAN
layout(set = 1, binding = 0)
#endif
uniform sampler2D baseTex;

layout(location = 0) in vec2 TexCoord;

layout(location = 0) out vec4 FragColor;

void main()
{
    // The bounds are on a log scale, while the texture holds linear data so that it can be filtered
    float db = log(texture(baseTex, TexCoord).r);

    // Normalize to be between min and max values
    float i = clamp((db - data_min)/(data_max - data_min), 0.0, 1.0);

    // Black, blue, cyan, yellow, red
    vec3 color;
    if (i < 0.25)
        color = vec3(0.0, 0.0, i*4.0);
    else if (i < 0.5)
        color = vec3(0.0, (i - 0.25)*4.0, 1.0);
    else if (i < 0.75)
        color = vec3((i - 0.50)*4.0, 1.0, 1.0 - (i - 0.50)*4.0);
    else
        color = vec3(1.0, 1.0 - (i - 0.75)*4.0, 0.0);

    FragColor = vec4(color, 1.0);
}
