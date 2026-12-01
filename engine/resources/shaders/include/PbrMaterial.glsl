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

float GetCoverage(float alpha)
{
    if (u_AlphaCutoff <= 0.0)
    {
        return 1.0;
    }
    float coverage = clamp((alpha - u_AlphaCutoff) / max(fwidth(alpha), 1.0e-4) + 0.5, 0.0, 1.0);
    if (coverage < (gl_NumSamples > 1 ? 1.0e-3 : 0.5))
    {
        discard;
    }
    return coverage;
}
