#pragma once
#include "AreaLight.h"
#include "Material.h"
#include "Model/Model.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

struct PostSettings {
    bool operator==(const PostSettings&) const = default;
    enum class Tone { Reinhard, AcesFit, Linear };
    static constexpr const char* Keys[] = { "reinhard", "aces", "linear" };
    static constexpr float MinEV = -5, MaxEV = 5;
    Tone tone = Tone::Reinhard;
    float exposure = 0;
    bool dithering = true;
};

// Phase 19: one depth map per shadow point on the area light.
struct ShadowSettings {
    bool operator==(const ShadowSettings&) const = default;
    static constexpr float MaxBias = 10;
    bool enabled = true;
    float bias = 2; // In shadow map texels, so it follows the model size.
    // A single hard shadow needs a sharper map than many blended ones.
    static constexpr int MapSize(int points) { return points > 1 ? 1024 : 2048; }
    static constexpr int MemoryMiB(int points) { return points*(MapSize(points)/512)*(MapSize(points)/512); }
};

// Ambient light that shapes on the screen keep away. Needs the deferred path.
struct OcclusionSettings {
    bool operator==(const OcclusionSettings&) const = default;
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
        if (index < int(lights.size())) light.name = lights[index].name; // A reset keeps it.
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
    // "Key" becomes "Key 2", then "Key 3". A light without a name stays without one.
    std::string CopyName(std::string name) const {
        if (name.empty()) return name;
        if (name.size() > 2 && name[name.size()-2] == ' ' && name.back() >= '2' && name.back() <= '9')
            name.resize(name.size()-2);
        // Room for the number, without cutting a UTF-8 letter in half.
        if (size_t end = AreaLight::MaxName-2; name.size() > end) {
            while (end && (name[end] & 0xC0) == 0x80) --end;
            name.resize(end);
        }
        for (char n='2'; ; ++n) {
            const auto next = name+' '+n;
            if (std::none_of(lights.begin(),lights.end(),[&](const AreaLight& l) { return l.name == next; })) return next;
        }
    }
    // A copy with the same settings beside the selected light.
    bool DuplicateLight() {
        if (int(lights.size()) == MaxLights) return false;
        auto copy = Light();
        copy.name = CopyName(copy.name);
        const float step = (std::max)(copy.Width(),copy.Height())+.5f;
        const float side = copy.position.x+3*step > AreaLight::MaxPosition ? -step : step;
        const auto taken = [&] {
            return std::any_of(lights.begin(),lights.end(),[&](const AreaLight& l) {
                return (l.position-copy.position).Length() < .5f*step;
            });
        };
        do copy.position.x += side; while (taken());
        lights.push_back(copy);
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
    // Two lights behind the model, one on each side as the viewer sees it, both aimed at it.
    // Seen from above, the three form a triangle. Distances and sizes follow the model.
    static constexpr const char* PairNames[] = {"Warm / cool","Orange / blue"};
    static constexpr const char* PairKeys[] = {"warm-cool","orange-blue"};
    void SetLightPair(int kind, const cy::Vec3f& viewer) {
        constexpr float degree = 3.14159265f/180;
        constexpr float limit = AreaLight::MaxPosition;
        const bool vivid = kind == 1;
        const auto center = model ? ModelPose().center : ModelStart+cy::Vec3f(0.f,1.f,0.f);
        const float unit = model ? model->Radius()*modelScale : 1.3f;
        const float front = std::atan2(viewer.x-center.x,viewer.z-center.z);
        lights.assign(2,AreaLight{});
        selected = 0;
        for (int i=0; i<2; ++i) {
            auto& light = lights[i];
            // 110 degrees away from the viewer, so 20 degrees behind the model.
            const float angle = front+(i ? 110 : -110)*degree;
            const auto spot = center+cy::Vec3f(2.3f*std::sin(angle),.95f,2.3f*std::cos(angle))*unit;
            light.position = {std::clamp(spot.x,-limit,limit),std::clamp(spot.y,-limit,limit),std::clamp(spot.z,-limit,limit)};
            const auto aim = center-light.position;
            light.yaw = std::atan2(aim.x,aim.z)/degree;
            light.pitch = std::atan2(-aim.y,std::hypot(aim.x,aim.z))/degree;
            light.shadowPoints = NewShadowPoints;
            if (vivid && i) light.SetShape(AreaLight::Shape::Disk);
            light.SetSize((vivid && i ? 1.6f : 1.2f)*unit,1.6f*unit);
            light.SetIntensity(vivid ? 10.f : 8.f);
        }
        lights[0].color = vivid ? cy::Vec3f(1.f,.3f,.05f) : cy::Vec3f(1.f,.62f,.3f);
        lights[1].color = vivid ? cy::Vec3f(.1f,.32f,1.f) : cy::Vec3f(.3f,.58f,1.f);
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
