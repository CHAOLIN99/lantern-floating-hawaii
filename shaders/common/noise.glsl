// Hash and value-noise helpers (GPU only for now: sky clouds, city-light flicker, dithering).
// The shoreline's CPU-side 1D noise in src/render/ShorelineRenderer.cpp uses the same value-noise
// construction (hash per integer lattice point, smoothstep interpolation) but is not required to match.

#define NOISE_FBM_OCTAVES 5
#define NOISE_FBM_GAIN 0.5
#define NOISE_FBM_NORM (1.0 / (1.0 - 0.03125)) // 1 / (sum of the 5 octave amplitudes 0.5 .. 0.03125)

// "Hash without sine" (Dave Hoskins): uniform values in [0, 1).
float hash11(float p) {
    p = fract(p * 0.1031);
    p *= p + 33.33;
    p *= p + p;
    return fract(p);
}

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float valueNoise1(float x) {
    float i = floor(x);
    float f = fract(x);
    float u = f * f * (3.0 - 2.0 * f);
    return mix(hash11(i), hash11(i + 1.0), u);
}

float valueNoise2(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = hash12(i);
    float b = hash12(i + vec2(1.0, 0.0));
    float c = hash12(i + vec2(0.0, 1.0));
    float d = hash12(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

// Fractal sum of value noise in [0, 1]. Each octave is rotated to hide lattice alignment.
float fbm2(vec2 p) {
    const mat2 octaveRotation = mat2(1.6, 1.2, -1.2, 1.6); // rotation by ~37 deg, scale 2
    float sum = 0.0;
    float amp = 0.5;
    for (int i = 0; i < NOISE_FBM_OCTAVES; ++i) {
        sum += amp * valueNoise2(p);
        p = octaveRotation * p;
        amp *= NOISE_FBM_GAIN;
    }
    return sum * NOISE_FBM_NORM;
}
