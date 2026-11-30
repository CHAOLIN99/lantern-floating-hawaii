#version 410 core

#include "common/particles.glsl"

// Instanced camera-facing particle quads (ParticleRenderer).
layout(location = 0) in vec2 aCorner;   // quad corner in [-1, 1]^2
layout(location = 1) in vec4 iPosSize;  // xyz: world center, w: diameter (m)
layout(location = 2) in vec4 iMisc;     // x: life fraction, y: alpha scale, z: max diameter (m), w: mode

uniform mat4 uViewProj;
uniform vec3 uCameraRight;
uniform vec3 uCameraUp;
uniform float uPixelScale; // pixels per meter at distance 1 along the view axis (fbHeight / 2 * proj[1][1])
uniform float uMinPixels;
uniform float uStretch;
uniform vec4 uClipPlane; // world-space clip plane (used by the mirrored reflection pass)

out vec2 vUV;
out float vLife;
out float vAlpha;
out float vMode;
out vec3 vWorldPos;

void main() {
    vec3 center = iPosSize.xyz;
    float size = iPosSize.w;
    // Sprites smaller than uMinPixels on screen are drawn at that size (capped by the max diameter)
    // with their brightness scaled by the area ratio, so distant flames don't sparkle.
    vec4 clipCenter = uViewProj * vec4(center, 1.0);
    float pixels = size * uPixelScale / max(clipCenter.w, 1e-4);
    float grow = clamp(uMinPixels / max(pixels, 1e-6), 1.0, max(iMisc.z / max(size, 1e-6), 1.0));
    float drawSize = size * grow;

    // Fire sprites are bottom-anchored on the particle (the wick): the whole stretched height grows
    // upward along the camera up axis. That keeps the teardrop above the wax/float so depth testing
    // against those solids does not clip away most of the flame. Smoke and far glow stay centered.
    vec3 offset;
    if (abs(iMisc.w - PARTICLE_MODE_FIRE) < 0.5) {
        float y = (aCorner.y * 0.5 + 0.5) * uStretch * drawSize; // 0 at the wick, stretch*D at the tip
        offset = uCameraRight * (aCorner.x * 0.5 * drawSize) + uCameraUp * y;
    } else {
        offset = (uCameraRight * aCorner.x + uCameraUp * (aCorner.y * uStretch)) * (0.5 * drawSize);
    }
    vWorldPos = center + offset;
    vUV = aCorner;
    vLife = iMisc.x;
    vAlpha = iMisc.y / (grow * grow);
    vMode = iMisc.w;
    gl_Position = uViewProj * vec4(vWorldPos, 1.0);
    gl_ClipDistance[0] = dot(uClipPlane, vec4(vWorldPos, 1.0));
}
