#pragma once
#include "Camera/Camera.h"
#include "Scene/Scene.h"
#include "Graphics/Mesh.h"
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
    bool DrawShadowMap(const Scene& scene);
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
    static constexpr int ShadowSize = 2048;
    cy::GLSLProgram depth_;
    cy::GLRenderDepth2D shadowMap_;
    Mesh floor_;
    Mesh panel_;
    std::optional<AreaLight> uploadedLight_;
};
