#version 410 core

#include "common/tonemap.glsl"

in vec3 vColor;
in vec3 vWorldPos;

uniform vec3 uCameraPos;
uniform float uFadeDistance;

out vec4 fragColor;

void main() {
    float fade = 1.0 - smoothstep(0.5 * uFadeDistance, uFadeDistance, distance(vWorldPos, uCameraPos));
    fragColor = vec4(linearToSrgb(vColor), fade);
}
