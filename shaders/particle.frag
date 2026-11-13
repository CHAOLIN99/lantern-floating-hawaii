#version 410 core

#include "common/particles.glsl"

in vec2 vUV;
in float vLife;
in float vAlpha;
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

out vec4 fragColor;

void main() {
    float shape = spriteFalloff(vUV);
    if (shape <= 0.0) discard;

    // Soft particles: fade out where the sprite gets close to the geometry behind it.
    float sceneZ = linearDepth(texture(uSceneDepth, gl_FragCoord.xy / uViewportSize).r, uNear, uFar);
    float fragZ = linearDepth(gl_FragCoord.z, uNear, uFar);
    float soft = uSoftDistance > 0.0 ? clamp((sceneZ - fragZ) / uSoftDistance, 0.0, 1.0) : 1.0;

    vec4 fire = fireColor(vLife, uColor0, uColor1, uColor2, uColor3, uStop1, uStop2);
    float fog = 1.0 - exp(-uFogDensity * length(vWorldPos - uCameraPos));
    // Additive blending (GL_ONE, GL_ONE): fog only removes light, it adds none.
    fragColor = vec4(fire.rgb * (fire.a * shape * soft * vAlpha * uIntensity * (1.0 - fog)), 0.0);
}
