layout(std140, binding = 6) uniform FogVolume
{
    mat4 u_FogViewToWorld;
    vec4 u_FogVolume;
    vec4 u_FogAlbedo;
};

float GetFogSliceDepth(float slice)
{
    return exp((slice - u_FogVolume.w) / u_FogVolume.z);
}

float GetFogSlice(float depth)
{
    return log(max(depth, 1e-4)) * u_FogVolume.z + u_FogVolume.w;
}
