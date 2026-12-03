#type compute
#version 450 core
layout(local_size_x = 8, local_size_y = 8) in;

#include "include/Common.glsl"
#include "include/Lights.glsl"
#include "include/Fog.glsl"

layout(binding = 1, rgba16f) writeonly uniform image3D u_Scattering;

const float FogDensityLimit = 1e4;
const float HistorySnap = 1e-3;

float ReadVolumeShadow(vec3 position)
{
    if (u_Shadow.x == 0.0)
    {
        return 1.0;
    }
    vec4 clip = u_ShadowViewProjection * vec4(position, 1.0);
    vec3 coordinates = clip.xyz / clip.w;
    if (coordinates.z > 1.0)
    {
        return 1.0;
    }
    return texture(u_ShadowMap, vec3(coordinates.xy * 0.5 + 0.5, coordinates.z - u_Shadow.y));
}

vec3 GetCellPosition(vec2 uv, float depth)
{
    return (u_FogViewToWorld * vec4(GetViewPoint(uv * 2.0 - 1.0, depth), 1.0)).xyz;
}

vec3 GetPreviousCell(vec3 position, float slices)
{
    vec4 clip = u_FogPreviousViewProjection * vec4(position, 1.0);
    float depth = -dot(u_FogPreviousDepth, vec4(position, 1.0));
    float slice = log(max(depth, 1e-4)) * u_FogHistory.z + u_FogHistory.w;
    return vec3(clip.xy / clip.w * 0.5 + 0.5, slice / slices);
}

vec4 ReadHistory(vec3 coordinates, ivec3 size)
{
    vec3 texel = coordinates * vec3(size) - 0.5;
    vec3 nearest = round(texel);
    if (all(lessThan(abs(texel - nearest), vec3(HistorySnap))))
    {
        return texelFetch(u_FogVolumeMap, clamp(ivec3(nearest), ivec3(0), size - 1), 0);
    }
    return texture(u_FogVolumeMap, coordinates);
}

vec3 GetLocalLight(vec2 pixel, float depth, vec3 position, vec3 direction)
{
    vec3 light = vec3(0.0);
    uint cluster = GetClusterAt(pixel, depth);
    uint count = GetClusterLightCount(cluster);
    for (uint index = 0u; index < count; ++index)
    {
        LocalLight local = GetClusterLight(cluster, index);
        vec3 toLight = local.PositionRange.xyz - position;
        if (IsInRange(toLight, local.PositionRange.w))
        {
            vec3 toward = normalize(toLight);
            light += GetLocalLightRadiance(local, toLight, toward) * GetFogPhase(dot(direction, toward));
        }
    }
    return light;
}

void main()
{
    ivec3 size = imageSize(u_Scattering);
    ivec3 froxel = ivec3(gl_GlobalInvocationID);
    if (any(greaterThanEqual(froxel, size)))
    {
        return;
    }
    vec3 cell = vec3(froxel) + 0.5 + u_FogJitter.xyz;
    vec2 uv = cell.xy / vec2(size.xy);
    float depth = GetFogSliceDepth(cell.z);
    vec3 position = GetCellPosition(uv, depth);
    vec3 direction = normalize(position - GetFogStart(position));
    vec3 sun = u_FogSun.rgb * GetFogPhase(dot(direction, -u_DirectionalDirection)) * ReadVolumeShadow(position);
    vec2 pixel = uv * u_ClusterSlices.zw * vec2(u_ClusterCount.xy);
    vec3 light = GetFogAmbient(direction, GetFogSkyVisibility(position)) + sun + u_FogAlbedo.rgb * GetLocalLight(pixel, depth, position, direction);
    vec4 scattering = vec4(light, min(GetFogDensity(position.y), FogDensityLimit));
    if (u_FogHistory.x != 0.0)
    {
        vec3 center = vec3(froxel) + 0.5;
        vec3 previous = GetPreviousCell(GetCellPosition(center.xy / vec2(size.xy), GetFogSliceDepth(center.z)), float(size.z));
        if (all(greaterThanEqual(previous, vec3(0.0))) && all(lessThanEqual(previous, vec3(1.0))))
        {
            scattering = mix(ReadHistory(previous, size), scattering, u_FogHistory.y);
        }
    }
    imageStore(u_Scattering, froxel, scattering);
}
