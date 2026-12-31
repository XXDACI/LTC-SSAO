#pragma once
#include "Camera/Camera.h"
#include "Scene/Scene.h"
#include "Graphics/GBuffer.h"
#include "Graphics/Mesh.h"
#include "Graphics/ShadowMaps.h"
#include "Graphics/ViewportTarget.h"
#include "Graphics/Texture.h"
#include <cyGL.h>
#include <array>
#include <optional>

class Renderer {
public:
    bool Initialize();
    // Optional single-pixel query in top-left viewport coordinates.
    struct Pick { int x, y; bool model = false; int light = -1; };
    void Render(const Scene& scene, const Camera& camera, int width, int height, Pick* pick = nullptr);

private:
    // Draws floor and model with either the forward or the G-Buffer shader.
    void DrawSurfaces(cy::GLSLProgram& program, const Scene& scene, const CameraFrame& frame);
    void BindFloor(cy::GLSLProgram& program, const Material& material);
    void BindGBuffer(cy::GLSLProgram& program, const CameraFrame& frame);
    // What all lights share, for the forward or the deferred shader.
    void BindLighting(cy::GLSLProgram& program, const Scene& scene, const CameraFrame& frame);
    // One light and its shadow. Each light is drawn in a pass of its own.
    void BindLight(cy::GLSLProgram& program, const Scene& scene, int index);
    void DrawShadowMaps(const Scene& scene, int index);
    struct MapBinding {
        Texture texture;
        std::weak_ptr<const FloorImage> source;
        bool uploaded = false;
    };
    std::array<MapBinding, Material::Count> floorMaps_;
    void UpdatePanel(int index, const AreaLight& light);

    ViewportTarget hdr_{ViewportTarget::Format::Hdr};
    GBuffer gbuffer_; // Allocated on the first deferred frame.
    cy::GLSLProgram post_;
    Mesh fullScreen_;
    cy::GLSLProgram program_; // Forward, and the emitter in both paths.
    cy::GLSLProgram surfaces_, lighting_; // The two deferred passes.
    cy::GLSLProgram ssao_, blur_; // Between them, how much ambient light arrives.
    Texture ltcMatrix_;
    Texture ltcAmplitude_;
    Texture ltcSchlick_;
    // One camera on the light. The layout matches LightPoint in shadow.glsl.
    struct LightView {
        cy::Matrix4f matrix;
        cy::Vec3f eye;
        float texel; // World size of one texel at distance one.
    };
    static LightView ViewFrom(const cy::Vec3f& eye, const cy::Vec3f& facing,
                              const cy::Vec3f& center, float radius, int size);
    // What the depth maps currently show. They are redrawn only on a change.
    struct ShadowState {
        std::weak_ptr<const Model> model;
        Model::Pose pose;
        float scale = 0;
        std::vector<LightView> views;
    };
    // Each light has depth maps of its own.
    struct Shadow {
        ShadowMaps maps;
        ShadowState drawn;
        int points = 0; // Light points with a depth map, 0 without shadows.
    };
    std::array<Shadow, Scene::MaxLights> shadows_;
    cy::GLSLProgram depth_;
    Mesh floor_;
    // The visible shape of each light, and the light it was made from.
    struct Panel {
        Mesh mesh;
        std::optional<AreaLight> light;
    };
    std::array<Panel, Scene::MaxLights> panels_;
};
