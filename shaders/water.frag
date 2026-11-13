#version 410 core

#include "common/noise.glsl"
#include "common/sky.glsl"

in vec3 vWorldPos;

uniform vec3 uCameraPos;
uniform vec3 uDeepColor;   // refraction color of deep water
uniform float uF0;         // Schlick Fresnel reflectance at normal incidence
uniform float uFogDensity; // 1/m
uniform float uReflectionSunScale;

out vec4 fragColor;

void main() {
    const vec3 n = vec3(0.0, 1.0, 0.0);
    vec3 toEye = uCameraPos - vWorldPos;
    float dist = length(toEye);
    vec3 v = toEye / dist;

    float cosTheta = max(dot(n, v), 0.0);
    float fresnel = uF0 + (1.0 - uF0) * pow(1.0 - cosTheta, 5.0);
    vec3 reflected = skyColor(reflect(-v, n), uReflectionSunScale);
    vec3 color = mix(uDeepColor, reflected, fresnel);

    float fog = 1.0 - exp(-uFogDensity * dist);
    fragColor = vec4(mix(color, skyFogColor(-v), fog), 1.0);
}
