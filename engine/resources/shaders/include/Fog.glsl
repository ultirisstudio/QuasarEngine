#include "FogVolume.glsl"

const float FogExponentLimit = 80.0;
const float FogSeriesLimit = 1e-3;
const float FogEndless = 1e20;

layout(binding = 11) uniform sampler3D u_FogVolumeMap;

float GetFogPhase(float cosine)
{
    float anisotropy = u_FogSun.w;
    float spread = 1.0 + anisotropy * anisotropy - 2.0 * anisotropy * cosine;
    return (1.0 - anisotropy * anisotropy) / (spread * sqrt(spread));
}

vec3 GetFogAmbient(vec3 direction, float skyVisibility)
{
    return u_FogColor.rgb * GetEnvironmentReflection(direction, 1.0) * skyVisibility;
}

vec3 GetFogColor(vec3 direction, float skyVisibility)
{
    return GetFogAmbient(direction, skyVisibility) + u_FogSun.rgb * GetFogPhase(dot(direction, -u_DirectionalDirection));
}

float GetFogDensity(float height)
{
    return u_Fog.x * exp(clamp(u_Fog.y * (u_Fog.z - height), -FogExponentLimit, FogExponentLimit));
}

vec3 GetViewForward()
{
    return -vec3(u_View[0][2], u_View[1][2], u_View[2][2]);
}

vec3 GetFogStart(vec3 position)
{
    if (u_Projection[3][3] != 1.0)
    {
        return u_CameraPosition.xyz;
    }
    vec3 forward = GetViewForward();
    return position - forward * max(dot(position - u_CameraPosition.xyz, forward), 0.0);
}

vec4 GetFogBetween(vec3 start, vec3 end, float skyVisibility)
{
    vec3 offset = end - start;
    float rise = u_Fog.y * offset.y;
    float along = abs(rise) > FogSeriesLimit ? (1.0 - exp(-max(rise, -FogExponentLimit))) / rise : 1.0 - rise * (0.5 - rise / 6.0);
    float reach = length(offset);
    vec3 direction = reach > 0.0 ? offset / reach : offset;
    float transmittance = exp(-GetFogDensity(start.y) * reach * along);
    return vec4(GetFogColor(direction, skyVisibility) * (1.0 - transmittance), transmittance);
}

vec4 GetEndlessFog(vec3 start, vec3 direction)
{
    float rise = u_Fog.y * direction.y;
    float transmittance = exp(-(rise > 0.0 ? GetFogDensity(start.y) / rise : FogEndless));
    return vec4(GetFogColor(direction, 1.0) * (1.0 - transmittance), transmittance);
}

vec4 AddFogBehind(vec4 front, vec4 behind)
{
    return vec4(front.rgb + front.a * behind.rgb, front.a * behind.a);
}

vec3 BlendFog(vec3 color, vec4 fog)
{
    float opacity = 1.0 - fog.a;
    float limit = opacity > u_Fog.w ? u_Fog.w / opacity : 1.0;
    return color * (1.0 - opacity * limit) + fog.rgb * limit;
}

vec4 ReadFogVolume(vec2 uv, float slice)
{
    return texture(u_FogVolumeMap, vec3(uv, (slice - 0.5) / float(textureSize(u_FogVolumeMap, 0).z)));
}

vec3 ApplyFog(vec3 color, vec3 position)
{
    if (u_Fog.x <= 0.0)
    {
        return color;
    }
    vec3 start = GetFogStart(position);
    if (u_FogVolume.x == 0.0)
    {
        return BlendFog(color, GetFogBetween(start, position, GetFogSkyVisibility(position)));
    }
    float depth = -(u_View * vec4(position, 1.0)).z;
    vec4 clip = u_ViewProjection * vec4(position, 1.0);
    vec2 uv = clip.xy / clip.w * 0.5 + 0.5;
    vec4 fog = ReadFogVolume(uv, GetFogSlice(depth));
    if (depth > u_FogVolume.y)
    {
        fog = AddFogBehind(fog, GetFogBetween(mix(start, position, u_FogVolume.y / depth), position, GetFogSkyVisibility(position)));
    }
    return BlendFog(color, fog);
}

vec3 ApplySkyFog(vec3 color, vec3 direction, vec2 uv)
{
    if (u_Fog.x <= 0.0)
    {
        return color;
    }
    if (u_FogVolume.x == 0.0)
    {
        return BlendFog(color, GetEndlessFog(u_CameraPosition.xyz, direction));
    }
    vec3 end = u_CameraPosition.xyz + direction * (u_FogVolume.y / max(dot(direction, GetViewForward()), 1e-4));
    return BlendFog(color, AddFogBehind(ReadFogVolume(uv, GetFogSlice(u_FogVolume.y)), GetEndlessFog(end, direction)));
}
