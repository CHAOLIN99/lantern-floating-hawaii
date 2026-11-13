#version 410 core

#include "common/noise.glsl"
#include "common/tonemap.glsl"

in vec2 vUv;

uniform sampler2D uScene;
uniform sampler2D uBloom;
uniform float uBloomStrength; // already divided by the number of bloom levels
uniform float uExposure;
uniform float uVignette;

out vec4 fragColor;

void main() {
    vec3 hdr = texture(uScene, vUv).rgb + texture(uBloom, vUv).rgb * uBloomStrength;
    hdr *= uExposure;
    hdr *= 1.0 - uVignette * smoothstep(VIGNETTE_INNER, VIGNETTE_OUTER, length(vUv - 0.5));
    vec3 srgb = linearToSrgb(acesFitted(hdr));
    srgb += (hash12(gl_FragCoord.xy) - 0.5) * DITHER_AMPLITUDE;
    fragColor = vec4(srgb, 1.0);
}
