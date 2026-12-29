#include "Camera.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr float radians = 3.1415926f / 180.0f;
}

cy::Vec3f Camera::Offset() const
{
    const float yaw = yaw_ * radians;
    const float pitch = pitch_ * radians;
    return {radius_ * std::cos(pitch) * std::sin(yaw),
            radius_ * std::sin(pitch),
            radius_ * std::cos(pitch) * std::cos(yaw)};
}

// The orbit controls move the eye around the current pivot.
void Camera::SetOrbit(float yaw, float pitch, float radius)
{
    yaw_ = std::remainder(yaw, 360.0f);
    pitch_ = std::clamp(pitch, -MaxPitch, MaxPitch);
    radius_ = std::clamp(radius, MinRadius, MaxRadius);
    position_ = target_ + Offset();
}

void Camera::SetPosition(const cy::Vec3f& position)
{
    position_ = position;
    target_ = position_ - Offset();
}

void Camera::SetSpeed(float speed)
{
    speed_ = std::clamp(speed, MinSpeed, MaxSpeed);
}

// Mouse look keeps the eye fixed, moving the pivot instead.
void Camera::Look(float deltaYaw, float deltaPitch)
{
    yaw_ = std::remainder(yaw_ + deltaYaw, 360.0f);
    pitch_ = std::clamp(pitch_ + deltaPitch, -MaxPitch, MaxPitch);
    target_ = position_ - Offset();
}

void Camera::SetFov(float degrees)
{
    fov_ = std::clamp(degrees, MinFov, MaxFov);
}

void Camera::SetSensitivity(float degreesPerCount)
{
    sensitivity_ = std::clamp(degreesPerCount, MinSensitivity, MaxSensitivity);
}

void Camera::Move(float forward, float right, float up, float seconds)
{
    if (seconds <= 0 || (!forward && !right && !up)) return;
    const float yaw = yaw_ * radians;
    const cy::Vec3f lateral(std::cos(yaw), 0, -std::sin(yaw));
    // Walk ignores pitch. Only explicit elevation input changes height.
    const auto facing = mode == Mode::Walk
        ? cy::Vec3f(-std::sin(yaw), 0, -std::cos(yaw))
        : Offset() * (-1.0f / radius_);
    const auto direction = lateral * right + facing * forward + cy::Vec3f(0, up, 0);
    // Opposing vertical input and a steep view can nearly cancel in Fly mode.
    const float length = (std::max)(1.0f, direction.Length());
    SetPosition(position_ + direction * (speed_ * seconds / length));
}

CameraFrame Camera::Frame(float aspect) const
{
    const auto view = cy::Matrix4f::View(position_, target_, cy::Vec3f(0, 1, 0));
    const auto projection = cy::Matrix4f::Perspective(fov_ * radians, aspect, 0.1f, 1000.0f);
    return {position_, projection * view, view, projection};
}
