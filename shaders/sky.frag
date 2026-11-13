#version 410 core

#include "common/noise.glsl"
#include "common/sky.glsl"

in vec2 vNdc;

uniform mat4 uInvProj;
uniform mat4 uInvView;

out vec4 fragColor;

void main() {
    vec4 viewRay = uInvProj * vec4(vNdc, 1.0, 1.0);
    vec3 dir = normalize(mat3(uInvView) * (viewRay.xyz / viewRay.w));
    fragColor = vec4(skyColor(dir, 1.0), 1.0);
}
