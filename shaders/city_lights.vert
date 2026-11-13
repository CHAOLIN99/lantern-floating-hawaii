#version 410 core

#include "common/noise.glsl"

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aColor;    // per-light tint
layout(location = 2) in vec2 aSizeSeed; // x: size multiplier, y: flicker seed

uniform mat4 uViewProj;
uniform vec4 uClipPlane; // world-space clip plane (used by the mirrored reflection pass)
uniform vec3 uLightColor;
uniform float uIntensity;
uniform float uPointSize;    // pixels (already scaled to the framebuffer)
uniform float uTime;
uniform float uFlicker;      // relative flicker amplitude
uniform float uFlickerSpeed; // noise cells per second

out vec3 vColor;

void main() {
    gl_Position = uViewProj * vec4(aPos, 1.0);
    gl_ClipDistance[0] = dot(uClipPlane, vec4(aPos, 1.0));
    float flicker = 1.0 + uFlicker * (2.0 * valueNoise1(uTime * uFlickerSpeed + aSizeSeed.y) - 1.0);
    vColor = uLightColor * aColor * uIntensity * flicker;
    gl_PointSize = uPointSize * aSizeSeed.x;
}
