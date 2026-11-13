// Shared lighting helpers. Include common/sky.glsl first (for the SkyBlock sun direction and color).

#define SUN_SET_FADE 0.02    // sun light fades out while the sun direction's y goes from +this to -this
#define AMBIENT_SKY_LIFT 0.3 // the sky ambient is looked up this much above a normal's horizontal direction
#define PI 3.14159265358979323846
#define SKY_ROUGH_SAMPLES 6
#define SKY_ROUGH_GOLDEN 2.399963229728653 // Vogel spiral angle (radians)

// Schlick's Fresnel approximation.
float fresnelSchlick(float f0, float cosTheta) {
    return f0 + (1.0 - f0) * pow(1.0 - clamp(cosTheta, 0.0, 1.0), 5.0);
}

// Water body Fresnel: slightly steeper than classic Schlick so near/mid water stays dark navy until
// true grazing (photo / ocean_before). Kept softer than pow 6.5 so swell faces do not form sharp
// dark "puddle" patches against warm sky reflections.
float fresnelWater(float f0, float cosTheta) {
    float c = clamp(cosTheta, 0.0, 1.0);
    return f0 + (1.0 - f0) * pow(1.0 - c, 5.0);
}

// Roughness-aware Fresnel: high σ² averages the lobe so grazing water does not become a hard white band.
// Keep the flatten mild so mid-distance water still shows the dark navy body instead of a muddy sky wash.
float fresnelSchlickRough(float f0, float cosTheta, float sigma2) {
    float flatten = clamp(1.8 * max(sigma2, 0.0), 0.0, 0.4);
    float c = mix(clamp(cosTheta, 0.0, 1.0), 1.0, flatten);
    return fresnelWater(f0, c);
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
    // Cap roughness for the sun path so far/mid water still shows a glitter column (high σ² would
    // otherwise dilute the lobe into an invisible haze). Near water keeps a lower floor so
    // unresolved σ² does not wash into a viscous sheen — crisp glints come from real normals.
    float sigma2Sun = min(max(sigma2, 0.0), 0.014);
    float alpha2 = max(2.0 * sigma2Sun, 1e-4);
    vec3 l = uSunDir.xyz;
    vec3 h = normalize(v + l);
    float nh = max(dot(n, h), 0.0);
    float nl = max(dot(n, l), 0.0);
    float nh2 = nh * nh;
    float denom = nh2 * (alpha2 - 1.0) + 1.0;
    float D = alpha2 / (PI * denom * denom);
    D = min(D, 1.0 / (PI * alpha2));
    float F = fresnelSchlickRough(f0, max(dot(v, h), 0.0), sigma2Sun);
    // Soft secondary lobe: far glitter body only. Near water (higher v.y) uses GGX from
    // real ripple normals — no flat gold wash.
    float alpha2Path = clamp(alpha2, 0.0035, 0.018);
    float wide = glow / (PI * max(9.0 * alpha2Path, 1e-3)) *
                 exp(-((1.0 - nh2) / max(nh2, 1e-4)) / max(9.0 * alpha2Path, 1e-3));
    // v.y ≈ 0.02 at the horizon, ≈ 0.2–0.4 on near water from the ~3 m camera.
    float nearDown = smoothstep(0.055, 0.26, v.y);
    wide *= mix(1.0, 0.08, nearDown);

    // Anisotropic soft path under the sun on the mean plane: mid/far column only.
    vec3 rFlat = reflect(-v, vec3(0.0, 1.0, 0.0));
    float sunHit = max(dot(normalize(rFlat), l), 0.0);
    vec2 sunXZ = length(l.xz) > 1e-4 ? normalize(l.xz) : vec2(0.0, -1.0);
    vec2 rXZ = length(rFlat.xz) > 1e-4 ? normalize(rFlat.xz) : sunXZ;
    float az = 1.0 - clamp(dot(rXZ, sunXZ), 0.0, 1.0);
    float path = pow(sunHit, 5.0) * exp(-az * az / max(0.0012 + 2.5 * sigma2Sun, 1e-4));
    path *= 0.50 + 0.50 * smoothstep(0.10, 0.95, max(n.y, 0.0));
    path *= glow * 0.95;
    path *= mix(1.0, 0.0, nearDown); // fully off on near water
    float faceSun = pow(max(dot(n, h), 0.0), 2.0);
    path *= mix(0.25, 1.0, faceSun);

    return uSunColor.rgb * ((intensity * D + wide + path) * F * max(nl, 0.10)) * sunVisibility();
}

// Sky reflection averaged over a cone of radius ~ skyRoughScale * √σ² (Vogel disk of skyBase
// samples around one centered skyColor). Kills the hard orange contour lines of a perfect mirror
// without washing mid-distance water into a muddy warm average of the horizon band.
// `seed` (e.g. fract of screen pos) rotates the disk so the fixed Vogel pattern cannot tile into a
// visible checker / waffle in the orange reflection.
vec3 skyColorRough(vec3 r0, float discScale, float sigma2, float skyRoughScale, float seed) {
    vec3 r = normalize(vec3(r0.x, abs(r0.y), r0.z));
    float sigma = sqrt(max(sigma2, 0.0));
    // Small minimum cone: enough to soften the thin bright horizon band, not enough to tint the
    // whole sea mauve (the old defaults used skyRoughScale≈22 with σ≈0.1 → cone > 2 rad).
    float cone = max(skyRoughScale * sigma, 0.028);
    float w = clamp(cone * 1.15, 0.0, 1.0);
    vec3 up = abs(r.y) < 0.95 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 t = normalize(cross(up, r));
    vec3 b = cross(r, t);

    // Lift so near/mid water mirrors cooler upper sky; warm horizon only when r is grazing.
    float lift = 0.14 * clamp(r.y * 2.0, 0.0, 1.0) + 0.04;
    vec3 rLift = normalize(vec3(r.x, max(r.y, 0.0) + lift * (1.0 - 0.7 * w), r.z));
    vec3 sharp = skyColor(rLift, discScale * (1.0 - 0.8 * w));
    vec3 coolNear = mix(skyBase(normalize(vec3(r.x, max(r.y, 0.15), r.z))), sharp, 0.65);
    // Continuous blend into the Vogel average — a hard `w < 0.08` cut made sharp dark/warm
    // cell edges (post-fix dark blob patches) wherever σ crossed the threshold.
    float diskAmt = smoothstep(0.04, 0.16, w);
    vec3 col = coolNear;
    if (diskAmt > 0.02) {
        float rot = seed * 6.2831853;
        float cr = cos(rot);
        float sr = sin(rot);
        vec3 sum = sharp;
        for (int i = 0; i < SKY_ROUGH_SAMPLES; ++i) {
            float fi = float(i) + 0.5;
            float rad = cone * sqrt(fi / float(SKY_ROUGH_SAMPLES));
            float ang = fi * SKY_ROUGH_GOLDEN;
            float ca = cos(ang);
            float sa = sin(ang);
            vec2 disk = vec2(cr * ca - sr * sa, sr * ca + cr * sa) * rad;
            vec3 d = normalize(rLift + t * disk.x + b * disk.y);
            d.y = abs(d.y);
            sum += skyBase(d);
        }
        vec3 avg = sum / float(SKY_ROUGH_SAMPLES + 1);
        // Mild pull toward a lifted (cooler) sky — only at high roughness (far water).
        vec3 horiz = skyBase(normalize(vec3(r.x, 0.03, r.z)));
        vec3 lifted = skyBase(normalize(vec3(r.x, max(r.y, 0.0) + 0.3 * cone + 0.18, r.z)));
        vec3 soft = mix(horiz, lifted, 0.7);
        vec3 rough = mix(avg, soft, 0.12 * w + 0.28 * w * w);
        col = mix(coolNear, rough, diskAmt);
    }
    // Upward reflections: cool and darken so near water stays navy, not muddy mauve.
    float upAmt = clamp(r.y * 1.8, 0.0, 1.0);
    vec3 coolUp = skyBase(normalize(vec3(r.x, 0.55, r.z))) * vec3(0.55, 0.65, 0.85);
    return mix(col, mix(col, coolUp, 0.55), upAmt * (1.0 - 0.5 * w));
}


// Lambert sun light on a surface with normal n.
vec3 sunDiffuse(vec3 n) { return uSunColor.rgb * max(dot(n, uSunDir.xyz), 0.0) * sunVisibility(); }

// Hemisphere ambient: the sky in the direction the surface faces (slightly raised), blended toward
// the ground (water) color for surfaces that face down.
vec3 hemisphereAmbient(vec3 n, vec3 ground) {
    vec3 skyDir = normalize(vec3(n.x, max(n.y, 0.0) + AMBIENT_SKY_LIFT, n.z));
    return mix(ground, skyBase(skyDir), 0.5 + 0.5 * n.y);
}
