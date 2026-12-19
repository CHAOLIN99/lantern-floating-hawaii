#pragma once

#include "Params.h"
#include "gfx/Camera.h"

#include <glm/glm.hpp>

#include <cstdio>
#include <string>
#include <vector>

// Scripted 75 s demo: reference shot → fly-over → ripple clicks → UI param sweeps →
// flow-arrow high view → back to reference. Applied once per rendered frame in --demo mode.
class DemoDirector {
public:
    static constexpr float kDuration = 75.0f; // seconds of sim/render time
    static constexpr int kFps = 30;

    // Opens an ffmpeg pipe that writes H.264 MP4 to `outputPath`. Returns false
    // (with a message) for a bad size or path, or if the pipe cannot be opened. A missing ffmpeg shows
    // up later, as a failed writeFrame.
    bool begin(const std::string& outputPath, int width, int height);
    // Closes the pipe. Returns false if ffmpeg exited with an error (true when nothing was open).
    bool end();

    // Advances one output frame: mutates camera / params / UI visibility and appends the world XZ of
    // any scripted ripple splats for this frame to `splats`.
    void tick(gfx::Camera& camera, Params& params, bool& showUi, std::vector<glm::vec2>& splats);

    // Writes one RGB frame (top-left origin, tightly packed) into the encoder. Returns false on I/O error.
    bool writeFrame(const unsigned char* rgb, int width, int height);

    int frameIndex() const { return frame_; }
    int totalFrames() const { return static_cast<int>(kDuration * kFps + 0.5f); }

private:
    void applyAt(float t, gfx::Camera& camera, Params& params, bool& showUi, std::vector<glm::vec2>& splats);

    FILE* pipe_ = nullptr;
    int frame_ = 0;
    int width_ = 0;
    int height_ = 0;
    // Which scripted splat events have already fired (bit i = event i).
    unsigned splatMask_ = 0;
    Params defaults_;
};
