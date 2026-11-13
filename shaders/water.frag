#version 410 core

#include "common/noise.glsl"
#include "common/sky.glsl"
#include "common/lighting.glsl"
#include "common/waves.glsl"

in vec3 vWorldPos;
in vec2 vRest;

uniform vec3 uCameraPos;
uniform vec3 uDeepColor;   // refraction color of deep water
uniform float uF0;         // Schlick Fresnel reflectance at normal incidence
uniform float uFogDensity; // 1/m
uniform float uReflectionSunScale;
uniform vec4 uSunSpec;     // x: sharp intensity, y: sharp power, z: glow intensity, w: glow power

out vec4 fragColor;

void main() {
    vec3 toEye = uCameraPos - vWorldPos;
    float dist = length(toEye);
    vec3 v = toEye / dist;

    // Analytic normal at this pixel's rest position. Distant waves stay in the shading (they are
    // only faded out of the geometry); waves smaller than the pixel are dropped.
    vec2 fw = fwidth(vRest);
    vec3 n = gerstnerNormal(vRest, max(fw.x, fw.y), 0.0);

    float fresnel = fresnelSchlick(uF0, dot(n, v));
    vec3 r = reflect(-v, n);
    r.y = abs(r.y); // facets that reflect downward at grazing angles see the sky's mirror image
    vec3 reflected = skyColor(normalize(r), uReflectionSunScale);
    vec3 color = mix(uDeepColor, reflected, fresnel) + sunSpecular(n, v, uF0, uSunSpec);

    float fog = 1.0 - exp(-uFogDensity * dist);
    fragColor = vec4(mix(color, skyFogColor(-v), fog), 1.0);
}
