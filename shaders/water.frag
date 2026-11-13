#version 410 core

#include "common/noise.glsl"
#include "common/sky.glsl"
#include "common/lighting.glsl"
#include "common/lights.glsl"
#include "common/waves.glsl"
#include "common/ripple.glsl"
#include "common/water_shade.glsl"

in vec3 vWorldPos;
in vec2 vRest;

uniform float uTime;

uniform sampler2D uReflection;
uniform int uReflectionEnabled;
uniform vec2 uInvViewport;
uniform vec2 uViewRightXZ;
uniform vec2 uViewForwardXZ;
uniform vec2 uReflectDistort;
uniform vec2 uReflectWeight;
uniform vec4 uReflectMip; // x: across mip scale, y: aniso vertical stretch, zw unused

uniform vec2 uLightSpec;

uniform sampler2D uDetailNormal;
uniform int uDetailEnabled;
uniform vec4 uDetailScales;
uniform vec4 uDetailSpeeds;
uniform vec4 uDetailAngles;
uniform vec4 uDetailFade;

uniform vec2 uCenter;
uniform float uWaterHalfSize;

out vec4 fragColor;

// Sample the baked slope map in a rotated UV frame, then rotate the slope back to world XZ.
// Rotating each layer independently stops the 256² tile from lining up into a grid.
// textureGrad uses the rotated footprints so mip/aniso pick correctly on coarse outer rings.
vec2 detailLayerSlope(float scale, float speed, float angle, float t) {
    float c = cos(angle);
    float s = sin(angle);
    vec2 p = vWorldPos.xz * scale;
    vec2 uv = vec2(c * p.x - s * p.y, s * p.x + c * p.y);
    uv += vec2(sin(angle), -cos(angle)) * (speed * scale * t);
    vec2 dPdx = dFdx(vWorldPos.xz) * scale;
    vec2 dPdy = dFdy(vWorldPos.xz) * scale;
    vec2 duvdx = vec2(c * dPdx.x - s * dPdx.y, s * dPdx.x + c * dPdx.y);
    vec2 duvdy = vec2(c * dPdy.x - s * dPdy.y, s * dPdy.x + c * dPdy.y);
    vec2 local = textureGrad(uDetailNormal, uv, duvdx, duvdy).rg;
    return vec2(c * local.x + s * local.y, -s * local.x + c * local.y);
}

void main() {
    vec3 toEye = uCameraPos - vWorldPos;
    float dist = length(toEye);
    vec3 v = toEye / dist;

    vec2 fw = fwidth(vRest);
    float footprint = max(fw.x, fw.y);
    vec4 nv = gerstnerNormalVariance(vRest, footprint, 0.0);
    vec3 n = nv.xyz;
    float rippleSigma2 = 0.0;
    {
        float cell = max(uRippleField.z, 1e-4);
        float aa = 1.0 - smoothstep(RIPPLE_AA_START, RIPPLE_AA_END,
                                    max(fwidth(vWorldPos.x), fwidth(vWorldPos.z)) / cell);
        vec2 rgFull = rippleGradient(vWorldPos.xz);
        vec2 rg = rgFull * aa;
        n = normalize(n - vec3(rg.x, 0.0, rg.y));
        // Lost ripple slope detail becomes BRDF roughness (Bruneton / Step 1 σ² path).
        float lost = 1.0 - aa;
        rippleSigma2 = 0.5 * dot(rgFull, rgFull) * lost;
    }

    float detailSigma2 = 0.0;
    if (uDetailEnabled == 1) {
        float distKeep = 1.0 - smoothstep(uDetailFade.x, uDetailFade.y, dist);
        // Soft near-camera falloff so the largest waves dominate close up (photo look).
        float nearKeep = smoothstep(1.5, 8.0, dist);
        float strength = uDetailScales.w * nearKeep;
        vec2 slope = vec2(0.0);
        float layerVar = uDetailFade.w;
        for (int i = 0; i < 3; ++i) {
            float scale = uDetailScales[i];
            float speed = uDetailSpeeds[i];
            float angle = uDetailAngles[i];
            float cellsPerPixel = footprint * scale;
            // Fade earlier so coarse outer-ring triangles never show a blocky texel grid.
            float footKeep = 1.0 - smoothstep(0.12, 0.35, cellsPerPixel);
            float keep = distKeep * footKeep;
            vec2 s = detailLayerSlope(scale, speed, angle, uTime) * strength;
            slope += s * keep;
            detailSigma2 += 0.5 * layerVar * strength * strength * (1.0 - keep);
        }
        n = normalize(n - vec3(slope.x, 0.0, slope.y));
        detailSigma2 *= uDetailFade.z;
    }

    float sigma2 = max(uSlopeVar.x + uSlopeVar.y * nv.w + detailSigma2 + rippleSigma2 + uSlopeVar.z * dist, 0.0);
    sigma2 = applySpecularAa(n, min(sigma2, 0.12));

    // Blend geometric Fresnel toward the flat-water Fresnel so a swell face cannot paint a hard
    // dark/orange silhouette seam across the frame (near/far cliff).
    float Fgeom = fresnelSchlickRough(uF0, max(dot(n, v), 0.0), sigma2);
    float Fflat = fresnelSchlickRough(uF0, max(v.y, 0.0), sigma2);
    float fresnel = mix(Fgeom, Fflat, 0.55);
    // Looking down at near water: keep troughs dark navy like the photo / ocean_before.
    float lookDown = smoothstep(0.04, 0.42, v.y);
    fresnel *= mix(1.0, 0.06, lookDown);
    float distWarm = smoothstep(150.0, 550.0, dist) * 0.15;
    fresnel = clamp(fresnel + distWarm * (1.0 - fresnel), 0.0, 1.0);
    vec3 r = reflect(-v, n);
    r.y = abs(r.y);
    float skySeed = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453);
    vec3 sky = skyColorRough(normalize(r), uReflectionSunScale, sigma2, uSlopeVar.w, skySeed);
    // Mid-distance sky reflection was too hot (flat orange band / seam). Keep near cool and let
    // horizon fog restore the warm join at true distance.
    float skyDim = mix(0.62, 1.0, smoothstep(180.0, 700.0, dist));
    sky *= mix(skyDim, 1.0, lookDown * 0.35);
    vec3 objects = vec3(0.0);
    if (uReflectionEnabled == 1) {
        // Anisotropic planar reflection: sharp across the streak, long soft smear along screen Y
        // (toward the camera under the reference shot) so every lantern keeps a bright vertical trail.
        vec2 tilt = vec2(dot(n.xz, uViewRightXZ), dot(n.xz, uViewForwardXZ));
        vec2 uv = gl_FragCoord.xy * uInvViewport + tilt * uReflectDistort;
        float sigma = sqrt(sigma2);
        float mipAcross = uReflectMip.x * sigma * 0.2;
        float stepY = max(uReflectMip.y, 0.0) * 0.011;
        float weight = uReflectWeight.x * max(fresnel, uReflectWeight.y);
        // Roughness stretches the streak; it must not dim it away.
        weight *= 1.0 / (1.0 + 0.8 * sigma2);

        vec4 center = textureLod(uReflection, clamp(uv, 0.0, 1.0), mipAcross);
        vec3 sum = center.rgb;
        float aSum = center.a;
        // Additive vertical taps lengthen the streak without averaging the peak away.
        for (int i = 1; i <= 4; ++i) {
            float t = float(i);
            float wt = 0.55 / t;
            vec2 o = vec2(0.0, t * stepY);
            vec4 a = textureLod(uReflection, clamp(uv + o, 0.0, 1.0), mipAcross);
            vec4 b = textureLod(uReflection, clamp(uv - o, 0.0, 1.0), mipAcross);
            sum += (a.rgb + b.rgb) * wt;
            aSum += (a.a + b.a) * wt * 0.5;
        }
        objects = sum * weight;
        sky *= 1.0 - clamp(center.a, 0.0, 1.0);
    }

    vec3 deep = oceanDeepColor(v, dist);
    vec3 color = mix(deep, sky, fresnel) + objects + crestSubsurface(n, v, vWorldPos.y) * (1.0 - fresnel) +
                 sunSpecularGGX(n, v, uF0, sigma2, uSunSpec.x, uSunSpec.z) +
                 lanternLightsSpecular(vWorldPos, n, v, uLightSpec.y, uF0, sigma2) * uLightSpec.x;

    vec3 viewDir = -v;
    float fog = 1.0 - exp(-uFogDensity * dist);
    float ang = max(uHorizonFog.y, 1e-4);
    float horizonMix = smoothstep(-ang, ang * 0.2, viewDir.y) * clamp(uHorizonFog.x, 0.0, 1.0);
    fog = clamp(max(fog, horizonMix), 0.0, 1.0);
    vec3 fogSky = skyFogColor(viewDir);
    vec3 fogLift = skyBase(normalize(vec3(viewDir.x, 0.12, viewDir.z)));
    vec3 fogCol = mix(fogSky, fogLift, 0.4) * 0.72;
    color = mix(color, fogCol, fog);

    // Wide radial blend into the flat far-water shade so the displaced outer ring never leaves a
    // hard color/brightness step (and so mid-distance shading stays continuous while the camera moves).
    float halfSize = max(uWaterHalfSize, 1.0);
    float radial = length(vRest - uCenter) / halfSize;
    float edgeStart = clamp(uHorizonFog.z, 0.35, 0.99);
    float edgeFade = smoothstep(edgeStart, 1.0, radial);
    if (edgeFade > 0.0) {
        vec3 farPos = vec3(vRest.x, 0.0, vRest.y);
        float farFoot = max(fwidth(vRest.x), fwidth(vRest.y));
        vec4 farNv = gerstnerNormalVariance(vRest, farFoot, 0.0);
        float farDetail = min(1.5 * smoothstep(80.0, 220.0, length(uCameraPos - farPos)), 0.08);
        vec3 farColor = shadeOceanSurface(farPos, farNv.xyz, farNv.w, farDetail, specularAaExtra(farNv.xyz),
                                          uReflectionSunScale);
        color = mix(color, farColor, edgeFade);
    }

    fragColor = vec4(color, 1.0);
}
