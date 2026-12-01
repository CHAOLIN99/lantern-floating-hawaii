#version 410 core

#include "common/noise.glsl"
#include "common/sky.glsl"
#include "common/lighting.glsl"
#include "common/lantern.glsl"
#include "common/lights.glsl"

in vec3 vWorldPos;
flat in vec3 vOwnLight;
flat in vec3 vFlame;
flat in float vSize;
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
uniform float uCandleBase;   // top of the float / bottom of the wax
uniform float uCandleRadius; // wax half-width (lantern sizes)
uniform vec3 uCandleColor;  // HDR candle light (color * glow) transmitted through the paper
uniform float uGlowRadius;
uniform float uPaperAlpha;
uniform float uPaperAlphaNearFlame; // thinner paper near the wick so the flame shows through
uniform float uFlameWindow;         // lantern sizes: radius of the near-flame paper window
uniform float uFlameSpotBoost;      // extra emissive at the wick (local glow spot)
uniform float uFlameBloom;          // near paper: glow where the view ray passes the flame
uniform float uPaperAlbedo;
uniform float uFibre;
uniform float uTextChance;
uniform vec3 uFloatColor;
uniform vec3 uFrameColor;
uniform vec3 uCordColor;
uniform vec3 uBlossomColor;
uniform vec3 uLeafColor;
uniform vec3 uCandleWaxColor;
uniform float uAmbient;
uniform float uSunDiffuse;
uniform float uCandleOnWood;
uniform float uWoodGrain;    // +- albedo along the float's grain
uniform float uWetDarkening; // albedo multiplier below the waterline
uniform float uWaterline;    // lantern-local height of the waterline on the float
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
    vec2 cloudUV = vUV * PAPER_CLOUD_FREQ + seed * PAPER_FIBRE_SEED_OFFSET;
    vec2 cloudWidth = fwidth(cloudUV);
    vec2 grainUV = woodGrainCoord(vLocalPos, seed);
    vec2 grainWidth = fwidth(grainUV);

    // Passes that write depth fade in and out with an ordered dither, so a nearly invisible lantern
    // doesn't hide what is behind it.
    if (uDitherFade == 1 && fade < bayer4x4(gl_FragCoord.xy)) discard;

    vec3 n = normalize(vNormal);
    vec3 light = hemisphereAmbient(n, uGroundColor) * uAmbient + sunDiffuse(n) * uSunDiffuse +
                 lanternLightsDiffuse(vWorldPos, n, vOwnLight) * uLightsOnLanterns;
    float heat = candleFalloff(vLocalPos, uCandleHeight, uGlowRadius);
    vec3 candle = vTintGlow.rgb * uCandleColor * (vTintGlow.w * fade) * heat;

    vec3 color;
    float alpha;
    int material = int(vPart.x + 0.5);
    if (material == LANTERN_MAT_PAPER) {
        float cloud = fbm2(cloudUV, max(cloudWidth.x, cloudWidth.y));
        float fibre = (1.0 + uFibre * (2.0 * fibreNoise - 1.0)) * (1.0 + PAPER_CLOUD * (2.0 * cloud - 1.0));
        float fold = paperFold(vUV);
        float ink = paperInk(vUV, seed, vPart.y, uTextChance) * inkResolved;
        bool inner = dot(vLocalNormal.xz, vLocalPos.xz) < 0.0; // faces the candle
        // Local window around the wick: thinner paper + brighter glow spot (not a full-panel wash).
        vec3 toWick = vLocalPos - vec3(0.0, uCandleHeight, 0.0);
        toWick.y *= PAPER_GLOW_VERTICAL_SCALE;
        float nearFlame = 1.0 - smoothstep(0.0, max(uFlameWindow, 1e-4), length(toWick));
        float spot = nearFlame * nearFlame;
        // Dim + thin the paper over the wax's projection on the panel (UV), so the dark candle
        // reads through instead of being washed out by transmitted glow. Panel UV y is 0 at the
        // float and 1 at the top rail; the wax fills the bottom-center of that map.
        float bodyH = max(uCandleHeight - uCandleBase, 1e-4);
        float waxV1 = bodyH / LANTERN_BODY_HEIGHT;
        // Widen past the geometric radius: perspective shifts the wax projection on the near panel.
        float waxU = 1.0 - smoothstep(uCandleRadius * 1.1, uCandleRadius * 3.0, abs(vUV.x - 0.5));
        float waxV = smoothstep(-0.02, 0.0, vUV.y) * (1.0 - smoothstep(waxV1 * 0.7, waxV1 + 0.08, vUV.y));
        float waxSilhouette = waxU * waxV;
        vec3 emissive = candle * fibre * mix(1.0, INK_TRANSMISSION, ink) * (inner ? PAPER_INNER_BOOST : 1.0) *
                        (1.0 + uFlameSpotBoost * spot) * mix(1.0, 0.05, waxSilhouette) *
                        mix(vec3(1.0), PAPER_FOLD_TINT * PAPER_FOLD_TRANSMISSION, fold) *
                        mix(PAPER_COOL_TRANSMISSION, PAPER_HOT_TRANSMISSION,
                            smoothstep(PAPER_HEAT_START, PAPER_HEAT_END, heat));
        vec3 diffuse = vTintGlow.rgb * uPaperAlbedo * mix(1.0, INK_ALBEDO, ink) * light;
        if (!inner) {
            // The flame behind a near wall lights the paper around where it appears: light scattered
            // through the fibres, brightest where the view ray passes closest to the flame.
            vec3 toFrag = normalize(vWorldPos - uCameraPos);
            vec3 toFlame = vFlame - uCameraPos;
            float miss = length(toFlame - toFrag * dot(toFlame, toFrag)) / vSize;
            emissive += vTintGlow.rgb * uCandleColor * (vTintGlow.w * fade) * uFlameBloom * PAPER_HOT_TRANSMISSION *
                        flameBloom(miss);
        }
        if (inner) emissive += vTintGlow.rgb * uCandleColor * (vTintGlow.w * fade) * INTERIOR_FILL * fibre;
        color = diffuse + emissive;
        float paperA = mix(uPaperAlpha, uPaperAlphaNearFlame, max(nearFlame, waxSilhouette));
        paperA = mix(paperA, PAPER_FOLD_ALPHA, fold);
        alpha = paperA * (uDitherFade == 1 ? 1.0 : fade);
    } else {
        vec3 albedo = material == LANTERN_MAT_FLOAT    ? uFloatColor
                      : material == LANTERN_MAT_CANDLE ? uCandleWaxColor
                      : material == LANTERN_MAT_CORD   ? uCordColor * cordPlies(vUV, uvWidth.x)
                      : material == LANTERN_MAT_BLOSSOM ? uBlossomColor
                      : material == LANTERN_MAT_LEAF    ? uLeafColor
                                                        : uFrameColor;
        if (material == LANTERN_MAT_BLOSSOM || material == LANTERN_MAT_LEAF) {
            albedo *= 1.0 + FLOWER_VARIATION * (2.0 * vPart.y - 1.0);
        }
        if (material == LANTERN_MAT_FLOAT) {
            vec2 warp = vec2(0.0, WOOD_WARP * valueNoise2(vLocalPos.xz * WOOD_WARP_FREQ + seed));
            float grain = fbm2(grainUV + warp, max(grainWidth.x, grainWidth.y));
            albedo *= 1.0 + uWoodGrain * (2.0 * grain - 1.0);
            float top = woodTopness(normalize(vLocalNormal).y); // blends across the rounded edge
            albedo *= mix(WOOD_SIDE_SHADE, 1.0, top);
            float wet = 1.0 - smoothstep(uWaterline - WOOD_WET_BAND, uWaterline + WOOD_WET_BAND, vLocalPos.y);
            albedo *= mix(1.0, uWetDarkening, wet * (1.0 - top));
        }
        vec3 toCandle = normalize(vec3(0.0, uCandleHeight, 0.0) - vLocalPos);
        float candleCos = max(dot(normalize(vLocalNormal), toCandle), 0.0);
        // The wax body stays mostly dark so it reads as a candle under the flame; a little top light
        // keeps it from disappearing into the float.
        float waxLit = material == LANTERN_MAT_CANDLE ? 0.35 : 1.0;
        // Light the glowing paper walls throw on the board and the cord outside them.
        float outside = max(max(abs(vLocalPos.x), abs(vLocalPos.z)) - 0.5 * LANTERN_BODY_WIDTH, 0.0);
        vec3 paperGlow = vTintGlow.rgb * uCandleColor * (vTintGlow.w * fade) * exp(-outside / WOOD_PAPER_BOUNCE_DIST);
        vec3 bounce = vec3(0.0);
        if (material == LANTERN_MAT_FLOAT) {
            bounce = paperGlow * WOOD_PAPER_BOUNCE * woodTopness(normalize(vLocalNormal).y);
        } else if (material == LANTERN_MAT_FRAME || material == LANTERN_MAT_CANDLE) {
            bounce = paperGlow * INTERIOR_FILL;
        } else if (material == LANTERN_MAT_CORD || material == LANTERN_MAT_BLOSSOM || material == LANTERN_MAT_LEAF) {
            // Wrapped: the side facing the paper sees it fully, the far side not at all.
            vec2 toBody = -normalize(vLocalPos.xz);
            bounce = paperGlow * CORD_PAPER_BOUNCE * (0.5 + 0.5 * dot(normalize(vLocalNormal.xz + 1e-5), toBody));
        }
        color = albedo * (light + candle * candleCos * uCandleOnWood * waxLit + bounce * uCandleOnWood);
        alpha = 1.0;
    }

    vec3 toFrag = vWorldPos - uCameraPos;
    float dist = length(toFrag);
    float fog = 1.0 - exp(-uFogDensity * dist);
    fragColor = vec4(mix(color, skyFogColor(toFrag / dist), fog), alpha);
}
