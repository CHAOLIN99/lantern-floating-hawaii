#version 410 core

#include "common/noise.glsl"
#include "common/sky.glsl"

in vec3 vWorldPos;
in float vCrest;

uniform vec3 uCameraPos;
uniform vec3 uBaseColor;
uniform vec3 uCrestColor;
uniform float uFogDensity; // same fog as the water
uniform float uHaze;       // fraction of that fog applied to the silhouette

out vec4 fragColor;

void main() {
    vec3 toFrag = vWorldPos - uCameraPos;
    float dist = length(toFrag);
    vec3 color = mix(uBaseColor, uCrestColor, vCrest);
    float haze = (1.0 - exp(-uFogDensity * dist)) * uHaze;
    fragColor = vec4(mix(color, skyFogColor(toFrag / dist), haze), 1.0);
}
