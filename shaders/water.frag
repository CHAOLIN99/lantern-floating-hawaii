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
uniform vec4 uReflectMip;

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

vec2 detailLayerSlope(float scale, float speed, float angle, float t) {
    vec2 dir = vec2(sin(angle), -cos(angle));
    vec2 uv = vWorldPos.xz * scale + dir * (speed * scale * t);
    return texture(uDetailNormal, uv).rg;
}

void main() {
    vec3 toEye = uCameraPos - vWorldPos;
    float dist = length(toEye);
    vec3 v = toEye / dist;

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

    float detailSigma2 = 0.0;
    if (uDetailEnabled == 1) {
        float distKeep = 1.0 - smoothstep(uDetailFade.x, uDetailFade.y, dist);
        float strength = uDetailScales.w;
        vec2 slope = vec2(0.0);
        float layerVar = uDetailFade.w;
        for (int i = 0; i < 3; ++i) {
            float scale = uDetailScales[i];
            float speed = uDetailSpeeds[i];
            float angle = uDetailAngles[i];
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

    float sigma2 = max(uSlopeVar.x + uSlopeVar.y * nv.w + detailSigma2 + uSlopeVar.z * dist, 0.0);
    sigma2 = applySpecularAa(n, min(sigma2, 0.12));

    float fresnel = fresnelSchlickRough(uF0, dot(n, v), sigma2);
    vec3 r = reflect(-v, n);
    r.y = abs(r.y);
    vec3 sky = skyColorRough(normalize(r), uReflectionSunScale, sigma2, uSlopeVar.w);
    vec3 objects = vec3(0.0);
    if (uReflectionEnabled == 1) {
        vec2 tilt = vec2(dot(n.xz, uViewRightXZ), dot(n.xz, uViewForwardXZ));
        vec2 uv = gl_FragCoord.xy * uInvViewport + tilt * uReflectDistort;
        float mip = uReflectMip.x * sqrt(sigma2);
        vec4 planar = textureLod(uReflection, clamp(uv, 0.0, 1.0), mip);
        sky *= 1.0 - clamp(planar.a, 0.0, 1.0);
        objects = planar.rgb * (uReflectWeight.x * max(fresnel, uReflectWeight.y));
    }

    vec3 deep = oceanDeepColor(v, dist);
    vec3 color = mix(deep, sky, fresnel) + objects + crestSubsurface(n, v, vWorldPos.y) * (1.0 - fresnel) +
                 sunSpecularGGX(n, v, uF0, sigma2, uSunSpec.x, uSunSpec.z) +
                 lanternLightsSpecular(vWorldPos, n, v, uLightSpec.y, uF0, sigma2) * uLightSpec.x;

    vec3 viewDir = -v;
    float fog = 1.0 - exp(-uFogDensity * dist);
    float ang = max(uHorizonFog.y, 1e-4);
    float horizonMix = smoothstep(-ang, 0.0, viewDir.y) * clamp(uHorizonFog.x, 0.0, 1.0);
    fog = clamp(max(fog, horizonMix), 0.0, 1.0);
    color = mix(color, skyFogColor(viewDir), fog);

    float halfSize = max(uWaterHalfSize, 1.0);
    float radial = length(vRest - uCenter) / halfSize;
    float edgeStart = clamp(uHorizonFog.z, 0.5, 0.99);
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
