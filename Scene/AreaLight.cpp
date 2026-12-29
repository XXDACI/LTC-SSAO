#include "AreaLight.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

void AreaLight::Seek(double phase)
{
    phase_ = std::clamp(phase, 0.0, 1.0);
    sweeping_ = false;
}

void AreaLight::Advance(double seconds)
{
    if (sweeping_ && seconds > 0)
        phase_ = std::fmod(phase_ + seconds / SweepSeconds, 1.0);
}

cy::Vec3f AreaLight::Center() const
{
    const double angle = 2.0 * std::numbers::pi * phase_;
    const float x = phase_ == 0.5 || phase_ == 1.0 ? 0.0f : SweepRadius * float(std::sin(angle));
    return {x, 2.5f, -2.5f};
}

void AreaLight::SetSize(float width, float height)
{
    width_ = std::clamp(width, MinSize, MaxSize);
    height_ = Radial() ? width_ : std::clamp(height, MinSize, MaxSize);
}

void AreaLight::SetIntensity(float value)
{
    intensity_ = std::clamp(value, 0.0f, MaxIntensity);
}

AreaLight::Shape AreaLight::ParseShape(std::string_view value)
{
    for (int i=0; i<int(std::size(Keys)); ++i)
        if (value==Keys[i]) return Shape(i);
    throw std::invalid_argument("Expected rectangle, disk, ellipse, triangle, polygon or star.");
}

void AreaLight::SetShape(Shape value)
{
    if (shape==value) return;
    shape=value;
    if (Radial()) height_=width_;
    if (shape==Shape::Ellipse && width_==height_)
        height_=width_==MinSize ? 2*MinSize : std::max(.6f*width_,MinSize);
}

AreaLight::Corners AreaLight::GetCorners() const
{
    constexpr float pi=std::numbers::pi_v<float>;
    const float a=yaw*pi/180, b=pitch*pi/180, c=roll*pi/180;
    // Local roll, then pitch about X, then world yaw about Y.
    const cy::Vec3f right(std::cos(a),0,-std::sin(a));
    const cy::Vec3f up(std::sin(a)*std::sin(b),std::cos(b),std::cos(a)*std::sin(b));
    const auto u=right*std::cos(c)+up*std::sin(c);
    const auto v=up*std::cos(c)-right*std::sin(c);
    const auto center=Center();
    const auto point=[&](float x,float y) { return center+u*x+v*y; };
    const float w=width_*.5f, h=height_*.5f;
    if (shape==Shape::Rectangle)
        return {point(-w,-h),point(-w,h),point(w,h),point(w,-h)};
    if (shape==Shape::Triangle)
        return {point(-w,-height_/3),point(0,2*height_/3),point(w,-height_/3)};

    const int n=shape==Shape::Star ? 10 : shape==Shape::Polygon ? sides : MaxVertices;
    Corners points;
    points.reserve(n);
    for (int i=0; i<n; ++i) {
        const float t=2*pi*i/n;
        const float scale=shape==Shape::Star && i%2 ? innerRatio : 1.f;
        points.push_back(point(w*scale*std::sin(t),h*scale*std::cos(t)));
    }
    return points;
}
