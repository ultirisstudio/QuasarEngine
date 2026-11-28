#type compute
#version 450 core
layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform samplerCube u_Sky;
layout(binding = 0, rgba16f) writeonly uniform imageCube u_Reflections;

uniform float u_Roughness;

#include "include/BRDF.glsl"
#include "include/CubeDirection.glsl"
#include "include/ImportanceSampling.glsl"

const uint SampleCount = 256u;

void main()
{
    int size = imageSize(u_Reflections).x;
    ivec3 texel = ivec3(gl_GlobalInvocationID);
    if (texel.x >= size || texel.y >= size)
    {
        return;
    }
    vec3 normal = GetCubeDirection(texel, size);
    float skySize = float(textureSize(u_Sky, 0).x);
    if (u_Roughness == 0.0)
    {
        imageStore(u_Reflections, texel, textureLod(u_Sky, normal, log2(skySize / float(size))));
        return;
    }

    float skyTexelAngle = 4.0 * Pi / (6.0 * skySize * skySize);
    vec3 color = vec3(0.0);
    float weight = 0.0;
    for (uint index = 0u; index < SampleCount; ++index)
    {
        vec3 halfway = ToWorld(SampleHalfwayGGX(Hammersley(index, SampleCount), u_Roughness), normal);
        float normalDotHalf = dot(normal, halfway);
        vec3 toLight = 2.0 * normalDotHalf * halfway - normal;
        float normalDotLight = dot(normal, toLight);
        if (normalDotLight > 0.0)
        {
            float sampleAngle = 4.0 / (float(SampleCount) * DistributionGGX(normalDotHalf, u_Roughness));
            float level = max(0.5 * log2(sampleAngle / skyTexelAngle) + 1.0, 0.0);
            color += textureLod(u_Sky, toLight, level).rgb * normalDotLight;
            weight += normalDotLight;
        }
    }
    imageStore(u_Reflections, texel, vec4(color / weight, 1.0));
}
