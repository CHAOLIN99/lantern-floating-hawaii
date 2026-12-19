#version 410 core

// Instanced unit lantern (LanternRenderer): per-vertex mesh data plus a per-instance transform.
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec2 aPart;     // x: material id, y: paper panel index, or a flower piece's random value
layout(location = 4) in vec4 iModel0;   // model matrix columns (includes the uniform size scale)
layout(location = 5) in vec4 iModel1;
layout(location = 6) in vec4 iModel2;
layout(location = 7) in vec4 iModel3;
layout(location = 8) in vec4 iTintGlow; // rgb: paper tint, w: glow multiplier
layout(location = 9) in vec4 iMisc;     // x: fade, y: random value

uniform mat4 uViewProj;
uniform vec4 uClipPlane;    // world-space clip plane (used by the mirrored reflection pass)
uniform float uLightHeight; // lantern-local height of the lantern's own point light (LightManager)
uniform float uFlameHeight; // lantern-local height of the flame's bright middle

out vec3 vWorldPos;
flat out vec3 vOwnLight; // world position of this lantern's own point light, left out of its lighting
flat out vec3 vFlame;    // world position of the flame's bright middle
flat out float vSize;    // lantern size (the model's uniform scale)
out vec3 vNormal;
out vec3 vLocalPos;
out vec3 vLocalNormal;
out vec2 vUV;
flat out vec2 vPart;
flat out vec4 vTintGlow;
flat out vec2 vFadeSeed;

void main() {
    mat4 model = mat4(iModel0, iModel1, iModel2, iModel3);
    vec4 world = model * vec4(aPos, 1.0);
    vWorldPos = world.xyz;
    vOwnLight = (model * vec4(0.0, uLightHeight, 0.0, 1.0)).xyz;
    vFlame = (model * vec4(0.0, uFlameHeight, 0.0, 1.0)).xyz;
    vSize = length(model[0].xyz);
    gl_ClipDistance[0] = dot(uClipPlane, world);
    vNormal = mat3(model) * aNormal; // uniform scale: no inverse transpose needed
    vLocalPos = aPos;
    vLocalNormal = aNormal;
    vUV = aUV;
    vPart = aPart;
    vTintGlow = iTintGlow;
    vFadeSeed = iMisc.xy;
    gl_Position = uViewProj * world;
}
