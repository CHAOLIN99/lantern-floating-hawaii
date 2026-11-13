#version 410 core

// Re-centering of the ripple field by whole texels: texel i of the new field is texel i + uShift of
// the old one (the same world position), so the content is copied exactly. Texels that come from
// outside the old field start flat.
uniform sampler2D uState; // RG32F
uniform ivec2 uShift;

out vec4 fragColor;

void main() {
    ivec2 src = ivec2(gl_FragCoord.xy) + uShift;
    ivec2 size = textureSize(uState, 0);
    bool inside = all(greaterThanEqual(src, ivec2(0))) && all(lessThan(src, size));
    fragColor = inside ? vec4(texelFetch(uState, src, 0).rg, 0.0, 1.0) : vec4(0.0, 0.0, 0.0, 1.0);
}
