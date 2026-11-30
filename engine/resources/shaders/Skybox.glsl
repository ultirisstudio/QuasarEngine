#type vertex
#version 450 core
layout(location = 0) out vec2 v_Position;

void main()
{
    const vec2 positions[3] = vec2[](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));
    v_Position = positions[gl_VertexID];
    gl_Position = vec4(positions[gl_VertexID], 1.0, 1.0);
}

#type fragment
#version 450 core
layout(location = 0) in vec2 v_Position;

#include "include/Common.glsl"
#include "include/Lights.glsl"
#include "include/Fog.glsl"

layout(binding = 0) uniform samplerCube u_Sky;
uniform mat4 u_ClipToSky;
uniform float u_Intensity;

layout(location = 0) out vec4 o_Color;

void main()
{
    vec4 far = u_ClipToSky * vec4(v_Position, 1.0, 1.0);
    vec4 near = u_ClipToSky * vec4(v_Position, 0.0, 1.0);
    vec3 direction = normalize(far.xyz / far.w - near.xyz / near.w);
    vec3 sky = textureLod(u_Sky, direction, 0.0).rgb * u_Intensity;
    o_Color = vec4(ApplySkyFog(sky, transpose(mat3(u_WorldToEnvironment)) * direction, v_Position * 0.5 + 0.5), 1.0);
}
