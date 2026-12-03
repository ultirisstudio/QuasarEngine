layout(binding = 1) uniform sampler2D u_NormalMap;
layout(binding = 2) uniform sampler2D u_MetallicRoughnessMap;

const float MinPerceptualRoughness = 0.045;
const float SpecularAntiAliasingVariance = 0.15;
const float SpecularAntiAliasingThreshold = 0.2;
const float NormalLengthTolerance = 0.01;

vec3 ReadNormalMap(vec2 texCoord)
{
    return texture(u_NormalMap, texCoord).xyz * 2.0 - 1.0;
}

vec3 GetNormal(vec3 mapped, vec3 geometric, vec4 tangent)
{
    mapped.xy *= u_NormalScale;
    vec3 bitangent = cross(geometric, tangent.xyz) * tangent.w;
    return normalize(tangent.xyz * mapped.x + bitangent * mapped.y + geometric * mapped.z);
}

float GetNormalMapKernel(vec3 mapped)
{
    float blended = min(length(mapped) + NormalLengthTolerance, 1.0);
    if (blended >= 1.0)
    {
        return 0.0;
    }
    float sharpness = (3.0 * blended - blended * blended * blended) / (1.0 - blended * blended);
    return u_NormalScale * u_NormalScale / sharpness;
}

float FilterRoughness(vec3 normal, float perceptualRoughness, float normalMapKernel)
{
    vec3 alongX = dFdx(normal);
    vec3 alongY = dFdy(normal);
    float variance = SpecularAntiAliasingVariance * (dot(alongX, alongX) + dot(alongY, alongY));
    float roughness = perceptualRoughness * perceptualRoughness;
    float kernel = min(2.0 * variance, SpecularAntiAliasingThreshold) + normalMapKernel;
    return sqrt(sqrt(clamp(roughness * roughness + kernel, 0.0, 1.0)));
}

float GetPerceptualRoughness(vec3 geometric, vec3 mapped, float roughnessMap)
{
    return FilterRoughness(geometric, clamp(u_Roughness * roughnessMap, MinPerceptualRoughness, 1.0), GetNormalMapKernel(mapped));
}
