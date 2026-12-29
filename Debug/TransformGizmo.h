#pragma once
#include <cyVector.h>
#include <memory>

class Camera;
class Model;
class CommandParser;
struct Scene;
struct ImVec2;

class TransformGizmo {
public:
    // Returns true only for an unconsumed selection click on the viewport image.
    bool Draw(Scene& scene, Camera& camera, CommandParser& commands, ImVec2 origin,
              int width, int height, bool hovered, bool interactive);
    void Picked(bool model);
    bool Dragging() const { return dragging_; }
    void Release();

private:
    enum Tool { Select, Move, Rotate, Scale };
    bool Manipulate(Scene& scene, const Camera& camera, ImVec2 origin, int width, int height);
    void Toolbar(ImVec2 origin, int width);
    std::weak_ptr<const Model> observed_;
    Tool tool_ = Select;
    bool dragging_ = false;
    cy::Vec3f startPosition_, startRotation_, pivot_;
    float startScale_ = 1;
};
