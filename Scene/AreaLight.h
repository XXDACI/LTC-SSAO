#pragma once
#include <array>
#include <string>
#include <string_view>
#include <vector>
#include <cyVector.h>

class AreaLight {
public:
    bool operator==(const AreaLight&) const = default;
    static constexpr float MinSize = 0.2f, MaxSize = 10.0f, MaxIntensity = 10.0f;
    // The demonstration moves one emitter on a fixed horizontal track.
    static constexpr double SweepSeconds = 8.0;
    static constexpr float SweepRadius = 5.0f;
    static constexpr float MaxPosition = 50.0f;
    // A light that is off has no emitter, no light and no depth maps.
    bool enabled = true;
    // Shown in the list. Empty shows "Light 1", "Light 2" and so on.
    static constexpr int MaxName = 48; // bytes
    std::string name;
    // The middle of the track. Center() is where the light is right now.
    cy::Vec3f position{0, 2.5f, -2.5f};
    cy::Vec3f color{1, 1, 1};
    bool Sweeping() const { return sweeping_; }
    void SetSweeping(bool play) { sweeping_ = play; }
    double Phase() const { return phase_; }
    void Seek(double phase);
    void CopyPhase(const AreaLight& other) { phase_ = other.phase_; }
    void Advance(double seconds);
    cy::Vec3f Center() const;

    enum class Shape { Rectangle, Disk, Ellipse, Triangle, Polygon, Star };
    static constexpr const char* Names[] = {"Rectangle","Disk","Ellipse","Triangle","Polygon","Star"};
    static constexpr const char* Keys[] = {"rectangle","disk","ellipse","triangle","polygon","star"};
    static constexpr int MaxVertices = 32;
    static constexpr float MinInner = .10f, MaxInner = .78f;
    // Shadows look at the scene from this many points spread over the light.
    // One point is the center and gives a hard shadow.
    static constexpr int MaxShadowPoints = 64;
    int shadowPoints = 32;
    Shape shape = Shape::Rectangle;
    int sides = 6;
    float innerRatio = .40f;
    float yaw = 0, pitch = 0, roll = 0; // degrees, positive pitch aims down
    void SetShape(Shape value);
    static Shape ParseShape(std::string_view value);
    bool Radial() const { return shape==Shape::Disk || shape==Shape::Polygon || shape==Shape::Star; }
    float Radius() const { return width_*.5f; }
    void SetRadius(float r) { SetSize(2*r,2*r); }
    void ResetRotation() { yaw=pitch=roll=0; }
    // Unit vectors along the width and the height.
    std::array<cy::Vec3f,2> Axes() const;

    // Clockwise outline as seen from the emitting side.
    using Corners = std::vector<cy::Vec3f>;
    Corners GetCorners() const;
    // Evenly spread over the area inside the outline.
    std::vector<cy::Vec3f> SurfacePoints(int count) const;
    // Two edges of the piece of the light that one of count points stands for.
    std::array<cy::Vec3f,2> Patch(int count) const;
    float Area() const;
    void SetSize(float width, float height);
    void SetIntensity(float value);

    float Width() const { return width_; }
    float Height() const { return height_; }
    float Intensity() const { return intensity_; }

private:
    double phase_ = 0;
    bool sweeping_ = false;
    float width_ = 2.5f;
    float height_ = 2.5f;
    float intensity_ = 2.0f;
};
