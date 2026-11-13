#version 410 core

#include "common/ripple.glsl"

// One fixed step of the damped 2D wave equation (§5.3), run by sim::RippleSim:
//   h_new = (2h - h_prev + C^2 (h_N + h_S + h_E + h_W - 4h)) * damping,  C = c dt / dx
// The first step of a frame adds the accumulated splats. Over the outer uEdgeTexels texels the
// heights are damped a little more each step toward the border, where they are held at 0, so
// rings leave the field instead of bouncing back.
uniform sampler2D uState;  // RG32F: R = h, G = h_prev
uniform sampler2D uSplats; // R16F: height to add
uniform int uAddSplats;
uniform float uCourant2;
uniform float uDamping;
uniform int uEdgeTexels;

out vec4 fragColor;

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    ivec2 hi = textureSize(uState, 0) - 1;
    vec2 s = texelFetch(uState, p, 0).rg;
    float hn = texelFetch(uState, min(p + ivec2(0, 1), hi), 0).r;
    float hs = texelFetch(uState, max(p - ivec2(0, 1), ivec2(0)), 0).r;
    float he = texelFetch(uState, min(p + ivec2(1, 0), hi), 0).r;
    float hw = texelFetch(uState, max(p - ivec2(1, 0), ivec2(0)), 0).r;

    float h = (2.0 * s.r - s.g + uCourant2 * (hn + hs + he + hw - 4.0 * s.r)) * uDamping;
    if (uAddSplats == 1) h += texelFetch(uSplats, p, 0).r;

    int d = min(min(p.x, p.y), min(hi.x - p.x, hi.y - p.y));
    float edge = clamp(1.0 - float(d) / float(uEdgeTexels), 0.0, 1.0);
    float keep = d == 0 ? 0.0 : 1.0 - RIPPLE_EDGE_ABSORB * edge * edge;
    fragColor = vec4(h * keep, s.r * keep, 0.0, 1.0);
}
