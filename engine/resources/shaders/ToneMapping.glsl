#type vertex
#version 450 core
#include "include/FullscreenTriangle.glsl"

#type fragment
#version 450 core
layout(binding = 0) uniform sampler2D u_Scene;
uniform float u_Exposure;
uniform int u_Tonemapping;
uniform int u_UseAutoExposure;

layout(std430, binding = 0) readonly buffer AutoExposure
{
    float u_AutoExposure;
};

layout(location = 0) out vec4 o_Color;

vec3 Reinhard(vec3 color)
{
    return color / (1.0 + color);
}

vec3 Aces(vec3 color)
{
    return clamp((color * (2.51 * color + 0.03)) / (color * (2.43 * color + 0.59) + 0.14), 0.0, 1.0);
}

vec3 AgXContrast(vec3 x)
{
    vec3 x2 = x * x;
    vec3 x4 = x2 * x2;
    return 15.5 * x4 * x2 - 40.14 * x4 * x + 31.96 * x4 - 6.868 * x2 * x + 0.4298 * x2 + 0.1191 * x - 0.00232;
}

vec3 AgX(vec3 color)
{
    const mat3 inset = mat3(0.842479062253094, 0.0423282422610123, 0.0423756549057051, 0.0784335999999992, 0.878468636469772, 0.0784336,
                            0.0792237451477643, 0.0791661274605434, 0.879142973793104);
    const mat3 outset = mat3(1.19687900512017, -0.0528968517574562, -0.0529716355144438, -0.0980208811401368, 1.15190312990417, -0.0980434501171241,
                             -0.0990297440797205, -0.0989611768448433, 1.15107367264116);
    const float minEv = -12.47393;
    const float maxEv = 4.026069;
    vec3 encoded = (clamp(log2(max(inset * color, vec3(1e-10))), minEv, maxEv) - minEv) / (maxEv - minEv);
    return pow(max(outset * AgXContrast(encoded), vec3(0.0)), vec3(2.2));
}

vec3 PbrNeutral(vec3 color)
{
    const float startCompression = 0.76;
    const float desaturation = 0.15;
    float lowest = min(color.r, min(color.g, color.b));
    color -= lowest < 0.08 ? lowest - 6.25 * lowest * lowest : 0.04;
    float peak = max(color.r, max(color.g, color.b));
    if (peak < startCompression)
    {
        return color;
    }
    const float knee = 1.0 - startCompression;
    float newPeak = 1.0 - knee * knee / (peak + knee - startCompression);
    color *= newPeak / peak;
    float gray = 1.0 - 1.0 / (desaturation * (peak - newPeak) + 1.0);
    return mix(color, vec3(newPeak), gray);
}

vec3 LinearToSrgb(vec3 color)
{
    return mix(color * 12.92, 1.055 * pow(color, vec3(1.0 / 2.4)) - 0.055, greaterThan(color, vec3(0.0031308)));
}

void main()
{
    float exposure = u_UseAutoExposure != 0 ? u_Exposure * u_AutoExposure : u_Exposure;
    vec3 color = max(texelFetch(u_Scene, ivec2(gl_FragCoord.xy), 0).rgb * exposure, vec3(0.0));
    if (u_Tonemapping == 1)
    {
        color = Reinhard(color);
    }
    else if (u_Tonemapping == 2)
    {
        color = Aces(color);
    }
    else if (u_Tonemapping == 3)
    {
        color = AgX(color);
    }
    else if (u_Tonemapping == 4)
    {
        color = PbrNeutral(color);
    }
    o_Color = vec4(LinearToSrgb(clamp(color, 0.0, 1.0)), 1.0);
}
