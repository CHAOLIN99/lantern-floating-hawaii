#version 410 core

#include "common/particles.glsl"

in vec2 vUV;
in float vLife;
in float vAlpha;
in float vMode;
in vec3 vWorldPos;

uniform sampler2D uSceneDepth; // copy of the scene depth (opaque geometry drawn so far)
uniform vec2 uViewportSize;
uniform float uNear;
uniform float uFar;
uniform float uSoftDistance; // m
uniform vec3 uCameraPos;
uniform float uFogDensity;

uniform vec3 uColor0;
uniform vec3 uColor1;
uniform vec3 uColor2;
uniform vec3 uColor3;
uniform float uStop1;
uniform float uStop2;
uniform float uIntensity;
uniform vec3 uSmokeColor;
uniform float uSmokeMaxAlpha;
uniform vec3 uGlowColor;

out vec4 fragColor;

void main() {
    float shape = spriteFalloff(vUV);
    if (shape <= 0.0) discard;

    float soft = 1.0;
    if (uSoftDistance > 0.0) {
        float sceneZ = linearDepth(texture(uSceneDepth, gl_FragCoord.xy / uViewportSize).r, uNear, uFar);
        float fragZ = linearDepth(gl_FragCoord.z, uNear, uFar);
        soft = clamp((sceneZ - fragZ) / uSoftDistance, 0.0, 1.0);
    }
    float fog = 1.0 - exp(-uFogDensity * length(vWorldPos - uCameraPos));

    if (abs(vMode - PARTICLE_MODE_SMOKE) < 0.5) {
        // Normal alpha blending: warm grey, soft falloff, fog toward transparent.
        float a = shape * soft * vAlpha * uSmokeMaxAlpha * (1.0 - fog);
        fragColor = vec4(uSmokeColor, a); // straight alpha: blended with SRC_ALPHA, ONE_MINUS_SRC_ALPHA
        return;
    }

    if (abs(vMode - PARTICLE_MODE_GLOW) < 0.5) {
        // Far-tier candle stand-in: additive warm disc, vAlpha carries glow * fade * farWeight.
        float a = shape * soft * vAlpha * uIntensity * (1.0 - fog);
        fragColor = vec4(uGlowColor * a, 0.0);
        return;
    }

    vec4 fire = fireColor(vLife, uColor0, uColor1, uColor2, uColor3, uStop1, uStop2);
    // Additive blending (GL_ONE, GL_ONE): fog only removes light, it adds none.
    fragColor = vec4(fire.rgb * (fire.a * shape * soft * vAlpha * uIntensity * (1.0 - fog)), 0.0);
}
