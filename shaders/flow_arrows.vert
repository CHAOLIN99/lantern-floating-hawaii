#version 410 core

#include "common/noise.glsl"
#include "common/waves.glsl"
#include "common/flow.glsl"

// Flow debug view (§5.2): one arrow of u per grid point, lying on the wave surface. Every arrow is
// a shaft of ARROW_SHAFT_SEGMENTS line segments (so it follows the waves instead of cutting through
// crests) plus 2 head strokes, built from gl_VertexID; no vertex buffer. The fragment stage is
// debug_lines.frag.
#define ARROW_SHAFT_SEGMENTS 6
#define ARROW_VERTICES (2 * ARROW_SHAFT_SEGMENTS + 4) // FlowDebug.cpp: kArrowVertices
#define ARROW_HEAD_FRACTION 0.3 // head length / arrow length
#define ARROW_HEAD_MAX 0.4      // head length cap, in grid spacings
#define ARROW_HEAD_WIDTH 0.5    // head half-width / head length
#define ARROW_LIFT 0.03         // m above the surface, so the wave mesh's tessellation error doesn't hide it
#define ARROW_SLOW_COLOR vec3(0.15, 0.45, 1.6)
#define ARROW_FAST_COLOR vec3(1.8, 1.1, 0.1)

uniform mat4 uViewProj;
uniform vec2 uArrowOrigin;   // world XZ of arrow 0 (grid corner)
uniform float uArrowSpacing; // m
uniform int uArrowsPerRow;
uniform float uArrowSeconds;    // arrow length per m/s of current
uniform float uArrowSpeedScale; // speed at the fast end of the color ramp, m/s

out vec3 vColor;
out vec3 vWorldPos;

vec3 onSurface(vec2 xz) {
    float h = gerstnerDisplace(gerstnerFindRest(xz)).y;
    return vec3(xz.x, h + ARROW_LIFT, xz.y);
}

void main() {
    int arrow = gl_VertexID / ARROW_VERTICES;
    int corner = gl_VertexID - arrow * ARROW_VERTICES;
    vec2 center = uArrowOrigin + uArrowSpacing * vec2(arrow % uArrowsPerRow, arrow / uArrowsPerRow);

    vec2 u = flowVelocity(center);
    float speed = length(u);
    vec2 dir = speed > 1e-6 ? u / speed : vec2(0.0, -1.0);
    vec2 side = vec2(-dir.y, dir.x);
    float len = speed * uArrowSeconds;
    vec2 tail = center - 0.5 * len * dir;
    vec2 tip = center + 0.5 * len * dir;
    float head = min(ARROW_HEAD_FRACTION * len, ARROW_HEAD_MAX * uArrowSpacing);

    vec2 p = tip;
    if (corner < 2 * ARROW_SHAFT_SEGMENTS) {
        float along = float(corner / 2 + corner % 2) / float(ARROW_SHAFT_SEGMENTS);
        p = mix(tail, tip, along);
    } else {
        int k = corner - 2 * ARROW_SHAFT_SEGMENTS; // 0 and 2: tip, 1 and 3: the two barbs
        if (k == 1) p = tip - head * (dir - ARROW_HEAD_WIDTH * side);
        if (k == 3) p = tip - head * (dir + ARROW_HEAD_WIDTH * side);
    }

    vec3 world = onSurface(p);
    vColor = mix(ARROW_SLOW_COLOR, ARROW_FAST_COLOR, clamp(speed / uArrowSpeedScale, 0.0, 1.0));
    vWorldPos = world;
    gl_Position = uViewProj * vec4(world, 1.0);
}
