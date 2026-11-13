// Hash and noise helpers.
// - Value noise / fbm: GPU only (sky clouds, city-light flicker, dithering, paper fibre). The
//   shoreline's CPU-side 1D noise in src/render/ShorelineRenderer.cpp uses the same value-noise
//   construction (hash per integer lattice point, smoothstep interpolation) but is not required to match.
// - simplex3 (flow field): CPU twin in src/sim/Noise.cpp. It must match exactly; change both together.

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

// Octaves whose cells shrink to this range of pixels-per-cell fade to their mean (0.5) instead of aliasing.
#define NOISE_AA_START 0.25 // noise cells per pixel where an octave starts to fade
#define NOISE_AA_END 0.5

// Fractal sum of value noise in [0, 1]. Each octave is rotated to hide lattice alignment.
// `footprint` is the size of a pixel in noise cells of the first octave (e.g. from fwidth); 0 = no filtering.
float fbm2(vec2 p, float footprint) {
    const mat2 octaveRotation = mat2(1.6, 1.2, -1.2, 1.6); // rotation by ~37 deg, scale 2
    float sum = 0.0;
    float amp = 0.5;
    for (int i = 0; i < NOISE_FBM_OCTAVES; ++i) {
        float resolved = 1.0 - smoothstep(NOISE_AA_START, NOISE_AA_END, footprint);
        sum += amp * mix(0.5, valueNoise2(p), resolved);
        p = octaveRotation * p;
        amp *= NOISE_FBM_GAIN;
        footprint *= 2.0;
    }
    return sum * NOISE_FBM_NORM;
}

// ---------------------------------------------------------------------------------------------
// 3D simplex noise with analytic gradient. CPU twin: sim::simplex3 in src/sim/Noise.cpp.

#define SIMPLEX_SKEW (1.0 / 3.0)   // kSkew
#define SIMPLEX_UNSKEW (1.0 / 6.0) // kUnskew
#define SIMPLEX_RADIUS2 0.5        // kRadius2
#define SIMPLEX_VALUE_SCALE 76.0   // kValueScale

const vec3 SIMPLEX_GRADIENTS[12] = vec3[12](
    vec3(1, 1, 0), vec3(-1, 1, 0), vec3(1, -1, 0), vec3(-1, -1, 0), vec3(1, 0, 1), vec3(-1, 0, 1),
    vec3(1, 0, -1), vec3(-1, 0, -1), vec3(0, 1, 1), vec3(0, -1, 1), vec3(0, 1, -1), vec3(0, -1, -1));

// sim::hashU32 (lowbias32).
uint hashU32(uint x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

// latticeHash
uint simplexLatticeHash(vec3 cell, uint seed) {
    uvec3 i = uvec3(ivec3(cell));
    return hashU32(i.x + hashU32(i.y + hashU32(i.z + seed)));
}

// sim::simplex3. Returns (value, gradient).
vec4 simplex3(vec3 p, uint seed) {
    vec3 cell = floor(p + (p.x + p.y + p.z) * SIMPLEX_SKEW);
    vec3 x0 = p - cell + (cell.x + cell.y + cell.z) * SIMPLEX_UNSKEW;
    vec3 g = step(x0.yzx, x0.xyz);
    vec3 l = 1.0 - g;
    vec3 corners[4] = vec3[4](vec3(0.0), min(g, l.zxy), max(g, l.zxy), vec3(1.0));

    float value = 0.0;
    vec3 grad = vec3(0.0);
    for (int c = 0; c < 4; ++c) {
        vec3 d = x0 - corners[c] + float(c) * SIMPLEX_UNSKEW;
        float t = SIMPLEX_RADIUS2 - dot(d, d);
        if (t <= 0.0) continue;
        vec3 gr = SIMPLEX_GRADIENTS[simplexLatticeHash(cell + corners[c], seed) % 12u];
        float gd = dot(gr, d);
        float t2 = t * t;
        float t3 = t2 * t;
        float t4 = t2 * t2;
        value += t4 * gd;
        grad += t4 * gr - 8.0 * t3 * gd * d;
    }
    return vec4(value, grad) * SIMPLEX_VALUE_SCALE;
}
