// Shared ocean shading for the Gerstner mesh and the far-water fullscreen pass.
// Include common/sky.glsl and common/lighting.glsl first. Look only — no CPU twin.
// Far-ocean ray helpers live in far_water.frag (they need common/waves.glsl).

uniform vec3 uDeepColor;
uniform float uF0;
uniform float uFogDensity;
uniform float uReflectionSunScale;
uniform vec4 uSunSpec;     // x: GGX intensity, z: soft glitter glow
uniform vec4 uSlopeVar;    // base, filtered scale, distance (/m), skyRoughScale
uniform vec4 uHorizonFog;  // x strength [0..1], y angle (rad), z mesh-edge fade start, w unused
uniform vec3 uCameraPos;

// Build σ² and shade an ocean sample (normals + roughness). `filteredSigma2` is
// gerstnerNormalVariance(...).w; `detailSigma2` is any faded detail variance.
vec3 shadeOceanSurface(vec3 worldPos, vec3 n, float filteredSigma2, float detailSigma2, float discScale) {
    vec3 toEye = uCameraPos - worldPos;
    float dist = length(toEye);
    vec3 v = toEye / max(dist, 1e-4);

    float sigma2 = max(uSlopeVar.x + uSlopeVar.y * filteredSigma2 + detailSigma2 + uSlopeVar.z * dist, 0.0);
    sigma2 = min(sigma2, 0.12);

    float fresnel = fresnelSchlickRough(uF0, max(dot(n, v), 0.0), sigma2);
    vec3 r = reflect(-v, n);
    r.y = abs(r.y);
    vec3 sky = skyColorRough(normalize(r), discScale, sigma2, uSlopeVar.w);

    vec3 color = mix(uDeepColor, sky, fresnel) +
                 sunSpecularGGX(n, v, uF0, sigma2, uSunSpec.x, uSunSpec.z);

    // Aerial perspective: exponential fog plus a horizon blend over the last few degrees so the
    // sea melts into the sky's horizon color (fog color is already that azimuth's horizon sky).
    // viewDir.y → 0 at the geometric horizon; more negative when looking steeply down.
    vec3 viewDir = -v; // eye → surface
    float fog = 1.0 - exp(-uFogDensity * dist);
    float ang = max(uHorizonFog.y, 1e-4);
    float horizonMix = smoothstep(-ang, 0.0, viewDir.y) * clamp(uHorizonFog.x, 0.0, 1.0);
    fog = clamp(max(fog, horizonMix), 0.0, 1.0);
    return mix(color, skyFogColor(viewDir), fog);
}
