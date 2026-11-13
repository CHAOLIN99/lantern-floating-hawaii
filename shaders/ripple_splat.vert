#version 410 core

#include "common/ripple.glsl"

// One instanced quad per splat, drawn into the ripple field's splat accumulator (additive).
layout(location = 0) in vec4 aSplat; // xy: world XZ, z: Gaussian sigma (m), w: peak velocity (m/s)

uniform vec2 uFieldOrigin; // world XZ of the field's min corner
uniform float uFieldSize;  // m

out vec2 vLocal; // position in sigmas from the splat center
out float vAmount;

const vec2 kCorners[6] = vec2[6](vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(1.0, 1.0),
                                 vec2(-1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, 1.0));

void main() {
    vLocal = kCorners[gl_VertexID] * RIPPLE_SPLAT_EXTENT;
    vAmount = aSplat.w;
    vec2 world = aSplat.xy + vLocal * aSplat.z;
    vec2 uv = (world - uFieldOrigin) / uFieldSize;
    gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
}
