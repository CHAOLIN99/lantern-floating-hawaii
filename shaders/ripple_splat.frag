#version 410 core

// Gaussian bump (or dip, for a negative amount) added to the ripple field (§5.3 splats).
in vec2 vLocal;
in float vAmount;

out vec4 fragColor;

void main() {
    fragColor = vec4(vAmount * exp(-0.5 * dot(vLocal, vLocal)), 0.0, 0.0, 1.0);
}
