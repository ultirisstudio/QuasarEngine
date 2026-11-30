#type compute
#version 450 core
layout(local_size_x = 8, local_size_y = 8) in;

#include "include/LightGrid.glsl"
#include "include/FogVolume.glsl"

layout(binding = 11) uniform sampler3D u_Scattering;
layout(binding = 1, rgba16f) writeonly uniform image3D u_Integrated;

void main()
{
    ivec3 size = imageSize(u_Integrated);
    ivec2 column = ivec2(gl_GlobalInvocationID.xy);
    if (any(greaterThanEqual(column, size.xy)))
    {
        return;
    }
    vec2 ndc = (vec2(column) + 0.5) / vec2(size.xy) * 2.0 - 1.0;
    float stretch = length(GetViewPoint(ndc, 2.0) - GetViewPoint(ndc, 1.0));
    vec3 scattered = vec3(0.0);
    float transmittance = 1.0;
    for (int slice = 0; slice < size.z; ++slice)
    {
        vec4 froxel = texelFetch(u_Scattering, ivec3(column, slice), 0);
        float span = (GetFogSliceDepth(float(slice + 1)) - GetFogSliceDepth(float(slice))) * stretch;
        float passed = exp(-froxel.a * span);
        scattered += transmittance * froxel.rgb * (1.0 - passed);
        transmittance *= passed;
        imageStore(u_Integrated, ivec3(column, slice), vec4(scattered, transmittance));
    }
}
