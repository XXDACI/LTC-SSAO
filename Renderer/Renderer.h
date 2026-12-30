#pragma once
#include "Camera/Camera.h"
#include "Scene/Scene.h"
#include "Graphics/Mesh.h"
#include "Graphics/ShadowMaps.h"
#include "Graphics/ViewportTarget.h"
#include "Graphics/Texture.h"
#include <cyGL.h>
#include <optional>

class Renderer {
public:
    bool Initialize();
    // Optional single-pixel query in top-left viewport coordinates.
    struct Pick { int x, y; bool model = false; };
    void Render(const Scene& scene, const Camera& camera, int width, int height, Pick* pick = nullptr);

private:
    void BindFloor(const Material& material);
    // Returns the number of light points with a depth map, 0 without shadows.
    int DrawShadowMaps(const Scene& scene);
    struct MapBinding {
        Texture texture;
        std::weak_ptr<const FloorImage> source;
        bool uploaded = false;
    };
    std::array<MapBinding, Material::Count> floorMaps_;
    void UpdatePanel(const AreaLight& light);

    ViewportTarget hdr_{ViewportTarget::Format::Hdr};
    cy::GLSLProgram post_;
    Mesh fullScreen_;
    cy::GLSLProgram program_;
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
    ShadowState drawn_;
    cy::GLSLProgram depth_;
    ShadowMaps shadowMaps_;
    Mesh floor_;
    Mesh panel_;
    std::optional<AreaLight> uploadedLight_;
};
