#version 440

layout(location = 0) in vec4 v_color;
layout(location = 1) in float v_distance;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform ViewportParams {
    float width;
    float height;
    float yFlip;
    float dpr;
    float offsetX;
    float offsetY;
    float alpha;
    float dashOffset;
    float patternLength;
    float patternCount;
    float pad0;
    float pad1;
    vec4 pattern[2];
} pc;

void main()
{
    // The pattern is on/off lengths in pixels along the line; the vertex shader carries the arc
    // length, so the dash phase belongs to the geometry and survives a pan.
    float phase = mod(v_distance + pc.dashOffset, pc.patternLength);
    // The entries alternate dash, gap, dash, gap...: the prefix sums give each entry's end, and the
    // gaps are the four intervals [end of dash, end of gap). The slots past patternCount hold zero
    // (plottable-rhi-layer.cpp), so their gaps are empty and never take the phase.
    // No loop, no integer % and no vector indexed by a variable: GLSL 1.20 (desktop OpenGL) and
    // GLSL ES 1.00 (WebGL, the browser gallery) have no integer %, and a dynamic index compiles to
    // a chain of selects there.
    vec4 a = pc.pattern[0];
    vec4 b = pc.pattern[1];
    vec4 endA = vec4(a.x, a.x + a.y, a.x + a.y + a.z, a.x + a.y + a.z + a.w);
    vec4 endB = endA.w + vec4(b.x, b.x + b.y, b.x + b.y + b.z, b.x + b.y + b.z + b.w);
    vec4 gapStart = vec4(endA.x, endA.z, endB.x, endB.z);
    vec4 gapEnd = vec4(endA.y, endA.w, endB.y, endB.w);
    vec4 inGap = step(gapStart, vec4(phase)) * (vec4(1.0) - step(gapEnd, vec4(phase)));
    if (dot(inGap, vec4(1.0)) > 0.0)
        discard;
    fragColor = v_color;
}
