#version 410 core

#include "common/bloom.glsl"

// First bloom level: 13-tap downsample of the HDR scene, then a soft-knee threshold.
in vec2 vUv;

uniform sampler2D uSource;
uniform vec2 uTexel;      // source texel size
uniform float uThreshold;
uniform float uKnee;
uniform float uClamp;     // max brightness entering the bloom chain

out vec4 fragColor;

void main() {
    vec3 c = min(downsample13(uSource, vUv, uTexel), vec3(uClamp));
    float brightness = max(c.r, max(c.g, c.b));
    float soft = clamp(brightness - uThreshold + uKnee, 0.0, 2.0 * uKnee);
    soft = soft * soft / (4.0 * uKnee + 1e-5);
    float contribution = max(soft, brightness - uThreshold) / max(brightness, 1e-5);
    fragColor = vec4(c * contribution, 1.0);
}
