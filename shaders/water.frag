#version 410 core

#include "common/noise.glsl"
#include "common/sky.glsl"
#include "common/lighting.glsl"
#include "common/lights.glsl"
#include "common/waves.glsl"
#include "common/ripple.glsl"

in vec3 vWorldPos;
in vec2 vRest;

uniform vec3 uCameraPos;
uniform float uTime;
uniform vec3 uDeepColor;   // refraction color of deep water
uniform float uF0;         // Schlick Fresnel reflectance at normal incidence
uniform float uFogDensity; // 1/m
uniform float uReflectionSunScale;
uniform vec4 uSunSpec;     // x: GGX intensity, y: unused, z: soft glitter glow, w: unused

// Slope variance → rough reflections (Bruneton). xyz: base, filtered-wave scale, distance (/m);
// w: skyRoughScale. uReflectMip.x: planar textureLod scale.
uniform vec4 uSlopeVar;
uniform vec4 uReflectMip;

// Planar reflection (premultiplied rgb, coverage in alpha) of the objects above the water, rendered
// with the mirrored camera. Uncovered texels show the analytic sky reflection instead.
uniform sampler2D uReflection;
uniform int uReflectionEnabled;
uniform vec2 uInvViewport;   // 1 / framebuffer size
uniform vec2 uViewRightXZ;   // camera right and forward projected onto the water plane (unit)
uniform vec2 uViewForwardXZ;
uniform vec2 uReflectDistort; // screen-uv offset per unit of normal tilt: x across the view, y along it
uniform vec2 uReflectWeight;  // x: strength of reflected objects, y: lower bound of their Fresnel weight

uniform vec2 uLightSpec; // x: point-light specular strength, y: Blinn-Phong exponent

// Tileable detail-normal slopes (RG), scrolled at three scales. Look only.
uniform sampler2D uDetailNormal;
uniform int uDetailEnabled;
uniform vec4 uDetailScales; // xyz: UV scales (1/m), w: strength
uniform vec4 uDetailSpeeds; // xyz: scroll speeds (m/s along each layer direction)
uniform vec4 uDetailAngles; // xyz: scroll azimuths (rad)
uniform vec4 uDetailFade;   // x/y: distance fade start/end (m), z: variance scale, w: baked ½|s|² (~1)

out vec4 fragColor;

vec2 detailLayerSlope(float scale, float speed, float angle, float t) {
    vec2 dir = vec2(sin(angle), -cos(angle));
    // scale = cycles per meter. The baked RG map is normalized to unit slope variance per tile;
    // strength (applied by the caller) sets world-space slope weight so spatial frequency alone
    // changes with scale — not amplitude (avoids 2–3× sparkle on the finest layer).
    vec2 uv = vWorldPos.xz * scale + dir * (speed * scale * t);
    return texture(uDetailNormal, uv).rg;
}

void main() {
    vec3 toEye = uCameraPos - vWorldPos;
    float dist = length(toEye);
    vec3 v = toEye / dist;

    // Analytic normal + filtered slope variance at this pixel's rest position. Distant waves stay in
    // the shading (they are only faded out of the geometry); waves smaller than the pixel contribute
    // their slope variance to σ² instead of vanishing. Ripple slopes are added on top.
    vec2 fw = fwidth(vRest);
    float footprint = max(fw.x, fw.y);
    vec4 nv = gerstnerNormalVariance(vRest, footprint, 0.0);
    vec3 n = nv.xyz;
    {
        float cell = max(uRippleField.z, 1e-4);
        float aa = 1.0 - smoothstep(RIPPLE_AA_START, RIPPLE_AA_END,
                                    max(fwidth(vWorldPos.x), fwidth(vWorldPos.z)) / cell);
        vec2 rg = rippleGradient(vWorldPos.xz) * aa;
        n = normalize(n - vec3(rg.x, 0.0, rg.y));
    }

    // Detail normals: three scrolling layers, faded with distance and with pixel footprint. Lost
    // slope energy is folded into σ² (Bruneton), matching filtered Gerstner waves above.
    float detailSigma2 = 0.0;
    if (uDetailEnabled == 1) {
        float distKeep = 1.0 - smoothstep(uDetailFade.x, uDetailFade.y, dist);
        float strength = uDetailScales.w;
        vec2 slope = vec2(0.0);
        float layerVar = uDetailFade.w; // baked map normalized so mean ½|s|² ≈ 1
        for (int i = 0; i < 3; ++i) {
            float scale = uDetailScales[i];
            float speed = uDetailSpeeds[i];
            float angle = uDetailAngles[i];
            // Fade a layer once its tile cells shrink below ~2–4 pixels.
            float cellsPerPixel = footprint * scale;
            float footKeep = 1.0 - smoothstep(0.25, 0.55, cellsPerPixel);
            float keep = distKeep * footKeep;
            vec2 s = detailLayerSlope(scale, speed, angle, uTime) * strength;
            slope += s * keep;
            detailSigma2 += 0.5 * layerVar * strength * strength * (1.0 - keep);
        }
        n = normalize(n - vec3(slope.x, 0.0, slope.y));
        detailSigma2 *= uDetailFade.z;
    }

    // σ² = wind floor + filtered Gerstner + faded detail + distance term.
    float sigma2 = max(uSlopeVar.x + uSlopeVar.y * nv.w + detailSigma2 + uSlopeVar.z * dist, 0.0);
    sigma2 = min(sigma2, 0.12);

    float fresnel = fresnelSchlickRough(uF0, dot(n, v), sigma2);
    vec3 r = reflect(-v, n);
    r.y = abs(r.y); // facets that reflect downward at grazing angles see the sky's mirror image
    vec3 sky = skyColorRough(normalize(r), uReflectionSunScale, sigma2, uSlopeVar.w);
    vec3 objects = vec3(0.0);
    if (uReflectionEnabled == 1) {
        // A facet tilted along the view moves its reflection up or down the screen, one tilted
        // across it sideways; the larger vertical factor stretches lights into vertical streaks.
        // Mip level grows with √σ² and distance so far streaks soften.
        vec2 tilt = vec2(dot(n.xz, uViewRightXZ), dot(n.xz, uViewForwardXZ));
        vec2 uv = gl_FragCoord.xy * uInvViewport + tilt * uReflectDistort;
        float mip = uReflectMip.x * sqrt(sigma2);
        vec4 planar = textureLod(uReflection, clamp(uv, 0.0, 1.0), mip);
        sky *= 1.0 - clamp(planar.a, 0.0, 1.0);
        objects = planar.rgb * (uReflectWeight.x * max(fresnel, uReflectWeight.y));
    }

    vec3 color = mix(uDeepColor, sky, fresnel) + objects +
                 sunSpecularGGX(n, v, uF0, sigma2, uSunSpec.x, uSunSpec.z) +
                 lanternLightsSpecular(vWorldPos, n, v, uLightSpec.y, uF0) * uLightSpec.x;

    float fog = 1.0 - exp(-uFogDensity * dist);
    fragColor = vec4(mix(color, skyFogColor(-v), fog), 1.0);
}
