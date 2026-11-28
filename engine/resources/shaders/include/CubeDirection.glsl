vec3 GetCubeDirection(ivec3 texel, int size)
{
    vec2 position = (vec2(texel.xy) + 0.5) / float(size) * 2.0 - 1.0;
    switch (texel.z)
    {
        case 0:
            return normalize(vec3(1.0, -position.y, -position.x));
        case 1:
            return normalize(vec3(-1.0, -position.y, position.x));
        case 2:
            return normalize(vec3(position.x, 1.0, position.y));
        case 3:
            return normalize(vec3(position.x, -1.0, -position.y));
        case 4:
            return normalize(vec3(position.x, -position.y, 1.0));
        default:
            return normalize(vec3(-position.x, -position.y, -1.0));
    }
}
