// Shared ocean shading for the Gerstner mesh and the far-water fullscreen pass.
// Include common/sky.glsl and common/lighting.glsl first. Look only — no CPU twin.
// Far-ocean ray helpers live in far_water.frag (they need common/waves.glsl).

uniform vec3 uDeepColor;
uniform float uF0;
uniform float uFogDensity;
uniform float uReflectionSunScale;
uniform vec2 uSunSpec;     // x: GGX intensity, y: soft glitter glow
uniform vec4 uSlopeVar;    // base, filtered scale, distance (/m), skyRoughScale
uniform vec4 uHorizonFog;  // x strength [0..1], y angle (rad), z mesh-edge fade start, w unused
uniform vec3 uCameraPos;

// Crest SSS, view-dependent deep color, specular AA.
uniform vec3 uSssColor;
uniform vec4 uSss;         // x strength, y backlit power, z crest power, w unused
uniform vec3 uDeepNadir;
uniform vec4 uDeepView;    // x nadir mix strength, y power, z fade distance (m), w unused
uniform vec2 uSpecAa;      // x scale for dFdx/dFdy(n)→σ², y max extra σ²

// Extra σ² from screen-space normal derivatives. Call only where neighbors are defined
// (never after a divergent discard — that hung the Metal GL driver).
float specularAaExtra(vec3 n) {
    vec3 dx = dFdx(n);
    vec3 dy = dFdy(n);
    float aa = 0.25 * (dot(dx, dx) + dot(dy, dy)) * max(uSpecAa.x, 0.0);
    return min(aa, max(uSpecAa.y, 0.0));
}

float applySpecularAa(vec3 n, float sigma2) {
    return min(sigma2 + specularAaExtra(n), 0.12);
}

// Deep water: lighter / greener when looking steeply down near the camera; darker toward the horizon.
vec3 oceanDeepColor(vec3 v, float dist) {
    float down = pow(clamp(v.y, 0.0, 1.0), max(uDeepView.y, 1e-3));
    float near = 1.0 - smoothstep(0.0, max(uDeepView.z, 1.0), dist);
    float w = clamp(uDeepView.x, 0.0, 1.0) * down * near;
    return mix(uDeepColor, uDeepNadir, w);
}

// Subsurface glow on thin backlit crests: warm/teal light through the wave face that points
// away from the camera while the view looks toward the sun. `crestHeight` (displaced y, ~0 mean)
// boosts taller crests on the Gerstner mesh; far-water passes 0.
vec3 crestSubsurface(vec3 n, vec3 v, float crestHeight) {
    float nv = max(dot(n, v), 0.0);
    float facingAway = pow(1.0 - nv, 1.25); // side facing away from the camera
    float towardSun = pow(max(dot(v, uSunDir.xyz), 0.0), max(uSss.y, 1e-3));
    float crest = pow(clamp(1.0 - n.y, 0.0, 1.0), max(uSss.z, 1e-3));
    // Wrap: sun bleeds onto the shadowed face of a swell (classic ocean SSS).
    float wrap = clamp((-dot(n, uSunDir.xyz) + 0.4) / 1.4, 0.0, 1.0);
    float heightBoost = 1.0 + 1.8 * smoothstep(-0.02, 0.10, crestHeight);
    float w = towardSun * (0.5 * facingAway + 0.5 * wrap) * max(crest, 0.18) * heightBoost;
    // Warm amber with a teal lean so lit crests read as thin water, not plastic orange.
    vec3 tint = mix(uSssColor, vec3(0.05, 0.16, 0.13), 0.4);
    return tint * (uSss.x * w * sunVisibility());
}

// Water Fresnel: geometric Fresnel blended heavily toward the flat-water value so large swell
// faces cannot paint hard dark/warm "puddle" cells, a look-down bias, and a slight warm lift with
// distance. `lookDown` (0..1, camera looking straight down) is also used by oceanSkyReflection.
float oceanFresnel(vec3 n, vec3 v, float sigma2, float dist, out float lookDown) {
    float Fgeom = fresnelSchlickRough(uF0, max(dot(n, v), 0.0), sigma2);
    float Fflat = fresnelSchlickRough(uF0, max(v.y, 0.0), sigma2);
    float fresnel = mix(Fgeom, Fflat, 0.93);
    lookDown = smoothstep(0.14, 0.65, v.y);
    fresnel *= mix(1.0, 0.34, lookDown);
    float distWarm = smoothstep(180.0, 650.0, dist) * 0.12;
    return clamp(fresnel + distWarm * (1.0 - fresnel), 0.0, 1.0);
}

// Per-pixel jitter in [0, 1) (interleaved gradient noise) for the rough-sky and streak taps.
float oceanPixelSeed() {
    return fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
}

// Rough sky reflection. The mid-distance reflection is kept cool so horizon fog restores the warm
// join at true distance, and the analytic sun halo is suppressed on near water, where glitter
// should come from GGX on real normals rather than a smooth gold smear.
vec3 oceanSkyReflection(vec3 n, vec3 v, float sigma2, float dist, float lookDown, float discScale, float seed) {
    vec3 r = reflect(-v, n);
    r.y = abs(r.y);
    vec3 sky = skyColorRough(normalize(r), discScale, sigma2, uSlopeVar.w, seed);
    float skyDim = mix(0.58, 1.0, smoothstep(200.0, 750.0, dist));
    sky *= mix(skyDim, 1.0, lookDown * 0.30);
    float sunAlign = max(dot(normalize(r), uSunDir.xyz), 0.0);
    float nearSunWash = pow(sunAlign, 5.0) * smoothstep(0.04, 0.30, v.y);
    return sky * (1.0 - 0.85 * nearSunWash);
}

// Aerial perspective: exponential fog plus a soft horizon blend so the sea melts into the sky.
// The fog color is a dimmed/lifted horizon (not the raw hot band) so mid-frame water stays dark
// navy instead of a flat orange sheet; the wide smoothstep avoids thin horizontal bands.
vec3 oceanFog(vec3 color, vec3 v, float dist) {
    vec3 viewDir = -v; // eye → surface
    float fog = 1.0 - exp(-uFogDensity * dist);
    float ang = max(uHorizonFog.y, 1e-4);
    float horizonMix = smoothstep(-ang * 1.5, ang * 0.55, viewDir.y) * clamp(uHorizonFog.x, 0.0, 1.0);
    fog = clamp(max(fog, horizonMix), 0.0, 1.0);
    vec3 fogSky = skyFogColor(viewDir);
    vec3 fogLift = skyBase(normalize(vec3(viewDir.x, 0.12, viewDir.z)));
    vec3 fogCol = mix(fogSky, fogLift, 0.4) * 0.72;
    return mix(color, fogCol, fog);
}

// Build σ² and shade an ocean sample (normals + roughness). `filteredSigma2` is
// gerstnerNormalVariance(...).w; `detailSigma2` is any faded detail variance.
// `aaExtra` is specularAaExtra(n) from a derivative-safe point (0 if unavailable).
vec3 shadeOceanSurface(vec3 worldPos, vec3 n, float filteredSigma2, float detailSigma2, float aaExtra,
                       float discScale) {
    vec3 toEye = uCameraPos - worldPos;
    float dist = length(toEye);
    vec3 v = toEye / max(dist, 1e-4);

    float sigma2 = max(uSlopeVar.x + uSlopeVar.y * filteredSigma2 + detailSigma2 + uSlopeVar.z * dist, 0.0);
    sigma2 = min(sigma2 + max(aaExtra, 0.0), 0.12);

    float lookDown;
    float fresnel = oceanFresnel(n, v, sigma2, dist, lookDown);
    vec3 sky = oceanSkyReflection(n, v, sigma2, dist, lookDown, discScale, oceanPixelSeed());

    vec3 deep = oceanDeepColor(v, dist);
    // SSS lives in the body (not the mirror), so weight by (1 − fresnel).
    vec3 color = mix(deep, sky, fresnel) + crestSubsurface(n, v, worldPos.y) * (1.0 - fresnel) +
                 sunSpecularGGX(n, v, uF0, sigma2, uSunSpec.x, uSunSpec.y);
    return oceanFog(color, v, dist);
}
