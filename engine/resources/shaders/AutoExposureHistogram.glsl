#type compute
#version 450 core
layout(local_size_x = 16, local_size_y = 16) in;

layout(binding = 0) uniform sampler2D u_Scene;
layout(std430, binding = 0) buffer Histogram
{
    uint u_Bins[256];
};

uniform vec2 u_LogRange;

shared uint s_Bins[256];

void main()
{
    uint index = gl_LocalInvocationIndex;
    s_Bins[index] = 0u;
    memoryBarrierShared();
    barrier();

    ivec2 pixel = ivec2(gl_GlobalInvocationID.xy);
    if (all(lessThan(pixel, textureSize(u_Scene, 0))))
    {
        float luminance = dot(texelFetch(u_Scene, pixel, 0).rgb, vec3(0.2126, 0.7152, 0.0722));
        uint bin = 0u;
        if (luminance > 0.0)
        {
            bin = uint(clamp((log2(luminance) - u_LogRange.x) / (u_LogRange.y - u_LogRange.x), 0.0, 1.0) * 254.0) + 1u;
        }
        atomicAdd(s_Bins[bin], 1u);
    }
    memoryBarrierShared();
    barrier();

    if (s_Bins[index] > 0u)
    {
        atomicAdd(u_Bins[index], s_Bins[index]);
    }
}
