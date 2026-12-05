#type vertex
#version 450 core
#extension GL_ARB_shader_draw_parameters : require
layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec3 a_Normal;

#include "include/Common.glsl"

invariant gl_Position;

layout(location = 1) out vec3 v_Normal;

void main()
{
    ObjectData object = u_Objects[gl_BaseInstanceARB + gl_InstanceID];
    v_Normal = mat3(u_View) * (object.NormalMatrix * a_Normal);
    gl_Position = u_ViewProjection * (object.Model * vec4(a_Position, 1.0));
}

#type fragment
#version 450 core
layout(location = 1) in vec3 v_Normal;

layout(location = 0) out vec4 o_Color;
layout(location = 1) out vec4 o_Surface;

void main()
{
    o_Color = vec4(1.0);
    o_Surface = vec4(normalize(v_Normal) * (gl_FrontFacing ? 1.0 : -1.0), 1.0);
}
