// Shared lighting helpers. Include common/sky.glsl first (for the SkyBlock sun direction and color).

#define SUN_SET_FADE 0.02 // sun specular fades out while the sun direction's y goes from +this to -this

// Schlick's Fresnel approximation.
float fresnelSchlick(float f0, float cosTheta) {
    return f0 + (1.0 - f0) * pow(1.0 - clamp(cosTheta, 0.0, 1.0), 5.0);
}

// Sun specular: a sharp Blinn-Phong highlight plus a wide glow, weighted by Fresnel.
// spec = (sharp intensity, sharp power, glow intensity, glow power).
vec3 sunSpecular(vec3 n, vec3 v, float f0, vec4 spec) {
    vec3 l = uSunDir.xyz;
    vec3 h = normalize(v + l);
    float nh = max(dot(n, h), 0.0);
    float lobes = spec.x * pow(nh, spec.y) + spec.z * pow(nh, spec.w);
    float sunUp = smoothstep(-SUN_SET_FADE, SUN_SET_FADE, l.y);
    return uSunColor.rgb * lobes * fresnelSchlick(f0, dot(v, h)) * sunUp;
}
