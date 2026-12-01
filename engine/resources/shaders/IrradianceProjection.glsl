#type compute
#version 450 core
layout(local_size_x = 8, local_size_y = 8) in;

#include "include/IrradianceProbe.glsl"

layout(binding = 0) uniform sampler2D u_Radiance;
layout(binding = 1) uniform sampler2D u_Visibility;
layout(std430, binding = 0) buffer Captures
{
    vec4 u_Captures[];
};

uniform mat4 u_ClipToWorld;
uniform int u_Capture;

shared vec4 s_Sums[64 * ProbeCaptureSize];

void main()
{
    uint thread = gl_LocalInvocationIndex;
    vec3 coefficients[9];
    for (int index = 0; index < 9; ++index)
    {
        coefficients[index] = vec3(0.0);
    }
    vec2 visibility = vec2(0.0);

    ivec2 size = textureSize(u_Radiance, 0);
    for (int y = int(gl_LocalInvocationID.y); y < size.y; y += 8)
    {
        for (int x = int(gl_LocalInvocationID.x); x < size.x; x += 8)
        {
            vec2 uv = (vec2(x, y) + 0.5) / vec2(size);
            vec2 ndc = uv * 2.0 - 1.0;
            vec4 near = u_ClipToWorld * vec4(ndc, 0.0, 1.0);
            vec4 far = u_ClipToWorld * vec4(ndc, 1.0, 1.0);
            vec3 direction = normalize(far.xyz / far.w - near.xyz / near.w);
            float weight = 1.0 / pow(1.0 + dot(ndc, ndc), 1.5);
            vec3 radiance = texelFetch(u_Radiance, ivec2(x, y), 0).rgb * weight;
            float basis[9] = GetProbeBasis(direction);
            for (int index = 0; index < 9; ++index)
            {
                coefficients[index] += radiance * (ProbeBasisScales[index] * basis[index]);
            }
            visibility += vec2(texture(u_Visibility, uv).r * weight, weight);
        }
    }

    for (int index = 0; index < 9; ++index)
    {
        s_Sums[thread * ProbeCaptureSize + index] = vec4(coefficients[index], 0.0);
    }
    s_Sums[thread * ProbeCaptureSize + 9] = vec4(visibility, 0.0, 0.0);
    memoryBarrierShared();
    barrier();

    for (uint stride = 32u; stride > 0u; stride /= 2u)
    {
        if (thread < stride)
        {
            for (int index = 0; index < ProbeCaptureSize; ++index)
            {
                s_Sums[thread * ProbeCaptureSize + index] += s_Sums[(thread + stride) * ProbeCaptureSize + index];
            }
        }
        memoryBarrierShared();
        barrier();
    }

    if (thread == 0u)
    {
        float total = s_Sums[9].y;
        float scale = total > 0.0 ? 4.0 * ProbePi / (6.0 * total) : 0.0;
        for (int index = 0; index < 9; ++index)
        {
            u_Captures[u_Capture * ProbeCaptureSize + index] = s_Sums[index] * scale;
        }
        u_Captures[u_Capture * ProbeCaptureSize + 9] = vec4(total > 0.0 ? s_Sums[9].x / total : 1.0, 1.0, 0.0, 0.0);
    }
}
