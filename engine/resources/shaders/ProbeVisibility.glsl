#type vertex
#version 450 core
#extension GL_ARB_shader_draw_parameters : require
layout(location = 0) in vec3 a_Position;

#include "include/Common.glsl"

invariant gl_Position;

void main()
{
    ObjectData object = u_Objects[gl_BaseInstanceARB + gl_InstanceID];
    gl_Position = u_ViewProjection * (object.Model * vec4(a_Position, 1.0));
}

#type fragment
#version 450 core

uniform int u_TwoSided;

layout(location = 0) out vec4 o_Front;

void main()
{
    o_Front = vec4(gl_FrontFacing || u_TwoSided != 0 ? 1.0 : 0.0);
}
