// Procedural sunset sky, shared by sky.frag (background), water.frag and far_water.frag
// (reflection and fog), lantern.frag (fog) and shoreline.frag (haze). Include common/noise.glsl first.
// The block layout must match SkyBlock in src/render/SkyRenderer.h (std140, vec4 members only).

layout(std140) uniform SkyBlock {
    vec4 uSunDir;       // xyz: unit direction toward the sun, w: cos(sun disc angular radius)
    vec4 uSunColor;     // rgb: sun color, w: disc intensity
    vec4 uSunHalo;      // x: halo intensity, y: halo power, z: glow intensity, w: glow power
    vec4 uHorizonColor; // rgb: horizon color, w: horizon brightness on the side away from the sun
    vec4 uMidColor;     // rgb: mid-sky color, w: elevation (rad) where it is reached
    vec4 uTopColor;     // rgb: zenith color, w: elevation (rad) where it is reached
    vec4 uCloudBand;    // x: low elevation (rad), y: high elevation (rad), z: lower fade (rad), w: upper fade (rad)
    vec4 uCloudShape;   // x: noise scale, y: curvature offset, z: softness, w: drift offset (speed * time)
    vec4 uCloudLight;   // rgb: underside color, w: edge glow strength
    vec4 uCloudMisc;    // x: underside horizon glow strength, y: coverage, zw: std140 padding
};

#define CLOUD_THIN_RANGE 2.0     // thin (sun-lit) cloud edges span this many softness widths
#define CLOUD_UNDERLIT_RANGE 3.0 // the horizon-lit underside spans this many lower-fade widths

float skyElevation(vec3 dir) { return asin(clamp(dir.y, -1.0, 1.0)); }

// 0 when facing away from the sun's azimuth, 1 when facing it.
float skySunSide(vec3 dir) {
    float len = length(dir.xz);
    float sunLen = length(uSunDir.xz);
    if (len < 1e-5 || sunLen < 1e-5) return 0.5;
    return 0.5 + 0.5 * dot(dir.xz / len, uSunDir.xz / sunLen);
}

// Gradient plus the sun's halo and glow, without clouds or the disc. Also the fog/haze color.
vec3 skyBase(vec3 dir) {
    float el = max(skyElevation(dir), 0.0);
    float side = skySunSide(dir);
    float sideTint = mix(uHorizonColor.w, 1.0, side * side);

    vec3 c = mix(uHorizonColor.rgb * sideTint, uMidColor.rgb * sqrt(sideTint), smoothstep(0.0, uMidColor.w, el));
    c = mix(c, uTopColor.rgb, smoothstep(uMidColor.w, uTopColor.w, el));

    float cosSun = max(dot(dir, uSunDir.xyz), 0.0);
    c += uSunColor.rgb * (uSunHalo.x * pow(cosSun, uSunHalo.y) + uSunHalo.z * pow(cosSun, uSunHalo.w));
    return c;
}

// Cloud color in rgb and coverage in a.
// Filtered by the screen-space change of `dir`, so the clouds seen in the wavy water reflection
// (where neighboring pixels can look in very different directions) do not alias.
vec4 skyClouds(vec3 dir) {
    float el = skyElevation(dir);
    // Project onto a flat cloud layer; the curvature offset keeps it finite near the horizon.
    vec2 uv = dir.xz / (max(dir.y, 0.0) + uCloudShape.y) * uCloudShape.x + vec2(uCloudShape.w, 0.0);
    // Footprints are taken before any branch: derivatives need uniform control flow.
    float elWidth = fwidth(el);
    vec2 uvWidth = fwidth(uv);
    float uvFootprint = max(uvWidth.x, uvWidth.y);

    float band = smoothstep(uCloudBand.x - elWidth, uCloudBand.x + uCloudBand.z + elWidth, el) *
                 (1.0 - smoothstep(uCloudBand.y - uCloudBand.w - elWidth, uCloudBand.y + elWidth, el));
    if (band <= 0.0) return vec4(0.0);

    float n = fbm2(uv, uvFootprint);
    float threshold = 1.0 - uCloudMisc.y;
    float density = smoothstep(threshold, threshold + uCloudShape.z, n) * band;

    float thin = 1.0 - smoothstep(threshold, threshold + CLOUD_THIN_RANGE * uCloudShape.z, n);
    float cosSun = max(dot(dir, uSunDir.xyz), 0.0);
    float edgeLight = uCloudLight.w * thin * thin * pow(cosSun, uSunHalo.w);
    float lowerEdge = 1.0 - smoothstep(uCloudBand.x, uCloudBand.x + CLOUD_UNDERLIT_RANGE * uCloudBand.z, el);
    float underLight = uCloudMisc.x * lowerEdge * skySunSide(dir);

    vec3 col = uCloudLight.rgb + uSunColor.rgb * edgeLight + uHorizonColor.rgb * underLight;
    return vec4(col, density);
}

// Full sky radiance in direction `dir`. `discScale` scales the sun disc (0 hides it).
vec3 skyColor(vec3 dir, float discScale) {
    vec3 c = skyBase(dir);
    float cosSun = dot(dir, uSunDir.xyz);
    float aa = max(fwidth(cosSun), 1e-6);
    c += uSunColor.rgb * uSunColor.w * discScale * smoothstep(uSunDir.w - aa, uSunDir.w + aa, cosSun);
    vec4 clouds = skyClouds(dir);
    return mix(c, clouds.rgb, clouds.a);
}

// Fog color for a surface seen along `viewDir` (from the eye): the horizon sky in that azimuth.
vec3 skyFogColor(vec3 viewDir) {
    vec2 h = viewDir.xz;
    float len = length(h);
    vec3 dir = len > 1e-5 ? vec3(h.x / len, 0.0, h.y / len) : vec3(0.0, 0.0, -1.0);
    return skyBase(dir);
}
