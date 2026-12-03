#type vertex
#version 450 core
#extension GL_ARB_shader_draw_parameters : require
layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_TexCoord;
layout(location = 3) in vec4 a_Tangent;

#include "include/Common.glsl"

invariant gl_Position;

layout(location = 1) out vec3 v_Normal;
layout(location = 2) out vec2 v_TexCoord;
layout(location = 3) out vec4 v_Tangent;

void main()
{
    ObjectData object = u_Objects[gl_BaseInstanceARB + gl_InstanceID];
    mat3 model = mat3(object.Model);
    v_Normal = object.NormalMatrix * a_Normal;
    v_TexCoord = a_TexCoord;
    v_Tangent = vec4(model * a_Tangent.xyz, determinant(model) < 0.0 ? -a_Tangent.w : a_Tangent.w);
    gl_Position = u_ViewProjection * (object.Model * vec4(a_Position, 1.0));
}

#type fragment
#version 450 core
layout(location = 1) in vec3 v_Normal;
layout(location = 2) in vec2 v_TexCoord;
layout(location = 3) in vec4 v_Tangent;

#include "include/Common.glsl"
#include "include/PbrMaterial.glsl"
#include "include/PbrSurface.glsl"

layout(binding = 0) uniform sampler2D u_Texture;

layout(location = 0) out vec4 o_Coverage;
layout(location = 1) out vec4 o_Surface;

void main()
{
    vec2 texCoord = v_TexCoord * u_Tiling + u_TilingOffset;
    o_Coverage = vec4(GetCoverage(texture(u_Texture, texCoord).a * u_Color.a));
    float facing = gl_FrontFacing ? 1.0 : -1.0;
    vec3 geometric = normalize(v_Normal) * facing;
    vec3 mapped = ReadNormalMap(texCoord);
    vec3 normal = GetNormal(mapped, geometric, v_Tangent * facing);
    float roughness = GetPerceptualRoughness(geometric, mapped, texture(u_MetallicRoughnessMap, texCoord).g);
    o_Surface = vec4(normalize(mat3(u_View) * normal), roughness);
}
