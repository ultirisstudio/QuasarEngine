const float FogSunExponent = 8.0;
const float FogExponentLimit = 80.0;
const float FogSeriesLimit = 1e-3;
const float FogEndless = 1e20;

vec3 GetFogColor(vec3 direction)
{
    return u_FogAmbient.rgb + u_FogSun.rgb * pow(max(dot(direction, -u_DirectionalDirection), 0.0), FogSunExponent);
}

float GetFogDensity(float height)
{
    return u_Fog.x * exp(clamp(u_Fog.y * (u_Fog.z - height), -FogExponentLimit, FogExponentLimit));
}

vec3 BlendFog(vec3 color, vec3 direction, float depth)
{
    return mix(color, GetFogColor(direction), min(1.0 - exp(-depth), u_Fog.w));
}

vec3 GetFogStart(vec3 position)
{
    if (u_Projection[3][3] != 1.0)
    {
        return u_CameraPosition.xyz;
    }
    vec3 forward = -vec3(u_View[0][2], u_View[1][2], u_View[2][2]);
    return position - forward * max(dot(position - u_CameraPosition.xyz, forward), 0.0);
}

vec3 ApplyFog(vec3 color, vec3 position)
{
    if (u_Fog.x <= 0.0)
    {
        return color;
    }
    vec3 start = GetFogStart(position);
    vec3 offset = position - start;
    float rise = u_Fog.y * offset.y;
    float along = abs(rise) > FogSeriesLimit ? (1.0 - exp(-max(rise, -FogExponentLimit))) / rise : 1.0 - rise * (0.5 - rise / 6.0);
    float reach = length(offset);
    vec3 direction = reach > 0.0 ? offset / reach : offset;
    return BlendFog(color, direction, GetFogDensity(start.y) * reach * along);
}

vec3 ApplySkyFog(vec3 color, vec3 direction)
{
    if (u_Fog.x <= 0.0)
    {
        return color;
    }
    float rise = u_Fog.y * direction.y;
    return BlendFog(color, direction, rise > 0.0 ? GetFogDensity(u_CameraPosition.y) / rise : FogEndless);
}
