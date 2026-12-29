#pragma once
#include "Input/InputManager.h"
#include "Debug/DebugConsole.h"
#include "Debug/ControlPanel.h"
#include "Renderer/Renderer.h"
#include <optional>

class Application {
public:
    Application() = default;
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;
    int Run(int argc, char** argv);

private:
    static Application& Current();
    void RegisterCallbacks();
    void Display();

    int width_ = 1920;
    int height_ = 1080;
    Camera camera_;
    Scene scene_;
    InputManager input_{camera_, scene_};
    // Construct and release the GL owners while the window's context is current.
    std::optional<Renderer> renderer_;
    std::optional<ControlPanel> panel_;
    DebugConsole console_;
};
