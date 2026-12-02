#version 410 core

// Far-water pass: shades the y = 0 plane beyond (or through the faded edge of) the finite
// Gerstner mesh, so the ocean reaches the geometric horizon. Vertex stage: far_water.vert, a ring
// from just inside the mesh edge to the horizon, so only those pixels run this shader.

#include "common/noise.glsl"
#include "common/sky.glsl"
#include "common/lighting.glsl"
#include "common/waves.glsl"
#include "common/water_shade.glsl"

uniform mat4 uInvProj;
uniform mat4 uInvView;
uniform vec2 uInvViewport; // 1 / viewport size in pixels

out vec4 fragColor;

void main() {
    vec2 ndc = gl_FragCoord.xy * uInvViewport * 2.0 - 1.0;
    vec4 viewRay = uInvProj * vec4(ndc, 1.0, 1.0);
    vec3 dir = normalize(mat3(uInvView) * (viewRay.xyz / viewRay.w));

    // Derivatives before discard: neighbors straddling the horizon would otherwise break fwidth /
    // dFdx (and that hung the Metal GL driver).
    float tDeriv = abs(uCameraPos.y) / max(abs(dir.y), 1e-5);
    vec3 derivPos = uCameraPos + dir * tDeriv;
    derivPos.y = 0.0;
    float footprint = max(length(dFdx(derivPos.xz)), length(dFdy(derivPos.xz)));
    vec4 nvDeriv = gerstnerNormalVariance(derivPos.xz, max(footprint, 0.0), 0.0);
    float aaExtra = specularAaExtra(nvDeriv.xyz);

    // The ring ends on the horizon, but a ray that grazes it can still miss the plane: such rays
    // are shaded anyway and discarded at the end, so every derivative below (sky lookups inside
    // shadeOceanSurface) runs in uniform control flow. The rasterized ring depth is the plane's.
    bool hits = dir.y < -1e-5;
    float t = -uCameraPos.y / min(dir.y, -1e-5);
    hits = hits && t > 0.0;

    vec3 worldPos = uCameraPos + dir * abs(t);
    worldPos.y = 0.0;

    vec4 nv = gerstnerNormalVariance(worldPos.xz, max(footprint, 0.0), 0.0);
    float dist = length(uCameraPos - worldPos);
    // Smooth far roughness ramp — avoid a step that reads as horizontal bands near the horizon.
    float detailSigma2 = min(1.2 * smoothstep(100.0, 320.0, dist), 0.06);
    fragColor = vec4(shadeOceanSurface(worldPos, nv.xyz, nv.w, detailSigma2, aaExtra, uReflectionSunScale), 1.0);
    if (!hits) discard;
}
