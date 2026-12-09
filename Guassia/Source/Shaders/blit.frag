#version 450

layout(location = 0) in vec2 vUV;
layout(set = 0, binding = 0) uniform texture2D uHdrTex;
layout(set = 0, binding = 1) uniform sampler uSampler;
layout(location = 0) out vec4 outColor;

void main()
{
    vec4 hdr = texture(sampler2D(uHdrTex, uSampler), vUV);
    outColor = vec4(clamp(hdr.rgb, 0.0, 1.0), 1.0);
}
