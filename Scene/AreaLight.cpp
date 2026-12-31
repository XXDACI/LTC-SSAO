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
    return position + cy::Vec3f(x, 0, 0);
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

std::array<cy::Vec3f,2> AreaLight::Axes() const
{
    constexpr float pi=std::numbers::pi_v<float>;
    const float a=yaw*pi/180, b=pitch*pi/180, c=roll*pi/180;
    // Local roll, then pitch about X, then world yaw about Y.
    const cy::Vec3f right(std::cos(a),0,-std::sin(a));
    const cy::Vec3f up(std::sin(a)*std::sin(b),std::cos(b),std::cos(a)*std::sin(b));
    return {right*std::cos(c)+up*std::sin(c),up*std::cos(c)-right*std::sin(c)};
}

AreaLight::Corners AreaLight::GetCorners() const
{
    constexpr float pi=std::numbers::pi_v<float>;
    const auto [u,v]=Axes();
    const auto center=Center();
    const auto point=[&,u=u,v=v](float x,float y) { return center+u*x+v*y; };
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

float AreaLight::Area() const
{
    const auto corners=GetCorners();
    const auto center=Center();
    float area=0;
    for (size_t i=0; i<corners.size(); ++i)
        area+=.5f*(corners[i]-center).Cross(corners[(i+1)%corners.size()]-center).Length();
    return area;
}

std::array<cy::Vec3f,2> AreaLight::Patch(int count) const
{
    // The points stretch with the light, so the pieces have its proportions.
    const float scale=std::sqrt(Area()/(width_*height_*count));
    const auto [u,v]=Axes();
    return {u*(width_*scale),v*(height_*scale)};
}

std::vector<cy::Vec3f> AreaLight::SurfacePoints(int count) const
{
    const auto center=Center();
    if (count<=1) return {center};
    // Every shape is a fan of triangles around its center.
    const auto corners=GetCorners();
    const size_t n=corners.size();
    std::vector<float> end(n);
    float total=0;
    for (size_t i=0; i<n; ++i) {
        total+=(corners[i]-center).Cross(corners[(i+1)%n]-center).Length();
        end[i]=total;
    }
    // A sunflower spiral. The golden ratio picks the direction by area and the
    // square root keeps the points equally dense from the center to the edge.
    std::vector<cy::Vec3f> points;
    points.reserve(count);
    for (int k=0; k<count; ++k) {
        const float t=total*float(std::fmod((k+.5)*std::numbers::phi,1.0));
        size_t i=0;
        while (i+1<n && t>end[i]) ++i;
        const float start=i ? end[i-1] : 0;
        const float along=std::clamp((t-start)/(end[i]-start),0.f,1.f);
        const auto edge=corners[i]+(corners[(i+1)%n]-corners[i])*along;
        points.push_back(center+(edge-center)*std::sqrt((k+.5f)/count));
    }
    return points;
}
