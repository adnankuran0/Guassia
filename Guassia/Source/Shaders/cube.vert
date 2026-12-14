#version 450

struct SplatData
{
    vec2 ndcCenter;
    float ndcDepth;
    float uvScale;
    vec2 ndcAxis1;
    vec2 ndcAxis2;
    vec4 color;
};

layout(std430, set = 0, binding = 0) readonly buffer SplatDataBuf
{
    SplatData splats[];
};

layout(std430, set = 0, binding = 1) readonly buffer IndicesBuf
{
    uint sortedIndices[];
};

layout(location = 0) out vec4 vColor;
layout(location = 1) out vec2 vUV;

void main()
{
    uint idx = sortedIndices[gl_InstanceIndex];
    SplatData s = splats[idx];

    const vec2 corners[4] = vec2[](vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(-1.0, 1.0), vec2(1.0, 1.0));
    vec2 c = corners[gl_VertexIndex];

    vec2 ndcPos = s.ndcCenter + c.x * s.ndcAxis1 + c.y * s.ndcAxis2;
    gl_Position = vec4(ndcPos, s.ndcDepth, 1.0);
    vUV = c * s.uvScale;
    vColor = s.color;
}
