#include "gfx/Camera.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace gfx {

namespace {
constexpr float kMaxPitch = glm::radians(89.0f);
constexpr float kMinDistance = 0.5f;
constexpr float kMaxDistance = 2000.0f;
constexpr float kZoomPerStep = 0.9f;
} // namespace

void Camera::setMode(CameraMode mode) {
    if (mode == mode_) return;
    if (mode == CameraMode::Fly) {
        eye_ = position();
    } else {
        target_ = eye_ + forward() * distance_;
    }
    mode_ = mode;
}

void Camera::setFly(const glm::vec3& position, float yawRad, float pitchRad) {
    mode_ = CameraMode::Fly;
    eye_ = position;
    yaw_ = yawRad;
    pitch_ = std::clamp(pitchRad, -kMaxPitch, kMaxPitch);
}

void Camera::setOrbit(const glm::vec3& target, float yawRad, float pitchRad, float distance) {
    mode_ = CameraMode::Orbit;
    target_ = target;
    yaw_ = yawRad;
    pitch_ = std::clamp(pitchRad, -kMaxPitch, kMaxPitch);
    distance_ = std::clamp(distance, kMinDistance, kMaxDistance);
}

void Camera::rotate(float dYaw, float dPitch) {
    yaw_ = std::remainder(yaw_ + dYaw, glm::two_pi<float>());
    pitch_ = std::clamp(pitch_ + dPitch, -kMaxPitch, kMaxPitch);
}

void Camera::zoom(float scrollSteps) {
    distance_ = std::clamp(distance_ * std::pow(kZoomPerStep, scrollSteps), kMinDistance, kMaxDistance);
}

void Camera::moveLocal(const glm::vec3& delta) {
    glm::vec3 f = forward();
    eye_ += right() * delta.x + glm::vec3(0.0f, 1.0f, 0.0f) * delta.y + f * delta.z;
}

void Camera::setPerspective(float fovYDeg, float aspect, float nearZ, float farZ) {
    fovYDeg_ = fovYDeg;
    aspect_ = aspect;
    near_ = nearZ;
    far_ = farZ;
}

glm::vec3 Camera::forward() const {
    float cp = std::cos(pitch_);
    return {cp * std::sin(yaw_), std::sin(pitch_), -cp * std::cos(yaw_)};
}

glm::vec3 Camera::right() const { return {std::cos(yaw_), 0.0f, std::sin(yaw_)}; }

glm::vec3 Camera::position() const {
    return mode_ == CameraMode::Orbit ? target_ - forward() * distance_ : eye_;
}

glm::mat4 Camera::view() const {
    glm::vec3 p = position();
    return glm::lookAt(p, p + forward(), glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::mat4 Camera::projection() const {
    return glm::perspective(glm::radians(fovYDeg_), aspect_, near_, far_);
}

} // namespace gfx
