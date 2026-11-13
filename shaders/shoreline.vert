#version 410 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in float aCrest; // 0 at the ridge base, 1 on the crest

uniform mat4 uViewProj;

out vec3 vWorldPos;
out float vCrest;

void main() {
    vWorldPos = aPos;
    vCrest = aCrest;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
