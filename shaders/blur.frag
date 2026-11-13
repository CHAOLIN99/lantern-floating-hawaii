#version 410 core

#include "common/bloom.glsl"

// uMode 0: bloom 13-tap downsample of the next-larger level.
// uMode 1: bloom tent upsample of the next-smaller level (added onto the target with additive blending).
// uMode 2: one axis of the separable Gaussian reflection blur (rgba, premultiplied).
in vec2 vUv;

uniform sampler2D uSource;
uniform vec2 uTexel; // source texel size
uniform int uMode;
uniform float uRadius; // modes 1 and 2: radius in source texels
uniform vec2 uAxis;    // mode 2: (1, 0) or (0, 1)

out vec4 fragColor;

void main() {
    if (uMode == 2) {
        fragColor = gaussian9(uSource, vUv, uTexel * uAxis * uRadius);
        return;
    }
    vec3 c = uMode == 0 ? downsample13(uSource, vUv, uTexel) : upsampleTent(uSource, vUv, uTexel * uRadius);
    fragColor = vec4(c, 1.0);
}
