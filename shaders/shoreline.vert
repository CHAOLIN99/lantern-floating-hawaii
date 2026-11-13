#version 410 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in float aCrest; // 0 at the ridge base, 1 on the crest

uniform mat4 uViewProj;
uniform vec4 uClipPlane; // world-space clip plane (used by the mirrored reflection pass)

out vec3 vWorldPos;
out float vCrest;

void main() {
    vWorldPos = aPos;
    vCrest = aCrest;
    gl_ClipDistance[0] = dot(uClipPlane, vec4(aPos, 1.0));
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
