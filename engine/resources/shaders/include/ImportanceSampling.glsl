vec2 Hammersley(uint index, uint count)
{
    return vec2(float(index) / float(count), float(bitfieldReverse(index)) * 2.3283064365386963e-10);
}

vec3 SampleHalfwayGGX(vec2 random, float roughness)
{
    float roughnessSquared = roughness * roughness;
    float angle = 2.0 * Pi * random.x;
    float cosine = sqrt((1.0 - random.y) / (1.0 + (roughnessSquared - 1.0) * random.y));
    float sine = sqrt(1.0 - cosine * cosine);
    return vec3(cos(angle) * sine, sin(angle) * sine, cosine);
}

vec3 ToWorld(vec3 local, vec3 normal)
{
    vec3 up = abs(normal.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
    vec3 tangent = normalize(cross(up, normal));
    vec3 bitangent = cross(normal, tangent);
    return tangent * local.x + bitangent * local.y + normal * local.z;
}
