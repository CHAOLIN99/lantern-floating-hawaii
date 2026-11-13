#pragma once

// Proportions of the procedural lantern (§7.1) in units of the lantern size (the paper body's edge).
// The simulation uses them for the float corners and draft, LanternRenderer for the mesh, and
// lantern.frag gets the candle height as a uniform.
namespace sim::lantern_shape {

constexpr float kFloatWidth = 1.3f;
constexpr float kFloatHeight = 0.06f;
constexpr float kBodyWidth = 1.0f;
constexpr float kBodyHeight = 1.15f;
constexpr float kBeamWidth = 0.03f;
constexpr float kPaperInset = 0.015f;  // paper sits this far inside the frame's outer faces
constexpr float kCandleHeight = 0.15f; // §6.2: the wick is at lantern-local (0, 0.15 size, 0)
constexpr float kCandleRadius = 0.085f; // dark wax body under the flame (half-width of the box)
constexpr float kCandleTopGap = 0.008f; // wax top sits this far below the wick

} // namespace sim::lantern_shape
