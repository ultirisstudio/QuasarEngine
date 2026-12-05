#type vertex
#version 450 core
#extension GL_ARB_shader_draw_parameters : require
layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_TexCoord;

#include "include/Common.glsl"

invariant gl_Position;

layout(location = 0) out vec2 v_TexCoord;

void main()
{
    v_TexCoord = a_TexCoord;
    ObjectData object = u_Objects[gl_BaseInstanceARB + gl_InstanceID];
    gl_Position = u_ViewProjection * (object.Model * vec4(a_Position, 1.0));
}

#type fragment
#version 450 core
layout(location = 0) in vec2 v_TexCoord;

#include "include/Common.glsl"

layout(std140, binding = 1) uniform Material
{
    vec4 u_Color;
};

layout(binding = 0) uniform sampler2D u_Texture;

layout(location = 0) out vec4 o_Color;

void main()
{
    o_Color = texture(u_Texture, v_TexCoord) * vec4(SrgbToLinear(u_Color.rgb), u_Color.a);
}
