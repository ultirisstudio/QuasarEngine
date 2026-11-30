#type compute
#version 450 core
layout(local_size_x = 64) in;

#include "include/Common.glsl"
#include "include/LightGrid.glsl"

layout(std430, binding = 4) writeonly buffer LightClusters
{
    uint u_ClusterLights[];
};

const uint BatchSize = 64u;

shared vec4 s_Lights[BatchSize];

vec3 GetViewPoint(vec2 ndc, float depth)
{
    vec4 nearPoint = u_ClusterInverseProjection * vec4(ndc, -1.0, 1.0);
    vec4 farPoint = u_ClusterInverseProjection * vec4(ndc, 1.0, 1.0);
    vec3 start = nearPoint.xyz / nearPoint.w;
    vec3 end = farPoint.xyz / farPoint.w;
    return mix(start, end, (-depth - start.z) / (end.z - start.z));
}

float GetSliceDepth(uint slice)
{
    if (slice == 0u)
    {
        return u_ClusterDepth.x;
    }
    return slice == u_ClusterCount.z ? u_ClusterDepth.y : exp((float(slice) - u_ClusterSlices.y) / u_ClusterSlices.x);
}

void main()
{
    uint cluster = gl_GlobalInvocationID.x;
    bool inside = cluster < GetClusterTotal();
    uvec3 position = uvec3(cluster % u_ClusterCount.x, (cluster / u_ClusterCount.x) % u_ClusterCount.y, cluster / (u_ClusterCount.x * u_ClusterCount.y));
    vec2 low = vec2(position.xy) / vec2(u_ClusterCount.xy) * 2.0 - 1.0;
    vec2 high = vec2(position.xy + 1u) / vec2(u_ClusterCount.xy) * 2.0 - 1.0;
    float nearDepth = GetSliceDepth(position.z);
    float farDepth = GetSliceDepth(position.z + 1u);
    vec3 boxMin = vec3(3.4e38);
    vec3 boxMax = vec3(-3.4e38);
    for (uint corner = 0u; corner < 8u; ++corner)
    {
        vec2 ndc = vec2((corner & 1u) == 0u ? low.x : high.x, (corner & 2u) == 0u ? low.y : high.y);
        vec3 point = GetViewPoint(ndc, (corner & 4u) == 0u ? nearDepth : farDepth);
        boxMin = min(boxMin, point);
        boxMax = max(boxMax, point);
    }

    uint count = 0u;
    for (uint batch = 0u; batch < u_LocalLightRange.y; batch += BatchSize)
    {
        uint load = batch + gl_LocalInvocationIndex;
        if (load < u_LocalLightRange.y)
        {
            vec4 light = u_LocalLights[u_LocalLightRange.x + load].PositionRange;
            s_Lights[gl_LocalInvocationIndex] = vec4((u_View * vec4(light.xyz, 1.0)).xyz, light.w);
        }
        barrier();
        uint size = min(BatchSize, u_LocalLightRange.y - batch);
        for (uint index = 0u; inside && index < size; ++index)
        {
            vec4 light = s_Lights[index];
            vec3 offset = light.xyz - clamp(light.xyz, boxMin, boxMax);
            if (dot(offset, offset) <= light.w * light.w)
            {
                if (count < u_ClusterCount.w)
                {
                    u_ClusterLights[GetClusterLightSlot(cluster, count)] = u_LocalLightRange.x + batch + index;
                }
                ++count;
            }
        }
        barrier();
    }
    if (inside)
    {
        u_ClusterLights[cluster] = count;
    }
}
