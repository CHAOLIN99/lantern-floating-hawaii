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

    // Below the geometric horizon: approximate the far-water fill so any residual gap already
    // looks like ocean. The fullscreen far-water pass does the real Gerstner shading for
    // uncovered pixels; this path must stay derivative-safe (no dFdx in divergent branches).
    if (uFarWaterInSky == 1 && dir.y < 0.0 && uCameraPos.y > 1e-3) {
        float down = clamp(-dir.y, 0.0, 1.0);
        float f = fresnelSchlickRough(uF0, down, 0.05);
        float horizonPull = 1.0 - smoothstep(0.0, 0.08, down);
        float w = max(f, 0.55 * horizonPull + 0.15);
        fragColor = vec4(mix(uDeepColor, skyFogColor(dir), clamp(w, 0.0, 1.0)), 1.0);
        return;
    }

    fragColor = vec4(skyColor(dir, 1.0), 1.0);
}
