#version 410 core

#include "common/noise.glsl"
#include "common/sky.glsl"
#include "common/lighting.glsl"
#include "common/water_shade.glsl"

in vec2 vNdc;

uniform mat4 uInvProj;
uniform mat4 uInvView;
uniform int uFarWaterInSky; // 1: below-horizon rays match far-ocean color (safety net for gaps)

out vec4 fragColor;

void main() {
    vec4 viewRay = uInvProj * vec4(vNdc, 1.0, 1.0);
    vec3 dir = normalize(mat3(uInvView) * (viewRay.xyz / viewRay.w));

    // Soften the geometric horizon in the sky itself: blend the last degree toward the horizon
    // fog color so the sea/sky join stays hazy like the photo (no razor-bright 1 px edge).
    // Computed for every pixel: skyColor takes derivatives, so it must not sit in a divergent branch.
    vec3 sky = skyColor(dir, 1.0);
    float el = skyElevation(dir);
    float haze = 1.0 - smoothstep(0.0, 0.06, el);
    sky = mix(sky, skyFogColor(dir), 0.55 * haze);

    // Below the geometric horizon: approximate the far-water fill so any residual gap already
    // looks like ocean. The far-water ring (far_water.frag) does the real Gerstner shading for
    // uncovered pixels.
    if (uFarWaterInSky == 1 && dir.y < 0.0 && uCameraPos.y > 1e-3) {
        float down = clamp(-dir.y, 0.0, 1.0);
        float f = fresnelSchlickRough(uF0, down, 0.05);
        // Wider soft join so a 1-pixel bright horizon line cannot appear where sky meets sea.
        float horizonPull = 1.0 - smoothstep(0.0, 0.14, down);
        float w = max(f, 0.5 * horizonPull + 0.12);
        sky = mix(uDeepColor, skyFogColor(dir), clamp(w, 0.0, 1.0));
    }
    fragColor = vec4(sky, 1.0);
}
