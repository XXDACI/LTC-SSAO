#pragma once
#include "CommandParser.h"
#include "PanelOrder.h"
#include "TransformGizmo.h"
#include "Graphics/ViewportTarget.h"
#include "Scene/SceneHistory.h"
#include "Input/RawMouse.h"
#include <chrono>
#include <array>
#include <deque>
#include <string>
#include <vector>

class Renderer;
class InputManager;

// The light whose name is being typed in the list, -1 for none.
struct LightRename {
    int index = -1, frame = 0;
    bool focus = false, escape = false;
    char text[AreaLight::MaxName+1]{};
};

class ControlPanel {
public:
    bool Initialize(const char* layout = "ltc-layout.ini");
    ~ControlPanel();
    ControlPanel() = default;
    ControlPanel(const ControlPanel&) = delete;
    ControlPanel& operator=(const ControlPanel&) = delete;

    void DrawFrame(Renderer& renderer, Scene& scene, Camera& camera, InputManager& input,
                   int width, int height);
    void SetUiScale(float scale);
    void EnablePointerCapture() { capturePointer_ = true; }
    void SetWindowActive(bool active, InputManager& input);
    void Toggle() { focused_ = !focused_; }
    void ResetLayout() { focused_ = false; resetLayout_ = true; }
    bool EditingTransform() const { return gizmo_.Dragging(); }
    bool QuitRequested() const { return commands_.QuitRequested(); }

private:
    void Controls(Scene& scene, Camera& camera);
    void Section(const std::string& name, int slot, Scene& scene, Camera& camera);
    void ModelControls(Scene& scene, Camera& camera);
    void Presets(Scene& scene, Camera& camera);
    void RefreshPresets();
    void Append(const std::string& message);
    void LogWindow(Scene& scene, Camera& camera);
    void Layout(Scene& scene, Camera& camera);
    void Undo(Scene& scene, bool redo);
    void UndoKeys(Scene& scene, const InputManager& input);
    void RecordStep(const Scene& scene);
    void DrawViewport(Renderer& renderer, Scene& scene, Camera& camera, InputManager& input);

    float uiScale_ = 0;
    ViewportTarget target_;
    RawMouse raw_;
    std::chrono::steady_clock::time_point lastFrame_{};
    std::array<float, 180> frameMs_{};
    int nextSample_ = 0, sampleCount_ = 0;
    bool showTiming_ = false;
    bool focused_ = false;
    bool focusFloor_ = false;
    bool focusLight_ = false;
    bool resetLayout_ = false;
    bool scroll_ = false;
    void ReleaseCursor(bool restore);
    bool windowActive_ = true;
    bool capturePointer_ = false;
    bool cursorHidden_ = false;
    int returnX_ = 0, returnY_ = 0;
    int lastX_ = 0, lastY_ = 0;
    int viewWidth_ = 0;
    int viewHeight_ = 0;
    char name_[49] = "default";
    char command_[1025]{};
    std::vector<std::string> presets_;
    std::string status_;
    std::deque<std::string> log_;
    CommandParser commands_;
    PanelOrder order_;
    TransformGizmo gizmo_;
    SceneHistory history_;
    LightRename rename_;
    bool typingCommand_ = false;
};
