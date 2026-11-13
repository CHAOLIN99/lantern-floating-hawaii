// Shared lighting helpers. Include common/sky.glsl first (for the SkyBlock sun direction and color).

#define SUN_SET_FADE 0.02    // sun light fades out while the sun direction's y goes from +this to -this
#define AMBIENT_SKY_LIFT 0.3 // the sky ambient is looked up this much above a normal's horizontal direction
#define PI 3.14159265358979323846
#define SKY_ROUGH_SAMPLES 8
#define SKY_ROUGH_GOLDEN 2.399963229728653 // Vogel spiral angle (radians)

// Schlick's Fresnel approximation.
float fresnelSchlick(float f0, float cosTheta) {
    return f0 + (1.0 - f0) * pow(1.0 - clamp(cosTheta, 0.0, 1.0), 5.0);
}

// Roughness-aware Fresnel: high σ² averages the lobe so grazing water does not become a hard white band.
float fresnelSchlickRough(float f0, float cosTheta, float sigma2) {
    float flatten = clamp(6.0 * max(sigma2, 0.0), 0.0, 0.85);
    return fresnelSchlick(f0, mix(clamp(cosTheta, 0.0, 1.0), 1.0, flatten));
}

// 1 while the sun is above the horizon, fading to 0 as it sets.
float sunVisibility() { return smoothstep(-SUN_SET_FADE, SUN_SET_FADE, uSunDir.y); }

// Sun specular: a sharp Blinn-Phong highlight plus a wide glow, weighted by Fresnel.
// spec = (sharp intensity, sharp power, glow intensity, glow power).
vec3 sunSpecular(vec3 n, vec3 v, float f0, vec4 spec) {
    vec3 l = uSunDir.xyz;
    vec3 h = normalize(v + l);
    float nh = max(dot(n, h), 0.0);
    float lobes = spec.x * pow(nh, spec.y) + spec.z * pow(nh, spec.w);
    return uSunColor.rgb * lobes * fresnelSchlick(f0, dot(v, h)) * sunVisibility();
}

// GGX (Trowbridge–Reitz) sun glitter from slope variance σ². α² ≈ 2 σ² (isotropic Bruneton map).
// `intensity` scales the lobe; `glow` adds a broader secondary path so the glitter stays visible.
// Peak of D is clamped by α² so a single-pixel facet cannot produce a frame-flickering sparkle
// (specular AA; callers should also raise σ² via applySpecularAa from water_shade.glsl).
vec3 sunSpecularGGX(vec3 n, vec3 v, float f0, float sigma2, float intensity, float glow) {
    float alpha2 = max(2.0 * max(sigma2, 0.0), 1e-4);
    vec3 l = uSunDir.xyz;
    vec3 h = normalize(v + l);
    float nh = max(dot(n, h), 0.0);
    float nl = max(dot(n, l), 0.0);
    float nh2 = nh * nh;
    float denom = nh2 * (alpha2 - 1.0) + 1.0;
    float D = alpha2 / (PI * denom * denom);
    // Cap the specular peak energy density at ~1/(π α²) so unresolved normals cannot explode.
    D = min(D, 1.0 / (PI * alpha2));
    float F = fresnelSchlickRough(f0, max(dot(v, h), 0.0), sigma2);
    // Soft secondary lobe: wider than the GGX peak, carries the glitter-path body.
    float wide = glow / (PI * max(8.0 * alpha2, 1e-3)) * exp(-((1.0 - nh2) / max(nh2, 1e-4)) / max(16.0 * alpha2, 1e-3));
    return uSunColor.rgb * ((intensity * D + wide) * F * nl) * sunVisibility();
}

// Sky reflection averaged over a cone of radius ~ skyRoughScale * √σ² (Vogel disk of skyBase
// samples around one centered skyColor). Kills the hard orange contour lines of a perfect mirror.
vec3 skyColorRough(vec3 r0, float discScale, float sigma2, float skyRoughScale) {
    vec3 r = normalize(vec3(r0.x, abs(r0.y), r0.z));
    float sigma = sqrt(max(sigma2, 0.0));
    // Minimum cone so even near, fully-resolved waves cannot mirror the sky's thin bright band
    // as a hard edge (the main source of the contour-line look).
    float cone = max(skyRoughScale * sigma, 0.12);
    float w = clamp(cone * 0.85, 0.0, 1.0);
    vec3 up = abs(r.y) < 0.95 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 t = normalize(cross(up, r));
    vec3 b = cross(r, t);

    // Fade the mirrored sun disc with roughness; the cone average carries the soft glitter path.
    vec3 sum = skyColor(r, discScale * (1.0 - 0.95 * w));
    for (int i = 0; i < SKY_ROUGH_SAMPLES; ++i) {
        float fi = float(i) + 0.5;
        float rad = cone * sqrt(fi / float(SKY_ROUGH_SAMPLES));
        float ang = fi * SKY_ROUGH_GOLDEN;
        vec3 d = normalize(r + (t * cos(ang) + b * sin(ang)) * rad);
        d.y = abs(d.y);
        sum += skyBase(d);
    }
    vec3 avg = sum / float(SKY_ROUGH_SAMPLES + 1);
    // Pull rough water toward the horizon sky so facets stop picking only the thin bright band.
    vec3 horiz = skyBase(normalize(vec3(r.x, 0.0, r.z)));
    vec3 lifted = skyBase(normalize(vec3(r.x, max(r.y, 0.0) + 0.35 * cone, r.z)));
    vec3 soft = mix(horiz, lifted, 0.45);
    return mix(avg, soft, 0.35 * w + 0.45 * w * w);
}

// Lambert sun light on a surface with normal n.
vec3 sunDiffuse(vec3 n) { return uSunColor.rgb * max(dot(n, uSunDir.xyz), 0.0) * sunVisibility(); }

// Hemisphere ambient: the sky in the direction the surface faces (slightly raised), blended toward
// the ground (water) color for surfaces that face down.
vec3 hemisphereAmbient(vec3 n, vec3 ground) {
    vec3 skyDir = normalize(vec3(n.x, max(n.y, 0.0) + AMBIENT_SKY_LIFT, n.z));
    return mix(ground, skyBase(skyDir), 0.5 + 0.5 * n.y);
}
