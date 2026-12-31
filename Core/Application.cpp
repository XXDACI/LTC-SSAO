#include "Application.h"
#include <GL/freeglut.h>
#include <imgui.h>
#include <backends/imgui_impl_glut.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <Windows.h>

namespace {
// With Ctrl held, freeglut delivers some letters as control codes, which ImGui does not know.
bool ControlLetter(unsigned char key, bool down)
{
    if (down && !(glutGetModifiers() & GLUT_ACTIVE_CTRL)) return false;
    const auto letter = key == 22 ? ImGuiKey_V : key == 25 ? ImGuiKey_Y : key == 26 ? ImGuiKey_Z : ImGuiKey_None;
    if (letter == ImGuiKey_None) return false;
    ImGui::GetIO().AddKeyEvent(letter, down);
    return true;
}

void EnableConsole()
{
    const HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    if (input && input != INVALID_HANDLE_VALUE) return; // Keep redirected handles.
    if (AllocConsole()) {
        FILE* stream = nullptr;
        freopen_s(&stream, "CONIN$", "r", stdin);
        freopen_s(&stream, "CONOUT$", "w", stdout);
        freopen_s(&stream, "CONOUT$", "w", stderr);
    }
}
}

int Application::Run(int argc, char** argv)
{
    bool textConsole = false;
    for (int i = 1; i < argc; ++i)
        if (std::string_view(argv[i]) == "--console") textConsole = true;
    if (textConsole) EnableConsole();

    glutInit(&argc, argv);
    glutSetOption(GLUT_ACTION_ON_WINDOW_CLOSE, GLUT_ACTION_GLUTMAINLOOP_RETURNS);
    // PerMonitorV2 gives GLUT physical pixels. Keep the initial logical size.
    const auto dpi = int(GetDpiForSystem());
    width_ = (std::min)(MulDiv(1440, dpi, 96), glutGet(GLUT_SCREEN_WIDTH) * 9 / 10);
    height_ = (std::min)(MulDiv(900, dpi, 96), glutGet(GLUT_SCREEN_HEIGHT) * 9 / 10);
    glutInitWindowSize(width_, height_);
    glutInitWindowPosition((glutGet(GLUT_SCREEN_WIDTH) - width_) / 2,
                           (glutGet(GLUT_SCREEN_HEIGHT) - height_) / 2);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA | GLUT_DEPTH);
    const int window = glutCreateWindow("LTC + SSAO | Area Light");

    const auto fail = [&](const char* message) {
        panel_.reset();
        renderer_.reset();
        glutDestroyWindow(window);
        MessageBoxA(nullptr, message, "LTC + SSAO", MB_ICONERROR);
        return EXIT_FAILURE;
    };
    if (glewInit() != GLEW_OK) return fail("GLEW initialization failed.");
    glGetError();
    if (!renderer_.emplace().Initialize()) return fail("Check the GL driver and the Shaders and Assets directories.");
    if (!panel_.emplace().Initialize()) return fail("Could not initialize the control panel.");

    panel_->EnablePointerCapture();
    glutSetWindowData(this);
    RegisterCallbacks();
    if (textConsole) console_.Start();
    glutMainLoop();
    return EXIT_SUCCESS;
}

Application& Application::Current()
{
    return *static_cast<Application*>(glutGetWindowData());
}

void Application::RegisterCallbacks()
{
    glutDisplayFunc([] { Current().Display(); });
    glutReshapeFunc([](int width, int height) {
        auto& app = Current();
        app.width_ = width;
        app.height_ = height;
        ImGui_ImplGLUT_ReshapeFunc(width, height);
        glutPostRedisplay();
    });
    glutIdleFunc([] {
        auto& app = Current();
        const HWND window = WindowFromDC(wglGetCurrentDC());
        app.panel_->SetWindowActive(window && GetFocus() == window && !IsIconic(window), app.input_);
        if (app.console_.Pump(app.camera_, app.scene_)) {
            glutLeaveMainLoop();
            return;
        }
        glutPostRedisplay();
    });
    glutKeyboardFunc([](unsigned char key, int x, int y) {
        ImGui_ImplGLUT_KeyboardFunc(key, x, y);
        // Paste, undo and redo belong to the panel. The scene must not see them.
        if (ControlLetter(key, true)) return;
        if (ImGui::GetIO().WantCaptureKeyboard || ImGui::IsAnyItemActive()) return;
        if (key == 27) {
            if (Current().panel_->EditingTransform() || Current().input_.Flying()) return;
            glutLeaveMainLoop();
            return;
        }
        if (Current().panel_->EditingTransform()) return;
        const bool resetChord = glutGetModifiers() == (GLUT_ACTIVE_CTRL | GLUT_ACTIVE_SHIFT);
        Current().input_.Key(key, resetChord);
        glutPostRedisplay();
    });
    glutKeyboardUpFunc([](unsigned char key, int x, int y) {
        ImGui_ImplGLUT_KeyboardUpFunc(key, x, y);
        ControlLetter(key, false);
    });
    glutSpecialFunc([](int key, int x, int y) {
        ImGui_ImplGLUT_SpecialFunc(key, x, y);
        if (ImGui::GetIO().WantCaptureKeyboard || ImGui::IsAnyItemActive()) return;
        if (key == GLUT_KEY_F1) Current().panel_->Toggle();
        else if (key == GLUT_KEY_F2) Current().panel_->ResetLayout();
        else if (key == GLUT_KEY_F11) glutFullScreenToggle();
        else Current().input_.SpecialKey(key);
        glutPostRedisplay();
    });
    glutSpecialUpFunc(ImGui_ImplGLUT_SpecialUpFunc);
    glutMouseFunc([](int button, int state, int x, int y) {
        if (button == GLUT_RIGHT_BUTTON && state == GLUT_UP) Current().input_.EndFlight();
        ImGui_ImplGLUT_MouseFunc(button, state, x, y);
    });
    glutMotionFunc(ImGui_ImplGLUT_MotionFunc);
    glutPassiveMotionFunc(ImGui_ImplGLUT_MotionFunc);
    glutMouseWheelFunc(ImGui_ImplGLUT_MouseWheelFunc);
    glutCloseFunc([] {
        Current().scene_.model.reset();
        Current().panel_.reset();
        Current().renderer_.reset();
    });
}

void Application::Display()
{
    if (width_ <= 0 || height_ <= 0) return;
    const UINT dpi = GetDpiForWindow(WindowFromDC(wglGetCurrentDC()));
    panel_->SetUiScale(dpi ? dpi / 96.0f : 1.0f);
    panel_->DrawFrame(*renderer_, scene_, camera_, input_, width_, height_);
    glutSwapBuffers();
    if (panel_->QuitRequested()) glutLeaveMainLoop();
}
