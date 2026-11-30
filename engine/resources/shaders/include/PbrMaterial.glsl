layout(std140, binding = 1) uniform Material
{
    vec4 u_Color;
    vec3 u_Emissive;
    float u_EmissiveIntensity;
    float u_Metallic;
    float u_Roughness;
    float u_NormalScale;
    float u_OcclusionStrength;
    vec2 u_Tiling;
    vec2 u_TilingOffset;
    float u_AlphaCutoff;
};
