layout(std140, binding = 3) uniform Lights
{
    vec3 u_DirectionalDirection;
    vec3 u_DirectionalColor;
    mat4 u_ShadowViewProjection;
    vec4 u_Shadow;
    vec4 u_AmbientOcclusion;
    mat4 u_WorldToEnvironment;
    vec4 u_Environment;
    vec4 u_EnvironmentDiffuse[9];
    vec4 u_Fog;
    vec4 u_FogAmbient;
    vec4 u_FogSun;
};

#include "LightGrid.glsl"

layout(std430, binding = 4) readonly buffer LightClusters
{
    uint u_ClusterLights[];
};

layout(binding = 12) uniform samplerCube u_ReflectionMap;
layout(binding = 13) uniform sampler2D u_ReflectionLookup;
layout(binding = 14) uniform sampler2D u_AmbientOcclusionMap;
layout(binding = 15) uniform sampler2DShadow u_ShadowMap;

float ReadAmbientOcclusion(vec2 pixel)
{
    return u_AmbientOcclusion.x == 0.0 ? 1.0 : texelFetch(u_AmbientOcclusionMap, ivec2(pixel), 0).r;
}

float GetDirectOcclusion(float occlusion)
{
    return mix(1.0, occlusion, u_AmbientOcclusion.y);
}

vec3 GetEnvironmentDiffuse(vec3 normal)
{
    vec3 n = mat3(u_WorldToEnvironment) * normal;
    vec3 light = u_EnvironmentDiffuse[0].rgb + u_EnvironmentDiffuse[1].rgb * n.y + u_EnvironmentDiffuse[2].rgb * n.z + u_EnvironmentDiffuse[3].rgb * n.x +
                 u_EnvironmentDiffuse[4].rgb * (n.x * n.y) + u_EnvironmentDiffuse[5].rgb * (n.y * n.z) +
                 u_EnvironmentDiffuse[6].rgb * (3.0 * n.z * n.z - 1.0) + u_EnvironmentDiffuse[7].rgb * (n.x * n.z) +
                 u_EnvironmentDiffuse[8].rgb * (n.x * n.x - n.y * n.y);
    return max(light, vec3(0.0));
}

vec3 GetEnvironmentReflection(vec3 direction, float perceptualRoughness)
{
    if (u_Environment.x == 0.0)
    {
        return GetEnvironmentDiffuse(direction);
    }
    float level = u_Environment.y * perceptualRoughness * (2.0 - perceptualRoughness);
    return textureLod(u_ReflectionMap, mat3(u_WorldToEnvironment) * direction, level).rgb * u_Environment.z;
}

float Attenuate(vec3 toLight, float range)
{
    float distanceSquared = max(dot(toLight, toLight), 1e-4);
    float fade = clamp(1.0 - pow(distanceSquared / (range * range), 2.0), 0.0, 1.0);
    return fade * fade / distanceSquared;
}

bool IsInRange(vec3 toLight, float range)
{
    return dot(toLight, toLight) < range * range;
}

uint GetClusterAt(vec2 pixel, float depth)
{
    if (u_LocalLightRange.y == 0u)
    {
        return 0u;
    }
    float slice = clamp(floor(log(max(depth, 1e-4)) * u_ClusterSlices.x + u_ClusterSlices.y), 0.0, float(u_ClusterCount.z - 1u));
    uvec2 tile = min(uvec2(max(pixel, vec2(0.0)) / u_ClusterSlices.zw), u_ClusterCount.xy - 1u);
    return GetClusterIndex(uvec3(tile, uint(slice)));
}

uint GetCluster(vec2 pixel, vec3 position)
{
    return GetClusterAt(pixel, -(u_View * vec4(position, 1.0)).z);
}

uint GetClusterLightCount(uint cluster)
{
    return u_LocalLightRange.y == 0u ? 0u : min(u_ClusterLights[cluster], u_ClusterCount.w);
}

LocalLight GetClusterLight(uint cluster, uint index)
{
    return u_LocalLights[u_ClusterLights[GetClusterLightSlot(cluster, index)]];
}

vec3 GetLocalLightRadiance(LocalLight light, vec3 toLight, vec3 direction)
{
    float cone = clamp((dot(-direction, light.DirectionOuter.xyz) - light.DirectionOuter.w) / (light.ColorInner.w - light.DirectionOuter.w), 0.0, 1.0);
    return light.ColorInner.rgb * (Attenuate(toLight, light.PositionRange.w) * cone * cone);
}

float ReadShadow(vec3 position, vec3 normal)
{
    if (u_Shadow.x == 0.0)
    {
        return 1.0;
    }
    vec4 clip = u_ShadowViewProjection * vec4(position + normal * u_Shadow.z, 1.0);
    vec3 coordinates = clip.xyz / clip.w;
    if (coordinates.z > 1.0)
    {
        return 1.0;
    }
    vec2 center = coordinates.xy * 0.5 + 0.5;
    float depth = coordinates.z - u_Shadow.y;
    float lit = 0.0;
    for (int y = -1; y <= 1; ++y)
    {
        for (int x = -1; x <= 1; ++x)
        {
            lit += texture(u_ShadowMap, vec3(center + vec2(x, y) * u_Shadow.w, depth));
        }
    }
    return lit / 9.0;
}
