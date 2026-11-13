#version 410 core

#include "common/ripple.glsl"

// One fixed step of Tessendorf iWave (ocean realism Step 6):
//   vd = G ∗ h   (13×13 vertical-derivative kernel, deep-water ± capillary)
//   h_new = (h·(2 − α Δt) − h_prev − g Δt² · vd) / (1 + α Δt)
// Splats are velocity impulses: h_new += splat · Δt (applied on the first few steps of a frame).
// Outer texels absorb so rings leave the field instead of bouncing back.
uniform sampler2D uState;  // RG32F: R = h, G = h_prev
uniform sampler2D uSplats; // R16F: velocity impulse (m/s)
uniform int uAddSplats;
uniform float uDt;
uniform float uAlpha;
uniform float uGdt2; // (gravity / cellSize) * dt²
uniform int uEdgeTexels;
uniform float uKernel[169]; // (2P+1)² with P = 6, index (l+P)*13+(k+P)

out vec4 fragColor;

float convolveVerticalDerivative(ivec2 p, ivec2 hi) {
    // Fold reflection symmetry: 1 center + 4-tap rings (Tessendorf). Still one fetch per tap.
    const int P = 6;
    float vd = uKernel[P * 13 + P] * texelFetch(uState, p, 0).r;
    for (int k = 1; k <= P; ++k) {
        float gAxial = uKernel[P * 13 + (k + P)];
        vd += gAxial * (texelFetch(uState, clamp(p + ivec2(k, 0), ivec2(0), hi), 0).r +
                        texelFetch(uState, clamp(p + ivec2(-k, 0), ivec2(0), hi), 0).r +
                        texelFetch(uState, clamp(p + ivec2(0, k), ivec2(0), hi), 0).r +
                        texelFetch(uState, clamp(p + ivec2(0, -k), ivec2(0), hi), 0).r);
        float gDiag = uKernel[(k + P) * 13 + (k + P)];
        vd += gDiag * (texelFetch(uState, clamp(p + ivec2(k, k), ivec2(0), hi), 0).r +
                       texelFetch(uState, clamp(p + ivec2(k, -k), ivec2(0), hi), 0).r +
                       texelFetch(uState, clamp(p + ivec2(-k, k), ivec2(0), hi), 0).r +
                       texelFetch(uState, clamp(p + ivec2(-k, -k), ivec2(0), hi), 0).r);
        for (int l = 1; l < k; ++l) {
            float g = uKernel[(l + P) * 13 + (k + P)]; // G(k,l) = G(l,k)
            vd += g * (texelFetch(uState, clamp(p + ivec2(k, l), ivec2(0), hi), 0).r +
                       texelFetch(uState, clamp(p + ivec2(k, -l), ivec2(0), hi), 0).r +
                       texelFetch(uState, clamp(p + ivec2(-k, l), ivec2(0), hi), 0).r +
                       texelFetch(uState, clamp(p + ivec2(-k, -l), ivec2(0), hi), 0).r +
                       texelFetch(uState, clamp(p + ivec2(l, k), ivec2(0), hi), 0).r +
                       texelFetch(uState, clamp(p + ivec2(l, -k), ivec2(0), hi), 0).r +
                       texelFetch(uState, clamp(p + ivec2(-l, k), ivec2(0), hi), 0).r +
                       texelFetch(uState, clamp(p + ivec2(-l, -k), ivec2(0), hi), 0).r);
        }
    }
    return vd;
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    ivec2 hi = textureSize(uState, 0) - 1;
    vec2 s = texelFetch(uState, p, 0).rg;

    float vd = convolveVerticalDerivative(p, hi);
    float adt = uAlpha * uDt;
    float inv = 1.0 / max(1.0 + adt, 1e-4);
    float h = (s.r * (2.0 - adt) - s.g - uGdt2 * vd) * inv;
    if (uAddSplats == 1) h += texelFetch(uSplats, p, 0).r * uDt;

    int d = min(min(p.x, p.y), min(hi.x - p.x, hi.y - p.y));
    float edge = clamp(1.0 - float(d) / float(uEdgeTexels), 0.0, 1.0);
    float keep = d == 0 ? 0.0 : 1.0 - RIPPLE_EDGE_ABSORB * edge * edge;
    fragColor = vec4(h * keep, s.r * keep, 0.0, 1.0);
}
