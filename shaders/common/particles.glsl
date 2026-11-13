// Particle sprites (src/render/ParticleRenderer.cpp; simulation in src/fx/).

#define PARTICLE_BIRTH_FADE 0.06 // life fraction over which a new sprite fades in (no popping at the wick)
#define PARTICLE_MODE_FIRE 0.0
#define PARTICLE_MODE_SMOKE 1.0
#define PARTICLE_MODE_GLOW 2.0

// Fire color over life: four HDR stops at 0, stop1, stop2, and 1; alpha is 1 until stop2, then
// fades to 0 at the end of life.
vec4 fireColor(float x, vec3 c0, vec3 c1, vec3 c2, vec3 c3, float stop1, float stop2) {
    vec3 c;
    if (x < stop1) {
        c = mix(c0, c1, x / max(stop1, 1e-4));
    } else if (x < stop2) {
        c = mix(c1, c2, (x - stop1) / max(stop2 - stop1, 1e-4));
    } else {
        c = mix(c2, c3, (x - stop2) / max(1.0 - stop2, 1e-4));
    }
    float alpha = (1.0 - smoothstep(stop2, 1.0, x)) * smoothstep(0.0, PARTICLE_BIRTH_FADE, x);
    return vec4(c, alpha);
}

// Soft round sprite: 1 at the center, 0 at the edge (uv in [-1, 1]^2), smooth at both ends.
float spriteFalloff(vec2 uv) {
    float r2 = dot(uv, uv);
    float k = max(1.0 - r2, 0.0);
    return k * k;
}

// Eye-space distance along the view axis from a [0, 1] depth-buffer value.
float linearDepth(float depth, float nearZ, float farZ) {
    float ndc = 2.0 * depth - 1.0;
    return 2.0 * nearZ * farZ / (farZ + nearZ - ndc * (farZ - nearZ));
}
