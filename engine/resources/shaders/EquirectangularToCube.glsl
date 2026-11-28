#type compute
#version 450 core
layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D u_Panorama;
layout(binding = 0, rgba16f) writeonly uniform imageCube u_Cube;

const float Pi = 3.14159265359;

vec3 GetDirection(int face, vec2 position)
{
    switch (face)
    {
        case 0:
            return vec3(1.0, -position.y, -position.x);
        case 1:
            return vec3(-1.0, -position.y, position.x);
        case 2:
            return vec3(position.x, 1.0, position.y);
        case 3:
            return vec3(position.x, -1.0, -position.y);
        case 4:
            return vec3(position.x, -position.y, 1.0);
        default:
            return vec3(-position.x, -position.y, -1.0);
    }
}

void main()
{
    int size = imageSize(u_Cube).x;
    ivec3 texel = ivec3(gl_GlobalInvocationID);
    if (texel.x >= size || texel.y >= size)
    {
        return;
    }
    vec2 position = (vec2(texel.xy) + 0.5) / float(size) * 2.0 - 1.0;
    vec3 direction = normalize(GetDirection(texel.z, position));
    float halfRow = 0.5 / float(textureSize(u_Panorama, 0).y);
    float down = clamp(acos(clamp(direction.y, -1.0, 1.0)) / Pi, halfRow, 1.0 - halfRow);
    vec2 coordinates = vec2(0.5 + atan(direction.x, -direction.z) / (2.0 * Pi), down);
    imageStore(u_Cube, texel, textureLod(u_Panorama, coordinates, 0.0));
}
