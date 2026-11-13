#version 410 core

in vec3 vColor;

out vec4 fragColor;

void main() {
    // Soft round sprite: (1 - r^2)^2 falloff, drawn with additive blending.
    vec2 d = gl_PointCoord * 2.0 - 1.0;
    float w = clamp(1.0 - dot(d, d), 0.0, 1.0);
    fragColor = vec4(vColor * w * w, 1.0);
}
