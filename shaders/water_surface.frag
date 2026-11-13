#version 410 core

// M2 debug check: paired with water.vert and a top-down orthographic projection whose pixel
// center is a query point, so the output is the rendered mesh's interpolated position there.
in vec3 vWorldPos;
in vec2 vRest;

out vec4 fragColor; // xyz: world position of the mesh at the pixel center, w: 1 = covered

void main() {
    fragColor = vec4(vWorldPos, 1.0);
}
