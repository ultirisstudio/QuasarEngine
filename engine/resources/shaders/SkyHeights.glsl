#type compute
#version 450 core
layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D u_Source;
layout(binding = 0, r32f) writeonly uniform image2D u_Target;
uniform int u_SourceLevel;
uniform vec4 u_Range;

void main()
{
    ivec2 texel = ivec2(gl_GlobalInvocationID.xy);
    ivec2 targetSize = imageSize(u_Target);
    if (any(greaterThanEqual(texel, targetSize)))
    {
        return;
    }
    if (u_SourceLevel < 0)
    {
        imageStore(u_Target, texel, vec4(u_Range.x - texelFetch(u_Source, texel, 0).r * u_Range.y));
        return;
    }
    ivec2 sourceSize = textureSize(u_Source, u_SourceLevel);
    ivec2 first = (texel * sourceSize) / targetSize;
    ivec2 last = min(((texel + 1) * sourceSize + targetSize - 1) / targetSize, sourceSize) - 1;
    float highest = -3.4e38;
    for (int y = first.y; y <= last.y; ++y)
    {
        for (int x = first.x; x <= last.x; ++x)
        {
            highest = max(highest, texelFetch(u_Source, ivec2(x, y), u_SourceLevel).r);
        }
    }
    imageStore(u_Target, texel, vec4(highest));
}
