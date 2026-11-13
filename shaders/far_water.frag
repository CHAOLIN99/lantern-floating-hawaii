#version 410 core

// Fullscreen far-water pass: fills pixels whose view ray hits y = 0 beyond (or through the
// faded edge of) the finite Gerstner mesh, so the ocean reaches the geometric horizon.
// Vertex stage: sky.vert (NDC + far-plane position; we overwrite depth per pixel).

#include "common/noise.glsl"
#include "common/sky.glsl"
#include "common/lighting.glsl"
#include "common/waves.glsl"
#include "common/water_shade.glsl"

in vec2 vNdc;

uniform mat4 uInvProj;
uniform mat4 uInvView;
uniform mat4 uViewProj;

out vec4 fragColor;

// Far ocean at a known y = 0 hit. `footprint` from fwidth before discard.
vec3 shadeFarOceanHit(vec3 worldPos, float footprint, float discScale) {
    worldPos.y = 0.0;
    vec4 nv = gerstnerNormalVariance(worldPos.xz, max(footprint, 0.0), 0.0);
    float dist = length(uCameraPos - worldPos);
    float detailSigma2 = min(1.5 * smoothstep(80.0, 220.0, dist), 0.08);
    return shadeOceanSurface(worldPos, nv.xyz, nv.w, detailSigma2, discScale);
}

void main() {
    vec4 viewRay = uInvProj * vec4(vNdc, 1.0, 1.0);
    vec3 dir = normalize(mat3(uInvView) * (viewRay.xyz / viewRay.w));

    // Derivatives before discard: neighbors straddling the horizon would otherwise break fwidth.
    float tDeriv = abs(uCameraPos.y) / max(abs(dir.y), 1e-5);
    vec3 derivPos = uCameraPos + dir * tDeriv;
    derivPos.y = 0.0;
    float footprint = max(length(dFdx(derivPos.xz)), length(dFdy(derivPos.xz)));

    if (dir.y >= -1e-5) discard;

    float t = -uCameraPos.y / dir.y;
    if (t <= 0.0) discard;

    vec3 worldPos = uCameraPos + dir * t;
    worldPos.y = 0.0;

    // Write the plane's depth so later geometry still depth-tests correctly, and so the mesh
    // (already drawn) wins where it covered the pixel.
    vec4 clip = uViewProj * vec4(worldPos, 1.0);
    gl_FragDepth = clip.z / clip.w * 0.5 + 0.5;

    fragColor = vec4(shadeFarOceanHit(worldPos, footprint, uReflectionSunScale), 1.0);
}
