#version 410 core

// Flat, camera-centered water plane at y = 0 (Gerstner displacement arrives in M2).
layout(location = 0) in vec2 aPos; // unit quad corner in [-1, 1]^2

uniform mat4 uViewProj;
uniform vec2 uCenter;   // world XZ of the plane center
uniform float uHalfSize;

out vec3 vWorldPos;

void main() {
    vec3 p = vec3(uCenter.x + aPos.x * uHalfSize, 0.0, uCenter.y + aPos.y * uHalfSize);
    vWorldPos = p;
    gl_Position = uViewProj * vec4(p, 1.0);
}
