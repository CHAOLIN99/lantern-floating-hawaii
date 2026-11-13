#version 410 core

#include "common/noise.glsl"
#include "common/sky.glsl"
#include "common/lighting.glsl"
#include "common/lights.glsl"
#include "common/waves.glsl"
#include "common/ripple.glsl"

in vec3 vWorldPos;
in vec2 vRest;

uniform vec3 uCameraPos;
uniform vec3 uDeepColor;   // refraction color of deep water
uniform float uF0;         // Schlick Fresnel reflectance at normal incidence
uniform float uFogDensity; // 1/m
uniform float uReflectionSunScale;
uniform vec4 uSunSpec;     // x: sharp intensity, y: sharp power, z: glow intensity, w: glow power

// Planar reflection (premultiplied rgb, coverage in alpha) of the objects above the water, rendered
// with the mirrored camera. Uncovered texels show the analytic sky reflection instead.
uniform sampler2D uReflection;
uniform int uReflectionEnabled;
uniform vec2 uInvViewport;   // 1 / framebuffer size
uniform vec2 uViewRightXZ;   // camera right and forward projected onto the water plane (unit)
uniform vec2 uViewForwardXZ;
uniform vec2 uReflectDistort; // screen-uv offset per unit of normal tilt: x across the view, y along it
uniform vec2 uReflectWeight;  // x: strength of reflected objects, y: lower bound of their Fresnel weight

uniform vec2 uLightSpec; // x: point-light specular strength, y: Blinn-Phong exponent

out vec4 fragColor;

void main() {
    vec3 toEye = uCameraPos - vWorldPos;
    float dist = length(toEye);
    vec3 v = toEye / dist;

    // Analytic normal at this pixel's rest position. Distant waves stay in the shading (they are
    // only faded out of the geometry); waves smaller than the pixel are dropped. Ripple slopes from
    // the height field are added on top and faded out once a texel covers more than a few pixels.
    vec2 fw = fwidth(vRest);
    vec3 n = gerstnerNormal(vRest, max(fw.x, fw.y), 0.0);
    {
        float cell = max(uRippleField.z, 1e-4);
        float aa = 1.0 - smoothstep(RIPPLE_AA_START, RIPPLE_AA_END,
                                    max(fwidth(vWorldPos.x), fwidth(vWorldPos.z)) / cell);
        vec2 rg = rippleGradient(vWorldPos.xz) * aa;
        n = normalize(n - vec3(rg.x, 0.0, rg.y));
    }

    float fresnel = fresnelSchlick(uF0, dot(n, v));
    vec3 r = reflect(-v, n);
    r.y = abs(r.y); // facets that reflect downward at grazing angles see the sky's mirror image
    vec3 sky = skyColor(normalize(r), uReflectionSunScale);
    vec3 objects = vec3(0.0);
    if (uReflectionEnabled == 1) {
        // A facet tilted along the view moves its reflection up or down the screen, one tilted
        // across it sideways; the larger vertical factor stretches lights into vertical streaks.
        vec2 tilt = vec2(dot(n.xz, uViewRightXZ), dot(n.xz, uViewForwardXZ));
        vec2 uv = gl_FragCoord.xy * uInvViewport + tilt * uReflectDistort;
        vec4 planar = texture(uReflection, clamp(uv, 0.0, 1.0));
        sky *= 1.0 - clamp(planar.a, 0.0, 1.0);
        objects = planar.rgb * (uReflectWeight.x * max(fresnel, uReflectWeight.y));
    }

    vec3 color = mix(uDeepColor, sky, fresnel) + objects + sunSpecular(n, v, uF0, uSunSpec) +
                 lanternLightsSpecular(vWorldPos, n, v, uLightSpec.y, uF0) * uLightSpec.x;

    float fog = 1.0 - exp(-uFogDensity * dist);
    fragColor = vec4(mix(color, skyFogColor(-v), fog), 1.0);
}
