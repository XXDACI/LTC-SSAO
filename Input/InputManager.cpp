#include "InputManager.h"
#include "Camera/Camera.h"
#include "Scene/Scene.h"
#include <GL/freeglut.h>
#include <algorithm>
#include <cmath>

void InputManager::Key(unsigned char key, bool resetChord)
{
    auto& floor = scene_.floor;
    switch (key) {
    case '[': floor.SetRoughness(floor.Roughness() - 0.02f); break;
    case ']': floor.SetRoughness(floor.Roughness() + 0.02f); break;
    case 'r':
    case 'R':
    case 18: // FreeGLUT can report Ctrl+R as ASCII DC2.
        if (!resetChord || flying_) break;
        camera_ = Camera{};
        scene_ = Scene{};
        break;
    }
}

void InputManager::SpecialKey(int key)
{
    auto& light = scene_.Light();
    const float w = light.Width();
    const float h = light.Height();
    if (light.Radial() && (key==GLUT_KEY_UP || key==GLUT_KEY_DOWN)) {
        light.SetRadius(light.Radius()+(key==GLUT_KEY_UP ? .05f : -.05f));
        return;
    }
    switch (key) {
    case GLUT_KEY_LEFT:      light.SetSize(w - 0.1f, h); break;
    case GLUT_KEY_RIGHT:     light.SetSize(w + 0.1f, h); break;
    case GLUT_KEY_DOWN:      light.SetSize(w, h - 0.1f); break;
    case GLUT_KEY_UP:        light.SetSize(w, h + 0.1f); break;
    case GLUT_KEY_PAGE_DOWN: light.SetIntensity(light.Intensity() - 0.04f); break;
    case GLUT_KEY_PAGE_UP:   light.SetIntensity(light.Intensity() + 0.04f); break;
    }
}

void InputManager::UpdateFlight(float dx, float dy, float forward, float right, float wheel, float dt, float up)
{
    if (!flying_) return;
    // Smooth the accumulated angle, not the frame rate. Discard residuals on release.
    const float gain = camera_.Sensitivity();
    pendingX_ -= dx * gain;
    pendingY_ += dy * (camera_.invertY ? -gain : gain);
    const float fraction = camera_.smoothing ? 1.0f - std::exp(-dt / 0.025f) : 1.0f;
    const float yaw = pendingX_ * fraction, pitch = pendingY_ * fraction;
    pendingX_ -= yaw;
    pendingY_ -= pitch;
    if (yaw || pitch) camera_.Look(yaw, pitch);
    if (wheel) camera_.SetSpeed(camera_.Speed() * std::pow(1.25f, wheel));
    // Ignore long pauses caused by window dragging or a debugger breakpoint.
    camera_.Move(forward, right, up, (std::min)(dt, 0.1f));
}
