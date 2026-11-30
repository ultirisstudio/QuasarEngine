struct LocalLight
{
    vec4 PositionRange;
    vec4 ColorInner;
    vec4 DirectionOuter;
};

layout(std140, binding = 5) uniform LightGrid
{
    mat4 u_ClusterInverseProjection;
    uvec4 u_ClusterCount;
    vec4 u_ClusterSlices;
    vec4 u_ClusterDepth;
    uvec4 u_LocalLightRange;
};

layout(std430, binding = 3) readonly buffer LocalLights
{
    LocalLight u_LocalLights[];
};

vec3 GetViewPoint(vec2 ndc, float depth)
{
    vec4 nearPoint = u_ClusterInverseProjection * vec4(ndc, -1.0, 1.0);
    vec4 farPoint = u_ClusterInverseProjection * vec4(ndc, 1.0, 1.0);
    vec3 start = nearPoint.xyz / nearPoint.w;
    vec3 end = farPoint.xyz / farPoint.w;
    return mix(start, end, (-depth - start.z) / (end.z - start.z));
}

uint GetClusterTotal()
{
    return u_ClusterCount.x * u_ClusterCount.y * u_ClusterCount.z;
}

uint GetClusterIndex(uvec3 cluster)
{
    return cluster.x + u_ClusterCount.x * (cluster.y + u_ClusterCount.y * cluster.z);
}

uint GetClusterLightSlot(uint cluster, uint index)
{
    return GetClusterTotal() + cluster * u_ClusterCount.w + index;
}
