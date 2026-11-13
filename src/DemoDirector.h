#pragma once

#include "Params.h"
#include "gfx/Camera.h"

#include <cstdio>
#include <string>

// Scripted 75 s demo for M9: reference shot → fly-over → ripple clicks → UI param sweeps →
// flow-arrow high view → back to reference. Applied once per rendered frame in --demo mode.
class DemoDirector {
public:
    static constexpr float kDuration = 75.0f; // seconds of sim/render time
    static constexpr int kFps = 30;

    // Opens an ffmpeg pipe that writes H.264 MP4 to `outputPath`. Returns false if ffmpeg failed.
    bool begin(const std::string& outputPath, int width, int height);
    void end();

    // Advances one output frame. `simTime` is the absolute simulation clock (starts near 0).
    // Mutates camera / params / UI visibility; may queue ripple splats through `addSplat`.
    // Returns false when the demo is finished.
    bool tick(float simTime, gfx::Camera& camera, Params& params, bool& showUi,
              void (*addSplat)(void* user, float x, float z), void* splatUser);

    // Writes one RGB frame (top-left origin, tightly packed) into the encoder. Returns false on I/O error.
    bool writeFrame(const unsigned char* rgb, int width, int height);

    int frameIndex() const { return frame_; }
    int totalFrames() const { return static_cast<int>(kDuration * kFps + 0.5f); }
    bool active() const { return pipe_ != nullptr; }

private:
    void applyAt(float t, gfx::Camera& camera, Params& params, bool& showUi,
                 void (*addSplat)(void* user, float x, float z), void* splatUser);

    FILE* pipe_ = nullptr;
    int frame_ = 0;
    int width_ = 0;
    int height_ = 0;
    // Which scripted splat events have already fired (bit i = event i).
    unsigned splatMask_ = 0;
    Params defaults_;
};
