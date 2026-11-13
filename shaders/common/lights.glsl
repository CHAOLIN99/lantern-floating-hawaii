// Lantern point lights (§7.5), chosen and uploaded each frame by src/render/LightManager.cpp.
// The block layout must match LightBlock in src/render/LightManager.h (std140, vec4 members only).
// Include common/lighting.glsl first (for fresnelSchlick).

#define MAX_LANTERN_LIGHTS 16    // LightManager::kMaxLights
#define LIGHT_SELF_DISTANCE2 1e-4 // m^2: a light this close to `self` is the lantern's own candle
#define INV_EIGHT_PI 0.0397887358

layout(std140) uniform LightBlock {
    vec4 uLightInfo; // x: active count, y: core radius^2 (m^2), zw: unused
    vec4 uLightPosRadius[MAX_LANTERN_LIGHTS];      // xyz: world position, w: range (m)
    vec4 uLightColorIntensity[MAX_LANTERN_LIGHTS]; // rgb: color, w: intensity (flicker, fade, selection applied)
};

int lanternLightCount() { return int(uLightInfo.x + 0.5); }

// Inverse-square falloff, softened near the light and windowed to reach exactly 0 at the range,
// so a light leaving the set has no visible edge.
float lanternLightFalloff(float d2, float range) {
    float x = d2 / (range * range);
    float window = clamp(1.0 - x * x, 0.0, 1.0);
    return window * window / (d2 + uLightInfo.y);
}

// Lambert light from every active lantern except the one at `self` (its candle is lit separately).
vec3 lanternLightsDiffuse(vec3 p, vec3 n, vec3 self) {
    vec3 sum = vec3(0.0);
    int count = lanternLightCount();
    for (int i = 0; i < count; ++i) {
        vec3 lp = uLightPosRadius[i].xyz;
        vec3 toSelf = lp - self;
        if (dot(toSelf, toSelf) < LIGHT_SELF_DISTANCE2) continue;
        vec3 d = lp - p;
        float d2 = dot(d, d);
        float falloff = lanternLightFalloff(d2, uLightPosRadius[i].w);
        if (falloff <= 0.0) continue;
        float nl = max(dot(n, d * inversesqrt(d2)), 0.0);
        sum += uLightColorIntensity[i].rgb * (uLightColorIntensity[i].w * falloff * nl);
    }
    return sum;
}

// Normalized Blinn-Phong specular from every active lantern, weighted by Fresnel (for the water).
// `sigma2` (ocean roughness) lowers the effective shininess and caps the lobe peak so unresolved
// normals cannot produce single-pixel sparkle that flickers between frames (specular AA).
vec3 lanternLightsSpecular(vec3 p, vec3 n, vec3 v, float shininess, float f0, float sigma2) {
    vec3 sum = vec3(0.0);
    // Cap roughness so nearby lantern sparkle stays bright (streaks are mostly planar reflection;
    // this adds a short glitter column under each lit lantern without washing out).
    float rough = max(2.0 * min(max(sigma2, 0.0), 0.02), 1e-4);
    float shin = shininess / (1.0 + shininess * rough * 0.5);
    float norm = (shin + 8.0) * INV_EIGHT_PI;
    norm = min(norm, 1.0 / (PI * rough));
    int count = lanternLightCount();
    for (int i = 0; i < count; ++i) {
        vec3 d = uLightPosRadius[i].xyz - p;
        float d2 = dot(d, d);
        float falloff = lanternLightFalloff(d2, uLightPosRadius[i].w);
        if (falloff <= 0.0) continue;
        vec3 l = d * inversesqrt(d2);
        vec3 h = normalize(l + v);
        float nl = max(dot(n, l), 0.0);
        float spec = norm * pow(max(dot(n, h), 0.0), shin) * fresnelSchlick(f0, dot(v, h));
        sum += uLightColorIntensity[i].rgb * (uLightColorIntensity[i].w * falloff * nl * spec);
    }
    return sum;
}
