// Tone mapping and output encoding for the final composite into the default (non-sRGB) framebuffer.

#define DITHER_AMPLITUDE (1.0 / 255.0) // +-0.5 LSB of 8-bit output, hides banding in the sky gradient
#define VIGNETTE_INNER 0.35            // distance from the screen center (uv units) where darkening starts
#define VIGNETTE_OUTER 0.85

// ACES filmic fit by Stephen Hill (sRGB/Rec.709 primaries in and out).
vec3 rrtAndOdtFit(vec3 v) {
    vec3 a = v * (v + 0.0245786) - 0.000090537;
    vec3 b = v * (0.983729 * v + 0.4329510) + 0.238081;
    return a / b;
}

vec3 acesFitted(vec3 color) {
    const mat3 acesIn = mat3(0.59719, 0.07600, 0.02840,
                             0.35458, 0.90834, 0.13383,
                             0.04823, 0.01566, 0.83777);
    const mat3 acesOut = mat3(1.60475, -0.10208, -0.00327,
                              -0.53108, 1.10813, -0.07276,
                              -0.07367, -0.00605, 1.07602);
    color = acesOut * rrtAndOdtFit(acesIn * color);
    return clamp(color, 0.0, 1.0);
}

vec3 linearToSrgb(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    vec3 lo = c * 12.92;
    vec3 hi = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
    return mix(hi, lo, vec3(lessThanEqual(c, vec3(0.0031308))));
}
