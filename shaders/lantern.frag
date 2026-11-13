#version 410 core

#include "common/noise.glsl"
#include "common/sky.glsl"
#include "common/lighting.glsl"
#include "common/lantern.glsl"
#include "common/lights.glsl"

in vec3 vWorldPos;
flat in vec3 vOwnLight;
in vec3 vNormal;
in vec3 vLocalPos;
in vec3 vLocalNormal;
in vec2 vUV;
flat in vec2 vPart;
flat in vec4 vTintGlow;
flat in vec2 vFadeSeed; // x: fade (presence), y: random value

uniform vec3 uCameraPos;
uniform float uFogDensity;
uniform vec3 uGroundColor;  // hemisphere ambient from below (the water)
uniform int uDitherFade;    // 1: fade by ordered dither (passes that write depth), 0: fade through alpha
uniform float uCandleHeight; // lantern-local
uniform vec3 uCandleColor;  // HDR candle light (color * glow) transmitted through the paper
uniform float uGlowRadius;
uniform float uPaperAlpha;
uniform float uPaperAlbedo;
uniform float uFibre;
uniform float uTextChance;
uniform vec3 uFloatColor;
uniform vec3 uFrameColor;
uniform float uAmbient;
uniform float uSunDiffuse;
uniform float uCandleOnWood;
uniform float uLightsOnLanterns; // diffuse from the neighbouring lanterns' point lights

out vec4 fragColor;

void main() {
    float fade = vFadeSeed.x;
    float seed = vFadeSeed.y;

    // Derivatives first, in uniform control flow.
    vec2 fibreUV = vUV * PAPER_FIBRE_FREQ + seed * PAPER_FIBRE_SEED_OFFSET;
    vec2 fibreWidth = fwidth(fibreUV);
    float fibreNoise = fbm2(fibreUV, max(fibreWidth.x, fibreWidth.y));
    vec2 uvWidth = fwidth(vUV);
    float inkResolved = 1.0 - smoothstep(INK_AA_START, INK_AA_END, max(uvWidth.x, uvWidth.y));

    // Passes that write depth fade in and out with an ordered dither, so a nearly invisible lantern
    // doesn't hide what is behind it.
    if (uDitherFade == 1 && fade < bayer4x4(gl_FragCoord.xy)) discard;

    vec3 n = normalize(vNormal);
    vec3 light = hemisphereAmbient(n, uGroundColor) * uAmbient + sunDiffuse(n) * uSunDiffuse +
                 lanternLightsDiffuse(vWorldPos, n, vOwnLight) * uLightsOnLanterns;
    vec3 candle = vTintGlow.rgb * uCandleColor * (vTintGlow.w * fade) *
                  candleFalloff(vLocalPos, uCandleHeight, uGlowRadius);

    vec3 color;
    float alpha;
    int material = int(vPart.x + 0.5);
    if (material == LANTERN_MAT_PAPER) {
        float fibre = 1.0 + uFibre * (2.0 * fibreNoise - 1.0);
        float ink = paperInk(vUV, seed, vPart.y, uTextChance) * inkResolved;
        bool inner = dot(vLocalNormal.xz, vLocalPos.xz) < 0.0; // faces the candle
        vec3 emissive = candle * fibre * mix(1.0, INK_TRANSMISSION, ink) * (inner ? PAPER_INNER_BOOST : 1.0);
        vec3 diffuse = vTintGlow.rgb * uPaperAlbedo * mix(1.0, INK_ALBEDO, ink) * light;
        color = diffuse + emissive;
        alpha = uPaperAlpha * (uDitherFade == 1 ? 1.0 : fade);
    } else {
        vec3 albedo = material == LANTERN_MAT_FLOAT ? uFloatColor : uFrameColor;
        vec3 toCandle = normalize(vec3(0.0, uCandleHeight, 0.0) - vLocalPos);
        float candleCos = max(dot(normalize(vLocalNormal), toCandle), 0.0);
        color = albedo * (light + candle * candleCos * uCandleOnWood);
        alpha = 1.0;
    }

    vec3 toFrag = vWorldPos - uCameraPos;
    float dist = length(toFrag);
    float fog = 1.0 - exp(-uFogDensity * dist);
    fragColor = vec4(mix(color, skyFogColor(toFrag / dist), fog), alpha);
}
