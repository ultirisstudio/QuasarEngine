#type compute
#version 450 core
layout(local_size_x = 64) in;

#include "include/Common.glsl"

struct Group
{
    vec4 Min;
    vec4 Max;
    uint First;
    uint Count;
    uint IndexCount;
    uint Tested;
};

struct DrawCommand
{
    uint IndexCount;
    uint InstanceCount;
    uint FirstIndex;
    uint BaseVertex;
    uint FirstInstance;
};

layout(std430, binding = 0) readonly buffer Groups
{
    Group u_Groups[];
};

layout(std430, binding = 1) writeonly buffer Commands
{
    DrawCommand u_Commands[];
};

layout(std430, binding = 5) writeonly buffer VisibleObjects
{
    ObjectData u_VisibleObjects[];
};

layout(binding = 0) uniform sampler2D u_Pyramid;
uniform mat4 u_CullViewProjection;
uniform int u_GroupCount;
uniform int u_FirstGroup;
uniform int u_Levels;

shared uint s_Visible;

bool IsVisible(mat4 model, vec3 low, vec3 high)
{
    mat4 projection = u_CullViewProjection * model;
    vec2 first = vec2(1.0);
    vec2 last = vec2(0.0);
    float nearest = 1.0;
    for (int corner = 0; corner < 8; ++corner)
    {
        vec3 position = vec3((corner & 1) != 0 ? high.x : low.x, (corner & 2) != 0 ? high.y : low.y, (corner & 4) != 0 ? high.z : low.z);
        vec4 clip = projection * vec4(position, 1.0);
        if (clip.w <= 1.0e-5)
        {
            return true;
        }
        vec3 ndc = clip.xyz / clip.w;
        first = min(first, ndc.xy * 0.5 + 0.5);
        last = max(last, ndc.xy * 0.5 + 0.5);
        nearest = min(nearest, ndc.z);
    }
    if (nearest <= 0.0)
    {
        return true;
    }
    first = clamp(first, 0.0, 1.0);
    last = clamp(last, 0.0, 1.0);

    ivec2 pyramidSize = textureSize(u_Pyramid, 0);
    vec2 extent = (last - first) * vec2(pyramidSize);
    int level = clamp(int(ceil(log2(max(max(extent.x, extent.y), 1.0)))), 0, u_Levels - 1);
    ivec2 size = max(pyramidSize >> level, ivec2(1));
    ivec2 firstTexel = min(ivec2(first * vec2(size)), size - 1);
    ivec2 lastTexel = min(ivec2(last * vec2(size)), size - 1);
    while (level < u_Levels - 1 && any(greaterThan(lastTexel - firstTexel, ivec2(1))))
    {
        ++level;
        size = max(pyramidSize >> level, ivec2(1));
        firstTexel = min(ivec2(first * vec2(size)), size - 1);
        lastTexel = min(ivec2(last * vec2(size)), size - 1);
    }

    float farthest = 0.0;
    for (int y = firstTexel.y; y <= lastTexel.y; ++y)
    {
        for (int x = firstTexel.x; x <= lastTexel.x; ++x)
        {
            farthest = max(farthest, texelFetch(u_Pyramid, ivec2(x, y), level).r);
        }
    }
    return nearest * (1.0 - 1.0e-5) <= farthest;
}

void main()
{
    int index = int(gl_WorkGroupID.x + gl_WorkGroupID.y * gl_NumWorkGroups.x);
    if (index >= u_GroupCount)
    {
        return;
    }
    Group group = u_Groups[u_FirstGroup + index];
    if (gl_LocalInvocationIndex == 0)
    {
        s_Visible = 0u;
    }
    memoryBarrierShared();
    barrier();

    for (uint instance = gl_LocalInvocationIndex; instance < group.Count; instance += gl_WorkGroupSize.x)
    {
        ObjectData object = u_Objects[group.First + instance];
        if (group.Tested == 0 || IsVisible(object.Model, group.Min.xyz, group.Max.xyz))
        {
            u_VisibleObjects[group.First + atomicAdd(s_Visible, 1u)] = object;
        }
    }
    memoryBarrierShared();
    barrier();

    if (gl_LocalInvocationIndex == 0)
    {
        u_Commands[index] = DrawCommand(group.IndexCount, s_Visible, 0u, 0u, group.First);
    }
}
