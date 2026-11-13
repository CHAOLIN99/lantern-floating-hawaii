// Ripple height field (Tessendorf iWave / §5.3). CPU twin: src/sim/RippleSim.cpp
// (rippleWeight = RippleFrame::weight, rippleHeight = RippleHeights::height). The CPU reads a
// block-averaged copy for buoyancy; here the full-resolution field is read. Uniforms are set by
// sim::RippleSim::setUniforms.

#define RIPPLE_SPLAT_EXTENT 3.0 // splat quads reach this many sigmas (RippleSim.cpp: kSplatExtent)
#define RIPPLE_EDGE_ABSORB 0.1  // per-step height loss at the field's outermost texels
// Ripple normals fade out while the pixel footprint grows from RIPPLE_AA_START to RIPPLE_AA_END texels.
#define RIPPLE_AA_START 1.0
#define RIPPLE_AA_END 4.0

uniform sampler2D uRipple;  // RG32F: R = height (m), G = previous height; texel (i, j) covers origin + [i, i + 1) * cell
uniform int uRippleEnabled;
uniform vec4 uRippleField;  // xy: world XZ of the field's min corner, z: cell size (m), w: resolution
uniform vec4 uRippleFade;   // xy: center of the visible disc, z: inner radius, w: outer radius (m)

// RippleFrame::weight
float rippleWeight(vec2 xz) {
    if (uRippleEnabled == 0) return 0.0;
    return 1.0 - smoothstep(uRippleFade.z, uRippleFade.w, distance(xz, uRippleFade.xy));
}

// Bilinear between texel centers, clamped at the border.
float rippleRaw(vec2 xz) {
    vec2 g = (xz - uRippleField.xy) / uRippleField.z - 0.5;
    vec2 f = floor(g);
    vec2 t = g - f;
    ivec2 hi = ivec2(int(uRippleField.w) - 1);
    ivec2 i0 = clamp(ivec2(f), ivec2(0), hi);
    ivec2 i1 = clamp(ivec2(f) + 1, ivec2(0), hi);
    float a = mix(texelFetch(uRipple, i0, 0).r, texelFetch(uRipple, ivec2(i1.x, i0.y), 0).r, t.x);
    float b = mix(texelFetch(uRipple, ivec2(i0.x, i1.y), 0).r, texelFetch(uRipple, i1, 0).r, t.x);
    return mix(a, b, t.y);
}

// RippleHeights::height: the visible ripple height at world XZ.
float rippleHeight(vec2 xz) {
    float w = rippleWeight(xz);
    return w > 0.0 ? w * rippleRaw(xz) : 0.0;
}

// d(rippleHeight)/dx, d/dz by central differences one texel apart (the slow weight is held constant).
vec2 rippleGradient(vec2 xz) {
    float w = rippleWeight(xz);
    if (w <= 0.0) return vec2(0.0);
    float e = uRippleField.z;
    vec2 g = vec2(rippleRaw(xz + vec2(e, 0.0)) - rippleRaw(xz - vec2(e, 0.0)),
                  rippleRaw(xz + vec2(0.0, e)) - rippleRaw(xz - vec2(0.0, e)));
    return g * (w / (2.0 * e));
}
