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
    vec4 u_FogColor;
    vec4 u_FogSun;
    mat4 u_SkyViewProjection;
    vec4 u_SkyVisibility;
};

#include "LightGrid.glsl"

layout(std430, binding = 4) readonly buffer LightClusters
{
    uint u_ClusterLights[];
};

layout(binding = 9) uniform sampler2D u_SkyHeightMap;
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

const int SkyDirections = 6;
const int SkySteps = 8;
const int SkyFogDirections = 4;
const int SkyFogSteps = 6;
const float SkyFadeStart = 0.9;

vec2 GetSkyMapPosition(vec3 position)
{
    return (u_SkyViewProjection * vec4(position, 1.0)).xy * 0.5 + 0.5;
}

float GetSkyMapFade(vec3 position)
{
    vec2 centered = abs(GetSkyMapPosition(position) * 2.0 - 1.0);
    return clamp((1.0 - max(centered.x, centered.y)) / (1.0 - SkyFadeStart), 0.0, 1.0);
}

float ReadSkyHeight(vec3 position, float level)
{
    return textureLod(u_SkyHeightMap, GetSkyMapPosition(position), clamp(level, 0.0, u_SkyVisibility.z - 1.0)).r;
}

float FindSkyHorizon(vec3 position, vec2 direction, int steps)
{
    float horizon = 0.0;
    float distance = u_SkyVisibility.y;
    for (int step = 0; step < steps; ++step)
    {
        distance *= 2.0;
        float height = ReadSkyHeight(position + vec3(direction.x, 0.0, direction.y) * distance, float(step));
        horizon = max(horizon, (height - position.y) / distance);
    }
    return horizon;
}

float GetSkyVisibilityFrom(vec3 position, int directions, int steps)
{
    if (u_SkyVisibility.x == 0.0)
    {
        return 1.0;
    }
    float fade = GetSkyMapFade(position);
    if (fade <= 0.0)
    {
        return 1.0;
    }
    float visibility = 0.0;
    for (int index = 0; index < directions; ++index)
    {
        float angle = (float(index) + 0.5) * 6.28318531 / float(directions);
        float horizon = FindSkyHorizon(position, vec2(cos(angle), sin(angle)), steps);
        visibility += 1.0 / (1.0 + horizon * horizon);
    }
    return mix(1.0, visibility / float(directions), fade);
}

vec3 GetSkyStart(vec3 position, vec3 normal)
{
    return position + normal * (1.5 * u_SkyVisibility.y) + vec3(0.0, u_SkyVisibility.y, 0.0);
}

float GetSkyVisibility(vec3 position, vec3 normal)
{
    return GetSkyVisibilityFrom(GetSkyStart(position, normal), SkyDirections, SkySteps);
}

float GetFogSkyVisibility(vec3 position)
{
    return GetSkyVisibilityFrom(position + vec3(0.0, u_SkyVisibility.y, 0.0), SkyFogDirections, SkyFogSteps);
}

float GetSkyReflectionVisibility(vec3 position, vec3 normal, vec3 direction, float perceptualRoughness, float visibility)
{
    if (u_SkyVisibility.x == 0.0)
    {
        return 1.0;
    }
    vec3 start = GetSkyStart(position, normal);
    float fade = GetSkyMapFade(start);
    if (fade <= 0.0)
    {
        return 1.0;
    }
    float hidden = 0.0;
    float travel = u_SkyVisibility.y;
    float across = length(direction.xz);
    for (int step = 0; step < SkySteps; ++step)
    {
        travel *= 2.0;
        vec3 point = start + direction * travel;
        float footprint = across * travel;
        float height = ReadSkyHeight(point, log2(max(footprint / u_SkyVisibility.y, 1.0)) - 1.0);
        hidden = max(hidden, clamp((height - point.y) / (0.5 * footprint + u_SkyVisibility.y), 0.0, 1.0));
    }
    return mix(mix(1.0, 1.0 - hidden, fade), visibility, perceptualRoughness);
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
