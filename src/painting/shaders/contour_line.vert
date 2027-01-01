#version 440

// One segment per instance, drawn as a quad that reaches half a line width, and a pixel for its soft
// edge, beyond both ends.
layout(location = 0) in vec4 segment; // both ends, in the frame: 0 to 1

layout(location = 0) out vec2 v_place;       // from the first end: along and across the line, in pixels
layout(location = 1) flat out float v_length;

layout(std140, binding = 0) uniform ContourLineParams {
    vec4 lineColor;
    vec4 frame;      // where (0, 0) and (1, 1) of the frame are, in pixels
    vec2 outputSize; // pixels
    float halfWidth; // pixels
    float yFlip;
};

void main()
{
    vec2 from = mix(frame.xy, frame.zw, segment.xy);
    vec2 to = mix(frame.xy, frame.zw, segment.zw);
    float len = length(to - from);
    vec2 along = len > 1e-6 ? (to - from) / len : vec2(1.0, 0.0);
    vec2 across = vec2(-along.y, along.x);

    float reach = halfWidth + 1.0;
    float x = (gl_VertexIndex & 1) == 0 ? -reach : len + reach;
    float y = (gl_VertexIndex & 2) == 0 ? -reach : reach;

    vec2 ndc = (from + along * x + across * y) / outputSize * 2.0 - 1.0;
    gl_Position = vec4(ndc.x, yFlip * ndc.y, 0.0, 1.0);
    v_place = vec2(x, y);
    v_length = len;
}
