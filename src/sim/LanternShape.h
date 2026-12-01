#pragma once

// Proportions of the procedural lantern in units of the lantern size (the paper body's edge).
// The simulation uses them for the float corners and draft, LanternRenderer for the mesh, and
// lantern.frag gets the candle height as a uniform.
namespace sim::lantern_shape {

constexpr float kFloatWidth = 1.3f;
constexpr float kFloatHeight = 0.06f;
constexpr float kFloatCornerRadius = 0.04f; // board corners, rounded in plan
constexpr float kFloatEdgeRadius = 0.018f;  // rounded top edge of the board (the bottom stays square)
constexpr float kBodyWidth = 1.0f;
constexpr float kBodyHeight = 1.15f;
constexpr float kBeamWidth = 0.03f;
constexpr float kFrameInset = 0.012f;  // the frame sits this far inside the paper, hidden behind it
constexpr float kCandleHeight = 0.12f; // the wick is at lantern-local (0, 0.12 size, 0)
constexpr float kCandleRadius = 0.085f; // dark wax body under the flame (half-width of the box)
constexpr float kCandleTopGap = 0.008f; // wax top sits this far below the wick
constexpr float kCordHeight = 0.07f;    // twine tied around the paper, this far above the paper's bottom
constexpr float kCordRadius = 0.007f;

} // namespace sim::lantern_shape
