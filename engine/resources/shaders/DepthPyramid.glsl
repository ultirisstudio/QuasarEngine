#type compute
#version 450 core
layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D u_Source;
layout(binding = 0, r32f) writeonly uniform image2D u_Target;
uniform int u_SourceLevel;

void main()
{
    ivec2 texel = ivec2(gl_GlobalInvocationID.xy);
    ivec2 targetSize = imageSize(u_Target);
    if (any(greaterThanEqual(texel, targetSize)))
    {
        return;
    }
    ivec2 sourceSize = textureSize(u_Source, u_SourceLevel);
    ivec2 first = (texel * sourceSize) / targetSize;
    ivec2 last = min(((texel + 1) * sourceSize + targetSize - 1) / targetSize, sourceSize) - 1;
    float farthest = 0.0;
    for (int y = first.y; y <= last.y; ++y)
    {
        for (int x = first.x; x <= last.x; ++x)
        {
            farthest = max(farthest, texelFetch(u_Source, ivec2(x, y), u_SourceLevel).r);
        }
    }
    imageStore(u_Target, texel, vec4(farthest));
}
