#version 410 core

#include "common/waves.glsl"
#include "common/ripple.glsl"

// Camera-centered water grid: the vertex offset is added to the snapped grid center, then
// displaced by the Gerstner waves (the same function the CPU uses for buoyancy) and lifted by the
// ripple field where it is visible.
layout(location = 0) in vec2 aOffset; // m, relative to the grid center

uniform mat4 uViewProj;
uniform vec2 uCenter; // world XZ of the grid center, snapped to the inner cell size

out vec3 vWorldPos;
out vec2 vRest; // undisplaced XZ, used for per-pixel analytic normals

void main() {
    vec2 x0 = uCenter + aOffset;
    vec3 p = gerstnerDisplace(x0);
    p.y += rippleHeight(p.xz);
    vRest = x0;
    vWorldPos = p;
    gl_Position = uViewProj * vec4(p, 1.0);
}
