#type compute
#version 450 core
layout(local_size_x = 256) in;

layout(std430, binding = 0) buffer Histogram
{
    uint u_Bins[256];
};
layout(std430, binding = 1) buffer Exposure
{
    float u_Exposure;
    float u_Luminance;
    float u_Adapted;
};

uniform vec2 u_LogRange;
uniform vec2 u_Percentiles;
uniform vec2 u_LuminanceRange;
uniform vec2 u_Speeds;
uniform float u_Compensation;
uniform float u_DeltaTime;
uniform int u_Reset;

shared float s_Counts[256];

void main()
{
    uint index = gl_LocalInvocationIndex;
    s_Counts[index] = index == 0u ? 0.0 : float(u_Bins[index]);
    u_Bins[index] = 0u;
    memoryBarrierShared();
    barrier();
    if (index != 0u)
    {
        return;
    }

    float total = 0.0;
    for (int bin = 1; bin < 256; ++bin)
    {
        total += s_Counts[bin];
    }
    float low = total * u_Percentiles.x;
    float high = total * u_Percentiles.y;
    float start = 0.0;
    float sum = 0.0;
    float weight = 0.0;
    for (int bin = 1; bin < 256; ++bin)
    {
        float count = s_Counts[bin];
        float inside = max(min(start + count, high) - max(start, low), 0.0);
        sum += (u_LogRange.x + (float(bin) - 0.5) / 254.0 * (u_LogRange.y - u_LogRange.x)) * inside;
        weight += inside;
        start += count;
    }
    float luminance = clamp(weight > 0.0 ? exp2(sum / weight) : u_LuminanceRange.x, u_LuminanceRange.x, u_LuminanceRange.y);
    float target = 0.18 * exp2(u_Compensation) / luminance;

    float exposure = target;
    if (u_Reset == 0 && u_Adapted != 0.0)
    {
        float speed = target > u_Exposure ? u_Speeds.x : u_Speeds.y;
        float blend = speed > 0.0 ? 1.0 - exp(-u_DeltaTime * speed) : 1.0;
        exposure = exp2(mix(log2(u_Exposure), log2(target), blend));
    }
    u_Exposure = exposure;
    u_Luminance = luminance;
    u_Adapted = 1.0;
}
