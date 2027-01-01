#version 440

layout(location = 0) in vec2 v_place;
layout(location = 1) flat in float v_length;

layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform ContourLineParams {
    vec4 lineColor;
    vec4 frame;
    vec2 outputSize;
    float halfWidth;
    float yFlip;
};

void main()
{
    float beyond = max(max(-v_place.x, v_place.x - v_length), 0.0);
    float away = length(vec2(beyond, v_place.y));
    fragColor = lineColor * clamp(halfWidth + 0.5 - away, 0.0, 1.0);
}
