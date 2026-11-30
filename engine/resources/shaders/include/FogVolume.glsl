layout(std140, binding = 6) uniform FogVolume
{
    mat4 u_FogViewToWorld;
    vec4 u_FogVolume;
    vec4 u_FogAlbedo;
    mat4 u_FogPreviousViewProjection;
    vec4 u_FogPreviousDepth;
    vec4 u_FogHistory;
    vec4 u_FogJitter;
};

float GetFogSliceDepth(float slice)
{
    return exp((slice - u_FogVolume.w) / u_FogVolume.z);
}

float GetFogSlice(float depth)
{
    return log(max(depth, 1e-4)) * u_FogVolume.z + u_FogVolume.w;
}
