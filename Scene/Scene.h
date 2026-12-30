#pragma once
#include "AreaLight.h"
#include "Material.h"
#include "Model/Model.h"
#include <cmath>
#include <memory>


struct PostSettings {
    enum class Tone { Reinhard, AcesFit, Linear };
    static constexpr const char* Keys[] = { "reinhard", "aces", "linear" };
    static constexpr float MinEV = -5, MaxEV = 5;
    Tone tone = Tone::Reinhard;
    float exposure = 0;
    bool dithering = true;
};

// Phase 19, first step: one depth map seen from the center of the light.
struct ShadowSettings {
    static constexpr float MaxBias = 10;
    bool enabled = true;
    float bias = 2; // In shadow map texels, so it follows the model size.
};

struct Scene {
    AreaLight light;
    Material floor;
    PostSettings post;
    ShadowSettings shadow;
    std::shared_ptr<const Model> model;
    inline static const cy::Vec3f ModelStart{0.f,0.f,2.f};
    inline static const cy::Vec3f BuiltinStart{0.f,0.f,2.5f};
    static constexpr float MinScale=.1f, MaxPosition=50.f;
    cy::Vec3f modelPosition = ModelStart;
    cy::Vec3f modelRotation{0.f}; // XYZ Euler angles in degrees
    float modelScale=1.f;
    bool modelDemoMaterial=false;
    cy::Vec3f modelTint{.76f,.78f,.80f};
    float modelRoughness=.32f;

    // Scale has no preset maximum. Squared lengths must stay finite because
    // the transform matrices and the gizmo depend on them.
    bool SetModelScale(float value) {
        if (!(value>=MinScale) || !std::isfinite(value*value)) return false;
        modelScale = value;
        return true;
    }
    void ResetModelTransform() {
        modelPosition = model && model->Builtin() ? BuiltinStart : ModelStart;
        modelRotation = cy::Vec3f(0.f);
        modelScale = 1.f;
    }
    void ResetModelMaterial() {
        modelTint = modelDemoMaterial ? cy::Vec3f(.28f,.68f,.68f) : cy::Vec3f(.76f,.78f,.80f);
        modelRoughness = modelDemoMaterial ? .24f : .32f;
    }
    Model::Pose ModelPose() const {
        return model->Placement(modelPosition,modelRotation,modelScale);
    }
};
