#version 410 core

#include "common/waves.glsl"

// M2 debug check: one fragment per query point. Runs the same rest-position search and
// displacement as WaveModel::sample on the CPU, so the two heights can be compared.
uniform sampler2D uPoints; // RG32F, world XZ of query i at texel (i, 0)

out vec4 fragColor; // x: height, yz: rest position, w: horizontal residual of the search

void main() {
    vec2 p = texelFetch(uPoints, ivec2(gl_FragCoord.xy), 0).xy;
    vec2 x0 = gerstnerFindRest(p);
    vec3 surface = gerstnerDisplace(x0);
    fragColor = vec4(surface.y, x0, length(surface.xz - p));
}
