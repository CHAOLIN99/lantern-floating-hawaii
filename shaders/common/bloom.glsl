// Blur filters. Bloom chain: Jimenez, "Next Generation Post Processing in Call of Duty: Advanced
// Warfare". Reflection blur: a separable Gaussian.

// 13-tap downsample: a box filter over 4 overlapping 2x2 blocks, `texel` = source texel size.
vec3 downsample13(sampler2D src, vec2 uv, vec2 texel) {
    vec3 a = texture(src, uv + texel * vec2(-2.0, 2.0)).rgb;
    vec3 b = texture(src, uv + texel * vec2(0.0, 2.0)).rgb;
    vec3 c = texture(src, uv + texel * vec2(2.0, 2.0)).rgb;
    vec3 d = texture(src, uv + texel * vec2(-2.0, 0.0)).rgb;
    vec3 e = texture(src, uv).rgb;
    vec3 f = texture(src, uv + texel * vec2(2.0, 0.0)).rgb;
    vec3 g = texture(src, uv + texel * vec2(-2.0, -2.0)).rgb;
    vec3 h = texture(src, uv + texel * vec2(0.0, -2.0)).rgb;
    vec3 i = texture(src, uv + texel * vec2(2.0, -2.0)).rgb;
    vec3 j = texture(src, uv + texel * vec2(-1.0, 1.0)).rgb;
    vec3 k = texture(src, uv + texel * vec2(1.0, 1.0)).rgb;
    vec3 l = texture(src, uv + texel * vec2(-1.0, -1.0)).rgb;
    vec3 m = texture(src, uv + texel * vec2(1.0, -1.0)).rgb;
    return e * 0.125 + (a + c + g + i) * 0.03125 + (b + d + f + h) * 0.0625 + (j + k + l + m) * 0.125;
}

// 3x3 tent upsample, `radius` in uv units.
vec3 upsampleTent(sampler2D src, vec2 uv, vec2 radius) {
    vec3 s = texture(src, uv).rgb * 4.0;
    s += (texture(src, uv + radius * vec2(-1.0, 0.0)).rgb + texture(src, uv + radius * vec2(1.0, 0.0)).rgb +
          texture(src, uv + radius * vec2(0.0, -1.0)).rgb + texture(src, uv + radius * vec2(0.0, 1.0)).rgb) * 2.0;
    s += texture(src, uv + radius * vec2(-1.0, -1.0)).rgb + texture(src, uv + radius * vec2(1.0, -1.0)).rgb +
         texture(src, uv + radius * vec2(-1.0, 1.0)).rgb + texture(src, uv + radius * vec2(1.0, 1.0)).rgb;
    return s / 16.0;
}

// 9-tap Gaussian along one axis in 5 bilinear fetches (binomial weights folded into linear taps).
// `stride` is the uv step of one texel along the axis, scaled by the blur radius. Blurs all four
// channels, so premultiplied color and its coverage stay consistent.
vec4 gaussian9(sampler2D src, vec2 uv, vec2 stride) {
    vec4 s = texture(src, uv) * 0.2270270270;
    s += (texture(src, uv + stride * 1.3846153846) + texture(src, uv - stride * 1.3846153846)) * 0.3162162162;
    s += (texture(src, uv + stride * 3.2307692308) + texture(src, uv - stride * 3.2307692308)) * 0.0702702703;
    return s;
}
