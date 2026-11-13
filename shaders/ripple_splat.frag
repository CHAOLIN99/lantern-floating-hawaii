#version 410 core

// Gaussian velocity impulse for the iWave ripple field (ocean realism Step 6).
// Peak amount is δv in m/s (negative = downward). The step shader adds amount·Δt to height.
in vec2 vLocal;
in float vAmount;

out vec4 fragColor;

void main() {
    fragColor = vec4(vAmount * exp(-0.5 * dot(vLocal, vLocal)), 0.0, 0.0, 1.0);
}
