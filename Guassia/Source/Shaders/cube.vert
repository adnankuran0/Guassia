#version 450
layout(location = 0) in vec3 inPos;
layout(location = 1) in vec4 inColor;
layout(location = 2) in float inRadius;

layout(push_constant) uniform PC { mat4 mvp; vec2 projScale; float radiusScale; } pc;

layout(location = 0) out vec4 vColor;
layout(location = 1) out vec2 vUV;

void main()
{
    const vec2 corners[4] = vec2[](vec2(-1,-1), vec2(1,-1), vec2(-1,1), vec2(1,1));
    vec2 c = corners[gl_VertexIndex];

    vec4 clip = pc.mvp * vec4(inPos, 1.0);
    clip.xy += c * inRadius * pc.radiusScale * pc.projScale;

    gl_Position = clip;
    vUV = c;
    vColor = vec4(clamp(inColor.rgb, 0.0, 1.0), inColor.a);
}