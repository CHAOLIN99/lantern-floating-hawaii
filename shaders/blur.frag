#version 410 core

#include "common/bloom.glsl"

// Bloom chain step. uMode 0: 13-tap downsample of the next-larger level.
// uMode 1: tent upsample of the next-smaller level (added onto the target with additive blending).
in vec2 vUv;

uniform sampler2D uSource;
uniform vec2 uTexel; // source texel size
uniform int uMode;
uniform float uRadius; // upsample radius in source texels

out vec4 fragColor;

void main() {
    vec3 c = uMode == 0 ? downsample13(uSource, vUv, uTexel) : upsampleTent(uSource, vUv, uTexel * uRadius);
    fragColor = vec4(c, 1.0);
}
