#version 450

struct Gaussian
{
    float px;
    float py;
    float pz;
    float sx;
    float sy;
    float sz;
    float rw;
    float rx;
    float ry;
    float rz;
    float cr;
    float cg;
    float cb;
    float opacity;
};

layout(std430, set = 0, binding = 0) readonly buffer GaussiansBuf
{
    Gaussian gaussians[];
};

layout(std430, set = 0, binding = 1) readonly buffer IndicesBuf
{
    uint sortedIndices[];
};

layout(push_constant) uniform PC
{
    mat4 modelView;
    vec4 proj;
    vec2 viewport;
    float scaleMod;
} pc;

layout(location = 0) out vec4 vColor;
layout(location = 1) out vec2 vUV;

void main()
{
    uint idx = sortedIndices[gl_InstanceIndex];
    Gaussian g = gaussians[idx];

    vec3 inPos = vec3(g.px, g.py, g.pz);
    vec3 inScale = vec3(g.sx, g.sy, g.sz);
    vec4 inRot = vec4(g.rw, g.rx, g.ry, g.rz);
    vec3 inColor = vec3(g.cr, g.cg, g.cb);
    float inOpacity = g.opacity;

    vec4 viewPos = pc.modelView * vec4(inPos, 1.0);
    if (viewPos.z > -0.1)
    {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        vColor = vec4(0.0);
        vUV = vec2(0.0);
        return;
    }

    float w = inRot.x;
    float x = inRot.y;
    float y = inRot.z;
    float z = inRot.w;

    mat3 R = mat3(
        1.0 - 2.0 * (y * y + z * z), 2.0 * (x * y + w * z), 2.0 * (x * z - w * y),
        2.0 * (x * y - w * z), 1.0 - 2.0 * (x * x + z * z), 2.0 * (y * z + w * x),
        2.0 * (x * z + w * y), 2.0 * (y * z - w * x), 1.0 - 2.0 * (x * x + y * y)
    );

    vec3 s = inScale * pc.scaleMod;
    mat3 S = mat3(
        s.x, 0.0, 0.0,
        0.0, s.y, 0.0,
        0.0, 0.0, s.z
    );

    mat3 T = mat3(pc.modelView) * R * S;

    vec2 focal = 0.5 * pc.viewport * pc.proj.xy;
    float limX = 1.3 / abs(pc.proj.x);
    float limY = 1.3 / abs(pc.proj.y);
    float tx = clamp(viewPos.x / viewPos.z, -limX, limX);
    float ty = clamp(viewPos.y / viewPos.z, -limY, limY);

    mat3x2 J = mat3x2(
        vec2(-focal.x / viewPos.z, 0.0),
        vec2(0.0, -focal.y / viewPos.z),
        vec2(focal.x * tx / viewPos.z, focal.y * ty / viewPos.z)
    );

    mat3x2 A = J * T;
    float a = A[0].x * A[0].x + A[1].x * A[1].x + A[2].x * A[2].x + 0.3;
    float b = A[0].x * A[0].y + A[1].x * A[1].y + A[2].x * A[2].y;
    float d = A[0].y * A[0].y + A[1].y * A[1].y + A[2].y * A[2].y + 0.3;

    float mid = 0.5 * (a + d);
    float halfDiff = 0.5 * (a - d);
    float disc = sqrt(max(1e-6, halfDiff * halfDiff + b * b));
    float lambda1 = mid + disc;
    float lambda2 = max(0.1, mid - disc);

    vec2 axis1 = normalize((halfDiff >= 0.0) ? vec2(halfDiff + disc, b) : vec2(b, disc - halfDiff));
    vec2 axis2 = vec2(-axis1.y, axis1.x);

    float r1 = min(3.0 * sqrt(lambda1), 2048.0);
    float r2 = min(3.0 * sqrt(lambda2), 2048.0);

    const vec2 corners[4] = vec2[](vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(-1.0, 1.0), vec2(1.0, 1.0));
    vec2 c = corners[gl_VertexIndex];

    vec2 pixelOffset = c.x * r1 * axis1 + c.y * r2 * axis2;
    vec2 ndcOffset = (2.0 * pixelOffset) / pc.viewport;

    vec4 clip = vec4(
        pc.proj.x * viewPos.x,
        pc.proj.y * viewPos.y,
        pc.proj.z * viewPos.z + pc.proj.w,
        -viewPos.z
    );

    gl_Position = vec4(clip.xy / clip.w + ndcOffset, clip.z / clip.w, 1.0);
    vUV = c;
    vColor = vec4(clamp(inColor, 0.0, 1.0), inOpacity);
}
