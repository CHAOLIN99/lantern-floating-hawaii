#version 410 core

#include "common/ripple.glsl"

// Panel preview of the ripple field: red where the water is raised, blue where it is lowered,
// the absorbing border darkened, and the visible disc's inner and outer radius as thin rings.
// Image row 0 is the field's -Z edge (ahead of the reference camera), shown at the top.
in vec2 vUv;

uniform float uGain;     // color per meter of height
uniform int uEdgeTexels;

out vec4 fragColor;

#define PREVIEW_RING_WIDTH 1.5 // texels
#define PREVIEW_EDGE_DIM 0.5
#define PREVIEW_BACKGROUND vec3(0.08)
#define PREVIEW_GREEN 0.25     // green share of |h|, so strong rings read brighter
#define PREVIEW_RING_COLOR vec3(0.9, 0.9, 0.3)

void main() {
    int res = int(uRippleField.w);
    ivec2 t = clamp(ivec2(vUv * float(res)), ivec2(0), ivec2(res - 1));
    float h = texelFetch(uRipple, t, 0).r * uGain;
    vec3 c = PREVIEW_BACKGROUND + vec3(max(h, 0.0), PREVIEW_GREEN * abs(h), max(-h, 0.0));

    int d = min(min(t.x, t.y), min(res - 1 - t.x, res - 1 - t.y));
    if (d < uEdgeTexels) c *= PREVIEW_EDGE_DIM;

    vec2 xz = uRippleField.xy + vUv * uRippleField.z * float(res);
    float r = distance(xz, uRippleFade.xy) / uRippleField.z;
    float ring = min(abs(r - uRippleFade.z / uRippleField.z), abs(r - uRippleFade.w / uRippleField.z));
    c = mix(c, PREVIEW_RING_COLOR, 1.0 - smoothstep(0.0, PREVIEW_RING_WIDTH, ring));
    fragColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
