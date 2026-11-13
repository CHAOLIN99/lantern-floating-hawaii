// Gerstner ocean waves. CPU twin: src/sim/WaveModel.cpp. Every function here mirrors one there
// (named in the comments); change both together. The block layout must match sim::WaveBlock
// in src/sim/WaveModel.h (std140, vec4 members only).

#define MAX_WAVES 32
#define WAVE_SEARCH_ITERATIONS 3 // WaveModel::kSearchIterations
// Shading-only anti-aliasing: a wave's normal contribution fades out while the pixel footprint
// grows from WAVE_AA_START to WAVE_AA_END of its wavelength.
#define WAVE_AA_START 0.1
#define WAVE_AA_END 0.35

layout(std140) uniform WaveBlock {
    vec4 uWaveParams;           // x: wave count, y: fade start, z: fade end (both in wavelengths), w: unused
    vec4 uWaveOrigin;           // xy: fade center and phase origin (camera XZ), zw: unused
    vec4 uWaveDirK[MAX_WAVES];  // xy: unit direction, z: wavenumber k, w: amplitude
    vec4 uWaveShape[MAX_WAVES]; // x: steepness Q (clamped), y: phase at the origin for this frame, z: wavelength, w: unused
};

int waveCount() { return int(uWaveParams.x + 0.5); }

// WaveModel::fade
float waveDistanceFade(float wavelength, float dist) {
    return 1.0 - smoothstep(uWaveParams.y * wavelength, uWaveParams.z * wavelength, dist);
}

float waveFootprintFade(float wavelength, float footprint) {
    return 1.0 - smoothstep(WAVE_AA_START * wavelength, WAVE_AA_END * wavelength, footprint);
}

// WaveModel::displace
vec3 gerstnerDisplace(vec2 x0) {
    vec2 rel = x0 - uWaveOrigin.xy;
    float dist = length(rel);
    vec3 p = vec3(x0.x, 0.0, x0.y);
    int n = waveCount();
    for (int i = 0; i < n; ++i) {
        vec4 dk = uWaveDirK[i];
        vec4 s = uWaveShape[i];
        float a = dk.w * waveDistanceFade(s.z, dist);
        float theta = dk.z * dot(dk.xy, rel) + s.y;
        float qa = s.x * a * cos(theta);
        p.x += qa * dk.x;
        p.z += qa * dk.y;
        p.y += a * sin(theta);
    }
    return p;
}

// WaveModel::normal plus Bruneton filtered-slope variance. `distanceFade` = 1 matches the rendered
// geometry (CPU); 0 keeps distant waves in the shading. `footprint` (world size of a pixel, 0 = off)
// removes waves too short to resolve; their slope variance (~½(k A)² each) is returned in .w so the
// fragment shader can turn lost detail into BRDF roughness instead of a perfect mirror.
vec4 gerstnerNormalVariance(vec2 x0, float footprint, float distanceFade) {
    vec2 rel = x0 - uWaveOrigin.xy;
    float dist = length(rel);
    vec3 tx = vec3(1.0, 0.0, 0.0);
    vec3 tz = vec3(0.0, 0.0, 1.0);
    float sigma2 = 0.0;
    int n = waveCount();
    for (int i = 0; i < n; ++i) {
        vec4 dk = uWaveDirK[i];
        vec4 s = uWaveShape[i];
        float keep = waveFootprintFade(s.z, footprint);
        float kaFull = dk.z * dk.w;
        // Energy of waves the footprint filter removes becomes roughness (not discarded).
        sigma2 += 0.5 * kaFull * kaFull * (1.0 - keep);
        float f = mix(1.0, waveDistanceFade(s.z, dist), distanceFade) * keep;
        float ka = kaFull * f;
        float theta = dk.z * dot(dk.xy, rel) + s.y;
        float c = cos(theta);
        float qs = s.x * ka * sin(theta);
        tx += vec3(-qs * dk.x * dk.x, ka * dk.x * c, -qs * dk.x * dk.y);
        tz += vec3(-qs * dk.x * dk.y, ka * dk.y * c, -qs * dk.y * dk.y);
    }
    return vec4(normalize(cross(tz, tx)), sigma2);
}

vec3 gerstnerNormal(vec2 x0, float footprint, float distanceFade) {
    return gerstnerNormalVariance(x0, footprint, distanceFade).xyz;
}

// WaveModel::sample: rest position whose displaced point lies over world position p.
vec2 gerstnerFindRest(vec2 p) {
    vec2 x0 = p;
    for (int i = 0; i < WAVE_SEARCH_ITERATIONS; ++i) {
        x0 -= gerstnerDisplace(x0).xz - p;
    }
    return x0;
}
