#pragma once
#include "Scene/AreaLight.h"
#include <cyVector.h>
#include <cyMatrix.h>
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
    // What the click hit: the model, a light (its index, else -1) or nothing.
    void Picked(Scene& scene, bool model, int light);
    // Handles on the selected light, for a pick in the panel.
    void ShowLight(const Scene& scene);
    bool Dragging() const { return dragging_; }
    void Release();

private:
    enum Tool { Select, Move, Rotate, Scale };
    enum class Target { Model, Light };
    void Apply(Scene& scene, const cy::Matrix4f& matrix, const cy::Vec3f& center, int axis);
    bool Manipulate(Scene& scene, const Camera& camera, ImVec2 origin, int width, int height);
    void Toolbar(ImVec2 origin, int width);
    std::weak_ptr<const Model> observed_;
    Tool tool_ = Select;
    Target target_ = Target::Model;
    size_t lightCount_ = 0;
    bool dragging_ = false;
    cy::Vec3f startPosition_, startRotation_, pivot_;
    float startScale_ = 1;
    AreaLight startLight_;
};
