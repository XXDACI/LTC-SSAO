#pragma once
#include <cyMatrix.h>

struct CameraFrame {
    cy::Vec3f position;
    cy::Matrix4f viewProjection, view, projection;
};

class Camera {
public:
    static constexpr float Near = 0.1f, Far = 1000.0f;
    static constexpr float MaxPitch = 89.0f, MinRadius = 2.0f, MaxRadius = 30.0f;
    static constexpr float MinSpeed = 0.1f, MaxSpeed = 100.0f;
    static constexpr float MinFov = 30.0f, MaxFov = 100.0f;
    static constexpr float MinSensitivity = 0.005f, MaxSensitivity = 0.5f;
    enum class Mode { Walk, Fly };
    Mode mode = Mode::Fly;
    bool smoothing = false;
    bool invertY = false;
    Camera() { SetOrbit(0, 15, 20); }
    void SetOrbit(float yaw, float pitch, float radius);
    void SetPosition(const cy::Vec3f& position);
    void SetTarget(const cy::Vec3f& target) { SetPosition(target + Offset()); }
    void SetSpeed(float speed);
    void Look(float deltaYaw, float deltaPitch);
    void Move(float forward, float right, float up, float seconds);
    void SetFov(float degrees);
    void SetSensitivity(float degreesPerCount);
    float Fov() const { return fov_; }
    float Sensitivity() const { return sensitivity_; }
    CameraFrame Frame(float aspect) const;

    const cy::Vec3f& Position() const { return position_; }
    float Speed() const { return speed_; }
    float Yaw() const { return yaw_; }
    float Pitch() const { return pitch_; }
    float Radius() const { return radius_; }

private:
    cy::Vec3f Offset() const;
    float yaw_, pitch_, radius_;
    float speed_ = 20.0f;
    float fov_ = 60.0f;
    float sensitivity_ = 0.07f;
    cy::Vec3f target_{0.0f, 1.0f, 0.0f};
    cy::Vec3f position_;
};
