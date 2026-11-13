#version 410 core

// Block average of the ripple height for the CPU copy (sim::RippleHeights): output texel (i, j) is
// the mean of the uBlock x uBlock field texels it covers.
uniform sampler2D uState; // RG32F, R = height
uniform int uBlock;

out vec4 fragColor;

void main() {
    ivec2 base = ivec2(gl_FragCoord.xy) * uBlock;
    float sum = 0.0;
    for (int j = 0; j < uBlock; ++j) {
        for (int i = 0; i < uBlock; ++i) sum += texelFetch(uState, base + ivec2(i, j), 0).r;
    }
    fragColor = vec4(sum / float(uBlock * uBlock), 0.0, 0.0, 1.0);
}
