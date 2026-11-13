// Shared lighting helpers. Include common/sky.glsl first (for the SkyBlock sun direction and color).

#define SUN_SET_FADE 0.02    // sun light fades out while the sun direction's y goes from +this to -this
#define AMBIENT_SKY_LIFT 0.3 // the sky ambient is looked up this much above a normal's horizontal direction

// Schlick's Fresnel approximation.
float fresnelSchlick(float f0, float cosTheta) {
    return f0 + (1.0 - f0) * pow(1.0 - clamp(cosTheta, 0.0, 1.0), 5.0);
}

// 1 while the sun is above the horizon, fading to 0 as it sets.
float sunVisibility() { return smoothstep(-SUN_SET_FADE, SUN_SET_FADE, uSunDir.y); }

// Sun specular: a sharp Blinn-Phong highlight plus a wide glow, weighted by Fresnel.
// spec = (sharp intensity, sharp power, glow intensity, glow power).
vec3 sunSpecular(vec3 n, vec3 v, float f0, vec4 spec) {
    vec3 l = uSunDir.xyz;
    vec3 h = normalize(v + l);
    float nh = max(dot(n, h), 0.0);
    float lobes = spec.x * pow(nh, spec.y) + spec.z * pow(nh, spec.w);
    return uSunColor.rgb * lobes * fresnelSchlick(f0, dot(v, h)) * sunVisibility();
}

// Lambert sun light on a surface with normal n.
vec3 sunDiffuse(vec3 n) { return uSunColor.rgb * max(dot(n, uSunDir.xyz), 0.0) * sunVisibility(); }

// Hemisphere ambient: the sky in the direction the surface faces (slightly raised), blended toward
// the ground (water) color for surfaces that face down.
vec3 hemisphereAmbient(vec3 n, vec3 ground) {
    vec3 skyDir = normalize(vec3(n.x, max(n.y, 0.0) + AMBIENT_SKY_LIFT, n.z));
    return mix(ground, skyBase(skyDir), 0.5 + 0.5 * n.y);
}
