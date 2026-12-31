#pragma once
#include "AreaLight.h"
#include "Material.h"
#include "Model/Model.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

struct PostSettings {
    enum class Tone { Reinhard, AcesFit, Linear };
    static constexpr const char* Keys[] = { "reinhard", "aces", "linear" };
    static constexpr float MinEV = -5, MaxEV = 5;
    Tone tone = Tone::Reinhard;
    float exposure = 0;
    bool dithering = true;
};

// Phase 19: one depth map per shadow point on the area light.
struct ShadowSettings {
    static constexpr float MaxBias = 10;
    bool enabled = true;
    float bias = 2; // In shadow map texels, so it follows the model size.
    // A single hard shadow needs a sharper map than many blended ones.
    static constexpr int MapSize(int points) { return points > 1 ? 1024 : 2048; }
    static constexpr int MemoryMiB(int points) { return points*(MapSize(points)/512)*(MapSize(points)/512); }
};

// Ambient light that shapes on the screen keep away. Needs the deferred path.
struct OcclusionSettings {
    static constexpr float MinRadius = .1f, MaxRadius = 2, MaxStrength = 4;
    bool enabled = true;
    float radius = .5f; // How far to look, at model scale 1. A quarter of the longest side of the model.
    float strength = 1; // A power. 0 = no effect, 1 = as counted.
};

struct Scene {
    // true = store the surfaces first, then light each pixel once. false = light while drawing.
    bool deferred = true;
    // Show how open each pixel is to ambient light instead of the picture. Needs the deferred path.
    bool showOcclusion = false;
    // Never empty. Their light adds up.
    static constexpr int MaxLights = 4;
    static constexpr int NewShadowPoints = 16; // Half of the first light. Each point is a depth map.
    std::vector<AreaLight> lights = std::vector<AreaLight>(1);
    int selected = 0;
    // The one that the panel, the keys and the commands change.
    AreaLight& Light() { return lights[selected]; }
    const AreaLight& Light() const { return lights[selected]; }
    // Default settings, on a spot that no other light uses. index is its place in the list.
    AreaLight FreshLight(int index) const {
        AreaLight light;
        if (index) light.shadowPoints = NewShadowPoints;
        // One spot per light, so at least one is always free.
        for (float x : {0.f, 4.f, -4.f, 8.f}) {
            light.position.x = x;
            bool used = false;
            for (int i=0; i<int(lights.size()); ++i)
                used |= i != index && (lights[i].Center()-light.position).Length() < 2;
            if (!used) break;
        }
        return light;
    }
    bool AddLight() {
        if (int(lights.size()) == MaxLights) return false;
        lights.push_back(FreshLight(int(lights.size())));
        selected = int(lights.size())-1;
        return true;
    }
    bool RemoveLight() {
        if (lights.size() == 1) return false;
        lights.erase(lights.begin()+selected);
        selected = (std::min)(selected,int(lights.size())-1);
        return true;
    }
    // The demos show a single light.
    AreaLight& OnlyLight() {
        lights.assign(1,AreaLight{});
        selected = 0;
        return lights.front();
    }
    Material floor;
    PostSettings post;
    ShadowSettings shadow;
    OcclusionSettings ssao;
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
