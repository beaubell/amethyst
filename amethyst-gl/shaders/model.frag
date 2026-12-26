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

#ifdef VULKAN
layout(set = 1, binding = 0)
#endif
uniform sampler2D baseTex;

layout(location = 0) in vec3 Position;
layout(location = 1) in vec3 Normal;
layout(location = 2) in vec2 TexCoord;

layout(location = 0) out vec4 FragColor;

void phongModel( vec3 pos, vec3 norm, out vec3 ambAndDiff, out vec3 spec)
{
    vec3 s = normalize( lightPosition.xyz - pos );
    vec3 v = normalize( -pos );
    vec3 h = normalize( v + s );
    vec3 ambient = lightIntensity.rgb * materialAmbient.rgb;
    vec3 diffuse = lightIntensity.rgb * materialDiffuse.rgb * max(0.0, dot(s, norm));
    // pow(0, 0) is undefined, so don't let the base reach zero
    spec = lightIntensity.rgb * materialSpecular.rgb * pow( max(1e-4, dot(h, norm)), materialSpecular.w );
    ambAndDiff = ambient + diffuse;
}

void main()
{
    vec3 ambAndDiff, spec;
    vec4 texColor = texture(baseTex, TexCoord);
    phongModel(Position, Normal, ambAndDiff, spec);
    FragColor = vec4(ambAndDiff, 1.0) * texColor + vec4(spec, 1.0);
}
