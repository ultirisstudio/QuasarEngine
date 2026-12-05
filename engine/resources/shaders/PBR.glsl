#type vertex
#version 450 core
#extension GL_ARB_shader_draw_parameters : require
layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_TexCoord;
layout(location = 3) in vec4 a_Tangent;

#include "include/Common.glsl"

invariant gl_Position;

layout(location = 0) out vec3 v_Position;
layout(location = 1) out vec3 v_Normal;
layout(location = 2) out vec2 v_TexCoord;
layout(location = 3) out vec4 v_Tangent;

void main()
{
    ObjectData object = u_Objects[gl_BaseInstanceARB + gl_InstanceID];
    vec4 position = object.Model * vec4(a_Position, 1.0);
    mat3 model = mat3(object.Model);
    v_Position = position.xyz;
    v_Normal = object.NormalMatrix * a_Normal;
    v_TexCoord = a_TexCoord;
    v_Tangent = vec4(model * a_Tangent.xyz, determinant(model) < 0.0 ? -a_Tangent.w : a_Tangent.w);
    gl_Position = u_ViewProjection * position;
}

#type fragment
#version 450 core
layout(location = 0) in vec3 v_Position;
layout(location = 1) in vec3 v_Normal;
layout(location = 2) in vec2 v_TexCoord;
layout(location = 3) in vec4 v_Tangent;

#include "include/Common.glsl"
#include "include/PbrMaterial.glsl"
#include "include/PbrSurface.glsl"
#include "include/Lights.glsl"
#include "include/Fog.glsl"
#include "include/BRDF.glsl"

layout(binding = 0) uniform sampler2D u_Texture;
layout(binding = 3) uniform sampler2D u_OcclusionMap;
layout(binding = 4) uniform sampler2D u_EmissiveMap;

layout(location = 0) out vec4 o_Color;

const float DielectricReflectance = 0.04;

struct Surface
{
    vec3 Normal;
    vec3 ToCamera;
    float NormalDotView;
    vec3 DiffuseColor;
    vec3 Reflectance;
    float PerceptualRoughness;
    float Roughness;
    vec3 EnergyCompensation;
};

vec3 Shade(Surface surface, vec3 toLight, vec3 radiance)
{
    float normalDotLight = dot(surface.Normal, toLight);
    if (normalDotLight <= 0.0)
    {
        return vec3(0.0);
    }
    vec3 halfway = normalize(toLight + surface.ToCamera);
    float normalDotHalf = clamp(dot(surface.Normal, halfway), 0.0, 1.0);
    float lightDotHalf = clamp(dot(toLight, halfway), 0.0, 1.0);
    float distribution = DistributionGGX(normalDotHalf, surface.Roughness);
    float visibility = VisibilitySmithGGX(surface.NormalDotView, normalDotLight, surface.Roughness);
    vec3 specular = distribution * visibility * FresnelSchlick(surface.Reflectance, lightDotHalf);
    return (surface.DiffuseColor + Pi * specular * surface.EnergyCompensation) * radiance * normalDotLight;
}

void main()
{
    vec2 texCoord = v_TexCoord * u_Tiling + u_TilingOffset;
    vec4 base = texture(u_Texture, texCoord) * vec4(SrgbToLinear(u_Color.rgb), u_Color.a);
    float coverage = GetCoverage(base.a);
    vec2 metallicRoughness = texture(u_MetallicRoughnessMap, texCoord).bg;
    float metallic = clamp(u_Metallic * metallicRoughness.x, 0.0, 1.0);

    float facing = gl_FrontFacing ? 1.0 : -1.0;
    vec3 geometric = normalize(v_Normal) * facing;
    vec4 tangent = v_Tangent * facing;

    Surface surface;
    vec3 mapped = ReadNormalMap(texCoord);
    surface.Normal = GetNormal(mapped, geometric, tangent);
    surface.ToCamera = normalize(u_CameraPosition.xyz - v_Position);
    surface.NormalDotView = max(dot(surface.Normal, surface.ToCamera), 1e-4);
    surface.DiffuseColor = base.rgb * (1.0 - metallic);
    surface.Reflectance = mix(vec3(DielectricReflectance), base.rgb, metallic);
    surface.PerceptualRoughness = GetPerceptualRoughness(geometric, mapped, metallicRoughness.y);
    surface.Roughness = surface.PerceptualRoughness * surface.PerceptualRoughness;
    vec2 lookup = texture(u_ReflectionLookup, vec2(surface.NormalDotView, surface.PerceptualRoughness)).rg;
    vec3 specularColor = surface.Reflectance * lookup.x + lookup.y;
    surface.EnergyCompensation = 1.0 + surface.Reflectance * (1.0 / max(lookup.x + lookup.y, 1e-4) - 1.0);

    vec3 color = vec3(0.0);
    vec3 toSun = -u_DirectionalDirection;
    if (dot(surface.Normal, toSun) > 0.0)
    {
        color += Shade(surface, toSun, u_DirectionalColor * ReadShadow(v_Position, geometric));
    }

    uint cluster = GetCluster(gl_FragCoord.xy, v_Position);
    uint lightCount = GetClusterLightCount(cluster);
    for (uint index = 0u; index < lightCount; ++index)
    {
        LocalLight light = GetClusterLight(cluster, index);
        vec3 toLight = light.PositionRange.xyz - v_Position;
        if (IsInRange(toLight, light.PositionRange.w))
        {
            vec3 direction = normalize(toLight);
            color += Shade(surface, direction, GetLocalLightRadiance(light, toLight, direction));
        }
    }

    float screenOcclusion = ReadAmbientOcclusion(gl_FragCoord.xy);
    float occlusion = screenOcclusion * mix(1.0, texture(u_OcclusionMap, texCoord).r, u_OcclusionStrength);
    vec3 reflected = reflect(-surface.ToCamera, surface.Normal);
    float horizon = min(1.0 + dot(reflected, geometric), 1.0);
    vec3 toward = mix(reflected, surface.Normal, surface.Roughness * surface.Roughness);
    float sky = GetSkyVisibility(v_Position, geometric);
    float skyReflection = GetSkyReflectionVisibility(v_Position, geometric, toward, surface.PerceptualRoughness, sky);
    vec3 diffuse = surface.DiffuseColor * (1.0 - specularColor) * GetEnvironmentDiffuse(surface.Normal) * (occlusion * sky);
    vec3 specular = GetEnvironmentReflection(toward, surface.PerceptualRoughness) * specularColor * surface.EnergyCompensation *
                    (GetSpecularOcclusion(surface.NormalDotView, occlusion, surface.Roughness) * horizon * horizon * skyReflection);
    vec3 emission = SrgbToLinear(u_Emissive) * u_EmissiveIntensity * texture(u_EmissiveMap, texCoord).rgb;

    o_Color = vec4(ApplyFog(color * GetDirectOcclusion(screenOcclusion) + diffuse + specular + emission, v_Position), coverage);
}
