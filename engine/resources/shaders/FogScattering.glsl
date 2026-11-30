#type compute
#version 450 core
layout(local_size_x = 8, local_size_y = 8) in;

#include "include/Common.glsl"
#include "include/Lights.glsl"
#include "include/Fog.glsl"

layout(binding = 1, rgba16f) writeonly uniform image3D u_Scattering;

const float FogDensityLimit = 1e4;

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
    vec2 uv = (vec2(froxel.xy) + 0.5) / vec2(size.xy);
    float depth = GetFogSliceDepth(float(froxel.z) + 0.5);
    vec3 position = (u_FogViewToWorld * vec4(GetViewPoint(uv * 2.0 - 1.0, depth), 1.0)).xyz;
    vec3 direction = normalize(position - GetFogStart(position));
    vec3 sun = u_FogSun.rgb * GetFogPhase(dot(direction, -u_DirectionalDirection)) * ReadVolumeShadow(position);
    vec2 pixel = uv * u_ClusterSlices.zw * vec2(u_ClusterCount.xy);
    vec3 light = u_FogAmbient.rgb + sun + u_FogAlbedo.rgb * GetLocalLight(pixel, depth, position, direction);
    imageStore(u_Scattering, froxel, vec4(light, min(GetFogDensity(position.y), FogDensityLimit)));
}
