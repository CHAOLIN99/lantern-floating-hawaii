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

uniform sampler2DArray uDetailNormal;
uniform int uDetailEnabled;
uniform vec4 uDetailScales;
uniform vec4 uDetailAngles;
uniform vec4 uDetailFade;
uniform vec2 uDetailLoop; // x: period (s), y: layer count

uniform vec2 uCenter;
uniform float uWaterHalfSize;

out vec4 fragColor;

// Sample the looping dispersive slope field in a rotated UV frame. Time selects neighbouring
// array layers (quantized Tessendorf animation); there is no rigid UV scroll — the pattern
// evolves because each wavelength runs at its own ω = √(gk).
vec2 detailLayerSlope(float scale, float angle, float t) {
    float c = cos(angle);
    float s = sin(angle);
    vec2 p = vWorldPos.xz * scale;
    vec2 uv = vec2(c * p.x - s * p.y, s * p.x + c * p.y);

    float period = max(uDetailLoop.x, 1e-3);
    float layers = max(uDetailLoop.y, 2.0);
    float phase = fract(t / period) * layers;
    float layer0 = floor(phase);
    float layer1 = mod(layer0 + 1.0, layers);
    float frac = fract(phase);

    // Implicit derivatives: layer index is uniform across a pixel quad, so mip follows UV.
    // (textureGrad on 2D arrays has been unreliable on Apple's GL.)
    vec2 a = texture(uDetailNormal, vec3(uv, layer0)).rg;
    vec2 b = texture(uDetailNormal, vec3(uv, layer1)).rg;
    vec2 local = mix(a, b, frac);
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

    // Look-only micro-ripples with deep-water dispersion ω = √(g k). Directions stay near the
    // wind (+Z travel); no full-strength reverse wave. Faded variance feeds σ² when unresolved.
    float microSigma2 = 0.0;
    {
        float microKeep = 1.0 - smoothstep(0.05, 0.28, footprint);
        microKeep *= 1.0 - smoothstep(40.0, 130.0, dist);
        vec2 ms = vec2(0.0);
        // h = A sin(k·x − ωt) → slope = A k cos(...) · D; ω = √(9.81 k).
        // Eight short waves, mostly down-wind; weak cross terms only.
        vec2 d0 = normalize(vec2(0.92, 0.25));
        vec2 d1 = normalize(vec2(-0.20, 0.98));
        vec2 d2 = normalize(vec2(0.70, -0.71));
        vec2 d3 = normalize(vec2(-0.55, 0.84));
        vec2 d4 = normalize(vec2(0.40, 0.92));
        vec2 d5 = normalize(vec2(-0.88, 0.47));
        vec2 d6 = normalize(vec2(0.15, -0.99));
        vec2 d7 = normalize(vec2(0.98, -0.20));
        float k0 = 6.8, k1 = 10.6, k2 = 16.2, k3 = 23.0;
        float k4 = 31.0, k5 = 42.0, k6 = 12.4, k7 = 19.5;
        float p0 = dot(vWorldPos.xz, d0) * k0 - uTime * sqrt(9.81 * k0);
        float p1 = dot(vWorldPos.xz, d1) * k1 - uTime * sqrt(9.81 * k1);
        float p2 = dot(vWorldPos.xz, d2) * k2 - uTime * sqrt(9.81 * k2);
        float p3 = dot(vWorldPos.xz, d3) * k3 - uTime * sqrt(9.81 * k3);
        float p4 = dot(vWorldPos.xz, d4) * k4 - uTime * sqrt(9.81 * k4);
        float p5 = dot(vWorldPos.xz, d5) * k5 - uTime * sqrt(9.81 * k5);
        float p6 = dot(vWorldPos.xz, d6) * k6 - uTime * sqrt(9.81 * k6);
        float p7 = dot(vWorldPos.xz, d7) * k7 - uTime * sqrt(9.81 * k7);
        ms += d0 * (0.072 * cos(p0));
        ms += d1 * (0.058 * cos(p1));
        ms += d2 * (0.022 * cos(p2)); // weaker cross / upwind
        ms += d3 * (0.040 * cos(p3));
        ms += d4 * (0.034 * cos(p4));
        ms += d5 * (0.016 * cos(p5));
        ms += d6 * (0.018 * cos(p6));
        ms += d7 * (0.048 * cos(p7));
        n = normalize(n - vec3(ms.x, 0.0, ms.y) * microKeep);
        microSigma2 = 0.5 * dot(ms, ms) * (1.0 - microKeep);
    }

    float detailSigma2 = 0.0;
    if (uDetailEnabled == 1) {
        float distKeep = 1.0 - smoothstep(uDetailFade.x, uDetailFade.y, dist);
        // Keep detail strong on near water so ripples make crisp glints (not a viscous blur).
        float nearKeep = smoothstep(0.4, 2.5, dist);
        float strength = uDetailScales.w * nearKeep;
        vec2 slope = vec2(0.0);
        float layerVar = uDetailFade.w;
        // Two non-integer scales with different rotations (third scale kept for UI but optional).
        int layerCount = uDetailScales.z > 1e-4 ? 3 : 2;
        for (int i = 0; i < 3; ++i) {
            if (i >= layerCount) break;
            float scale = uDetailScales[i];
            if (scale < 1e-5) continue;
            float angle = uDetailAngles[i];
            float cellsPerPixel = footprint * scale;
            // Fade earlier so coarse outer-ring triangles never show a blocky texel grid.
            float footKeep = 1.0 - smoothstep(0.12, 0.35, cellsPerPixel);
            float keep = distKeep * footKeep;
            vec2 s = detailLayerSlope(scale, angle, uTime) * strength;
            slope += s * keep;
            detailSigma2 += 0.5 * layerVar * strength * strength * (1.0 - keep);
        }
        n = normalize(n - vec3(slope.x, 0.0, slope.y));
        detailSigma2 *= uDetailFade.z;
    }

    // Slope variance from unresolved real waves only — keep the constant floor tiny so near
    // water shows crisp moving glints instead of a viscous blurred sheen.
    float sigma2 =
        max(uSlopeVar.x + uSlopeVar.y * nv.w + detailSigma2 + rippleSigma2 + microSigma2 + uSlopeVar.z * dist, 0.0);
    sigma2 = applySpecularAa(n, min(sigma2, 0.12));

    // Blend geometric Fresnel toward the flat-water Fresnel so a swell face cannot paint a hard
    // dark/orange silhouette seam across the frame (near/far cliff).
    float Fgeom = fresnelSchlickRough(uF0, max(dot(n, v), 0.0), sigma2);
    float Fflat = fresnelSchlickRough(uF0, max(v.y, 0.0), sigma2);
    // Heavy flat bias: large Gerstner faces must not paint dark/warm "puddle" cells.
    float fresnel = mix(Fgeom, Fflat, 0.93);
    float lookDown = smoothstep(0.14, 0.65, v.y);
    fresnel *= mix(1.0, 0.34, lookDown);
    float distWarm = smoothstep(180.0, 650.0, dist) * 0.12;
    fresnel = clamp(fresnel + distWarm * (1.0 - fresnel), 0.0, 1.0);
    vec3 r = reflect(-v, n);
    r.y = abs(r.y);
    float skySeed = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    vec3 sky = skyColorRough(normalize(r), uReflectionSunScale, sigma2, uSlopeVar.w, skySeed);
    // Mid-distance sky reflection was too hot (flat orange band / seam). Keep near cool and let
    // horizon fog restore the warm join at true distance.
    float skyDim = mix(0.58, 1.0, smoothstep(200.0, 750.0, dist));
    sky *= mix(skyDim, 1.0, lookDown * 0.30);
    // Near water: the analytic sun halo in the sky reflection paints a diagonal gold smear.
    // Glitter there should come from GGX on ripple normals, not a smooth sky disc wash.
    float sunAlign = max(dot(normalize(r), uSunDir.xyz), 0.0);
    float nearSunWash = pow(sunAlign, 5.0) * smoothstep(0.04, 0.30, v.y);
    sky *= 1.0 - 0.85 * nearSunWash;
    vec3 objects = vec3(0.0);
    if (uReflectionEnabled == 1) {
        // Anisotropic planar reflection: dense jittered taps along screen Y so the blur is smooth
        // (no ghost rows of city lights). Extent is capped to ~1.5–3 lantern heights so streaks
        // stay anchored under their lanterns instead of running to the screen bottom.
        vec2 tilt = vec2(dot(n.xz, uViewRightXZ), dot(n.xz, uViewForwardXZ));
        // Cap tilt so large swell slopes cannot yank the sample far from the lantern anchor.
        tilt = clamp(tilt, vec2(-1.2), vec2(1.2));
        vec2 uv = gl_FragCoord.xy * uInvViewport + tilt * uReflectDistort;
        float sigma = sqrt(sigma2);
        float mipAcross = uReflectMip.x * sigma * 0.45;
        // Far / rough water: lean on mips so shore-light rows never resolve as discrete taps.
        float mipAlong = mipAcross + 0.7 + 2.2 * sigma + smoothstep(40.0, 180.0, dist) * 1.2;
        float aniso = max(uReflectMip.y, 0.0);
        // Hard cap streak half-length in screen UV (~1.5–3 lantern heights). Do NOT grow with
        // near-camera 1/dist — that let bottom-of-frame water pull mid-frame lanterns downward.
        float streakHalf = 0.012 * (aniso / 4.0);
        streakHalf *= mix(1.15, 0.70, smoothstep(8.0, 60.0, dist));
        streakHalf = clamp(streakHalf * (1.0 + 0.35 * sigma), 0.004, 0.016);
        float weight = uReflectWeight.x * max(fresnel, uReflectWeight.y);
        weight *= 1.0 / (1.0 + 0.8 * sigma2);

        // Interleaved gradient noise: per-pixel tap jitter + slight axis rotation.
        float ign = skySeed;
        float rot = (ign * 2.0 - 1.0) * 0.55;
        vec2 axis = vec2(sin(rot) * 0.22, cos(rot));

        const int kTaps = 6;
        vec4 center = textureLod(uReflection, clamp(uv, 0.0, 1.0), mipAcross);
        vec3 sum = center.rgb * 1.15;
        float wSum = 1.15;
        for (int i = 1; i <= kTaps; ++i) {
            float t = (float(i) - 0.35 + ign * 0.7) / float(kTaps);
            float o = t * streakHalf;
            float wt = exp(-5.0 * t * t);
            vec2 d = axis * o;
            // Tiny sideways jitter decorrelates horizontal ghost rows of point lights.
            d.x += (ign - 0.5) * 0.0015 * float(i);
            vec4 a = textureLod(uReflection, clamp(uv + d, 0.0, 1.0), mipAlong);
            vec4 b = textureLod(uReflection, clamp(uv - d, 0.0, 1.0), mipAlong);
            sum += (a.rgb + b.rgb) * wt;
            wSum += 2.0 * wt;
        }
        // Normalize for a smooth blur, then boost so peak brightness stays photo-like.
        objects = (sum / max(wSum, 1e-3)) * weight * mix(1.5, 2.4, clamp(center.a, 0.0, 1.0));
        sky *= 1.0 - clamp(center.a, 0.0, 1.0);
    }

    vec3 deep = oceanDeepColor(v, dist);
    vec3 color = mix(deep, sky, fresnel) + objects + crestSubsurface(n, v, vWorldPos.y) * (1.0 - fresnel) +
                 sunSpecularGGX(n, v, uF0, sigma2, uSunSpec.x, uSunSpec.z) +
                 lanternLightsSpecular(vWorldPos, n, v, uLightSpec.y, uF0, sigma2) * uLightSpec.x;

    vec3 viewDir = -v;
    float fog = 1.0 - exp(-uFogDensity * dist);
    float ang = max(uHorizonFog.y, 1e-4);
    // Wider, softer horizon join kills thin horizontal contour bands near the geometric horizon.
    float horizonMix = smoothstep(-ang * 1.5, ang * 0.55, viewDir.y) * clamp(uHorizonFog.x, 0.0, 1.0);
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
