#type compute
#version 450 core
layout(local_size_x = 8, local_size_y = 8) in;

#include "include/CubeDirection.glsl"

layout(binding = 0) uniform sampler2D u_Face;
layout(binding = 0, rgba16f) writeonly uniform imageCube u_Cube;

uniform mat4 u_ViewProjection;
uniform vec3 u_Position;
uniform int u_FaceIndex;

void main()
{
    int size = imageSize(u_Cube).x;
    ivec3 texel = ivec3(gl_GlobalInvocationID.xy, u_FaceIndex);
    if (texel.x >= size || texel.y >= size)
    {
        return;
    }
    vec4 clip = u_ViewProjection * vec4(u_Position + GetCubeDirection(texel, size), 1.0);
    imageStore(u_Cube, texel, vec4(texture(u_Face, clip.xy / clip.w * 0.5 + 0.5).rgb, 1.0));
}
