// Color-space helpers shared by passes that write to the default (non-sRGB) framebuffer.
// The CPU copy of linearToSrgb lives in src/App.cpp (used for the clear color).

vec3 linearToSrgb(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    vec3 lo = c * 12.92;
    vec3 hi = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
    return mix(hi, lo, vec3(lessThanEqual(c, vec3(0.0031308))));
}
