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

layout(std430, set = 0, binding = 2) readonly buffer SHBuf
{
    float sh[];
};

layout(push_constant) uniform PC
{
    mat4 modelView;
    vec4 proj;
    vec4 camPos;
    vec2 viewport;
    float scaleMod;
    int shDegree;
} pc;

layout(location = 0) out vec4 vColor;
layout(location = 1) out vec2 vUV;

const float SH_C1 = 0.4886025119029199;
const float SH_C2[5] = float[5](
    1.0925484305920792,
    -1.0925484305920792,
    0.31539156525252005,
    -1.0925484305920792,
    0.5462742152960396
);
const float SH_C3[7] = float[7](
    -0.5900435899266435,
    2.890611442640554,
    -0.4570457994644658,
    0.3731763325901154,
    -0.4570457994644658,
    1.445305721320277,
    -0.5900435899266435
);

vec3 getSH(uint base, uint k)
{
    uint o = base + k * 3u;
    return vec3(sh[o], sh[o + 1u], sh[o + 2u]);
}

vec3 evalSH(uint idx, vec3 baseColor, vec3 dir)
{
    vec3 color = baseColor;
    if (pc.shDegree >= 1)
    {
        uint base = idx * 45u;
        float x = dir.x;
        float y = dir.y;
        float z = dir.z;

        color = color
            - SH_C1 * y * getSH(base, 0u)
            + SH_C1 * z * getSH(base, 1u)
            - SH_C1 * x * getSH(base, 2u);

        if (pc.shDegree >= 2)
        {
            float xx = x * x;
            float yy = y * y;
            float zz = z * z;
            float xy = x * y;
            float yz = y * z;
            float xz = x * z;

            color = color
                + SH_C2[0] * xy * getSH(base, 3u)
                + SH_C2[1] * yz * getSH(base, 4u)
                + SH_C2[2] * (2.0 * zz - xx - yy) * getSH(base, 5u)
                + SH_C2[3] * xz * getSH(base, 6u)
                + SH_C2[4] * (xx - yy) * getSH(base, 7u);

            if (pc.shDegree >= 3)
            {
                color = color
                    + SH_C3[0] * y * (3.0 * xx - yy) * getSH(base, 8u)
                    + SH_C3[1] * xy * z * getSH(base, 9u)
                    + SH_C3[2] * y * (4.0 * zz - xx - yy) * getSH(base, 10u)
                    + SH_C3[3] * z * (2.0 * zz - 3.0 * xx - 3.0 * yy) * getSH(base, 11u)
                    + SH_C3[4] * x * (4.0 * zz - xx - yy) * getSH(base, 12u)
                    + SH_C3[5] * z * (xx - yy) * getSH(base, 13u)
                    + SH_C3[6] * x * (xx - 3.0 * yy) * getSH(base, 14u);
            }
        }
    }
    return max(color, 0.0);
}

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
    float a0 = A[0].x * A[0].x + A[1].x * A[1].x + A[2].x * A[2].x;
    float b = A[0].x * A[0].y + A[1].x * A[1].y + A[2].x * A[2].y;
    float d0 = A[0].y * A[0].y + A[1].y * A[1].y + A[2].y * A[2].y;

    float detOrig = max(0.0, a0 * d0 - b * b);
    float a = a0 + 0.3;
    float d = d0 + 0.3;
    float detBlur = max(1e-6, a * d - b * b);
    float effOpacity = inOpacity * sqrt(clamp(detOrig / detBlur, 0.0, 1.0));
    if (effOpacity < 1.0 / 255.0)
    {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        vColor = vec4(0.0);
        vUV = vec2(0.0);
        return;
    }

    float mid = 0.5 * (a + d);
    float halfDiff = 0.5 * (a - d);
    float disc = sqrt(max(1e-6, halfDiff * halfDiff + b * b));
    float lambda2 = max(0.3, mid - disc);
    float lambda1 = max(lambda2, mid + disc);

    vec2 axis1 = normalize((halfDiff >= 0.0) ? vec2(halfDiff + disc, b) : vec2(b, disc - halfDiff));
    vec2 axis2 = vec2(-axis1.y, axis1.x);

    float extent = min(3.0, sqrt(max(0.0, 2.0 * log(255.0 * effOpacity))));
    float maxRadius = max(pc.viewport.x, pc.viewport.y) * 0.5;
    float r2 = min(extent * sqrt(lambda2), maxRadius);
    float r1 = min(extent * sqrt(lambda1), min(maxRadius, r2 * 12.0));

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

    vec3 diff = inPos - pc.camPos.xyz;
    float d2 = dot(diff, diff);
    vec3 dir = (d2 > 1e-12) ? diff * inversesqrt(d2) : vec3(0.0, 0.0, 1.0);

    gl_Position = vec4(clip.xy / clip.w + ndcOffset, clip.z / clip.w, 1.0);
    vUV = c * (extent / 3.0);
    vColor = vec4(evalSH(idx, inColor, dir), effOpacity);
}
