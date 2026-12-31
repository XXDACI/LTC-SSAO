#pragma once
#include "Scene.h"
#include <deque>
#include <optional>
#include <utility>
#include <vector>

// Undo and redo. Every step is a copy of the scene. Models and textures are shared, not copied.
class SceneHistory {
public:
    static constexpr int MaxSteps = 100;
    bool CanUndo() const { return !undo_.empty(); }
    bool CanRedo() const { return !redo_.empty(); }

    // Call once per frame while nothing is being dragged. A finished change becomes one step.
    void Record(const Scene& scene) {
        if (!current_) current_ = scene;
        else if (Same(*current_,scene)) {
            // Selecting a light or swinging along its track is not a step, but remember it.
            current_->lights = scene.lights;
            current_->selected = scene.selected;
        } else {
            undo_.push_back(std::move(*current_));
            if (int(undo_.size()) > MaxSteps) undo_.pop_front();
            current_ = scene;
            redo_.clear();
        }
    }
    bool Undo(Scene& scene) {
        Record(scene); // A change of this very frame.
        if (undo_.empty()) return false;
        redo_.push_back(std::move(*current_));
        current_ = std::move(undo_.back());
        undo_.pop_back();
        Restore(scene);
        return true;
    }
    bool Redo(Scene& scene) {
        Record(scene);
        if (redo_.empty()) return false;
        undo_.push_back(std::move(*current_));
        current_ = std::move(redo_.back());
        redo_.pop_back();
        Restore(scene);
        return true;
    }

private:
    static bool Same(const Scene& a, const Scene& b) {
        if (a.lights.size() != b.lights.size()) return false;
        for (size_t i=0; i<a.lights.size(); ++i) {
            auto light = a.lights[i];
            if (light.Sweeping() && b.lights[i].Sweeping()) light.CopyPhase(b.lights[i]);
            if (!(light == b.lights[i])) return false;
        }
        return a.floor == b.floor && a.post == b.post && a.shadow == b.shadow && a.ssao == b.ssao &&
               a.model == b.model && a.modelPosition == b.modelPosition && a.modelRotation == b.modelRotation &&
               a.modelScale == b.modelScale && a.modelDemoMaterial == b.modelDemoMaterial &&
               a.modelTint == b.modelTint && a.modelRoughness == b.modelRoughness;
    }
    void Restore(Scene& scene) {
        auto next = *current_;
        // How the picture is drawn is a view setting, not a part of the scene.
        next.deferred = scene.deferred;
        next.showOcclusion = scene.showOcclusion;
        // A light that keeps swinging does not jump back.
        for (size_t i=0; i<next.lights.size() && i<scene.lights.size(); ++i)
            if (next.lights[i].Sweeping() && scene.lights[i].Sweeping()) next.lights[i].CopyPhase(scene.lights[i]);
        scene = std::move(next);
    }

    std::optional<Scene> current_; // The scene after the last step.
    std::deque<Scene> undo_;
    std::vector<Scene> redo_;
};
