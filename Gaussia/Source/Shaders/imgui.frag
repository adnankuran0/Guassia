#version 450
layout(location = 0) in vec2 inUV;
layout(location = 1) in vec4 inColor;

layout(set = 0, binding = 0) uniform texture2D uFontTexture;
layout(set = 0, binding = 1) uniform sampler uFontSampler;

layout(location = 0) out vec4 outColor;

void main() {
    outColor = inColor * texture(sampler2D(uFontTexture, uFontSampler), inUV);
}