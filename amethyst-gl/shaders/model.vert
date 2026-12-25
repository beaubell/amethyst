#version 330
#extension GL_ARB_separate_shader_objects : enable
#extension GL_ARB_shading_language_420pack : enable

// Built for both OpenGL and Vulkan.  The uniforms match ModelUniforms in renderer.h.

#ifdef VULKAN
layout(std140, set = 0, binding = 0)
#else
layout(std140)
#endif
uniform Draw {
    mat4 mvp;
    mat4 modelView;
    vec4 lightPosition;    // In view space
    vec4 lightIntensity;
    vec4 materialAmbient;
    vec4 materialDiffuse;
    vec4 materialSpecular; // w is the shininess
};

layout(location = 0) in vec3 vertexPosition;
layout(location = 1) in vec3 vertexNormal;
layout(location = 2) in vec2 vertexTexCoord;

layout(location = 0) out vec3 Position;
layout(location = 1) out vec3 Normal;
layout(location = 2) out vec2 TexCoord;

void main()
{
    // Models are never scaled, so the upper left of modelView can rotate normals too
    Normal = normalize(mat3(modelView) * vertexNormal);
    TexCoord = vertexTexCoord;
    Position = vec3(modelView * vec4(vertexPosition, 1.0));
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
