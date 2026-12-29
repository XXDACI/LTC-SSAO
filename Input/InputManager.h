#pragma once
class Camera;
struct Scene;

class InputManager {
public:
    InputManager(Camera& camera, Scene& scene) : camera_(camera), scene_(scene) {}
    void Key(unsigned char key, bool resetChord = false);
    void SpecialKey(int key);
    bool Flying() const { return flying_; }
    void BeginFlight() { flying_ = true; }
    void EndFlight() { flying_ = false; pendingX_ = pendingY_ = 0; }
    void UpdateFlight(float dx, float dy, float forward, float right, float wheel, float dt, float up = 0);

private:
    Camera& camera_;
    Scene& scene_;
    bool flying_ = false;
    float pendingX_ = 0, pendingY_ = 0;
};
