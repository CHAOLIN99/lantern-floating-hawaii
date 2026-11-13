#version 410 core

#include "common/noise.glsl"
#include "common/flow.glsl"

// M4 debug check: one fragment per query point, evaluating the same current as FlowField::velocity
// on the CPU, so the two can be compared.
uniform sampler2D uPoints; // RG32F, world XZ of query i at texel (i, 0)

out vec4 fragColor; // xy: current, m/s

void main() {
    vec2 p = texelFetch(uPoints, ivec2(gl_FragCoord.xy), 0).xy;
    fragColor = vec4(flowVelocity(p), 0.0, 1.0);
}
