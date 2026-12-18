#version 410 core

// Far-water ring: the y = 0 plane from just inside the Gerstner grid's edge out to the horizon.
// Inner vertices (w = 1) lie on a square kMeshEdgeMargin inside the grid edge; outer vertices
// (w = 0) are the points at infinity in the same diagonal directions, so the ring ends exactly on
// the horizon and never covers the sky or the mesh interior. The draw enables depth clamping so
// the far plane doesn't clip it; a browser without depth clamp (NO_DEPTH_CLAMP, set by
// gfx::adaptShaderSource) puts those vertices on the far plane instead.

layout(location = 0) in vec3 aCorner; // xy: corner direction in xz (+-1), z: 1 inner, 0 at infinity

uniform mat4 uViewProj;
uniform vec2 uCenter;         // world XZ of the Gerstner grid center
uniform float uWaterHalfSize; // half-size (m) of the square Gerstner grid

// Inside the grid by more than this (m), the displaced mesh is known to cover the pixel.
const float kMeshEdgeMargin = 50.0;

void main() {
    vec2 xz = aCorner.z > 0.5 ? uCenter + aCorner.xy * (uWaterHalfSize - kMeshEdgeMargin) : aCorner.xy;
    gl_Position = uViewProj * vec4(xz.x, 0.0, xz.y, aCorner.z);
#ifdef NO_DEPTH_CLAMP
    gl_Position.z = min(gl_Position.z, gl_Position.w);
#endif
}
