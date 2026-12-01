#type compute
#version 450 core
layout(local_size_x = 64) in;

#include "include/IrradianceProbe.glsl"

layout(std430, binding = 0) buffer Captures
{
    vec4 u_Captures[];
};
layout(binding = 0, rgba16f) writeonly uniform image3D u_Probes;

uniform vec3 u_Resolution;
uniform int u_Clear;

const float ProbeCosineBlur[9] = float[](1.0, 2.0 / 3.0, 2.0 / 3.0, 2.0 / 3.0, 0.25, 0.25, 0.25, 0.25, 0.25);
const float MinFrontShare = 0.6;
const float FullFrontShare = 0.9;

void main()
{
    ivec3 resolution = ivec3(u_Resolution);
    int probe = int(gl_GlobalInvocationID.x);
    if (probe >= resolution.x * resolution.y * resolution.z)
    {
        return;
    }
    vec3 coefficients[9];
    for (int index = 0; index < 9; ++index)
    {
        coefficients[index] = vec3(0.0);
    }
    vec2 visibility = vec2(0.0);
    for (int face = 0; face < 6; ++face)
    {
        int first = (probe * 6 + face) * ProbeCaptureSize;
        for (int index = 0; index < 9; ++index)
        {
            coefficients[index] += u_Captures[first + index].xyz;
        }
        visibility += u_Captures[first + 9].xy;
        for (int index = 0; index < ProbeCaptureSize; ++index)
        {
            u_Captures[first + index] = vec4(0.0);
        }
    }
    if (u_Clear != 0)
    {
        return;
    }

    float front = (visibility.x + 6.0 - visibility.y) / 6.0;
    float kept = smoothstep(MinFrontShare, FullFrontShare, front);
    vec3 c[9];
    for (int index = 0; index < 9; ++index)
    {
        c[index] = coefficients[index] * (kept * ProbeCosineBlur[index] * ProbeBasisScales[index]);
    }
    ivec3 cell = ivec3(probe % resolution.x, (probe / resolution.x) % resolution.y, probe / (resolution.x * resolution.y));
    vec4 blocks[7] = vec4[](vec4(c[0], c[1].x), vec4(c[1].yz, c[2].xy), vec4(c[2].z, c[3]), vec4(c[4], c[5].x), vec4(c[5].yz, c[6].xy),
                            vec4(c[6].z, c[7]), vec4(c[8], kept));
    for (int block = 0; block < 7; ++block)
    {
        imageStore(u_Probes, cell + ivec3(0, 0, block * resolution.z), blocks[block]);
    }
}
