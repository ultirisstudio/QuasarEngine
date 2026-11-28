#type compute
#version 450 core
layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0, rgba16f) writeonly uniform image2D u_Lookup;

#include "include/BRDF.glsl"
#include "include/ImportanceSampling.glsl"

const uint SampleCount = 512u;

void main()
{
    ivec2 size = imageSize(u_Lookup);
    ivec2 texel = ivec2(gl_GlobalInvocationID.xy);
    if (texel.x >= size.x || texel.y >= size.y)
    {
        return;
    }
    float normalDotView = (float(texel.x) + 0.5) / float(size.x);
    float perceptualRoughness = (float(texel.y) + 0.5) / float(size.y);
    float roughness = perceptualRoughness * perceptualRoughness;
    vec3 toCamera = vec3(sqrt(1.0 - normalDotView * normalDotView), 0.0, normalDotView);

    vec2 sum = vec2(0.0);
    for (uint index = 0u; index < SampleCount; ++index)
    {
        vec3 halfway = SampleHalfwayGGX(Hammersley(index, SampleCount), roughness);
        float viewDotHalf = dot(toCamera, halfway);
        vec3 toLight = 2.0 * viewDotHalf * halfway - toCamera;
        if (toLight.z > 0.0 && viewDotHalf > 0.0)
        {
            float visibility = VisibilitySmithGGX(normalDotView, toLight.z, roughness) * 4.0 * viewDotHalf * toLight.z / halfway.z;
            float complement = 1.0 - viewDotHalf;
            float squared = complement * complement;
            float fresnel = squared * squared * complement;
            sum += vec2(1.0 - fresnel, fresnel) * visibility;
        }
    }
    imageStore(u_Lookup, texel, vec4(sum / float(SampleCount), 0.0, 1.0));
}
