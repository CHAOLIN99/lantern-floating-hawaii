// Lantern materials (§7.1). The mesh and its proportions come from src/render/LanternRenderer.cpp
// and src/sim/LanternShape.h; the candle height arrives as a uniform. Include common/noise.glsl first.

// Material ids, matching kMat* in LanternRenderer.cpp.
#define LANTERN_MAT_FLOAT 0
#define LANTERN_MAT_FRAME 1
#define LANTERN_MAT_PAPER 2
#define LANTERN_MAT_CANDLE 3
#define LANTERN_BODY_HEIGHT 1.15 // matches sim::lantern_shape::kBodyHeight

#define PAPER_GLOW_VERTICAL_SCALE 0.8 // squashes the candle falloff vertically (bright lower halves)
#define PAPER_INNER_BOOST 1.3         // inner paper faces see the candle directly
#define PAPER_FIBRE_FREQ vec2(9.0, 30.0) // fibre noise cells across / up a panel (long vertical fibres)
#define PAPER_FIBRE_SEED_OFFSET 37.0

// A column of glyphs on some panels: TEXT_GLYPHS glyphs inside the uv box, each a 3x3 grid of
// random blocks, separated by TEXT_GAP (fraction of a glyph's height).
#define TEXT_U0 0.42
#define TEXT_U1 0.58
#define TEXT_V0 0.22
#define TEXT_V1 0.82
#define TEXT_GLYPHS 4.0
#define TEXT_GAP 0.12
#define TEXT_GRID 3.0
#define TEXT_FILL 0.5            // chance that a glyph block is inked
#define INK_TRANSMISSION 0.2     // light through inked paper
#define INK_ALBEDO 0.3
#define INK_AA_START 0.006       // uv change per pixel where the glyphs start to fade out
#define INK_AA_END 0.02
#define TEXT_HASH_SALT vec4(113.0, 71.0, 5.0, 17.0) // decorrelates the hash inputs below

// Candle light falloff at lantern-local position p (unit lantern), 1 at the wick.
float candleFalloff(vec3 p, float candleHeight, float radius) {
    vec3 d = p - vec3(0.0, candleHeight, 0.0);
    d.y *= PAPER_GLOW_VERTICAL_SCALE;
    float r = length(d) / radius;
    return 1.0 / (1.0 + r * r);
}

// 1 where the paper is inked. `seed` is the lantern's random value, `panel` the side index.
float paperInk(vec2 uv, float seed, float panel, float chance) {
    if (hash12(vec2(seed * TEXT_HASH_SALT.x, panel + 0.5)) >= chance) return 0.0;
    vec2 q = (uv - vec2(TEXT_U0, TEXT_V0)) / vec2(TEXT_U1 - TEXT_U0, TEXT_V1 - TEXT_V0);
    if (any(lessThan(q, vec2(0.0))) || any(greaterThan(q, vec2(1.0)))) return 0.0;
    float gy = q.y * TEXT_GLYPHS;
    float glyph = floor(gy);
    float local = (fract(gy) - TEXT_GAP) / (1.0 - 2.0 * TEXT_GAP);
    if (local < 0.0 || local > 1.0) return 0.0;
    vec2 cell = floor(vec2(q.x, local) * TEXT_GRID);
    vec2 h = vec2(seed * TEXT_HASH_SALT.y + glyph * TEXT_HASH_SALT.z + cell.x, panel * TEXT_HASH_SALT.w + cell.y);
    return step(hash12(h), TEXT_FILL);
}

// Ordered 4x4 dither threshold in (0, 1), for fading opaque geometry in and out.
float bayer4x4(vec2 fragCoord) {
    const float m[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0,
                                  3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
    ivec2 p = ivec2(fragCoord) & 3;
    return (m[p.x + 4 * p.y] + 0.5) / 16.0;
}
