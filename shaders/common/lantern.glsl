// Lantern materials. The mesh and its proportions come from src/render/LanternRenderer.cpp
// and src/sim/LanternShape.h; the candle height arrives as a uniform. Include common/noise.glsl first.

// Material ids, matching kMat* in LanternRenderer.cpp.
#define LANTERN_MAT_FLOAT 0
#define LANTERN_MAT_FRAME 1
#define LANTERN_MAT_PAPER 2
#define LANTERN_MAT_CANDLE 3
#define LANTERN_MAT_CORD 4
#define LANTERN_MAT_BLOSSOM 5
#define LANTERN_MAT_LEAF 6
#define LANTERN_BODY_HEIGHT 1.15 // matches sim::lantern_shape::kBodyHeight
#define LANTERN_BODY_WIDTH 1.0   // matches sim::lantern_shape::kBodyWidth
#define LANTERN_TWO_PI 6.28318530718

#define PAPER_GLOW_VERTICAL_SCALE 0.8 // squashes the candle falloff vertically (bright lower halves)
#define PAPER_INNER_BOOST 1.3         // inner paper faces see the candle directly
#define INTERIOR_FILL 0.1 // candle light bounced around inside the lantern (fraction), on the inner
                          // paper faces, the frame and the wax, so the inside glows away from the flame
// Color of the light through the paper: near the flame it is hot and pale, farther out the longer
// scattering path through the fibres leaves a deeper amber. Mixed by the candle falloff (1 at the wick).
#define PAPER_HOT_TRANSMISSION vec3(1.0, 0.97, 0.85)
#define PAPER_COOL_TRANSMISSION vec3(1.0, 0.6, 0.34)
#define PAPER_HEAT_START 0.15
#define PAPER_HEAT_END 0.8
#define PAPER_FIBRE_FREQ vec2(9.0, 30.0) // fibre noise cells across / up a panel (long vertical fibres)
#define LANTERN_SEED_OFFSET 37.0 // scales the lantern's random value to decorrelate its noise
#define PAPER_CLOUD_FREQ vec2(2.5, 3.0) // low-frequency thickness variation (uneven pulp)
#define PAPER_CLOUD 0.18                // +- transmission from that variation

// Paper folded over the frame: a double layer along each panel's edges hides the beams behind it.
#define PAPER_FOLD_U 0.05      // fold width across a panel (uv; covers kFrameInset + kBeamWidth)
#define PAPER_FOLD_V 0.035     // fold height at the top and bottom edges (uv)
#define PAPER_FOLD_ALPHA 0.96
#define PAPER_FOLD_TRANSMISSION 0.5
#define PAPER_FOLD_TINT vec3(1.0, 0.8, 0.6) // two layers filter the light deeper orange

// Wood grain on the float: long streaks along x, gently warped, in lantern-local units.
#define WOOD_GRAIN_FREQ vec2(1.5, 26.0)
#define WOOD_WARP_FREQ vec2(0.8, 3.0)
#define WOOD_WARP 0.6
#define WOOD_SIDE_SHADE 0.8   // end grain and weathered edges read darker than the top
#define WOOD_WET_BAND 0.006   // lantern sizes: soft edge of the wet line
#define WOOD_PAPER_BOUNCE 0.12 // fraction of the candle light the glowing paper throws on the board
#define PAPER_BOUNCE_DIST 0.12 // lantern sizes outside the paper over which that light falls to 1/e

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

// Twine: three plies twisted along the cord (uv.x is the distance along it, uv.y the angle around it).
#define CORD_TWIST_PITCH 0.02   // lantern sizes along the cord per full turn of a ply
#define CORD_PLIES 3.0
#define CORD_GROOVE 0.55        // albedo in the grooves between plies
#define CORD_PAPER_BOUNCE 0.25  // fraction of the candle light the glowing paper throws on the cord
                                // and flowers
#define FLOWER_VARIATION 0.35   // +- albedo per blossom / leaf (from its random value)

// Ply pattern in [CORD_GROOVE, 1]; fades to its mean once a turn of a ply is under ~2 pixels.
// `alongWidth` is fwidth(uv.x).
float cordPlies(vec2 uv, float alongWidth) {
    float ridge = 0.5 + 0.5 * cos(LANTERN_TWO_PI * (uv.x / CORD_TWIST_PITCH + CORD_PLIES * uv.y));
    float shade = mix(CORD_GROOVE, 1.0, sqrt(ridge));
    float resolved = 1.0 - smoothstep(0.25 * CORD_TWIST_PITCH, 0.5 * CORD_TWIST_PITCH, alongWidth);
    return mix(mix(CORD_GROOVE, 1.0, 0.66), shade, resolved);
}

// Glow on the near paper around the flame's apparent position: a tight core over a wide tail.
// `miss` is how far the view ray passes from the flame, in lantern sizes.
#define FLAME_BLOOM_CORE 0.07
#define FLAME_BLOOM_TAIL 0.22
#define FLAME_BLOOM_TAIL_WEIGHT 0.35
float flameBloom(float miss) {
    float core = exp(-(miss * miss) / (FLAME_BLOOM_CORE * FLAME_BLOOM_CORE));
    float t = miss / FLAME_BLOOM_TAIL;
    return core + FLAME_BLOOM_TAIL_WEIGHT / (1.0 + t * t);
}

// 1 inside the folded double layer along a panel's edges.
float paperFold(vec2 uv) {
    vec2 e = min(uv, 1.0 - uv);
    float side = 1.0 - smoothstep(PAPER_FOLD_U * 0.85, PAPER_FOLD_U, e.x);
    float cap = 1.0 - smoothstep(PAPER_FOLD_V * 0.85, PAPER_FOLD_V, e.y);
    return max(side, cap);
}

// Coordinates of the float's grain at lantern-local position p; streaks run along x on every face.
vec2 woodGrainCoord(vec3 p, float seed) {
    return vec2(p.x, p.z + 0.5 * p.y) * WOOD_GRAIN_FREQ + seed * LANTERN_SEED_OFFSET;
}

// 1 on the board's top, 0 on its sides and bottom, blending over the rounded edge (normal y).
float woodTopness(float normalY) {
    return smoothstep(0.3, 0.9, normalY);
}

// Ordered 4x4 dither threshold in (0, 1), for fading opaque geometry in and out.
float bayer4x4(vec2 fragCoord) {
    const float m[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0,
                                  3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
    ivec2 p = ivec2(fragCoord) & 3;
    return (m[p.x + 4 * p.y] + 0.5) / 16.0;
}
