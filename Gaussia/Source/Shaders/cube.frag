#version 450

layout(location = 0) in vec4 vColor;
layout(location = 1) in vec2 vUV;
layout(location = 0) out vec4 outColor;

void main()
{
    float r2 = dot(vUV, vUV);
    if (r2 > 1.0) discard;

    float alpha = min(0.99, vColor.a * exp(-4.5 * r2));
    if (alpha < 1.0 / 255.0) discard;

    outColor = vec4(vColor.rgb * alpha, alpha);
}
