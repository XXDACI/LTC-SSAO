#include "Renderer/Renderer.h"
#include "Model/Model.h"
#include "Graphics/ViewportTarget.h"
#include "Input/InputManager.h"
#include "Scene/SceneHistory.h"
#include "Debug/ControlPanel.h"
#include "Debug/Language.h"
#include <imgui.h>
#include <imgui_internal.h>
#include "Dependencies/ImGuizmo/ImGuizmo.h"
#include "Debug/DebugOverlay.h"
#include "Debug/DebugConsole.h"
#include <Windows.h>
#include <GL/freeglut.h>
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

void CheckLtc();

namespace {
void Require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void CheckControls()
{
    Scene scene;
    Camera camera;
    InputManager input(camera, scene);
    input.SpecialKey(GLUT_KEY_RIGHT);
    auto corners = scene.Light().GetCorners();
    Require(std::abs(corners[2].x - 1.30f) < 1e-5f && corners[0].y == 1.25f, "wrong corner");
    for (int i = 0; i < 210; ++i) {
        input.SpecialKey(GLUT_KEY_RIGHT);
        input.SpecialKey(GLUT_KEY_DOWN);
        input.SpecialKey(GLUT_KEY_PAGE_UP);
        input.Key('[');
    }
    Require(scene.Light().Width() == 10 && scene.Light().Height() == 0.2f, "size bounds");
    Require(scene.Light().Intensity() == 10 && scene.floor.Roughness() == 0.02f, "material bounds");
    camera.SetOrbit(10, 100, -100);
    Require(camera.Pitch() == 89 && camera.Radius() == 2, "orbit bounds");
    const auto start = scene.Light().GetCorners();
    input.Key('1');
    input.Key('2');
    scene.Light().Advance(2);
    Require(scene.floor.diffuse == cy::Vec3f(1,1,1) && scene.floor.specular == cy::Vec3f(1,1,1)
            && scene.Light().GetCorners() == start, "static defaults and retired keys");
    for (int fps : {30, 120}) {
        scene.Light().Seek(0);
        scene.Light().SetSweeping(true);
        for (int i = 0; i < 2*fps; ++i) scene.Light().Advance(1.0/fps);
        Require(std::abs(scene.Light().Phase() - 0.25) < 1e-8, "sweep frame independence");
        for (int i=0; i<4; ++i)
            Require(scene.Light().GetCorners()[i] == start[i] + cy::Vec3f(5,0,0), "light translated rigidly");
        scene.Light().Advance(6);
        Require(std::abs(scene.Light().Center().x) < 1e-5f, "sweep loop");
    }
    scene.Light().position = {1,3,-4};
    scene.Light().Seek(.25);
    Require(scene.Light().Center() == cy::Vec3f(6,3,-4), "the sweep swings around the position");
    // The ready-made pairs stand behind the target, one on each side, and look at it.
    const auto model = Model::Load(Model::Presets[0].path);
    for (float scale : {0.f, 1.f, 3.f}) for (int kind : {0,1}) for (int turn=0; turn<8; ++turn) {
        scene = {};
        if (scale > 0) {
            scene.model = model;
            scene.modelScale = scale;
            scene.modelPosition = {4,1,-6};
        }
        const auto target = scene.model ? scene.ModelPose().center : cy::Vec3f(0,1,2);
        const float a = turn*.785398f+.1f;
        const cy::Vec3f front(std::sin(a),0,std::cos(a)), side(std::cos(a),0,-std::sin(a));
        scene.SetLightPair(kind,target+front*20.f+cy::Vec3f(0,5,0));
        Require(scene.lights.size() == 2 && scene.selected == 0, "two lights");
        const auto left = scene.lights[0].Center()-target, right = scene.lights[1].Center()-target;
        Require(left.Dot(side) < -1 && right.Dot(side) > 1 && left.Dot(front) < 0 && right.Dot(front) < 0 && left.y > 0,
                "left and right behind the target");
        Require(std::abs(left.Length()-right.Length()) < .01f, "same distance");
        for (const auto& l : scene.lights) {
            const auto c = l.GetCorners();
            const auto facing = (c[1]-l.Center()).Cross(c[0]-l.Center()).GetNormalized();
            Require(facing.Dot((target-l.Center()).GetNormalized()) > .9999f && l.enabled && l.shadowPoints == 16, "aimed at the target");
            for (const auto& p : c) Require(p.y > 0, "above the floor");
        }
    }
    scene.modelScale = 100;
    scene.SetLightPair(0,{0,5,20});
    for (const auto& l : scene.lights) for (int i=0; i<3; ++i)
        Require(std::abs(l.position[i]) <= AreaLight::MaxPosition, "a pair stays inside the limits");
    // The list never gets empty or too long, and new lights do not hide in each other.
    scene = {};
    Require(!scene.RemoveLight(), "the last light stays");
    for (int i=1; i<Scene::MaxLights; ++i)
        Require(scene.AddLight() && scene.selected == i && scene.Light().shadowPoints == 16, "add a light");
    Require(!scene.AddLight() && scene.lights.size() == 4, "light limit");
    Require(!scene.DuplicateLight() && scene.lights.size() == 4, "copy limit");
    for (float x : {0.f,49.f,-50.f,50.f}) {
        Scene copies;
        copies.Light().position = {x,3,1};
        copies.Light().SetShape(AreaLight::Shape::Star);
        copies.Light().SetSize(10,10);
        copies.Light().yaw = 33;
        copies.Light().color = {.2f,.4f,.6f};
        copies.Light().shadowPoints = 7;
        for (int i=1; i<4; ++i) {
            Require(copies.DuplicateLight() && copies.selected == i, "copy a light");
            const auto& a = copies.lights[0];
            const auto& b = copies.Light();
            Require(b.shape == a.shape && b.Width() == a.Width() && b.yaw == a.yaw && b.color == a.color &&
                    b.shadowPoints == 7 && b.Intensity() == a.Intensity() && b.position.y == a.position.y &&
                    b.position.z == a.position.z && std::abs(b.position.x) <= AreaLight::MaxPosition, "copied settings");
            for (int j=0; j<i; ++j)
                Require(std::abs(copies.lights[j].position.x-b.position.x) > 10, "copies overlap");
            copies.selected = 0; // Copy the first one again. The places are taken by then.
        }
    }
    for (int i=0; i<4; ++i) for (int j=0; j<i; ++j)
        Require((scene.lights[i].Center()-scene.lights[j].Center()).Length() > 3, "new lights lie apart");
    input.SpecialKey(GLUT_KEY_RIGHT);
    Require(scene.lights[3].Width() == 2.6f && scene.lights[0].Width() == 2.5f, "keys change the selected light");
    scene.selected = 1;
    const auto third = scene.lights[2].position;
    Require(scene.RemoveLight() && scene.selected == 1 && scene.Light().position == third, "delete in the middle");
    scene.selected = 2;
    Require(scene.RemoveLight() && scene.selected == 1, "delete the last row");
    scene = {};
    input.Key('r');
    camera.SetOrbit(10, 100, -100);
    Require(camera.Radius()==2,"bare R must not reset");
    input.Key(18,true);
    Require(camera.Radius() == 20 && scene.Light().Width() == 2.5f &&
            scene.floor.specular == cy::Vec3f(1,1,1), "reset");
}

void CheckFlight()
{
    Camera camera;
    Scene scene;
    InputManager input(camera, scene);
    Require(camera.Fov() == 60 && camera.Speed() == 20 && camera.Sensitivity() == 0.07f &&
            camera.mode == Camera::Mode::Fly && !camera.smoothing && !camera.invertY, "camera defaults");
    camera.SetSpeed(5);
    camera.SetSensitivity(0.15f);
    camera.SetOrbit(0, 0, 20);
    const auto start = camera.Position();
    input.UpdateFlight(20, 20, 1, 1, 2, 0.1f);
    Require(start == camera.Position() && camera.Speed() == 5 && camera.Yaw() == 0, "inactive flight");
    input.BeginFlight();
    auto advance = [&](int steps, float f, float r) {
        for (int i=0; i<steps; ++i) input.UpdateFlight(0, 0, f, r, 0, 1.0f/steps);
    };
    advance(30, 1, 0);
    const auto end = camera.Position();
    Require(std::abs(end.z - 15) < 0.001f, "forward speed");
    advance(120, -1, 0);
    Require((camera.Position()-start).Length() < 0.001f, "frame independence");
    advance(60, 1, 1);
    Require(std::abs((camera.Position()-start).Length()-5) < 0.001f, "normalized diagonal");
    const auto eye = camera.Position();
    input.UpdateFlight(600, -1000, 0, 0, 100, 0.01f);
    Require(camera.Position() == eye && camera.Yaw() == -90 && camera.Pitch() == -89 &&
            camera.Speed() == Camera::MaxSpeed, "stationary look and speed clamp");
    input.UpdateFlight(0, 1500, 0, 0, -100, 0.01f);
    Require(camera.Pitch() == 89 && camera.Speed() == Camera::MinSpeed, "pitch and min speed");
    camera.SetSpeed(5);
    camera.Look(0, -89);
    advance(60, 1, 0);
    advance(60, 0, -1);
    Require((camera.Position() - eye - cy::Vec3f(5,0,-5)).Length() < 0.001f, "camera relative move");
    input.EndFlight();
    const auto stop = camera.Position();
    advance(30, -1, 1);
    Require(camera.Position() == stop, "movement after release");
}

void CheckNavigation()
{
    Scene scene;
    Camera camera;
    InputManager input(camera, scene);
    camera.mode = Camera::Mode::Walk;
    input.BeginFlight();
    const auto start = camera.Position();
    for (int i=0; i<60; ++i) input.UpdateFlight(1, 1, 1, 0, 0, 1.0f/60);
    Require(camera.Position().y == start.y && camera.Position().z < start.z &&
            camera.Position().x > start.x, "walk while turning must stay level");
    input.UpdateFlight(0,0,0,0,0,0.1f,1);
    Require(std::abs(camera.Position().y-start.y-2.f) < 0.0001f, "rise");
    input.UpdateFlight(0,0,0,0,0,0.1f,-1);
    Require(std::abs(camera.Position().y-start.y) < 0.0001f, "descend");
    camera.mode = Camera::Mode::Fly;
    input.UpdateFlight(0,0,1,0,0,0.1f);
    Require(camera.Position().y < start.y, "fly must obey pitch");
    camera = {};
    camera.invertY = true;
    input.UpdateFlight(100,100,0,0,0,0.01f);
    Require(camera.Yaw() == -7 && camera.Pitch() == 8, "sensitivity and inverted Y");
    camera = {};
    camera.smoothing = true;
    input.UpdateFlight(100,0,0,0,0,0.01f);
    Require(camera.Yaw() < 0 && camera.Yaw() > -7, "smoothing first step");
    for (int i=0; i<50; ++i) input.UpdateFlight(0,0,0,0,0,0.01f);
    Require(std::abs(camera.Yaw()+7) < 0.001f, "smoothing preserves total");
    input.UpdateFlight(100,0,0,0,0,0.01f);
    const float released = camera.Yaw();
    input.EndFlight();
    input.BeginFlight();
    input.UpdateFlight(0,0,0,0,0,0.01f);
    Require(camera.Yaw() == released, "smoothing leaked between gestures");
    RawMouse mouse;
    const HWND window = WindowFromDC(wglGetCurrentDC());
    Require(window && mouse.Start(window), "raw input registration");
    float dx=1, dy=1;
    Require(mouse.Read(dx,dy) && dx==0 && dy==0, "unexpected initial raw delta");
    mouse.Stop();
    Require(!mouse.Active() && !mouse.Read(dx,dy) && !mouse.Start(nullptr), "raw release/fallback");
    std::cout << "Navigation and raw input registration passed." << std::endl;
}

void CheckCommands()
{
    Camera camera;
    Scene scene;
    CommandParser parser("framecheck-presets");
    auto run = [&](const std::string& cmd) { return parser.Execute(cmd, camera, scene); };
    Require(run("help").find("light.size") != std::string::npos, "help");
    Require(run("  light.size  4 2 ").starts_with("[LIGHT]"), "set size");
    Require(run("light.width").find("width=4") != std::string::npos, "query width");
    run("light.intensity 10");
    run("material.roughness 0.15");
    run("camera.rotation -25 31");
    run("camera.radius 12");
    run("camera.fov 75");
    run("camera.mode walk");
    run("camera.smoothing on");
    run("camera.inverty on");
    run("camera.sensitivity 0.035");
    Require(camera.Fov() == 75 && camera.Sensitivity() == 0.035f && camera.smoothing &&
            camera.invertY && camera.mode == Camera::Mode::Walk, "navigation commands");
    run("camera.speed 8.5");
    run("camera.position 1.5 3 -4");
    Require(camera.Speed() == 8.5f && camera.Position() == cy::Vec3f(1.5f,3,-4), "camera commands");
    run("material.specular 0.7 0.6 0.5");
    run("material.diffuse 0.5 0.6 0.7");
    run("light.color 1 0.75 0.5");
    run("light.sweep on");
    Require(scene.Light().Sweeping(), "sweep command");
    run("light.phase 0.75");
    Require(!scene.Light().Sweeping() && scene.Light().Center().x == -5 &&
            scene.Light().color == cy::Vec3f(1,0.75f,0.5f), "seek and emission");
    const auto color = scene.floor.specular;
    const auto info = run("info");
    Require(scene.Light().Width() == 4 && scene.Light().Height() == 2 && scene.Light().Intensity() == 10 &&
            scene.floor.Roughness() == 0.15f && scene.floor.specular == cy::Vec3f(0.7f,0.6f,0.5f) &&
            camera.Yaw() == -25 && camera.Pitch() == 31 && camera.Radius() == 12, "settings");
    for (const char* cmd : {"light.size 6", "light.size 6 xyz", "light.width 0.1",
          "light.intensity 10.1", "material.roughness nan", "material.roughness 0.3x",
          "camera.fov 101", "camera.mode float", "camera.smoothing 42", "camera.sensitivity 0",
          "camera.inverty maybe", "camera.speed 0", "camera.speed 101", "camera.position 2 3 nan", "camera.rotation 50 90", "camera.radius inf", "camera.yaw 1e999",
          "material.diffuseanim on", "material.specularanim on", "light.phase 1.2", "light.sweep bad",
          "light.color 1 2 0", "material.specular 1 0 nan", "save ../bad", "reset extra", "load", "no-such-command"}) {
        Require(run(cmd).starts_with("[ERROR]"), cmd);
        Require(run("info") == info, "invalid command modified state");
    }
    run("light.sweep on");
    Require(run("save snapshot").starts_with("[SAVED]"), "save");
    run("reset");
    Require(camera.mode == Camera::Mode::Fly, "scene reset must restore Fly");
    Require(run("load snapshot").starts_with("[LOADED]"), "load");
    Require(run("info") == info && scene.floor.specular == color, "preset round trip");
    std::ofstream("framecheck-presets/ltc-broken.txt") << "LTC1\n1 2 3 0.5\n0 15 20\n0 1";
    Require(run("load broken").starts_with("[ERROR]") && run("info") == info, "partial load");
    run("light.reset");
    Require(scene.Light().Width() == 2.5f && scene.floor.Roughness() == 0.15f, "light reset scope");
    run("material.reset");
    Require(scene.floor.preset=="legacy" && scene.floor.legacy && scene.floor.Roughness()==.25f &&
            scene.floor.specular==cy::Vec3f(1,1,1) && camera.Radius()==12,"material reset scope");
    run("camera.reset");
    Require(camera.mode == Camera::Mode::Fly, "camera reset must restore Fly");
    Require(camera.Radius() == 20 && run("history").find("camera.reset") != std::string::npos, "history");
    std::ofstream("framecheck-presets/ltc-old.txt")
        << "LTC1\n4 2 3 0.2\n0 0 10\n1 0 1 0 1 0 0\n1 0 1 0 1 0 0\n";
    Require(run("load old").starts_with("[LOADED]") && camera.Speed() == 5 &&
            camera.Position() == cy::Vec3f(0,1,10), "legacy preset");
    std::ofstream("framecheck-presets/ltc-v2.txt")
        << "LTC2\n4 2 3 0.2\n0 0 10\n0 2 5 7\n1 0 1 0 1 0 0\n1 0 1 0 1 0 0\n";
    Require(run("load v2").starts_with("[LOADED]") && camera.Speed() == 7 &&
            camera.Fov() == 40 && camera.Position() == cy::Vec3f(0,2,5), "v2 preset");
    Require(scene.floor.ambient == 0, "old presets have no ambient light");
    std::ofstream("framecheck-presets/ltc-v3.txt")
        << "LTC3\n4 2 3 0.2\n0 0 10\n0 2 5 7\n60 0.07 1 0 0\n0.5 1 1 0 1 0 1\n1 0 0.3 1 1 1 1\n";
    Require(run("load v3").starts_with("[LOADED]") && !scene.Light().Sweeping() &&
            scene.floor.diffuse.x == 0.5f && scene.floor.specular.y == 0.3f, "legacy animation frozen");
    // Several lights. Every setting of every light survives a preset.
    run("reset");
    run("light.color 1 0.5 0.1");
    Require(run("light.add").ends_with("light=2/2") && scene.selected == 1, "add command");
    for (const char* cmd : {"light.shape star", "light.radius 0.7", "light.inner 0.3", "light.position -3.5 1.25 2",
          "light.rotation 40 -20 15", "light.color 0.1 0.4 1", "light.intensity 7.5", "light.points 9", "light.phase 0.3"})
        Require(run(cmd).starts_with("[LIGHT]"), cmd);
    Require(scene.lights[0].color.x == 1 && scene.lights[0].shadowPoints == 32 &&
            scene.lights[0].position == cy::Vec3f(0,2.5f,-2.5f), "the other light stays");
    run("light.add");
    run("light.enabled off");
    run("light.shape polygon");
    run("light.sides 9");
    run("light.duplicate");
    Require(scene.selected == 3 && !scene.Light().enabled && scene.Light().sides == 9, "duplicate command");
    run("light.shape ellipse");
    // Names may hold anything that a file or a label could trip over.
    scene.lights[0].name = "Key light";
    scene.lights[1].name = "\"a\\b\" ###x %s";
    scene.lights[3].name = "\xE4\xB8\xBB\xE7\x81\xAF";
    const auto many = run("light.list");
    Require(many.find("name=\"Key light\"") != std::string::npos, "name in the list");
    Require(std::ranges::count(many,'\n') == 3 && run("info").starts_with(many), "light list");
    for (const char* cmd : {"light.add", "light.duplicate", "light.select 0", "light.select 5", "light.select 1.5", "light.position 1 2",
          "light.position 0 51 0", "light.enabled maybe"}) {
        Require(run(cmd).starts_with("[ERROR]"), cmd);
        Require(run("light.list") == many, "invalid light command modified a light");
    }
    run("save lights");
    run("reset");
    Require(scene.lights.size() == 1 && run("light.remove").starts_with("[ERROR]"), "reset leaves one light");
    run("load lights");
    Require(run("light.list") == many && scene.selected == 0, "LTC15 light list");
    Require(scene.lights[1].name == "\"a\\b\" ###x %s" && scene.lights[2].name.empty(), "names survive a preset");
    std::ifstream saved("framecheck-presets/ltc-lights.txt");
    const std::string text((std::istreambuf_iterator<char>(saved)), {});
    // Cut the file anywhere: it either loads as a whole or changes nothing.
    for (size_t end=text.size()-2; end>text.size()-150; --end) {
        std::ofstream("framecheck-presets/ltc-cut.txt") << text.substr(0,text.rfind(' ',end));
        Require(run("load cut").starts_with("[ERROR]") && run("light.list") == many, "cut light list");
    }
    for (const auto& [good, bad] : {std::pair{"\n4\n","\n5\n"}, {"\n4\n","\n0\n"}, {"\n4\n","\n3\n"},
          {"1 -3.5 1.25 2\n","1 -3.5 99 2\n"}, {" 9\nstar"," 65\nstar"}, {"\nstar 6","\nmoon 6"},
          {"\"Key light\"","Key"}, {"\"Key light\"","\"Key\tlight\""},
          {"Key light","1234567890123456789012345678901234567890123456789"}}) {
        auto broken = text;
        const auto at = broken.rfind(good);
        Require(at != std::string::npos, "preset text");
        std::ofstream("framecheck-presets/ltc-badlight.txt") << broken.replace(at,std::strlen(good),bad);
        Require(run("load badlight").starts_with("[ERROR]") && run("light.list") == many, "bad light list");
    }
    // The ready-made pairs replace all lights and nothing else.
    const auto rest = [&] { return run("camera.info")+run("material.info")+run("shadow.info")+run("post.info")+run("ssao.info"); };
    const auto untouched = rest();
    Require(run("light.preset neon").starts_with("[ERROR]") && run("light.list") == many, "unknown pair");
    Require(run("light.preset warm-cool").ends_with("light=1/2") && scene.lights[1].shape == AreaLight::Shape::Rectangle, "warm and cool");
    Require(run("light.preset orange-blue").ends_with("light=1/2") && scene.lights[1].shape == AreaLight::Shape::Disk, "orange and blue");
    Require(rest() == untouched, "a pair changes only the lights");
    const auto pair = run("light.list");
    run("save pair");
    run("light.preset warm-cool");
    run("load pair");
    Require(run("light.list") == pair, "a pair survives a preset");
    run("load lights");
    run("light.select 2");
    run("light.remove");
    Require(scene.lights.size() == 3 && !scene.Light().enabled && scene.Light().sides == 9, "remove command");
    run("load snapshot");
    Require(scene.lights.size() == 1 && scene.Light().shadowPoints == 32, "a preset with one light replaces the list");
    run("light.add");
    run("light.demo");
    Require(scene.lights.size() == 1 && scene.Light().shape == AreaLight::Shape::Star, "demos show one light");
    run("quit");
    Require(parser.QuitRequested(), "quit");
}

void CheckReader()
{
    // A real Windows pipe left open on a partial command must not hold up shutdown.
    HANDLE input, writer;
    Require(CreatePipe(&input, &writer, nullptr, 0), "create test pipe");
    const auto original = GetStdHandle(STD_INPUT_HANDLE);
    Require(SetStdHandle(STD_INPUT_HANDLE, input), "redirect test input");
    Camera camera;
    Scene scene;
    {
        DebugConsole console;
        console.Start();
        const char batch[] = "light.width 4\r\nlight.width 5\nmaterial.roughness 0.";
        DWORD sent;
        Require(WriteFile(writer, batch, sizeof(batch) - 1, &sent, nullptr), "send commands");
        const auto deadline = GetTickCount64() + 3000;
        bool sawFirst = false;
        while (scene.Light().Width() != 5 && GetTickCount64() < deadline) {
            console.Pump(camera, scene);
            if (scene.Light().Width() == 4) sawFirst = true;
            Sleep(1);
        }
        Require(sawFirst && scene.Light().Width() == 5, "ordered console input");
        Sleep(30);
        console.Pump(camera, scene);
        Require(scene.floor.Roughness() == 0.25f, "partial input applied");
    }
    SetStdHandle(STD_INPUT_HANDLE, original);
    CloseHandle(writer);
    CloseHandle(input);
}

using Pixels = std::vector<unsigned char>;
Pixels ReadFrame()
{
    Pixels pixels(960 * 540 * 4);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, 960, 540, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    Require(glGetError() == GL_NO_ERROR, "OpenGL error");
    return pixels;
}

void CheckFrames()
{
    Renderer renderer;
    Require(renderer.Initialize(), "initialize renderer");
    Camera camera;
    Scene scene;
    InputManager input(camera, scene);
    auto draw = [&] {
        // Keep the original 40-degree composition as a separate LTC rendering baseline.
        camera.SetFov(40);
        renderer.Render(scene, camera, 960, 540);
        DebugOverlay::Draw(scene, camera, 960, 540);
    };
    auto special = [&](int k) { input.SpecialKey(k); };
    auto key = [&](unsigned char k) { input.Key(k); };


    Pixels initial;
    auto capture = [&](const std::string& name) {
        draw();
        const auto pixels = ReadFrame();
        draw();
        Require(pixels == ReadFrame(), "first draw differs from second draw");
        if (name == "initial") initial = pixels;
        else Require((initial == pixels) == (name == "reset"), "unexpected frame difference");
        std::ofstream file(name + ".rgba", std::ios::binary);
        file.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
        Require(file.good(), "write frame");
    };
    capture("initial");
    camera.SetFov(60);
    renderer.Render(scene, camera, 960, 540);
    DebugOverlay::Draw(scene, camera, 960, 540);
    Require(initial != ReadFrame(), "FOV must change projection");
    for (int i=0; i<18; ++i) special(GLUT_KEY_RIGHT);
    for (int i=0; i<8; ++i) special(GLUT_KEY_DOWN);
    special(GLUT_KEY_PAGE_UP);
    key(']');
    capture("wide");
    // Recreate the old orbit shot independently of the new mouse bindings.
    camera.SetOrbit(-27.5f, 31, 20.0f - 142 * 0.03f);
    capture("orbit");
    scene.Light().Seek(0.25);
    capture("moved");
    input.Key('R',true);
    capture("reset");

    // Equivalent console and direct setter edits must produce the same back buffer.
    CommandParser commands;
    commands.Execute("light.width 4", camera, scene);
    commands.Execute("light.intensity 3", camera, scene);
    commands.Execute("material.roughness 0.12", camera, scene);
    draw();
    const auto viaConsole = ReadFrame();
    Require(viaConsole != initial, "no console rendering change");
    std::ofstream("console.rgba", std::ios::binary).write(
        reinterpret_cast<const char*>(viaConsole.data()), viaConsole.size());
    input.Key('r',true);
    scene.Light().SetSize(4, 2.5f);
    scene.Light().SetIntensity(3);
    scene.floor.SetRoughness(0.12f);
    draw();
    Require(viaConsole == ReadFrame(), "different setter and console frames");
}
void CheckSweepFrames()
{
    Renderer renderer;
    Require(renderer.Initialize(), "sweep renderer");
    Camera camera;
    Scene scene;
    scene.floor.ambient = 0; // These checks isolate the area light.
    auto shot = [&](const char* name) {
        renderer.Render(scene, camera, 960, 540);
        auto pixels = ReadFrame();
        std::ofstream file(std::string(name) + ".rgba", std::ios::binary);
        file.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
        Require(file.good(), "save sweep frame");
        return pixels;
    };
    // Readback uses a bottom-left origin. Split at the horizon between panel and floor.
    auto peakX = [](const Pixels& pixels, int first, int last) {
        double weight = 0, weightedX = 0;
        for (int y=first; y<last; ++y) for (int x=0; x<960; ++x) {
            const int v = pixels[4*(960*y+x)];
            if (v < 100) continue;
            weight += v;
            weightedX += v*x;
        }
        Require(weight > 0, "empty bright region");
        return weightedX / weight;
    };
    const auto center = shot("center");
    scene.Light().SetSweeping(true);
    scene.Light().Advance(2);
    const auto right = shot("right");
    scene.Light().Advance(4);
    const auto left = shot("left");
    scene.Light().SetSweeping(false);
    scene.Light().Advance(3);
    Require(left == shot("paused"), "unstable pause");
    for (int y : {0,270}) {
        const auto a = peakX(left,y,y+270), b = peakX(center,y,y+270), c = peakX(right,y,y+270);
        std::cout << (y ? "Emitter" : "Floor") << " bright X: " << a << ", " << b << ", " << c << std::endl;
        Require(a < b-25 && b < c-25, "light and reflection must both shift");
    }
    scene.Light().Seek(0);
    Require(center == shot("centered"), "center must match initial frame");
    scene.Light().color = {1,0,0};
    const auto red = shot("red");
    for (size_t i=0; i<red.size(); i+=4)
        Require(red[i] == center[i] && !red[i+1] && !red[i+2], "emission must tint both paths");
    scene.Light().color = {1,1,1};
    camera.SetPosition(camera.Position()+cy::Vec3f(2,0,0));
    Require(shot("viewpoint") != center && scene.Light().Center().x == 0, "camera-only comparison");
    Require(scene.floor.specular == cy::Vec3f(1,1,1) && scene.floor.diffuse == cy::Vec3f(1,1,1),
            "lighting changed material");
}

void CheckModel()
{
    namespace fs=std::filesystem;
    const fs::path path(u8"framecheck-presets/\u6a21\u578b sample.OBJ");
    const auto u8=path.u8string();
    const std::string load="model.load \""+std::string(u8.begin(),u8.end())+"\"";
    const std::string quad="v 0 0 0\nv 2 0 0\nv 2 2 0\nv 0 2 0\n";
    auto write=[&](const std::string& s) {
        std::ofstream out(path,std::ios::binary);
        out<<s;
        Require(out.good(),"model fixture");
    };
    write("\xef\xbb\xbf"+quad+"vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\nvn 0 0 2\n"
          "f -4/1/1 -3/2/1 -2/3/1 -1/4/1 # quad\n");
    auto mesh=ReadObj(path);
    Require(mesh.vertices.size()==4 && mesh.indices.size()==6 && mesh.generated==0 && mesh.textured==4,
            "indexed OBJ quad");
    Require(mesh.vertices[2].normal.z==1 && mesh.vertices[2].uv.y==1 && mesh.vertices[0].position.x==-1,
            "model normal UV and bounds");
    write(quad+"v 1 .5 0\ns 1\nf 1 2 3 5 4\n");
    mesh=ReadObj(path);
    float area=0;
    for (size_t i=0;i<mesh.indices.size();i+=3) {
        auto pos=[&](size_t k){return mesh.vertices[mesh.indices[i+k]].position;};
        area+=(pos(1)-pos(0)).Cross(pos(2)-pos(0)).z*.5f;
    }
    Require(mesh.indices.size()==9 && std::abs(area-2.5f)<.001f,"concave OBJ");
    write(quad+"s 1\nf 1 2 3\nf 3 4 1\n");
    mesh=ReadObj(path);
    Require(mesh.generated==4 && mesh.vertices.size()==4,"smooth vertices reused");
    write(quad+"s off\nf 1 2 3\nf 3 4 1\n");
    Require(ReadObj(path).vertices.size()==6,"hard edges preserved");

    Renderer renderer;
    Require(renderer.Initialize(),"model renderer");
    Camera camera;
    Scene scene;
    CommandParser parser("framecheck-presets");
    auto run=[&](const std::string& line) {
        auto result=parser.Execute(line,camera,scene);
        if (result.starts_with("[ERROR]")) throw std::runtime_error(result);
        return result;
    };
    auto shot=[&](const char* file=nullptr) {
        renderer.Render(scene,camera,960,540);
        auto pixels=ReadFrame();
        Require(glGetError()==GL_NO_ERROR,"model GL state");
        if (file) {
            std::ofstream out(file,std::ios::binary);
            out.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
            Require(out.good(),"model image");
        }
        return pixels;
    };
    auto settingsMatch=[&](const Camera& saved) {
        return camera.Speed()==saved.Speed() && camera.Fov()==saved.Fov() &&
               camera.Sensitivity()==saved.Sensitivity() && camera.mode==saved.mode &&
               camera.invertY==saved.invertY && camera.smoothing==saved.smoothing;
    };
    auto unchanged=[&](const Camera& saved) {
        Require(settingsMatch(saved) && camera.Position()==saved.Position() &&
                camera.Pitch()==saved.Pitch() && camera.Yaw()==saved.Yaw() &&
                camera.Radius()==saved.Radius(),"model command changed camera");
    };
    camera.SetSpeed(36.38f);
    camera.SetFov(46);
    camera.SetSensitivity(.12f);
    camera.SetPosition({-18.77f,5.53f,2.41f});
    camera.Look(23,-11);
    camera.mode=Camera::Mode::Walk;
    camera.invertY=camera.smoothing=true;
    const Camera custom=camera;
    Require(parser.Execute("model.view",camera,scene).starts_with("[ERROR]"),"focus without model");
    run(load);
    unchanged(custom);
    Require(scene.modelPosition==cy::Vec3f(0,0,2),"default placement");
    run("model.view");
    Require(camera.Radius()==5.5f && settingsMatch(custom),"focus changed settings");
    const auto original=shot("model-quad.rgba");
    Require(original[4*(270*960+480)]>40,"lit vertical surface");
    // A vertical plane still sees light below its upper edge. With the floor
    // horizon left enabled the top of this 2-unit panel would lose energy.
    run("light.size 2.5 5");
    auto vertical=shot();
    Require(vertical!=original, "vertical light clipping");
    run("light.size 2.5 2.5");
    auto old=std::weak_ptr<const Model>(scene.model);
    Require(run("save withmodel").find("session-only")!=std::string::npos,"model save notice");
    run("load withmodel");
    Require(scene.model==old.lock(),"preset keeps session model");
    Require(shot()==original,"preset keeps framing");
    Require(parser.Execute("model.roughness 2",camera,scene).starts_with("[ERROR]") &&
            parser.Execute("model.color -1 0 0",camera,scene).starts_with("[ERROR]") &&
            shot()==original,"invalid model material");
    const auto eye=camera.Position();
    for (auto face: {"f 1 2 5", "f 0 2 3", "f 1/9 2 3", "f 1//2 2 3", "f 1 1 3",
                     "v nan 0 0", "f 1 2", "f 1 2 -9", ""}) {
        write(quad+face);
        Require(parser.Execute(load,camera,scene).starts_with("[ERROR]"),"bad OBJ accepted");
    }
    fs::remove(path);
    for (auto bad : {load,std::string("model.load"),std::string("model.load other.fbx")})
        Require(parser.Execute(bad,camera,scene).starts_with("[ERROR]"),"missing model accepted");
    Require(scene.model==old.lock() && camera.Position()==eye && original==shot(),"failed load retained model");
    camera=custom;
    scene.modelPosition={3,0,6};
    std::cout << run("model.demo") << std::endl;
    unchanged(custom);
    Require(scene.modelPosition==cy::Vec3f(0,0,2.5f),"demo vase placement");
    camera=Camera{};
    run("model.demo");
    unchanged(Camera{});
    shot("model-start.rgba");
    camera=custom;
    camera.SetFov(30);
    run("model.view");
    Require(camera.Fov()==30 && camera.Radius()>7.7f,"narrow FOV");
    shot("model-narrow.rgba");
    camera=custom;
    run("model.view");
    Require(settingsMatch(custom),"focus reset settings");
    Require(run("model.info").find("277440 triangles")!=std::string::npos,"demo geometry");
    Require(old.expired() && scene.model,"replacement release");
    auto first=shot("model-demo.rgba");
    Require(first==shot(),"model stability");
    const Camera focused=camera;
    run("model.scale 1.5");
    const auto enlarged=shot();
    Require(first!=enlarged,"GPU uniform scale");
    run("model.rotation 37 -49 18");
    Require(shot()!=enlarged,"GPU model rotation");
    run("model.position 1 0.25 3");
    const auto pose=scene.ModelPose();
    const auto geometry=ReadObj(Model::Presets[0].path);
    float bottom=100.f;
    for (const auto& v:geometry.vertices) {
        const auto world=pose.rotation*(v.position*scene.modelScale)+pose.translation;
        bottom=(std::min)(bottom,world.y);
    }
    Require(std::abs(bottom-.25f)<1e-5f && std::abs(pose.center.x-1.f)<1e-5f &&
            std::abs(pose.center.z-3.f)<1e-5f,"transformed floor clearance");
    for (auto bad: {"model.rotation 0 181 0","model.scale 0","model.scale -5","model.scale nan",
                    "model.scale inf","model.scale 1e30","model.scale 1e99","model.position 2 3 99"})
        Require(parser.Execute(bad,camera,scene).starts_with("[ERROR]"),"invalid model transform");
    Require(scene.modelScale==1.5f,"rejected scale changed the model");
    // No product maximum. Check the numerical behavior well past the old 4x limit.
    for (float value : {5.f,10.f,20.f,50.f,100.f,500.f,1000.f,1e4f,1e6f,1e9f,1e15f}) {
        camera=Camera{};
        run("model.scale "+std::to_string(value));
        Require(scene.modelScale==value,"unlimited scale");
        const auto pose=scene.ModelPose();
        float low=(std::numeric_limits<float>::max)();
        for (const auto& v:geometry.vertices)
            low=(std::min)(low,(pose.rotation*(v.position*value)+pose.translation).y);
        Require(std::abs(low-.25f)<=(std::max)(1e-5f,value*1e-6f),"scaled ground clearance");
        shot();
        const auto before=camera.Position();
        const auto focus=parser.Execute("model.view",camera,scene);
        const bool ok=!focus.starts_with("[ERROR]");
        Require(ok || camera.Position()==before,"failed focus moved camera");
        Require(ok==(value<2e6f),"focus precision limit");
        shot();
        std::cout<<"scale "<<value<<" ground error "<<low-.25f<<" focus "<<ok
                 <<" radius "<<camera.Radius()<<" wanted "<<value*5.5f<<std::endl;
    }
    camera=focused;
    run("model.scale 1.5");
    const auto transformed=shot();
    run("model.color 1 0 0");
    run("model.roughness 0.82");
    run("model.material.reset");
    Require(scene.modelScale==1.5f && scene.modelPosition==cy::Vec3f(1,.25f,3) &&
            scene.modelRotation==cy::Vec3f(37,-49,18) && transformed==shot(),"model material reset");
    unchanged(focused);
    run("model.reload");
    Require(transformed==shot(),"reload lost pose");
    run("save transformed");
    run("load transformed");
    Require(scene.modelDemoMaterial && scene.modelScale==1.5f && scene.modelRotation.x==37,
            "preset lost session pose");
    run("model.view");
    Require(std::abs(camera.Radius()-focused.Radius()*1.5f)<1e-4f,"scaled focus distance");
    camera=focused;
    run("model.color 0.7 0.2 0.3");
    run("model.transform.reset");
    Require(scene.modelPosition==Scene::BuiltinStart && scene.modelScale==1 &&
            scene.modelRotation==cy::Vec3f(0.f) && scene.modelTint.x==.7f,"model transform reset");
    run("model.material.reset");
    Require(shot()==first,"demo reset must restore original render");
    std::cout<<"Model transforms, ground clearance, scaled focus and resets passed."<<std::endl;
    scene.modelPosition.x+=4;
    Require(shot()[4*(270*960+481)+1]!=first[4*(270*960+481)+1],"GPU model translation");
    scene.modelPosition=Scene::BuiltinStart;
    const auto i=4*(270*960+480);
    Require(first[i+1]>first[i]+10 && first[i+1]>30,"lit teal model");
    run("model.roughness 0.77");
    Require(first!=shot("model-rough.rgba"),"model roughness");
    run("model.roughness 0.24");
    run("model.color 0.9 0.32 0.16");
    Require(first!=shot("model-color.rgba"),"model tint");
    run("model.color 0.28 0.68 0.68");
    unchanged(focused);
    run("light.phase 0.06");
    Require(first!=shot("model-light.rgba") && shot()[i+1]!=first[i+1],"model area light");
    run("light.phase 0.84");
    camera.SetOrbit(-114,41,4.4f);
    Require(first!=shot("model-top.rgba") && shot()[i+1]>20,"model orbit");
    run("model.view");
    Require(first==shot(),"model refocus");
    run("light.intensity 0");
    Require(scene.floor.ambient==.02f,"default ambient");
    run("material.ambient 0");
    const auto dark=shot();
    for(size_t k=0;k<dark.size();k+=4)
        Require(!(dark[k]||dark[k+1]||dark[k+2]),"model survives lights off");
    // The model shares the floor ambient, also over the legacy floor, which has none.
    run("material.ambient 0.02");
    const auto filled=shot("model-ambient.rgba");
    Require(filled[i+1]>20 && filled[i+1]>filled[i],"model ambient light");
    scene.floor.legacy=true;
    const auto legacy=shot();
    Require(std::abs(int(legacy[i+1])-int(filled[i+1]))<=1 && !legacy[4*(20*960+20)+1],"model ambient over legacy floor");
    scene.floor.legacy=false;
    run("material.ambient 0");
    Require(shot()==dark,"ambient back to zero");
    run("material.reset");
    run("light.intensity 6");
    old=scene.model;
    run("model.clear");
    unchanged(focused);
    Require(old.expired() && !scene.model && shot("model-empty.rgba")!=first,"model clear");
    const Camera beforeSwitch=camera;
    const auto lightCenter=scene.Light().Center();
    const auto floorColor=scene.floor.base;
    for (const auto& item: Model::Presets) {
        const auto status=run(std::string("model.load ")+item.path);
        Require(scene.model->Builtin()==&item && scene.modelPosition==Scene::BuiltinStart,
                "model picker selection");
        unchanged(beforeSwitch);
        Require(scene.Light().Center()==lightCenter && scene.floor.base==floorColor,"picker changed scene");
        if (&item==&Model::Presets[1])
            Require(status.find("35634 triangles")!=std::string::npos &&
                    scene.model->Height()>.95f && scene.model->Height()<1.f,"teapot orientation");
        const auto pixels=shot();
        run("model.clear");
        Require(pixels!=shot(),"built-in invisible");
    }

    // FBX 7400 binary triangle with zlib-compressed coordinates and indices.
    run("model.load Tests/Triangle.fbx");
    Require(scene.model && scene.model->Height()==1.f &&
            scene.model->Info().find("1 triangles")!=std::string::npos,"binary FBX");
    run("model.clear");
    // Two instances of a quad in a Z-up file, one translated by three units.
    const fs::path fbx(u8"framecheck-presets/\u6a21\u578b pair.FbX");
    const auto fbxName=fbx.u8string();
    const std::string openFbx="model.load \""+std::string(fbxName.begin(),fbxName.end())+"\"";
    std::ofstream(fbx,std::ios::binary) << R"FBX(; FBX 7.4.0 project file
FBXHeaderExtension: {
    FBXHeaderVersion: 1003
    FBXVersion: 7400
}
GlobalSettings: {
    Properties70: {
        P: "UpAxis", "int", "Integer", "",2
        P: "UpAxisSign", "int", "Integer", "",1
        P: "FrontAxis", "int", "Integer", "",1
        P: "FrontAxisSign", "int", "Integer", "",-1
        P: "CoordAxis", "int", "Integer", "",0
        P: "CoordAxisSign", "int", "Integer", "",1
    }
}
Objects: {
    Geometry: 100, "Geometry::Quad", "Mesh" {
        Vertices: *12 { a: 0,0,0,1,0,0,1,0,2,0,0,2 }
        PolygonVertexIndex: *4 { a: 0,1,2,-4 }
    }
    Model: 200, "Model::Left", "Mesh" {
        Version: 232
    }
    Model: 201, "Model::Right", "Mesh" {
        Version: 232
        Properties70: {
            P: "Lcl Translation", "Lcl Translation", "", "A",3,0,0
        }
    }
}
Connections: {
    C: "OO",100,200
    C: "OO",100,201
    C: "OO",200,0
    C: "OO",201,0
}
)FBX";
    const auto pair=ReadFbx(fbx);
    Require(pair.indices.size()==12 && pair.generated==8 && pair.dimensions.x==2.f &&
            pair.dimensions.y==1.f && pair.dimensions.z==0.f,"FBX instances, up axis and normals");
    run(openFbx);
    Require(scene.model && !scene.model->Builtin() && scene.modelPosition==Scene::ModelStart,
            "custom FBX model");
    unchanged(beforeSwitch);
    run("model.color 0.2 0.6 0.8");
    run("model.roughness 0.45");
    run("model.position -1 0.2 2");
    run("model.rotation 10 15 30");
    run("model.scale 1.25");
    const auto rendered=shot();
    run("model.reload");
    Require(shot()==rendered && scene.modelRoughness==.45f && scene.modelTint.x==.2f,
            "FBX reload changed material");
    const auto lastModel=scene.model;
    std::ofstream(fbx,std::ios::binary) << "invalid file";
    Require(parser.Execute("model.reload",camera,scene).starts_with("[ERROR]") &&
            parser.Execute(openFbx,camera,scene).starts_with("[ERROR]") &&
            scene.model==lastModel && rendered==shot(),"failed FBX load rollback");
    run("model.transform.reset");
    run("model.material.reset");
    Require(scene.modelPosition==Scene::ModelStart && scene.modelTint==cy::Vec3f(.76f,.78f,.80f)
            && scene.modelRoughness==.32f && scene.modelScale==1.f,"custom model reset defaults");
    fs::remove(fbx);
    run("model.clear");
    Require(shot()!=rendered,"FBX invisible");
    std::cout<<"Model picker, FBX transforms, reload and rollback passed."<<std::endl;
    run("model.load Assets/Models/Flute.obj");
    Require(scene.modelPosition==Scene::BuiltinStart,"built-in vase placement");
    run("reset");
    Require(!scene.model && camera.Speed()==20,"model reset");
    std::cout<<"Model CPU, Unicode load, rollback, lighting and lifetime checks passed."<<std::endl;
}

// Phase 19. One point gives the hard shadow, checked against plane geometry and
// rays traced on the CPU. More points are checked against rays to the whole light.
void CheckShadows()
{
    constexpr int W=960, H=540;
    Renderer renderer;
    Require(renderer.Initialize(),"shadow renderer");
    Camera camera;
    Scene scene;
    CommandParser parser("framecheck-presets");
    auto run=[&](const std::string& line) {
        auto result=parser.Execute(line,camera,scene);
        if (result.starts_with("[ERROR]")) throw std::runtime_error(result);
        return result;
    };
    Require(scene.Light().shadowPoints==32,"default shadow points");
    run("material.ambient 0"); // These checks isolate the area light.
    int points=1;
    auto shot=[&](const char* file=nullptr) {
        scene.Light().shadowPoints=points;
        renderer.Render(scene,camera,W,H);
        auto pixels=ReadFrame();
        if (file) {
            std::ofstream out(file,std::ios::binary);
            out.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
        }
        return pixels;
    };
    auto pair=[&](Pixels& on, Pixels& off) {
        scene.shadow.enabled=true;
        on=shot();
        scene.shadow.enabled=false;
        off=shot();
        scene.shadow.enabled=true;
    };
    Pixels on,off;
    pair(on,off);
    Require(on==off,"shadows changed an empty scene");

    // A thin upright board, one unit wide and high, at z = 2.5.
    std::ofstream("framecheck-presets/board.obj")
        << "v 0 0 0\nv 2 0 0\nv 2 2 0\nv 0 2 0\ns off\nf 1 2 3 4\n";
    run("model.load framecheck-presets/board.obj");
    run("model.scale 0.5");
    run("model.position 0 0 2.5");
    camera.SetOrbit(0,80,12);
    camera.SetTarget({0,0,4});
    // 0 = shadow, 1 = same light as without shadows, -1 = on the edge.
    auto at=[&](float x, float z) {
        const auto clip=camera.Frame(float(W)/H).viewProjection*cy::Vec4f(x,0,z,1);
        const int px=int((clip.x/clip.w*.5f+.5f)*W), py=int((clip.y/clip.w*.5f+.5f)*H);
        Require(px>=0 && px<W && py>=0 && py<H,"shadow probe outside view");
        const size_t i=4*(size_t(W)*py+px);
        Require(off[i]>8,"probe needs light");
        return on[i]==0 ? 0 : on[i]==off[i] ? 1 : -1;
    };
    // Similar triangles: the light center is 5 behind the board and 2.5 high.
    // The top edge lands at z = 2.5 + 5 * 1 / (2.5 - 1) = 5.83.
    auto checkBoard=[&](const char* what) {
        pair(on,off);
        const float lx=scene.Light().Center().x;
        const auto project=[&](float x, float z) { return lx+(x-lx)*(z+2.5f)/5.f; };
        for (float z : {2.6f,3.f,4.f,5.f,5.75f})
            for (float x : {-.45f,0.f,.45f})
                Require(at(project(x,z),z)==0,what);
        for (float x : {-.4f,0.f,.4f}) Require(at(project(x,5.92f),5.92f)==1,what);
        for (float z : {3.f,4.f,5.f})
            for (float x : {-.56f,.56f}) Require(at(project(x,z),z)==1,what);
        Require(at(0,1.8f)==1,what); // In front of the board.
    };
    checkBoard("board shadow edge");
    scene.Light().Seek(.25);
    camera.SetTarget({-2,0,4});
    checkBoard("shadow follows the light");
    scene.Light().Seek(0);
    camera.SetTarget({0,0,4});
    for (int i=0;i<int(std::size(AreaLight::Names));++i) {
        scene.Light().SetShape(AreaLight::Shape(i));
        checkBoard(AreaLight::Names[i]);
    }
    scene.Light()={};
    scene.Light().SetSize(4,1.5f);
    scene.Light().roll=30;
    checkBoard("light size and roll keep the center shadow");
    scene.Light()={};
    run("model.position 1.5 0 2.5");
    pair(on,off);
    Require(at(1.5f*1.5f,5)==0 && at(0,5)==1,"shadow follows the model");
    run("model.clear");
    pair(on,off);
    Require(on==off,"shadow left behind after clearing");

    struct Occluder { std::vector<cy::Vec3f> p; cy::Vec3f center; float radius; };
    auto occluder=[&](const char* path) {
        const auto pose=scene.ModelPose();
        const auto mesh=ReadObj(path);
        Occluder o{{},pose.center,scene.model->Radius()*scene.modelScale};
        for (auto k:mesh.indices)
            o.p.push_back(pose.rotation*(mesh.vertices[k].position*scene.modelScale)+pose.translation);
        return o;
    };
    auto trace=[](const Occluder& body, const cy::Vec3f& o, const cy::Vec3f& d, float limit, bool any, cy::Vec3f& n) {
        const auto& p=body.p;
        const auto c=body.center-o;
        const float along=c.Dot(d);
        if ((c-d*along).Length()>body.radius*1.001f) return limit;
        for (size_t i=0;i<p.size();i+=3) {
            const auto e=p[i+1]-p[i], f=p[i+2]-p[i], h=d.Cross(f);
            const float det=e.Dot(h);
            if (std::abs(det)<1e-14f) continue;
            const auto s=o-p[i];
            const float u=s.Dot(h)/det;
            if (u<0 || u>1) continue;
            const auto q=s.Cross(e);
            const float v=d.Dot(q)/det, t=f.Dot(q)/det;
            if (v<0 || u+v>1 || t<=0 || t>=limit) continue;
            limit=t;
            n=e.Cross(f);
            if (any) return limit;
        }
        return limit;
    };
    // Self shadowing and curved outlines against brute-force rays.
    auto compare=[&](const char* path, const std::string& scale, float phase, float bias) {
        scene={};
        scene.floor.ambient=0;
        run(std::string("model.load ")+path);
        run("model.scale "+scale);
        run("model.rotation 0 35 0");
        scene.Light().Seek(phase);
        scene.Light().SetIntensity(10);
        scene.post.exposure=3;
        scene.shadow.bias=bias;
        const float size=scene.modelScale;
        camera=Camera{};
        camera.SetFov(35);
        camera.SetOrbit(105,30,(std::max)(2.f,4.5f*size));
        const auto pose=scene.ModelPose();
        camera.SetTarget(pose.center);
        pair(on,off);
        const auto mesh=occluder(path);
        const auto frame=camera.Frame(float(W)/H);
        const auto inverse=frame.viewProjection.GetInverse();
        const auto eye=camera.Position(), lamp=scene.Light().Center();
        int body=0, floor=0, shade=0, wrong=0, wrongBody=0;
        for (int y=6;y<H;y+=13) for (int x=6;x<W;x+=13) {
            const size_t i=4*(size_t(W)*y+x);
            if (off[i]<6 || (on[i]!=0 && on[i]!=off[i])) continue; // Unlit or filtered edge.
            const auto far4=inverse*cy::Vec4f(2*(x+.5f)/W-1,2*(y+.5f)/H-1,1,1);
            const auto d=(cy::Vec3f(far4.x,far4.y,far4.z)/far4.w-eye).GetNormalized();
            cy::Vec3f n(0,1,0);
            const float ground=d.y<0 ? -eye.y/d.y : 1e9f;
            const float t=trace(mesh,eye,d,ground,false,n);
            if (t>1e8f) continue;
            if (d.z<0 && (lamp.z-eye.z)/d.z<t) continue; // The panel may be in front.
            if (n.Dot(d)>0) n=-n;
            const auto hit=eye+d*t+n.GetNormalized()*(2e-3f*size);
            const auto to=lamp-hit;
            cy::Vec3f unused;
            const float distance=to.Length();
            const bool blocked=trace(mesh,hit,to/distance,distance,true,unused)<distance;
            const bool bad=blocked!=(on[i]==0);
            (t<ground ? body : floor)++;
            shade+=blocked;
            wrong+=bad;
            wrongBody+=bad && t<ground;
        }
        const int total=body+floor;
        std::cout<<"Shadow rays "<<path<<" x"<<scale<<" phase "<<phase<<" bias "<<bias<<": "<<total
                 <<" probes, "<<body<<" on model, "<<shade<<" blocked, "<<wrong<<" differ ("
                 <<wrongBody<<" on model)"<<std::endl;
        Require(body>40 && floor>200 && shade>30,"shadow ray coverage");
        return float(wrong)/total;
    };
    const auto teapot=Model::Presets[1].path, torus=Model::Presets[2].path;
    Require(compare(teapot,"1",0,2)<.01f,"teapot shadow");
    Require(compare(teapot,"1",.25f,2)<.01f,"teapot shadow, side light");
    Require(compare(torus,"1",.84f,2)<.01f,"torus shadow");
    Require(compare(torus,"0.25",0,2)<.02f,"small torus shadow");

    // Soft shadows. On a diffuse floor the lit fraction is an integral over the
    // light. A dense grid of rays gives it without depth maps or SurfacePoints.
    auto soft=[&](const char* path, AreaLight::Shape shape, float width, float height, float phase, float limit) {
        scene={};
        scene.floor.ambient=0;
        run(std::string("model.load ")+path);
        run("model.rotation 0 35 0");
        run("material.diffuse 1 1 1");
        run("material.specular 0 0 0");
        run("post.tone linear");
        run("post.dither off");
        scene.Light().SetShape(shape);
        scene.Light().SetSize(width,height);
        scene.Light().Seek(phase);
        camera=Camera{};
        camera.SetFov(50);
        camera.SetOrbit(0,70,9);
        camera.SetTarget({-.3f*scene.Light().Center().x,0,4});
        const auto mesh=occluder(path);
        const auto corners=scene.Light().GetCorners();
        const auto inside=[&](float x, float y) {
            bool in=false;
            for (size_t i=0,j=corners.size()-1;i<corners.size();j=i++) {
                const auto &a=corners[i], &b=corners[j];
                if ((a.y>y)!=(b.y>y) && x<(b.x-a.x)*(y-a.y)/(b.y-a.y)+a.x) in=!in;
            }
            return in;
        };
        std::vector<cy::Vec3f> lamp;
#ifdef _DEBUG
        constexpr int G=8;
#else
        constexpr int G=16;
#endif
        const auto c=scene.Light().Center();
        for (int i=0;i<G;++i) for (int j=0;j<G;++j) {
            const float x=c.x+width*((i+.5f)/G-.5f), y=c.y+height*1.34f*((j+.5f)/G-.5f);
            if (inside(x,y)) lamp.push_back({x,y,c.z});
        }
        const auto inverse=camera.Frame(float(W)/H).viewProjection.GetInverse();
        const auto eye=camera.Position();
        // Brightest unclipped exposure.
        run("shadow.enabled off");
        for (scene.Light().SetIntensity(.5f);scene.Light().Intensity()<9;scene.Light().SetIntensity(scene.Light().Intensity()*1.3f)) {
            const auto p=shot();
            if (*std::max_element(p.begin(),p.end(),[](auto a,auto b){return (a==255?0:a)<(b==255?0:b);})>235) break;
        }
        const auto open=shot();
        run("shadow.enabled on");
        struct Probe { size_t i; float expected; };
        std::vector<Probe> probes;
        for (int y=9;y<H;y+=24) for (int x=9;x<W;x+=24) {
            const size_t i=4*(size_t(W)*y+x);
            if (open[i]<60 || open[i]>250) continue;
            const auto far4=inverse*cy::Vec4f(2*(x+.5f)/W-1,2*(y+.5f)/H-1,1,1);
            const auto d=(cy::Vec3f(far4.x,far4.y,far4.z)/far4.w-eye).GetNormalized();
            cy::Vec3f unused;
            const float ground=-eye.y/d.y;
            if (d.y>=0 || trace(mesh,eye,d,ground,true,unused)<ground) continue;
            const auto hit=eye+d*ground;
            float lit=0, all=0;
            for (const auto& point:lamp) {
                const auto to=point-hit;
                const float r=to.Length();
                if (to.y<=0) continue;
                const float w=to.y/(r*r*r*r);
                all+=w;
                if (trace(mesh,hit,to/r,r,true,unused)>=r) lit+=w;
            }
            probes.push_back({i,lit/all});
        }
        int partial=0;
        for (const auto& q:probes) partial+=q.expected>.02f && q.expected<.98f;
        std::cout<<"Soft shadow "<<path<<' '<<AreaLight::Names[int(shape)]<<' '<<width<<'x'<<height<<" phase "<<phase
                 <<": "<<probes.size()<<" probes, "<<partial<<" in penumbra, RMSE";
        Require(probes.size()>200 && partial>20,"soft shadow coverage");
        float error=0, hard=0;
        for (int n : {1,2,4,8,16,32,64}) {
            points=n;
            const auto image=shot();
            double sum=0;
            for (const auto& q:probes) {
                const double got=std::pow(image[q.i]/double(open[q.i]),2.2);
                sum+=(got-q.expected)*(got-q.expected);
            }
            error=float(std::sqrt(sum/probes.size()));
            if (n==1) hard=error;
            if (n==32) Require(error<limit && error<.5f*hard,"32 shadow points");
            std::cout<<' '<<n<<':'<<error;
        }
        std::cout<<std::endl;
        Require(error<limit,"64 shadow points");
        points=1;
    };
    using Shape=AreaLight::Shape;
    soft(teapot,Shape::Rectangle,2.5f,2.5f,0,.04f);
    soft(teapot,Shape::Star,4,4,0,.04f);
    soft(torus,Shape::Ellipse,5,1.5f,.1f,.04f);
    soft(torus,Shape::Triangle,3,3,0,.04f);

    // A large light close to the vase. The shadows of the points must blend: no
    // step between neighbouring floor pixels, unlike the edge of a single point.
    scene={};
    scene.floor.ambient=0;
    run("model.load Assets/Models/Flute.obj");
    run("model.position 0 0 0");
    run("post.dither off");
    scene.Light().SetSize(4,4);
    scene.Light().SetIntensity(1.2f);
    camera=Camera{};
    camera.SetFov(50);
    camera.SetOrbit(-60,35,3);
    camera.SetTarget({0,.4f,.6f});
    const auto step=[&](int n, const char* file) {
        points=n;
        const auto image=shot(file);
        int most=0;
        for (int y=20;y<340;++y) for (int x=550;x<950;++x) {
            const size_t i=4*(size_t(W)*y+x);
            most=(std::max)({most,std::abs(image[i]-image[i+4]),std::abs(image[i]-image[i-4*W])});
        }
        return most;
    };
    const int hard=step(1,"blend-1.rgba"), few=step(8,nullptr), many=step(32,"blend-32.rgba");
    std::cout<<"Largest floor step, 1, 8 and 32 points: "<<hard<<' '<<few<<' '<<many<<std::endl;
    Require(hard>50 && few<hard/4 && many<=5,"shadow layers are visible");

    // The model is lit with smooth normals. Its shadow must not follow the flat
    // triangles, so what it takes away has no jumps between pixels of the belly.
    camera.SetOrbit(-100,25,3);
    camera.SetTarget({0,.6f,0});
    points=32;
    const auto dark=shot("belly.rgba");
    scene.shadow.enabled=false;
    const auto bright=shot(nullptr);
    scene.shadow.enabled=true;
    int jumps=0, shaded=0;
    for (int y=165;y<440;++y) for (int x=400;x<565;++x) {
        const size_t i=4*(size_t(W)*y+x);
        const auto taken=[&](size_t k) { return bright[k]-dark[k]; };
        shaded+=taken(i)>5;
        jumps+=(std::max)(std::abs(taken(i)-taken(i+4)),std::abs(taken(i)-taken(i-4*W)))>8;
    }
    std::cout<<"Belly pixels: "<<shaded<<" shaded, "<<jumps<<" jumps"<<std::endl;
    Require(shaded>1000 && jumps<150,"flat triangles show in the shadow");
    points=1;

    // Every point lies on the light, and the points are balanced around it.
    for (int i=0;i<int(std::size(AreaLight::Names));++i) {
        AreaLight light;
        light.SetShape(Shape(i));
        light.yaw=20; light.pitch=30; light.roll=40;
        const auto corners=light.GetCorners();
        const auto normal=(corners[1]-light.Center()).Cross(corners[0]-light.Center()).GetNormalized();
        cy::Vec3f mean(0.f);
        const auto spread=light.SurfacePoints(64);
        for (const auto& point:spread) {
            Require(std::abs((point-light.Center()).Dot(normal))<1e-4f &&
                    (point-light.Center()).Length()<=light.Width(),"shadow point off the light");
            mean+=(point-light.Center())/64.f;
        }
        Require(spread.size()==64 && mean.Length()<.08f*light.Width(),"unbalanced shadow points");
        Require(light.SurfacePoints(1)==std::vector<cy::Vec3f>{light.Center()},"one shadow point is the center");
    }

    // Reused depth maps must follow every change and survive a camera move.
    scene={};
    scene.floor.ambient=0;
    run(std::string("model.load ")+teapot);
    points=32;
    const auto first=shot();
    scene.Light().yaw=25;
    Require(shot()!=first,"rotated light");
    scene.Light().yaw=0;
    Require(shot()==first,"restored light");
    points=7; shot(); points=32;
    Require(shot()==first,"restored points");
    const auto view=camera;
    camera.SetOrbit(camera.Yaw()+40,camera.Pitch(),camera.Radius()); shot();
    camera=view;
    Require(shot()==first,"restored camera");
    run(std::string("model.load ")+torus); shot();
    run(std::string("model.load ")+teapot);
    Require(shot()==first,"restored model");
    points=1;

    // Under the foot the edge is narrower than a texel of the depth map. It must
    // stay a smooth curve there, also with a small light and an enlarged model.
    scene={};
    scene.floor.ambient=0;
    scene.post.dithering=false;
    run("ssao.enabled off");
    run(std::string("model.load ")+teapot);
    camera=Camera{};
    camera.SetFov(40);
    points=32;
    scene.Light().SetIntensity(10);
    for (float scale : {1.f,3.f}) for (float size : {1.2f,.5f}) for (auto path : {"forward","deferred"}) {
        run("model.scale "+std::to_string(scale));
        scene.modelPosition=scale==1 ? Scene::BuiltinStart : cy::Vec3f(0,0,4.5f);
        scene.Light().SetSize(size,size);
        scene.post.exposure=(size<1 ? 3.f : 1.f)+(scale>1);
        const auto target=scene.modelPosition+cy::Vec3f(-.1f*scale,.03f*scale,0);
        camera.SetOrbit(-125,10,4);
        camera.SetTarget(target);
        camera.SetPosition(target+(camera.Position()-target)*(.2f*scale)); // Closer than an orbit.
        run(std::string("render.path ")+path);
        const auto pixels=shot(scale==1 && size<1 ? "foot.rgba" : nullptr);
        // Height of the edge in each column, coming up from the bright floor.
        std::array<double,W> edge{};
        for (int x=288; x<=712; ++x) {
            const auto green=[&](int y) { return double(pixels[4*(size_t(W)*y+x)+1]); };
            double bright=0;
            int y=0;
            for (; y<350; ++y) {
                bright=(std::max)(bright,green(y));
                if (green(y)<.15*bright) break;
            }
            Require(bright>60 && y>0 && y<350,"no shadow edge under the foot");
            edge[x]=y-(.15*bright-green(y))/(green(y-1)-green(y));
        }
        // Teeth = distance from the parabola that fits 25 columns best.
        double teeth=0;
        for (int x=300; x<=700; ++x) {
            double s2=0,s4=0,b0=0,b2=0;
            for (int i=-12; i<=12; ++i) {
                s2+=i*i; s4+=double(i*i)*(i*i); b0+=edge[x+i]; b2+=edge[x+i]*i*i;
            }
            const double d=edge[x]-(b0*s4-b2*s2)/(25*s4-s2*s2);
            teeth+=d*d;
        }
        teeth=std::sqrt(teeth/401);
        std::cout<<"Foot shadow, scale "<<scale<<", light "<<size<<", "<<path<<": "<<teeth<<" pixels off a smooth edge"<<std::endl;
        Require(teeth<.13,"teeth on the edge of a contact shadow");
    }

    // Grooves of an enlarged vase where every line to the light is blocked, but
    // light would graze the surface. No stripes of light may leak in.
    run(std::string("model.load ")+Model::Presets[0].path);
    scene.Light().SetSize(2.5f,2.5f);
    struct Groove { float scale, z, yaw, radius; cy::Vec3f target; float exposure; int left; };
    for (const auto& g : {Groove{4,4,-90,3,{-.5f,2,3.2f},2,0}, Groove{3,3,-70,4,{0,2.5f,3},1,400}})
        for (auto path : {"forward","deferred"}) {
            run("model.scale "+std::to_string(g.scale));
            scene.modelPosition={0,0,g.z};
            scene.post.exposure=g.exposure;
            camera.SetOrbit(g.yaw,15,g.radius);
            camera.SetTarget(g.target);
            run(std::string("render.path ")+path);
            const auto pixels=shot();
            int leaks=0;
            for (int y=0; y<H; ++y) for (int x=g.left; x<W; ++x) leaks+=pixels[4*(size_t(W)*y+x)+1]>1;
            std::cout<<"Grooves, scale "<<g.scale<<", "<<path<<": "<<leaks<<" pixels leak light"<<std::endl;
            Require(leaks<500,"light leaks into the grooves");
        }
    points=1;

    // Pictures for the documentation.
    scene={};
    scene.floor.ambient=0;
    run(std::string("model.load ")+teapot);
    camera=Camera{};
    camera.SetFov(50);
    camera.SetOrbit(41,27,8);
    camera.SetTarget({0,.4f,3.2f});
    scene.Light().SetIntensity(6);
    run("shadow.enabled off"); shot("shadow-off.rgba");
    run("shadow.reset"); shot("shadow-on.rgba");
    scene.Light().Seek(.15); shot("shadow-right.rgba");
    scene.Light().Seek(.85); shot("shadow-left.rgba");
    scene.Light().Seek(0);
    for (int n : {4,16,32,64}) {
        points=n;
        shot(("soft-"+std::to_string(n)+".rgba").c_str());
    }
    points=32;
    scene.Light().SetSize(.5f,.5f); scene.Light().SetIntensity(10); scene.post.exposure=3; shot("soft-small.rgba");
    scene.Light().SetSize(6,4); scene.Light().SetIntensity(6); scene.post.exposure=-1; shot("soft-large.rgba");
    scene.Light().SetSize(2.5f,2.5f); scene.post.exposure=0;
    run("material.preset polished");
    for (float r : {.05f,.3f}) for (int n : {1,32,64}) {
        scene.floor.SetRoughness(r);
        points=n;
        shot(("gloss-"+std::to_string(int(r*100))+"-"+std::to_string(n)+".rgba").c_str());
    }
    scene.floor=Material{};
    points=1;
    camera.SetOrbit(120,25,3.2f);
    camera.SetTarget({0,.5f,2.5f});
    run("shadow.enabled off"); shot("self-off.rgba");
    run("shadow.enabled on"); shot("self-on.rgba");
    run("shadow.bias 0"); shot("self-acne.rgba");
    points=32;
    run("shadow.bias 2"); shot("self-soft.rgba");
    run("shadow.bias 0");

    // The light may be inside the model, or the scale beyond any depth range.
    for (float scale : {5.f,50.f,1e6f,1e15f,1.5e19f}) {
        run("model.scale "+std::to_string(scale));
        shot();
    }
    for (auto bad : {"shadow.bias -1","shadow.bias 11","shadow.bias nan","shadow.enabled maybe"})
        Require(parser.Execute(bad,camera,scene).starts_with("[ERROR]") && scene.shadow.bias==0,"bad shadow command");
    run("shadow.enabled off");
    run("shadow.bias 3.5");
    for (auto bad : {"light.points 0","light.points 65","light.points 2.5","light.points x"})
        Require(parser.Execute(bad,camera,scene).starts_with("[ERROR]") && scene.Light().shadowPoints==32,"bad point count");
    run("light.points 12");
    run("save shadow");
    run("shadow.reset");
    Require(scene.Light().shadowPoints==12,"shadow reset changed the light");
    run("light.reset");
    Require(scene.Light().shadowPoints==32,"light reset restores the points");
    Require(scene.shadow.enabled && scene.shadow.bias==2,"shadow defaults");
    run("load shadow");
    Require(!scene.shadow.enabled && scene.shadow.bias==3.5f && scene.Light().shadowPoints==12,"shadow preset");
    run("light.reset");
    run("material.reset");
    run("post.reset");
    Require(!scene.shadow.enabled && scene.shadow.bias==3.5f,"other resets changed shadows");
    std::cout<<"Shadow edges, shapes, rays, presets and limits passed."<<std::endl;
}

void CheckPostProcessing()
{
    constexpr int w = 960, h = 540;
    Renderer renderer;
    Camera camera;
    Scene scene;
    CommandParser parser("framecheck-presets");
    auto cmd = [&](const char* s) { return parser.Execute(s, camera, scene); };
    Require(renderer.Initialize() && scene.post.dithering, "default dither");
    Require(cmd("post.dither off").ends_with("dither=off") && !scene.post.dithering, "disable dither");
    Require(cmd("post.dither invalid").starts_with("[ERROR]") && !scene.post.dithering, "invalid dither");
    cmd("post.exposure -2");
    cmd("post.tone aces");
    const auto saved = cmd("post.info");
    for (auto invalid : {"post.exposure 6", "post.exposure nan", "post.tone bad", "post.tone aces x"})
        Require(cmd(invalid).starts_with("[ERROR]") && cmd("post.info")==saved, "invalid post command");
    Require(cmd("save display").starts_with("[SAVED]"), "save test scene");
    cmd("post.reset");
    Require(cmd("load display").starts_with("[LOADED]") && !scene.post.dithering && cmd("post.info")==saved,
            "preset preserves display");
    scene = {};
    camera = {};
    scene.floor.ambient = 0; // Keep black areas and the original gradient.
    scene.post.dithering = false;

    // Reference includes the same tone curve and gamma, but no 8-bit conversion.
    ViewportTarget target;
    Require(target.Resize(w,h), "dither viewport");
    target.Bind();
    GLuint buffer;
    glGenRenderbuffers(1, &buffer);
    glBindRenderbuffer(GL_RENDERBUFFER, buffer);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA32F, w,h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, buffer);
    Require(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE, "float reference");
    renderer.Render(scene,camera,w,h);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    std::vector<float> ref(w*h*4);
    glReadPixels(0,0,w,h,GL_RGBA,GL_FLOAT,ref.data());
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target.Color(), 0);
    glDeleteRenderbuffers(1,&buffer);
    auto shot = [&](const char* name = nullptr) {
        renderer.Render(scene,camera,w,h);
        std::vector<unsigned char> out(w*h*4);
        glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,out.data());
        Require(glGetError()==GL_NO_ERROR, "dither viewport readback");
        if (name) {
            std::ofstream file(name, std::ios::binary);
            file.write(reinterpret_cast<const char*>(out.data()), out.size());
            Require(file.good(), "dither capture");
        }
        return out;
    };
    const auto off = shot("band-off.rgba");
    Require(cmd("post.dither on").ends_with("dither=on") && scene.post.dithering, "enable dither");
    const auto on = shot("band-on.rgba");
    Require(on == shot(), "static dither changed on next frame");
    float maxRoundError=0;
    for (size_t i=0; i<on.size(); i+=4) {
        maxRoundError=(std::max)(maxRoundError,std::abs(off[i]-255*ref[i]));

        Require(on[i]==on[i+1] && on[i]==on[i+2] && on[i+3]==off[i+3], "gray or alpha changed");
        Require(std::abs(on[i]-off[i])<=1 && std::abs(on[i]-255*ref[i])<=1.401f, "dither amplitude");
        if (ref[i]==0) Require(on[i]==0, "dither lifted black");
    }

    std::cout << "8-bit rounding max -> " << maxRoundError << std::endl;
    // Check noise at integer and half-integer levels separately. A single
    // aggregate mean can miss repeated stripes of low and high variance.
    int samples[2]{};
    double error2[2]{};
    for (int y=16; y<144; ++y) for (int x=96; x<864; ++x) {
        const int i=(w*y+x)*4;
        const double code=ref[i]*255.;
        const double frac=std::abs(code-std::round(code));
        if (frac>.05 && frac<.45) continue;
        const int bin=frac>.25;
        ++samples[bin];
        error2[bin]+=(on[i]-code)*(on[i]-code);
    }
    for (int b=0; b<2; ++b) {
        const double rms=std::sqrt(error2[b]/samples[b]);
        std::cout << "Dither RMS group " << b << " -> " << rms << std::endl;
        Require(samples[b]>1000 && rms>.45 && rms<.55, "uneven dither across code levels");
    }

    // Compare mean display-code error in 8x8 blocks of the dark foreground.
    double before=0, after=0;
    int tiles=0;
    for (int y=16; y<144; y+=8) for (int x=96; x<864; x+=8) {
        double a=0, b=0;
        for (int j=y; j<y+8; ++j) for (int k=x; k<x+8; ++k) {
            int i=(j*w+k)*4;
            a+=off[i]-255.0*ref[i];
            b+=on[i]-255.0*ref[i];
        }
        before+=std::abs(a)/64;
        after+=std::abs(b)/64;
        ++tiles;
    }
    std::cout << "Dither MAE " << before/tiles << " -> " << after/tiles << std::endl;
    Require(after < before*.6, "dark gradient quantization");

    // If the light were clipped to 1 before exposure, 8 and 4 would look identical.
    scene.Light().SetIntensity(8);
    cmd("post.dither off");
    cmd("post.exposure -4");
    cmd("post.tone linear");
    const auto eight=shot();
    // Sample the emitter, which sits above the image center in the default view.
    const size_t center=4*(315*w+480);
    Require(off[center]==212, "default lamp probe");
    auto code = [](float x) { return int(std::round(255*std::pow(x,1.f/2.2f))); };
    Require(std::abs(eight[center]-code(.5f))<=1, "HDR 8 at -4 EV");
    scene.Light().SetIntensity(4);
    Require(std::abs(shot()[center]-code(.25f))<=1, "HDR 4 at -4 EV");
    cmd("post.exposure -3");
    Require(std::abs(shot()[center]-eight[center])<=1, "exposure stop");
    cmd("post.tone reinhard");
    Require(std::abs(shot()[center]-code(1.f/3))<=1, "Reinhard curve");
    cmd("post.tone aces");
    Require(std::abs(shot()[center]-code(.616307f))<=1, "ACES fit curve");
    Require(scene.Light().Intensity()==4 && cmd("post.reset").ends_with("dither=on"), "post reset");
    scene.floor.Select("wood");
    scene.post.dithering = false;
    const auto woodOff = shot("band-wood-off.rgba");
    scene.post.dithering = true;
    const auto woodOn = shot("band-wood-on.rgba");
    Require(woodOff!=woodOn && woodOn==shot(), "static wood dither");
    for (size_t i=0; i<woodOn.size(); ++i)
        Require(std::abs(woodOn[i]-woodOff[i])<=1, "wood dither amplitude");
    scene.Light().SetIntensity(5);
    cmd("post.reset");
    shot("post-reinhard.rgba");
    cmd("post.tone aces");
    shot("post-aces.rgba");
    cmd("post.tone linear");
    shot("post-linear.rgba");
    glBindFramebuffer(GL_FRAMEBUFFER,0);
}

void CheckFloors()
{
    Renderer renderer;
    Require(renderer.Initialize(),"floor renderer");
    Camera camera;
    Scene scene;
    auto& floor = scene.floor;
    CommandParser parser("framecheck-presets");
    auto run = [&](const std::string& cmd) {
        auto answer = parser.Execute(cmd,camera,scene);
        if (answer.starts_with("[ERROR]")) throw std::runtime_error(cmd+" "+answer);
        return answer;
    };
    auto shot = [&](const char* name = nullptr) {
        renderer.Render(scene,camera,960,540);
        auto pixels = ReadFrame();
        Require(glGetError()==GL_NO_ERROR,"floor texture state");
        if (name) {
            std::ofstream file(std::string(name)+".rgba",std::ios::binary);
            file.write(reinterpret_cast<char*>(pixels.data()),pixels.size());
            Require(file.good(),"floor capture");
        }
        return pixels;
    };
    std::ofstream("framecheck-presets/ltc-v4.txt") <<
        "LTC4\n2.5 2.5 2 .25\n0 15 20\n0 6 19 2\n60 .07 1 0 0\n0\n1 1 1\n1 1 1\n1 1 1\n";
    run("load v4");
    Require(floor.legacy && floor.f0==.04f,"LTC4 shader migration");
    // Look at a nearly mirror-like floor and the emitter at the same time.
    run("reset");
    run("camera.rotation 0 9");
    run("camera.position 0 3 9");
    run("material.preset polished");
    run("material.roughness 0.04");
    run("light.intensity 5");
    run("light.size 3 3");
    for (auto key : AreaLight::Keys) {
        run(std::string("light.shape ")+key);
        if (scene.Light().shape==AreaLight::Shape::Ellipse) run("light.radii 1.7 0.94");
        if (scene.Light().shape==AreaLight::Shape::Triangle) run("light.size 3 2.8");
        if (scene.Light().shape==AreaLight::Shape::Polygon) run("light.sides 6");
        if (scene.Light().shape==AreaLight::Shape::Star) run("light.inner 0.62");
        const auto image=shot((std::string("shape-")+key).c_str());
        Require(image==shot(),"shape frame unstable");
    }
    const auto star=shot();
    run("light.demo");
    Require(shot()==star,"star demo differs from manual setup");
    run("material.roughness 0.25");
    const auto blurred=shot("star-rough");
    // Top-left screen coordinates: two legs of the emitter and their reflections
    // must be separated by the concave notch, even on the specular-only floor.
    auto red=[](const Pixels& f,int x,int y){return f[4*((539-y)*960+x)];};
    for (int y : {244,376})
        Require(red(star,460,y)>180 && red(star,500,y)>180 && red(star,480,y)<65,
                "star notch filled on panel or floor");
    Require(red(blurred,480,376)>red(star,480,376)+80 && red(blurred,480,244)==0,
            "roughness softens only the reflection");
    run("light.inner 0.95");
    run("material.roughness 0.04");
    Require(shot()!=star,"inner radius changed no pixels");
    run("light.demo");
    run("light.roll 36");
    auto rolled=shot("star-roll");
    Require(red(rolled,480,244)>180 && red(rolled,480,376)>180,
            "roll must rotate both star and reflection");
    run("light.demo");
    run("light.rotation 32 20 23");
    const auto tilted=shot("star-tilted");
    Require(star!=tilted,"rotation did not change the frame");
    run("save star");
    const auto starInfo=run("info");
    for (auto bad : {"light.shape unknown","light.radius -1","light.inner 2","light.rotation 13 0 181",
                     "light.pitch nan","light.size 2 3","light.sides 5"}) {
        Require(parser.Execute(bad,camera,scene).starts_with("[ERROR]") && run("info")==starInfo,
                "invalid geometry command changed state");
    }
    run("light.rotation.reset");
    Require(shot()==star,"rotation reset must preserve shape");
    run("reset");
    run("load star");
    Require(shot()==tilted && run("info")==starInfo,"rotated star snapshot");
    run("light.rotation 180 0 0");
    const auto back=shot("star-back");
    for (size_t y=0; y<back.size(); y+=4*960)
        Require(back[y+480*4]<2,"back face must not radiate toward the camera");
    run("light.shape polygon");
    for (const auto cmd : {"light.sides 2","light.sides 33","light.sides 3.5"})
        Require(parser.Execute(cmd,camera,scene).starts_with("[ERROR]") && scene.Light().sides==6,
                "reject invalid polygon side count");
    run("light.sides 32");
    run("light.radius 5");
    run("light.rotation 20 25 42");
    shot("clipped");
    run("light.sweep on");
    scene.Light().Advance(2.);
    Require(scene.Light().Center().x==5 && scene.Light().yaw==20 && scene.Light().sides==32,"sweep and pose");
    run("reset");
    // With no fill, the floor behind the one-sided lamp must merge into the
    // background. Probe actual floor pixels (bottom-left origin), not the sky.
    run("reset");
    Require(floor.fresnel && floor.refine,"Fresnel default");
    run("material.preset wood");
    Require(floor.ambient==.02f && floor.metallic==0 && floor.albedoGain>1, "wood material defaults");
    run("light.intensity 10");
    run("camera.rotation 0 5");
    run("camera.position 0 2 20");
    const auto woodDefault=shot();
    const auto woodBase=floor.maps[Material::Base].image;
    run("material.gain 1");
    run("material.roughness 0.25");
    run("material.f0 0.1");
    run("material.pom off");
    run("material.map normal off");
    run("material.reset");
    Require(floor.preset=="wood" && floor.maps[Material::Base].image==woodBase &&
            floor.maps[Material::Normal].enabled && floor.pom && floor.albedoGain==4 &&
            floor.Roughness()==.58f && floor.f0==.035f && shot()==woodDefault,
            "reset wood parameters without replacing its maps");
    run("material.map base off");
    const auto noBase=shot();
    run("material.gain 1");
    Require(noBase==shot(),"gain must not affect an inactive base map");
    run("material.preset wood");
    run("save woodgain");
    run("material.gain 1");
    Require(woodDefault!=shot(),"wood gain has no effect");
    run("load woodgain");
    Require(woodDefault==shot() && floor.albedoGain>1,"wood gain round trip");
    for (auto z : {"8","20","60"}) {
        run(std::string("camera.position 0 2 ")+z);
        const auto current=shot((std::string("woodA")+z).c_str());
        run("light.intensity 2");
        const auto atDefault=shot((std::string("woodDefaultA")+z).c_str());
        run("light.intensity 10");
        const auto preset=floor;
        // Recreate the Phase 6.1 wood in the same lighting for an A/B comparison.
        run("material.gain 1");
        run("material.roughness 0.45");
        run("material.f0 0.04");
        const auto previous=shot((std::string("woodBefore")+z).c_str());
        run("light.intensity 2");
        const auto oldDefault=shot((std::string("woodDefaultBefore")+z).c_str());
        run("light.intensity 10");
        auto warmth = [](const Pixels& frame) {
            long long total=0;
            for (size_t i=0; i<frame.size(); i+=4) total+=int(frame[i])-frame[i+2];
            return total;
        };
        Require(warmth(current)>warmth(previous) && warmth(atDefault)>warmth(oldDefault),
                "lit wood has lost its warm color");
        // At this camera position only the bottom of the frame contains floor.
        // The emitter and sky must remain byte-identical.
        for (size_t i=4*960*320; i<current.size(); ++i)
            Require(current[i]==previous[i],"wood changed unlit area or emitter");
        floor=preset;
    }
    // Preserve the historical Fresnel test's material, including its thresholds.
    run("material.gain 1");
    run("material.roughness 0.45");
    run("material.f0 0.04");
    for (auto z : {"8","20","60"}) {
        run("camera.rotation 0 5");
        run(std::string("camera.position 0 2 ")+z);
        run("material.refine off");
        const auto oldWood=shot((std::string("oldWood")+z).c_str());
        run("material.refine on");
        const auto newWood=shot((std::string("newWood")+z).c_str());
        // Scan up to the first row of the white panel (display code 244).
        // Count bright floor pixels in display codes, separate from linear GGX tests.
        auto bright = [](const Pixels& frame) {
            int count=0;
            for (size_t row=0; row<frame.size(); row+=960*4) {
                if (frame[row+480*4+1]>230) return count;
                for (size_t i=row+1; i<row+960*4; i+=4) count += frame[i]>=150;
            }
            return -1;
        };
        const int before=bright(oldWood), after=bright(newWood);
        Require(after>0 && after<before,"wood highlight should narrow without disappearing");
        if (std::string(z)=="8") Require(2*after>before,"near wood highlight overcorrected");
    }
    run("material.refine off");
    run("save unrefined");
    run("material.refine on");
    run("load unrefined");
    Require(!floor.refine && floor.fresnel,"refinement preset");
    run("reset");
    run("material.preset black");
    run("camera.position 0 1 12");
    run("material.fresnel off");
    const auto offFrame=shot("fresnelOff");
    run("save constant");
    run("material.fresnel on");
    Require(shot("fresnelOn")!=offFrame && run("info").find("fresnel=on")!=std::string::npos,
            "grazing Fresnel effect and log");
    run("load constant");
    Require(!floor.fresnel && shot()==offFrame,"restore disabled Fresnel");
    run("reset");
    run("camera.position 0 4 10");
    for (auto key : {"stone","wood","tile","concrete"}) {
        run(std::string("material.preset ")+key);
        Require(floor.ambient==.02f,"floor preset default ambient");
        run("material.ambient 0");
        const auto dark = shot((std::string(key)+"Dark").c_str());
        run("material.ambient 0.055");
        const auto fill = shot((std::string(key)+"Fill").c_str());
        int visible = 0;
        for (int y=270; y<305; ++y) for (int x=160; x<360; ++x) {
            const auto i=4*(960*y+x);
            Require(!(dark[i] || dark[i+1] || dark[i+2]), "light leaking behind lamp");
            if (fill[i] || fill[i+1] || fill[i+2]) ++visible;
        }
        Require(visible>6500,"probe must cover textured floor, ambient slider must work");
        run("material.ambient 0");
        run("light.intensity 0");
        const auto off = shot();
        for (size_t i=0; i<off.size(); i+=4)
            Require(!(off[i] || off[i+1] || off[i+2]),"unlit floor not black");
        Require(off!=dark,"direct reflection missing");
        run("light.reset");
    }
    run("material.demo");
    Require(floor.ambient==.02f,"floor demo default ambient");
    run("material.ambient 0");
    const auto full = shot("stone");
    Require(floor.pom && !floor.legacy && full==shot(),"stable floor");
    run("material.pom off");
    const auto normal = shot("normal");
    run("material.map normal off");
    const auto flat = shot("flat");
    Require(full!=normal && normal!=flat,"normal and POM must each affect the image");
    run("material.strength 0");
    run("material.map normal on");
    Require(flat==shot(),"zero normal strength");
    run("material.strength 1.25");
    run("material.pom on");
    run("material.map height off");
    Require(normal==shot(),"missing height fallback");
    run("material.map height on");
    run("material.depth 0");
    Require(normal==shot(),"zero POM");
    run("material.depth 0.048");
    for (auto slot : {"base","roughness"}) {
        run(std::string("material.map ")+slot+" off");
        Require(full!=shot(),"map disabled");
        run(std::string("material.map ")+slot+" on");
    }
    run("material.map ao off");
    Require(full==shot(),"AO must not darken direct lighting");
    run("material.ambient 0.055");
    const auto fillOnly = shot();
    run("material.map ao on");
    Require(fillOnly!=shot(),"AO must modulate ambient lighting");
    run("material.ambient 0");
    run("light.phase 0.25");
    Require(full!=shot("sweepStone"),"light sweep on stone");
    run("light.phase 0");
    run("camera.position 2.45 1.45 2.2");
    Require(full!=shot("sideStone"),"lateral view");
    run("camera.position 1.45 1.45 2.2");
    for (auto key : {"wood","tile","concrete","gold","copper","plastic"}) {
        run(std::string("material.preset ")+key);
        Require(full!=shot(key),"distinct preset");
    }
    run("material.preset tile");
    run("material.tiling 1.4 2.5");
    run("material.offset -0.22 0.4");
    run("material.flipy on");
    run("material.map normal off");
    run("material.f0 0.09");
    run("material.base 0.9 0.8 0.7");
    run("material.metallic 0.1");
    run("material.ambient 0.125");
    const auto original = shot();
    const auto info=run("info");
    run("save floor");
    run("reset");
    run("load floor");
    Require(original==shot() && info==run("info"),"LTC15 preset round trip");
    std::ifstream current("framecheck-presets/ltc-floor.txt");
    std::string body((std::istreambuf_iterator<char>(current)), {});
    const std::string oneLight = "1\n1 0 2.5 -2.5\n", noName = "\"\"\n";
    Require(body.starts_with("LTC15\n") && body.ends_with(oneLight+noName),"LTC15 format");
    body.resize(body.size()-noName.size());
    body.replace(0,5,"LTC14");
    std::ofstream("framecheck-presets/ltc-old14.txt") << body;
    run("load old14");
    Require(original==shot() && info==run("info"),"LTC14 has no names");
    body.resize(body.size()-oneLight.size());
    body.replace(0,5,"LTC13");
    std::ofstream("framecheck-presets/ltc-old13.txt") << body;
    run("light.add");
    run("load old13");
    Require(original==shot() && info==run("info"),"LTC13 holds one light");
    body.resize(body.rfind('\n',body.size()-2)+1);
    for (auto bad : {"","2 0.5 1\n","1 0.05 1\n","1 2.1 1\n","1 0.5\n","1 0.5 -1\n","1 0.5 4.1\n","1 0.5 1 0\n"}) {
        std::ofstream("framecheck-presets/ltc-badssao.txt") << body << bad;
        Require(parser.Execute("load badssao",camera,scene).starts_with("[ERROR]") &&
                run("info")==info,"bad SSAO settings must not change scene");
    }
    std::ofstream("framecheck-presets/ltc-ssao.txt") << body << "0 0.8 2.5\n";
    run("load ssao");
    Require(!scene.ssao.enabled && scene.ssao.radius==.8f && scene.ssao.strength==2.5f,"LTC13 SSAO settings");
    body.replace(0,5,"LTC12");
    std::ofstream("framecheck-presets/ltc-old12.txt") << body;
    run("load old12");
    Require(!scene.ssao.enabled && scene.ssao.radius==.8f && scene.ssao.strength==2.5f,
            "LTC12 keeps the current SSAO settings");
    run("ssao.reset");
    Require(run("info")==info,"SSAO reset");
    body.resize(body.rfind('\n',body.size()-2)+1);
    std::ofstream("framecheck-presets/ltc-badshadow.txt") << body << "1 10.5\n";
    Require(parser.Execute("load badshadow",camera,scene).starts_with("[ERROR]") &&
            run("info")==info,"bad shadow bias must not change scene");
    for (auto bad : {"1 2\n","1 2 0\n","1 2 65\n"}) {
        std::ofstream("framecheck-presets/ltc-badpoints.txt") << body << bad;
        Require(parser.Execute("load badpoints",camera,scene).starts_with("[ERROR]") &&
                run("info")==info,"bad shadow points must not change scene");
    }
    body.replace(0,5,"LTC11");
    std::ofstream("framecheck-presets/ltc-old11.txt") << body << "0 3.5\n";
    run("light.points 7");
    run("load old11");
    Require(!scene.shadow.enabled && scene.shadow.bias==3.5f && scene.Light().shadowPoints==7,
            "LTC11 keeps the current point count");
    run("shadow.reset");
    run("light.points 32");
    body.replace(0,5,"LTC10");
    std::ofstream("framecheck-presets/ltc-old10.txt") << body;
    run("shadow.enabled off");
    run("load old10");
    Require(!scene.shadow.enabled && shot()==original,"LTC10 keeps the current shadow setting");
    run("shadow.reset");
    body.resize(body.rfind('\n',body.size()-2)+1);
    std::ofstream("framecheck-presets/ltc-badpost.txt") << body << "6 aces 0\n";
    Require(parser.Execute("load badpost",camera,scene).starts_with("[ERROR]") &&
            run("info")==info,"bad exposure must not change scene");
    body.replace(0,5,"LTC9");
    std::ofstream("framecheck-presets/ltc-old9.txt") << body;
    run("post.exposure 3");
    run("load old9");
    Require(shot()==original && run("info")==info,"LTC9 defaults");
    body.resize(body.rfind('\n',body.size()-2)+1);
    std::ofstream("framecheck-presets/ltc-invalid9.txt") << body;
    Require(parser.Execute("load invalid9",camera,scene).starts_with("[ERROR]") &&
            run("info")==info,"missing geometry must not change scene");
    body[3]='8';
    std::ofstream("framecheck-presets/ltc-old8.txt") << body;
    run("light.shape star");
    run("light.pitch 55");
    run("load old8");
    Require(shot()==original && run("info")==info,"LTC8 restores unrotated rectangle");
    body.resize(body.size()-2);
    std::ofstream("framecheck-presets/ltc-invalid8.txt") << body;
    Require(parser.Execute("load invalid8",camera,scene).starts_with("[ERROR]") &&
            run("info")==info,"missing gain must not change scene");
    std::ofstream("framecheck-presets/ltc-invalidgain.txt") << body << "7\n";
    Require(parser.Execute("load invalidgain",camera,scene).starts_with("[ERROR]") &&
            run("info")==info,"out-of-range gain changed scene");
    body[3]='7';
    std::ofstream("framecheck-presets/ltc-old7.txt") << body;
    run("material.gain 4");
    run("load old7");
    Require(floor.albedoGain==1 && original==shot(),"LTC7 keeps original albedo");
    body.resize(body.size()-2);
    std::ofstream("framecheck-presets/ltc-invalid7.txt") << body;
    Require(parser.Execute("load invalid7",camera,scene).starts_with("[ERROR]") &&
            run("info")==info,"incomplete LTC7 must not change scene");
    body[3]='6';
    std::ofstream("framecheck-presets/ltc-old6.txt") << body;
    run("material.refine off");
    run("load old6");
    Require(floor.refine && original==shot(),"LTC6 enables refinement");
    body.resize(body.size()-2);
    std::ofstream("framecheck-presets/ltc-invalid6.txt") << body;
    Require(parser.Execute("load invalid6",camera,scene).starts_with("[ERROR]") &&
            run("info")==info,"incomplete LTC6 must not change scene");
    body[3]='5';
    std::ofstream("framecheck-presets/ltc-old5.txt") << body;
    run("load old5");
    Require(!floor.fresnel && shot()!=original,"LTC5 keeps constant F0");
    run("material.fresnel on");
    Require(shot()==original,"restore LTC6 response");

    namespace fs = std::filesystem;
    const fs::path custom = fs::path("framecheck-presets") /
        (std::to_wstring(GetTickCount64())+L" \u5730\u677f.jpg");
    fs::copy_file("Assets/Floors/pavement_03_rough_1k.jpg",custom,fs::copy_options::none);
    const auto text = custom.u8string();
    run("material.import metallic \""+std::string(text.begin(),text.end())+"\"");
    auto imported = shot();
    Require(imported!=original && floor.preset=="custom","Unicode metallic map");
    run("save imported");
    const auto metalMap=floor.maps[Material::Metal];
    run("material.reset");
    Require(floor.preset=="custom" && floor.maps[Material::Metal].image==metalMap.image &&
            floor.maps[Material::Metal].path==metalMap.path && floor.ambient==.02f && floor.f0==.04f,
            "custom reset must retain imported textures");
    run("material.clear all");
    Require(!floor.maps[Material::Normal].image,"clear all maps");
    run("load imported");
    Require(shot()==imported,"restore custom");
    for (auto cmd : {"material.import base missing-file.png","material.map x on","material.depth -1",
                     "material.gain 0","material.gain 6.1","material.gain nan","material.f0 1","material.tiling 1 nan","material.preset mystery","material.flipy maybe","material.fresnel maybe","material.refine maybe"}) {
        Require(parser.Execute(cmd,camera,scene).starts_with("[ERROR]"),cmd);
        Require(shot()==imported,"invalid input changed floor");
    }
    run("material.import metallic Assets/Floors/floor_tiles_06_rough_1k.jpg");
    Require(shot()!=imported,"replace same slot");
    run("material.clear metallic");
    Require(shot()==original,"clear metallic restores scalar");
    fs::remove(custom);
    Require(run("load imported").find("[WARN]")!=std::string::npos && original==shot(),"missing custom fallback");
    std::cout << "PBR, maps, normal, POM, Fresnel, refinement, albedo gain, shapes, LTC4/5/6/7/8/9/10/11, Unicode and fallback checks passed." << std::endl;
}

void CheckPanel()
{
    Renderer renderer;
    Require(renderer.Initialize(), "panel renderer");
    Scene scene;
    Camera camera;
    InputManager input(camera, scene);
    std::optional<ControlPanel> editor;
    auto& panel = editor.emplace();
    Require(panel.Initialize(nullptr), "panel initialization");
    auto frame = [&](int w = 1280, int h = 820) {
        panel.DrawFrame(renderer, scene, camera, input, w, h);
        Require(glGetError() == GL_NO_ERROR, "panel render error");
    };
    auto capture = [](const char* name) {
        Pixels pixels(1280 * 820 * 4);
        glReadBuffer(GL_BACK);
        glReadPixels(0, 0, 1280, 820, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        std::ofstream file(name, std::ios::binary);
        file.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
        Require(file.good(), "panel capture");
    };

    auto window = [](const char* name) {
        auto* win = ImGui::FindWindowByName((std::string("###")+name).c_str());
        Require(win && win->DockNode && win->DockIsActive, name);
        return win;
    };
    for (int i = 0; i < 5; ++i) frame();
    capture("panel.rgba");
    auto* controls = window("Control Panel");
    auto checkSceneArea = [&] {
        auto* sceneView = window("Viewport");
        Require(sceneView->DockNode->IsNoTabBar() && sceneView->InnerRect.Min.y == sceneView->Pos.y,
                "unused viewport tab strip");
        Require(sceneView->Pos.y == ImGui::GetMainViewport()->WorkPos.y,
                "scene must start just below the menu");
    };
    checkSceneArea();
    auto* view = window("Viewport");
    auto* log = window("Debug Log");
    Require(controls->Pos.x < view->Pos.x && view->Pos.x == log->Pos.x &&
            view->Pos.y < log->Pos.y && controls->Size.y > view->Size.y, "three dock layout");

    auto& io = ImGui::GetIO();
    auto move = [&](float x, float y) {
        io.AddMousePosEvent(x,y);
        frame();
    };
    auto press = [&](bool down) {
        io.AddMouseButtonEvent(0, down);
        frame();
    };
    auto drag = [&](float x, float y, float endX, float endY) {
        move(x,y);
        press(true);
        move(endX,endY);
        frame();
        press(false);
        frame();
    };

    ImGui::SetScrollY(controls, controls->ScrollMax.y);
    for (int i=0; i<3; ++i) frame();
    capture("post-controls.rgba");
    ImGui::SetScrollY(controls, 0.f);
    for (int i=0; i<3; ++i) frame();

    // Test the default layout at 1280 x 820, using actual ImGui input events.
    drag(115,306,115,306); // Frame-time overlay
    for (int i=0; i<185; ++i) frame();
    capture("timing.rgba");
    drag(22,258,22,258);
    drag(120,258,120,258);
    Require(camera.smoothing && camera.invertY, "camera checkboxes");
    drag(22,258,22,258);
    drag(120,258,120,258);
    const float step=ImGui::GetFrameHeightWithSpacing();
    const float gap=ImGui::GetStyle().ItemSpacing.y;
    const auto scrollTo=[&](float y) {
        ImGui::SetScrollY(controls,y);
        for (int i=0;i<3;++i) frame();
    };
    // Ambient is the first slider of the section, below its own title.
    const float title=ImGui::GetTextLineHeightWithSpacing()+2*ImGui::GetStyle().SeparatorTextPadding.y, lead=step+2*title;
    drag(60,365+title,145,365+title);
    Require(scene.floor.ambient>.4f && scene.lights==Scene{}.lights,"ambient slider above the lights");
    scene.floor.ambient=.02f;
    scrollTo(lead);
    // The list: one row per light, a row of buttons and a row of ready-made pairs.
    const float listY=365, listHeight=3*step;
    const auto click=[&](float x, float y) { drag(x,y,x,y); };
    click(50,listY+step); // Add light
    Require(scene.lights.size()==2 && scene.selected==1,"add light button");
    click(150,listY);
    Require(scene.selected==0,"pick a light in the list");
    click(22,listY+step);
    Require(scene.lights[0].enabled && !scene.lights[1].enabled && scene.selected==0,"light checkbox");
    capture("lights-panel.rgba");
    click(150,listY+step);
    click(50,listY+2*step);
    click(50,listY+3*step);
    Require(scene.lights.size()==4 && scene.selected==3,"add up to the limit");
    click(50,listY+4*step);
    Require(scene.lights.size()==4,"add button at the limit");
    for (int i=3; i>=0; --i) click(130,listY+(i+1)*step); // Delete light
    Require(scene.lights.size()==1 && scene.selected==0 && scene.Light().enabled,"delete light button");
    const auto standing=camera.Position();
    click(50,listY+2*step); // Warm / cool
    Require(scene.lights.size()==2 && scene.lights[1].shape==AreaLight::Shape::Rectangle,"warm and cool button");
    click(150,listY+3*step); // Orange / blue, one row lower with two lights
    Require(scene.lights.size()==2 && scene.lights[1].shape==AreaLight::Shape::Disk &&
            camera.Position()==standing,"orange and blue button");
    capture("pair-panel.rgba");
    scene.lights.assign(1,AreaLight{});
    frame();
    const float size=365+step+listHeight;
    drag(62,size,165,size);
    Require(scene.Light().Width() > 6 && camera.Yaw() == 0, "light slider or camera isolation");
    drag(60,size+54,220,size+54);
    Require(scene.Light().Intensity()==10,"intensity slider maximum");
    scene.Light().SetIntensity(2);
    drag(60,size+108,220,size+108);
    Require(scene.Light().shadowPoints==AreaLight::MaxShadowPoints,"shadow points slider maximum");
    drag(60,size+108,8,size+108);
    Require(scene.Light().shadowPoints==1,"shadow points slider minimum");
    scene.Light().shadowPoints=32;
    // Position lies below the slider and its memory line: a title and three fields.
    const float line=ImGui::GetTextLineHeightWithSpacing();
    drag(130,size+108+step+2*line,180,size+108+step+2*line);
    Require(scene.Light().position.y>3 && scene.Light().position.x==0 && scene.Light().position.z==-2.5f,"light height");
    scene.Light().position.y=2.5f;
    const float extra=listHeight+line+step;
    const float rows=step+line+extra;
    drag(52,500+step+rows,52,500+step+rows);
    Require(scene.Light().Sweeping(), "play sweep");
    drag(60,473+step+rows,165,473+step+rows);
    Require(!scene.Light().Sweeping() && scene.Light().Center().x < -3, "cycle slider");
    drag(139,500+step+rows,139,500+step+rows);
    Require(scene.Light().Center().x == 0, "center light");
    drag(120,554+rows,180,554+rows);
    Require(scene.Light().yaw>40,"light yaw slider");
    drag(60,635+rows,60,635+rows);
    Require(scene.Light().yaw==0,"reset rotation");
    // Scroll past the open shadow and SSAO groups: header, two titles, checkboxes, sliders and buttons.
    // Model sits above the floor. Folded, it takes one header.
    controls->StateStorage.SetInt(controls->GetID("###Model"),0);
    scrollTo(9*step+gap+2*title+lead+extra);
    drag(60,609+4*step+rows-extra,167,609+4*step+rows-extra);
    Require(scene.floor.Roughness()>.65f,"floor roughness slider");
    scrollTo(0);
    scene.floor = {};
    drag(115,306,115,306); // Hide timing overlay for the material capture.
    move(23,10);
    press(true);
    press(false);
    frame();
    auto& menu = ImGui::GetCurrentContext()->OpenPopupStack;
    Require(menu.Size==1 && menu[0].Window,"Scene menu");
    move(menu[0].Window->Pos.x+36,menu[0].Window->Pos.y+ImGui::GetStyle().WindowPadding.y+8);
    press(true);
    press(false);
    move(800,400);
    for(int i=0;i<4;++i) frame();
    Require(scene.floor.preset=="stone" && scene.floor.pom,"floor demo menu");
    capture("demo.rgba");
    const float hintHeight=ImGui::GetTextLineHeightWithSpacing();
    const float fresnelY=323+hintHeight+2*(step+gap); // Below the collapsed shadow and model headers.
    drag(22,fresnelY,22,fresnelY);
    Require(!scene.floor.fresnel,"Fresnel panel off");
    drag(22,fresnelY,22,fresnelY);
    Require(scene.floor.fresnel,"Fresnel panel on");
    const float reliefY=376+2*step+2*gap+hintHeight;
    drag(102,reliefY,102,reliefY);
    Require(!scene.floor.pom,"POM toggle");
    drag(22,reliefY,22,reliefY);
    Require(!scene.floor.maps[Material::Normal].enabled,"normal toggle");
    const auto stoneBase=scene.floor.maps[Material::Base].image;
    scene.floor.ambient=.07f;
    scrollTo(100);
    drag(165,686+step+2*gap,165,686+step+2*gap); // Reset material
    scrollTo(0);
    Require(scene.floor.ambient==.07f,"a floor reset keeps the ambient light");
    Require(scene.floor.preset=="stone" && scene.floor.maps[Material::Base].image==stoneBase &&
            scene.floor.maps[Material::Normal].enabled && scene.floor.pom &&
            scene.floor.Roughness()==.36f, "panel reset must keep the selected stone");
    move(23,10);
    press(true); press(false); frame();
    Require(menu.Size==1 && menu[0].Window,"open demos");
    move(menu[0].Window->Pos.x+36,menu[0].Window->Pos.y+ImGui::GetStyle().WindowPadding.y+8+ImGui::GetTextLineHeightWithSpacing());
    press(true); press(false);
    move(800,400);
    for (int i=0;i<4;++i) frame();
    Require(scene.Light().shape==AreaLight::Shape::Star && scene.floor.preset=="polished","star demo menu");
    capture("star-panel.rgba");
    drag(60,209+lead+listHeight,145,209+lead+listHeight);
    Require(scene.Light().innerRatio>.5f && scene.Light().Radius()==1.5f,"star inner radius slider");
    scene = {};
    camera = {};
    frame();
    drag(800,400,840,420);
    Require(camera.Yaw() == 0 && camera.Pitch() == 15, "left drag moved camera");
    auto right = [&](bool down) {
        io.AddMouseButtonEvent(ImGuiMouseButton_Right, down);
        frame();
    };
    move(120,320);
    right(true);
    move(800,400);
    Require(!input.Flying(), "right drag from controls");
    right(false);
    frame();
    const auto eye = camera.Position();
    io.AddKeyEvent(ImGuiKey_W,true);
    io.AddMouseWheelEvent(0,1);
    frame();
    frame();
    Require(camera.Position() == eye && camera.Speed() == 20, "W or wheel outside capture");
    io.AddKeyEvent(ImGuiKey_W,false);
    frame();
    right(true);
    Require(input.Flying(), "right click on viewport");
    move(840,360);
    Require(std::abs(camera.Yaw()+2.8f)<0.001f && std::abs(camera.Pitch()-12.2f)<0.001f && camera.Position() == eye, "mouse look");
    io.AddMouseWheelEvent(0,1);
    frame();
    Require(camera.Speed() == 25 && camera.Position() == eye, "wheel changed position");
    io.AddKeyEvent(ImGuiKey_W,true);
    frame();
    frame();
    Require(camera.Position().z < eye.z && camera.Position().x > eye.x, "W in viewport");
    Require(camera.Position().y < eye.y, "default Fly must follow downward pitch");
    capture("fly.rgba");
    io.AddKeyEvent(ImGuiKey_E,true);
    frame();
    Require(camera.Position().y > eye.y, "E with W in viewport");
    io.AddKeyEvent(ImGuiKey_E,false);
    io.AddKeyEvent(ImGuiKey_Q,true);
    const float raised = camera.Position().y;
    frame();
    frame();
    Require(camera.Position().y < raised, "Q with W in viewport");
    io.AddKeyEvent(ImGuiKey_Q,false);
    right(false);
    const auto stopped = camera.Position();
    move(850,400);
    frame();
    Require(!input.Flying() && camera.Position() == stopped && std::abs(camera.Yaw()+2.8f)<0.001f, "RMB release");
    right(true);
    Require(input.Flying(), "recapture");
    panel.SetWindowActive(false, input);
    const auto unfocused = camera.Position();
    frame();
    panel.SetWindowActive(true, input);
    frame();
    Require(!input.Flying() && camera.Position() == unfocused, "focus loss");
    right(false);
    io.AddKeyEvent(ImGuiKey_W,false);
    frame();
    camera = {};
    drag(610,799,610,799);
    io.AddInputCharactersUTF8("light.width 4");
    frame();
    io.AddKeyEvent(ImGuiKey_Enter,true);
    frame();
    io.AddKeyEvent(ImGuiKey_Enter,false);
    frame();
    Require(scene.Light().Width() == 4, "log command");
    io.AddKeyEvent(ImGuiKey_W,true);
    frame();
    io.AddKeyEvent(ImGuiKey_W,false);
    frame();
    Require(!input.Flying() && camera.Position() == Camera{}.Position(), "keyboard in log");
    move(700,300);
    right(true);
    Require(input.Flying(), "return from command field");
    io.AddMouseWheelEvent(0,-1);
    frame();
    right(false);
    Require(camera.Speed() == 16 && camera.Position() == Camera{}.Position(), "wheel down");
    const float before = view->Size.x;
    const float divider = view->Pos.x - 2;
    drag(divider,360,divider + 64,360);
    Require(view->Size.x < before - 50 && camera.Yaw() == 0, "dock splitter");
    capture("split.rgba");
    const float savedWidth = view->Size.x;
    size_t bytes;
    const char* layout = ImGui::SaveIniSettingsToMemory(&bytes);
    const std::string saved(layout, bytes);
    Require(saved.find("DockSpace") != std::string::npos, "dock settings");
    // Exercise View with mouse events in both directions, preserving the custom split.
    auto toggleFromMenu = [&](bool returning, bool dither = false) {
        auto* bar = ImGui::FindWindowByName("##MainMenuBar");
        Require(bar && bar->Active, "missing main menu");
        move(108, bar->Pos.y + bar->Size.y * 0.5f);
        press(true);
        press(false);
        frame();
        auto& menus = ImGui::GetCurrentContext()->OpenPopupStack;
        Require(menus.Size == 1 && menus[0].Window, "View menu unreachable");
        auto* popup = menus[0].Window;
        const float padding = ImGui::GetStyle().WindowPadding.y + 8;
        if (dither) capture("dithering-menu.rgba");
        move(popup->Pos.x + 35, popup->Pos.y + (dither ? popup->Size.y - padding : padding));
        if (returning) capture("focus-menu.rgba");
        press(true);
        press(false);
        for (int i=0; i<3; ++i) frame();
    };
    auto checkFocus = [&] {
        auto* focus = ImGui::FindWindowByName("##FocusView");
        auto* bar = ImGui::FindWindowByName("##MainMenuBar");
        const auto* screen = ImGui::GetMainViewport();
        Require(bar && bar->Active && focus && focus->Active && !controls->Active && !log->Active,
                "focus mode must keep only menu and scene");
        Require(focus->Pos.y >= bar->Pos.y + bar->Size.y && focus->Pos.x == screen->WorkPos.x &&
                focus->Pos.y == screen->WorkPos.y && focus->Size.x == screen->WorkSize.x &&
                focus->Size.y == screen->WorkSize.y, "focus viewport overlaps menu");
    };
    toggleFromMenu(false);
    checkFocus();
    toggleFromMenu(false, true);
    Require(!scene.post.dithering, "disable dither in viewport only");
    toggleFromMenu(false, true);
    Require(scene.post.dithering, "enable dither in viewport only");
    checkFocus();
    move(108, 10);
    right(true);
    Require(!input.Flying(), "menu started camera");
    right(false);
    toggleFromMenu(true);
    Require(controls->Active && log->Active && view->Active && view->Size.x == savedWidth,
            "return to custom layout via View");
    checkSceneArea();
    const float tabX = log->Pos.x + 70;
    const float tabY = log->Pos.y + 10;
    move(tabX, tabY);
    press(true);
    move(tabX, tabY - 60);
    frame();
    move(645, 245);
    frame();
    press(false);
    frame();
    Require(!log->DockIsActive, "log can undock");
    // Shared dock nodes still need a way to select either window.
    ImGui::DockBuilderDockWindow("###Debug Log", view->DockNode->ID);
    for (int i=0; i<5; ++i) frame();
    Require(log->DockNode == view->DockNode && !view->DockNode->IsNoTabBar() &&
            view->DockNode->TabBar && view->DockNode->TabBar->Tabs.Size == 2, "shared scene tabs");
    panel.ResetLayout();
    for (int i=0; i<4; ++i) frame();
    Require(window("Viewport")->Size.x == before && window("Debug Log")->Pos.y > 500, "reset layout");
    panel.Toggle();
    frame();
    frame();
    checkFocus();
    frame(800, 480);
    frame(800, 480);
    checkFocus();
    frame();
    frame();
    move(100,200);
    right(true);
    Require(input.Flying(), "fly in viewport only");
    right(false);
    panel.Toggle();
    for (int i = 0; i < 3; ++i) frame(800, 480);
    Require(window("Viewport")->Size.x < 800 && window("Debug Log")->Pos.y < 480, "resize");
    editor.reset();
    auto& restarted = editor.emplace();
    Require(restarted.Initialize(nullptr), "new editor");
    ImGui::LoadIniSettingsFromMemory(saved.data(), saved.size());
    for (int i=0; i<4; ++i) restarted.DrawFrame(renderer, scene, camera, input, 1280, 820);
    Require(window("Viewport")->Size.x == savedWidth, "restored split on restart");
    checkSceneArea();
    // Read the actual post-ImGui back buffer at 150% UI scale, then compare
    // with a direct render at exactly the physical dimensions of the image.
    restarted.SetUiScale(1.5f);
    restarted.ResetLayout();
    scene = {};
    camera = {};
    for (int i=0; i<4; ++i) restarted.DrawFrame(renderer, scene, camera, input, 1280, 820);
    capture("native-panel.rgba");
    Require(window("Control Panel")->Size.x>450, "150% controls");
    restarted.Toggle();
    for (int i=0; i<4; ++i) restarted.DrawFrame(renderer, scene, camera, input, 1280, 820);
    capture("native-focus.rgba");
    auto* focus = ImGui::FindWindowByName("##FocusView");
    Require(focus && focus->Active && focus->Pos.x==0 && focus->Size.x==1280,
            "native focus width");
    const int h=int(focus->Size.y);
    Require(h>750 && h<820, "native focus height");
    auto bottom = [&] {
        Pixels pixels(1280*200*4);
        glReadBuffer(GL_BACK);
        glReadPixels(0,0,1280,200,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        return pixels;
    };
    const auto composited=bottom();
    renderer.Render(scene,camera,1280,h);
    Require(composited==bottom(),"post-ImGui dither does not match viewport");
    restarted.Toggle();
    restarted.ResetLayout();
    auto paint=[&] { restarted.DrawFrame(renderer,scene,camera,input,1280,820); };
    for(int i=0;i<4;++i) paint();
    auto clickItem=[&](float x, float y) {
        auto& mouse=ImGui::GetIO();
        mouse.AddMousePosEvent(x,y); paint();
        mouse.AddMouseButtonEvent(0,true); paint();
        mouse.AddMouseButtonEvent(0,false); paint(); paint();
    };
    const Camera beforeModel=camera;
    clickItem(28,14);
    auto& sceneMenu=ImGui::GetCurrentContext()->OpenPopupStack;
    Require(sceneMenu.Size==1 && sceneMenu[0].Window,"model menu");
    const auto popupPos=sceneMenu[0].Window->Pos;
    clickItem(popupPos.x+55,popupPos.y+ImGui::GetStyle().WindowPadding.y+
              2.5f*ImGui::GetTextLineHeightWithSpacing());
    Require(scene.model && scene.modelTint.y>.6f,"model demo menu");
    for(int i=0;i<3;++i) paint();
    Require(camera.Position()==beforeModel.Position() && camera.Fov()==beforeModel.Fov() &&
            camera.Speed()==beforeModel.Speed(),"demo menu moved camera");
    capture("model-editor.rgba");
    clickItem(28,14);
    clickItem(popupPos.x+55,popupPos.y+ImGui::GetStyle().WindowPadding.y+
              3.5f*ImGui::GetTextLineHeightWithSpacing());
    Require(camera.Yaw()==-114 && camera.Radius()>=5.5f &&
            camera.Speed()==beforeModel.Speed() && camera.Fov()==beforeModel.Fov(),"focus menu");
    capture("model-focus.rgba");
    // Show all category colors together without changing the saved editor layout.
    auto* categories = window("Control Panel");
    for (const char* label : {"###Camera", "###Area Light", "###Shadows & AO",
                              "###Floor Material", "###Model", "###Post Processing", "###Presets"})
        categories->StateStorage.SetInt(categories->GetID(label), 0);
    ImGui::GetIO().AddMousePosEvent(750,350);
    for (int i=0; i<4; ++i) paint();
    Require(categories->ScrollMax.y==0, "collapsed panel categories");
    capture("categories.rgba");
    categories->StateStorage.SetInt(categories->GetID("###Model"), 1);
    for (int i=0; i<3; ++i) paint();
    const auto sourceId=ImHashStr("Source",0,categories->GetID("Model"));
    const float modelX=categories->Pos.x+categories->Size.x*.25f;
    float modelY=categories->Pos.y+20.f;
    for (;modelY<categories->Pos.y+categories->Size.y;modelY+=12.f) {
        ImGui::GetIO().AddMousePosEvent(modelX,modelY);
        paint();
        if (ImGui::GetCurrentContext()->HoveredId==sourceId) break;
    }
    Require(ImGui::GetCurrentContext()->HoveredId==sourceId,"source selector missing");
    const auto eyeBefore=camera.Position();
    for (int choice : {2,3,0,1}) {
        clickItem(modelX,modelY);
        Require(sceneMenu.Size==1 && sceneMenu[0].Window,"model picker popup");
        const auto pos=sceneMenu[0].Window->Pos;
        clickItem(pos.x+38,pos.y+ImGui::GetStyle().WindowPadding.y+
                  (choice+.5f)*ImGui::GetTextLineHeightWithSpacing());
        Require(choice ? scene.model && scene.model->Builtin()==&Model::Presets[choice-1]
                       : !scene.model,"model picker item");
        Require(camera.Position()==eyeBefore,"picker moved camera");
    }
    std::cout<<"Model selector interaction passed."<<std::endl;
    categories->StateStorage.SetInt(categories->GetID("###Shadows & AO"), 1);
    for (int i=0;i<3;++i) paint();
    ImGui::SetScrollY(categories,0.f);
    for (int i=0;i<3;++i) paint();
    capture("shadow-panel.rgba");
    auto pressShadow=[&](const char* name) {
        ImGui::ActivateItemByID(ImHashStr(name,0,categories->GetID("Shadows")));
        paint(); paint();
    };
    pressShadow("Enable shadows");
    Require(!scene.shadow.enabled,"shadow checkbox");
    pressShadow("Reset shadows");
    Require(scene.shadow.enabled && scene.model,"reset shadows");
    pressShadow("Enable SSAO");
    Require(!scene.ssao.enabled,"SSAO checkbox");
    scene.ssao.radius=1.5f;
    pressShadow("Reset SSAO");
    Require(scene.ssao.enabled && scene.ssao.radius==.5f && scene.shadow.enabled,"reset SSAO");
    categories->StateStorage.SetInt(categories->GetID("###Shadows & AO"), 0);
    for (int i=0;i<3;++i) paint();
    ImGui::SetScrollY(categories,categories->ScrollMax.y);
    for (int i=0;i<4;++i) paint();
    auto activate=[&](const char* name) {
        ImGui::ActivateItemByID(ImHashStr(name,0,categories->GetID("Model")));
        paint(); paint();
    };
    activate("+");
    Require(std::abs(scene.modelScale-1.1f)<1e-5f,"scale up button");
    activate("-");
    Require(std::abs(scene.modelScale-1.f)<1e-5f,"scale down button");
    scene.modelScale=4.f;
    activate("+");
    Require(std::abs(scene.modelScale-4.1f)<1e-5f,"scale button beyond 4x");
    const auto scaleId=ImHashStr("##scale",0,categories->GetID("Model"));
    auto type=[&](const char* text) {
        ImGui::ActivateItemByID(scaleId);
        ImGui::GetCurrentContext()->NavNextActivateFlags=ImGuiActivateFlags_PreferInput;
        paint(); paint();
        ImGui::GetIO().AddInputCharactersUTF8(text); paint();
        ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter,true); paint();
        ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter,false); paint();
    };
    type("250.5");
    Require(scene.modelScale==250.5f,"typed scale");
    type("1e99");
    Require(scene.modelScale==250.5f,"overflowing typed scale");
    type("0");
    Require(scene.modelScale==Scene::MinScale,"typed scale minimum");
    scene.modelScale=4.f;
    const float scaleX=categories->Pos.x+categories->Size.x*.5f;
    for (float y=categories->Pos.y+20.f;y<categories->Pos.y+categories->Size.y;y+=8.f) {
        ImGui::GetIO().AddMousePosEvent(scaleX,y); paint();
        if (ImGui::GetCurrentContext()->HoveredId!=scaleId) continue;
        ImGui::GetIO().AddMouseButtonEvent(0,true); paint();
        ImGui::GetIO().AddMousePosEvent(scaleX+40,y); paint(); paint();
        ImGui::GetIO().AddMouseButtonEvent(0,false); paint();
        break;
    }
    Require(scene.modelScale>4.5f,"dragged scale beyond 4x");
    capture("scale-large.rgba");
    scene.modelScale=2.f;
    scene.modelRotation.y=48;
    scene.modelPosition.y=1.2f;
    activate("1x");
    Require(scene.modelScale==1.f && scene.modelRotation.y==48,"scale only button");
    activate("Ground");
    Require(scene.modelPosition.y==0.f && scene.modelRotation.y==48,"ground button");
    scene.modelTint=cy::Vec3f(.2f,.4f,.7f);
    scene.modelRoughness=.88f;
    activate("Reset transform");
    Require(scene.modelPosition==Scene::BuiltinStart && scene.modelRotation==cy::Vec3f(0.f)
            && scene.modelRoughness==.88f,"transform reset button");
    scene.modelScale=1.6f;
    const auto floorBefore=scene.floor.base;
    activate("Reset material");
    Require(scene.modelScale==1.6f && scene.modelRoughness==.32f && scene.modelTint.x==.76f &&
            scene.floor.base==floorBefore && camera.Position()==eyeBefore,"material reset button");
    std::cout<<"Model transform and material buttons passed."<<std::endl;
    // Test the actual image, not the window or an assumed screen origin.
    activate("Reset transform");
    scene.modelTint = {.28f,.68f,.68f};
    scene.modelRoughness = .24f;
    auto* vp = window("Viewport");
    const ImVec2 mid=vp->InnerRect.GetCenter();
    auto& keys=ImGui::GetIO();
    auto point=[&](float dx, float dy) {
        keys.AddMousePosEvent(mid.x+dx,mid.y+dy); paint();
    };
    auto left=[&](bool state) { keys.AddMouseButtonEvent(0,state); paint(); };
    auto tap=[&](ImGuiKey key) {
        keys.AddKeyEvent(key,true); paint(); keys.AddKeyEvent(key,false); paint();
    };
    auto focusVase=[&] {
        camera.SetOrbit(-136,32,5.5f);
        camera.SetTarget(scene.ModelPose().center);
        point(230,112); paint();
    };
    focusVase();
    capture("tools-select.rgba");
    clickItem(mid.x,mid.y);
    point(230,112); paint();
    capture("tools-move.rgba");
    point(0,-60);
    Require(ImGuizmo::GetHoveredHandleType()==ImGuizmo::MT_MOVE_Y,"pick vase and hover Y");
    const auto still=camera.Position();
    left(true);
    Require(restarted.EditingTransform(),"start Y drag");
    point(0,-103); paint();
    Require(scene.modelPosition.y>.1f && camera.Position()==still,"move Y in viewport");
    capture("tools-drag.rgba");
    tap(ImGuiKey_Escape); left(false);
    Require(!restarted.EditingTransform() && scene.modelPosition==Scene::BuiltinStart,"cancel drag");
    tap(ImGuiKey_E); point(230,112); paint();
    capture("tools-rotate.rgba");
    tap(ImGuiKey_R); point(230,112); paint();
    capture("tools-scale.rgba");
    point(0,0); left(true);
    Require(restarted.EditingTransform(),"scale center hit");
    point(30,0); paint();
    Require(std::abs(scene.modelScale-1.3f)<.001f,"uniform center scale");
    left(false);
    Require(scene.modelPosition==Scene::BuiltinStart && camera.Position()==still,"scale moved origin");
    scene.modelScale=4.f;
    focusVase(); point(0,0); left(true); point(30,0); paint();
    Require(scene.modelScale>5.f,"gizmo scale beyond 4x");
    left(false);
    activate("1x");
    Require(scene.modelScale==1,"panel updates scale");
    focusVase();
    tap(ImGuiKey_Space); point(0,-60);
    Require(ImGuizmo::GetHoveredHandleType()==ImGuizmo::MT_MOVE_Y,"space cycles to move");
    left(true); point(0,-88); left(false);
    Require(scene.modelPosition.y>.1f && !restarted.EditingTransform(),"Y drag commit");
    activate("Ground");
    Require(scene.modelPosition==Scene::BuiltinStart,"panel re-ground after drag");
    std::cout<<"Gizmo selection, Y, scale, cancel and panel sync passed."<<std::endl;
    auto startDrag=[&](float x, float y, ImGuizmo::MOVETYPE expected) {
        point(x,y);
        if (ImGuizmo::GetHoveredHandleType()!=expected)
            std::cout<<"Gizmo hit expected "<<expected<<" actual "<<ImGuizmo::GetHoveredHandleType()<<std::endl;
        left(true);
        Require(ImGuizmo::GetActiveHandleType()==expected,"gizmo hit test");
    };
    startDrag(0,68,ImGuizmo::MT_MOVE_ZX);
    point(36,78); paint(); left(false);
    Require(scene.modelPosition.y==0 && std::abs(scene.modelPosition.x)>.03f &&
            std::abs(scene.modelPosition.z-2.5f)>.03f,"XZ plane lost ground");
    point(230,112); paint(); capture("tools-plane.rgba");
    activate("Reset transform");
    startDrag(73,37,ImGuizmo::MT_MOVE_X);
    point(97,48); left(false);
    Require(std::abs(scene.modelPosition.x)>.02f && scene.modelPosition.y==0 &&
            scene.modelPosition.z==2.5f,"X translation leaks");
    activate("Reset transform");
    startDrag(-71,39,ImGuizmo::MT_MOVE_Z);
    point(-97,54); left(false);
    Require(std::abs(scene.modelPosition.z-2.5f)>.02f && scene.modelPosition.y==0 &&
            scene.modelPosition.x==0,"Z translation leaks");
    activate("Reset transform");
    clickItem(vp->InnerRect.Min.x+299,vp->InnerRect.Min.y+40);
    startDrag(0,95,ImGuizmo::MT_ROTATE_Y);
    point(50,85); paint(); left(false);
    Require(std::abs(scene.modelRotation.y)>3 && scene.modelPosition==Scene::BuiltinStart,"Y rotation drag");
    point(230,112); paint(); capture("tools-turned.rgba");
    activate("Reset transform");
    startDrag(-98,-36,ImGuizmo::MT_ROTATE_X);
    point(-84,-72); left(false);
    Require(std::abs(scene.modelRotation.x)>3 && scene.modelPosition.y==0,"X rotation drag");
    activate("Reset transform");
    startDrag(102,-36,ImGuizmo::MT_ROTATE_Z);
    point(85,-76); left(false);
    Require(std::abs(scene.modelRotation.z)>3 && scene.modelPosition.y==0,"Z rotation drag");
    tap(ImGuiKey_R); focusVase();
    startDrag(0,-64,ImGuizmo::MT_SCALE_Y);
    point(0,-81); paint();
    Require(scene.modelScale>1.08f && scene.modelPosition.y==0,"uniform via Y");
    point(-481,0); left(false);
    Require(!restarted.EditingTransform(),"release outside viewport");
    activate("Reset transform"); focusVase();
    keys.AddMouseButtonEvent(1,true); paint();
    Require(input.Flying(),"fly with gizmo");
    tap(ImGuiKey_W); tap(ImGuiKey_E);
    keys.AddMouseButtonEvent(1,false); paint(); focusVase();
    startDrag(0,0,ImGuizmo::MT_SCALE_XYZ);
    left(false);
    tap(ImGuiKey_W);
    startDrag(0,-60,ImGuizmo::MT_MOVE_Y);
    left(false);
    clickItem(mid.x+250,mid.y+150);
    const auto beforeEmpty=scene.modelPosition;
    point(0,0); left(true);
    Require(!restarted.EditingTransform(),"empty click deselect");
    left(false);
    tap(ImGuiKey_F);
    Require(camera.Yaw()==-114 && camera.Speed()==beforeModel.Speed() &&
            scene.modelPosition==beforeEmpty,"focus shortcut");
    std::cout<<"Gizmo XYZ, plane, rotation, toolbar, deselect and fly isolation passed."<<std::endl;
    // A model's bounding box is not a pick target. Test empty space in an
    // upright ring and an unlit point on its actual surface at the same X.
    scene.model=Model::Load("Assets/Models/Torus.obj");
    scene.ResetModelTransform();
    camera.SetOrbit(0,0,5.5f);
    camera.SetTarget(scene.ModelPose().center);
    scene.Light().SetIntensity(0);
    Renderer::Pick hole{480,270}, solid{480,205}, invalid{-1,9,true};
    renderer.Render(scene,camera,960,540,&hole);
    renderer.Render(scene,camera,960,540,&solid);
    renderer.Render(scene,camera,960,540,&invalid);
    Require(!hole.model && solid.model && !invalid.model,"pick unlit ring or hole");
    scene.Light().SetIntensity(6);
    point(250,120); paint();
    clickItem(mid.x,mid.y-69);
    point(0,-55);
    Require(ImGuizmo::GetHoveredHandleType()==ImGuizmo::MT_MOVE_Y,"off-center ring click");
    clickItem(mid.x+260,mid.y+15);
    clickItem(mid.x,mid.y);
    point(0,0); left(true);
    Require(!restarted.EditingTransform(),"gap selected as solid");
    left(false);
    tap(ImGuiKey_E);
    scene.model.reset(); paint();
    Require(!restarted.EditingTransform() && glGetError()==GL_NO_ERROR,"clear gizmo");
    std::cout<<"Gizmo click-through and unlit picking passed."<<std::endl;
    std::cout << "Native 150% pixel comparison passed." << std::endl;
    std::cout << "Docking checks passed." << std::endl;
}

// Lights are picked and dragged in the picture like the model.
void CheckLightHandles()
{
    Renderer renderer;
    Require(renderer.Initialize(), "handle renderer");
    Scene scene;
    Camera camera;
    InputManager input(camera, scene);
    CommandParser commands("framecheck-presets");
    auto run = [&](const std::string& line) {
        Require(!commands.Execute(line,camera,scene).starts_with("[ERROR]"), "handle command");
    };
    run("light.preset orange-blue");
    camera.SetOrbit(0,8,14);
    camera.SetTarget(scene.lights[0].Center()*.5f+scene.lights[1].Center()*.5f);

    ControlPanel panel;
    Require(panel.Initialize(nullptr), "handle panel");
    auto paint = [&](int n = 1) {
        while (n--) panel.DrawFrame(renderer,scene,camera,input,1280,820);
        Require(glGetError() == GL_NO_ERROR, "handle render error");
    };
    paint(5);
    auto& io = ImGui::GetIO();
    // Where a point of the scene is in the window.
    auto screen = [&](const cy::Vec3f& p) {
        const auto r = ImGui::FindWindowByName("###Viewport")->InnerRect;
        const int w = int(r.GetWidth()), h = int(r.GetHeight());
        const auto c = camera.Frame(float(w)/h).viewProjection*cy::Vec4f(p,1.f);
        return ImVec2(r.Min.x+w*(.5f+.5f*c.x/c.w),r.Min.y+h*(.5f-.5f*c.y/c.w));
    };
    auto move = [&](ImVec2 p) { io.AddMousePosEvent(p.x,p.y); paint(); };
    auto button = [&](bool down) { io.AddMouseButtonEvent(0,down); paint(); };
    auto click = [&](ImVec2 p) { move(p); button(true); button(false); paint(); };
    auto tap = [&](ImGuiKey key) { io.AddKeyEvent(key,true); paint(); io.AddKeyEvent(key,false); paint(); };
    auto plus = [](ImVec2 p, float x, float y) { return ImVec2(p.x+x,p.y+y); };
    // The mouse looks for the handle itself.
    auto grab = [&](ImVec2 middle, ImGuizmo::MOVETYPE type) {
        for (int r=30; r<130; r+=6) for (int a=0; a<72; ++a) {
            const ImVec2 p(middle.x+r*std::cos(a*.0873f),middle.y+r*std::sin(a*.0873f));
            move(p);
            if (ImGuizmo::GetHoveredHandleType() == type) { button(true); return p; }
        }
        Require(false,"handle not found");
        return middle;
    };
    auto same = [](const AreaLight& a, const AreaLight& b) {
        return a.position == b.position && a.yaw == b.yaw && a.pitch == b.pitch && a.roll == b.roll &&
               a.Width() == b.Width() && a.Height() == b.Height() && a.Phase() == b.Phase();
    };

    // The renderer says which light a pixel shows, in both paths. A click changes no pixel.
    for (bool deferred : {false,true}) {
        scene.deferred = deferred;
        renderer.Render(scene,camera,960,540);
        const auto plain = ReadFrame();
        for (int i=0; i<2; ++i) {
            const auto c = camera.Frame(960.f/540).viewProjection*cy::Vec4f(scene.lights[i].Center(),1.f);
            Renderer::Pick hit{int(480+480*c.x/c.w),int(270-270*c.y/c.w)};
            renderer.Render(scene,camera,960,540,&hit);
            Require(hit.light == i && !hit.model, "which light");
            Require(ReadFrame() == plain, "a pick changes the picture");
        }
        Renderer::Pick sky{480,4,true,3}, floor{480,530,true,3}, outside{-1,5,true,3};
        for (auto* p : {&sky,&floor,&outside}) {
            renderer.Render(scene,camera,960,540,p);
            Require(p->light == -1 && !p->model, "empty pixel is a light");
        }
    }

    // Without a model: click a light, move, cancel, rotate, resize.
    scene.selected = 0;
    const auto first = scene.lights[0];
    auto at = screen(scene.lights[1].Center());
    click(at);
    Require(scene.selected == 1 && !panel.EditingTransform(), "click picks a light");
    const auto before = scene.lights[1];
    const auto eye = camera.Position();
    auto p = grab(at,ImGuizmo::MT_MOVE_Y);
    Require(panel.EditingTransform(), "drag a light");
    move(plus(p,0,-40)); paint();
    Require(scene.lights[1].position.y > before.position.y+.2f && scene.lights[1].position.x == before.position.x &&
            scene.lights[1].position.z == before.position.z, "a light moves up");
    Require(same(scene.lights[0],first) && camera.Position() == eye, "only the picked light moves");
    tap(ImGuiKey_Escape); button(false);
    Require(same(scene.lights[1],before) && !panel.EditingTransform(), "cancel a light");
    tap(ImGuiKey_E);
    p = grab(at,ImGuizmo::MT_ROTATE_Y);
    move(plus(p,30,8)); paint(); button(false);
    auto turned = scene.lights[1];
    Require(std::abs(std::remainder(turned.yaw-before.yaw,360.f)) > 3 && std::abs(turned.pitch-before.pitch) < .01f &&
            std::abs(turned.roll-before.roll) < .01f && turned.position == before.position, "a light turns in place");
    for (auto axis : {ImGuizmo::MT_ROTATE_X,ImGuizmo::MT_ROTATE_Z}) {
        // Many small steps, through pitch 90. The light must follow without a jump.
        scene.lights[1] = before;
        p = grab(at,axis);
        auto old = scene.lights[1].Axes();
        for (int i=1; i<=60; ++i) {
            move(plus(p,i*2.f,i*3.f));
            const auto now = scene.lights[1].Axes();
            for (int k=0; k<2; ++k) Require((now[k]-old[k]).Length() < .5f, "a light jumps while turning");
            old = now;
        }
        button(false);
        const auto start = before.Axes();
        Require((old[0]-start[0]).Length()+(old[1]-start[1]).Length() > .2f, "a light turns about X and Z");
    }
    scene.lights[0].SetSize(2,1);
    scene.lights[0].SetShape(AreaLight::Shape::Rectangle);
    at = screen(scene.lights[0].Center());
    click(at);
    Require(scene.selected == 0, "click the other light");
    tap(ImGuiKey_R);
    move(at); button(true); move(plus(at,30,0)); paint();
    Require(std::abs(scene.lights[0].Width()-2.6f) < .02f && std::abs(scene.lights[0].Height()-1.3f) < .02f, "resize a light");
    for (int i=1; i<20; ++i) move(plus(at,30.f*i,0));
    Require(std::abs(scene.lights[0].Width()-2*scene.lights[0].Height()) < .001f && scene.lights[0].Width() <= 10,
            "proportions at the limit");
    button(false);
    scene.lights[0] = first;

    // A swinging light stops when it is grabbed. Escape lets it swing again.
    scene.lights[0].SetSweeping(true);
    tap(ImGuiKey_W);
    p = grab(screen(scene.lights[0].Center()),ImGuizmo::MT_MOVE_Y);
    // The handle may swing away between the last look and the click.
    for (int i=0; i<9 && scene.lights[0].Sweeping(); ++i) {
        button(false);
        run("light.select 1");
        click(screen(scene.lights[0].Center()));
        p = grab(screen(scene.lights[0].Center()),ImGuizmo::MT_MOVE_Y);
    }
    Require(!scene.lights[0].Sweeping(), "a grabbed light stops");
    tap(ImGuiKey_Escape); button(false);
    Require(scene.lights[0].Sweeping(), "swing after cancel");
    scene.lights[0] = first;

    // Deleting ends the handles. Empty space deselects.
    paint();
    at = screen(scene.lights[1].Center());
    click(at);
    run("light.remove");
    paint();
    move(at); button(true);
    Require(!panel.EditingTransform() && scene.lights.size() == 1, "handles after delete");
    button(false);
    at = screen(scene.lights[0].Center());
    click(at);
    p = grab(at,ImGuizmo::MT_MOVE_Y); button(false);
    click(screen({0,8,-4}));
    move(p); button(true);
    Require(!panel.EditingTransform(), "empty click deselects a light");
    button(false);

    // Model and light take turns. Only what was clicked last moves.
    run("model.demo");
    run("model.view");
    camera.SetOrbit(camera.Yaw(),14,9);
    run("light.preset warm-cool");
    paint(3);
    const auto place = scene.modelPosition;
    at = screen(scene.lights[1].Center());
    click(at);
    Require(scene.selected == 1, "pick a light beside the model");
    const auto lamp = scene.lights[1];
    p = grab(at,ImGuizmo::MT_MOVE_Y); move(plus(p,0,-20)); paint(); button(false);
    Require(scene.modelPosition == place && scene.lights[1].position.y > lamp.position.y, "the light moves, not the model");
    const auto lifted = scene.lights[1];
    at = screen(scene.ModelPose().center);
    click(at);
    p = grab(at,ImGuizmo::MT_MOVE_Y); move(plus(p,0,-20)); paint(); button(false);
    Require(scene.modelPosition.y > place.y && same(scene.lights[1],lifted), "the model moves, not the light");
    std::cout << "Light picking and handles passed." << std::endl;

    // Undo and redo with the keys. One drag is one step, however long it takes.
    auto chord = [&](ImGuiKey key) {
        io.AddKeyEvent(ImGuiMod_Ctrl,true); io.AddKeyEvent(key,true); paint();
        io.AddKeyEvent(key,false); io.AddKeyEvent(ImGuiMod_Ctrl,false); paint();
    };
    auto undo = [&] { chord(ImGuiKey_Z); };
    auto redo = [&] { chord(ImGuiKey_Y); };
    const auto raised = scene.modelPosition;
    const auto view = camera.Position();
    undo();
    Require(scene.modelPosition == place && same(scene.lights[1],lifted), "undo the model drag");
    undo();
    Require(same(scene.lights[1],lamp) && scene.selected == 1, "undo the light drag");
    redo(); redo(); redo();
    Require(scene.modelPosition == raised && same(scene.lights[1],lifted), "redo both drags");
    Require(camera.Position() == view, "undo moved the camera");
    camera.SetOrbit(camera.Yaw(),30,10); // From above, so that no ring is edge-on.
    // Every tool, several mouse moves, then one step back.
    for (auto [key,type] : {std::pair{ImGuiKey_W,ImGuizmo::MT_MOVE_Y}, std::pair{ImGuiKey_E,ImGuizmo::MT_ROTATE_Y},
                            std::pair{ImGuiKey_R,ImGuizmo::MT_SCALE_Y}}) {
        for (bool light : {true,false}) {
            at = screen(light ? scene.lights[1].Center() : scene.ModelPose().center);
            tap(ImGuiKey_W); click(at); tap(key);
            const auto old = scene;
            p = grab(at,type);
            for (int i=1; i<=5; ++i) {
                move(plus(p,4.f*i,-4.f*i));
                if (i == 3) { undo(); Require(panel.EditingTransform(), "undo during a drag"); }
            }
            button(false);
            const auto now = scene;
            Require(!same(now.lights[1],old.lights[1]) || !(now.modelPosition == old.modelPosition) ||
                    now.modelRotation.y != old.modelRotation.y || now.modelScale != old.modelScale, "nothing dragged");
            undo();
            Require(same(scene.lights[1],old.lights[1]) && scene.modelPosition == old.modelPosition &&
                    scene.modelRotation == old.modelRotation && scene.modelScale == old.modelScale, "one drag, one step");
            redo();
            Require(same(scene.lights[1],now.lights[1]) && scene.modelPosition == now.modelPosition &&
                    scene.modelRotation == now.modelRotation && scene.modelScale == now.modelScale, "redo a drag");
        }
    }
    // Escape leaves no step behind.
    at = screen(scene.lights[1].Center());
    tap(ImGuiKey_W); click(at);
    const auto kept = scene.lights[1];
    p = grab(at,ImGuizmo::MT_MOVE_Y); move(plus(p,0,-20)); tap(ImGuiKey_Escape); button(false);
    Require(same(scene.lights[1],kept), "cancel before undo");
    const float tall = scene.modelScale;
    undo();
    Require(scene.modelScale < tall && same(scene.lights[1],kept), "a cancelled drag is not a step");
    redo();
    // Commands, presets and whole scenes. The picture comes back too.
    paint(2);
    auto viewport = [&] { renderer.Render(scene,camera,960,540); return ReadFrame(); };
    const auto full = scene;
    for (const char* cmd : {"light.remove","light.add","light.duplicate","light.preset orange-blue","model.clear",
                            "model.load Assets/Models/Torus.obj","material.demo","light.intensity 1.5","shadow.bias 7","reset"}) {
        scene.selected = 1;
        paint();
        run(cmd);
        paint();
        undo();
        Require(scene.lights == full.lights && scene.selected == 1 && scene.model == full.model &&
                scene.floor == full.floor && scene.modelPosition == full.modelPosition &&
                scene.shadow == full.shadow && scene.post == full.post, cmd);
    }
    camera.SetOrbit(-114,14,9);
    const auto pictureA = viewport();
    run("light.remove"); paint(); undo();
    Require(viewport() == pictureA, "picture after undo");
    // The Edit menu, and a held arrow key.
    run("light.intensity 2"); paint();
    auto menu = [&](float row) {
        click({66,10});
        const auto& open = ImGui::GetCurrentContext()->OpenPopupStack;
        Require(open.Size == 1 && open[0].Window, "Edit menu");
        const auto from = open[0].Window->Pos;
        click({from.x+35,from.y+ImGui::GetStyle().WindowPadding.y+(row+.5f)*ImGui::GetTextLineHeightWithSpacing()});
    };
    menu(0);
    Require(scene.lights == full.lights, "Edit > Undo");
    menu(1);
    Require(scene.Light().Intensity() == 2, "Edit > Redo");
    const float width = scene.Light().Width();
    io.AddKeyEvent(ImGuiKey_RightArrow,true);
    for (int i=0; i<5; ++i) { input.SpecialKey(GLUT_KEY_RIGHT); paint(); }
    io.AddKeyEvent(ImGuiKey_RightArrow,false); paint();
    Require(scene.Light().Width() > width+.4f, "arrow key");
    undo();
    Require(scene.Light().Width() == width, "a held key is one step");
    // Dragging a slider is one step. Typing in the command box keeps Ctrl+Z for the text.
    auto* controls = ImGui::FindWindowByName("###Control Panel");
    ImGui::SetScrollY(controls,0); paint(2);
    const auto slider = ImHashStr("Intensity",0,controls->ID);
    float row = 0;
    for (float y=controls->InnerRect.Min.y; y<controls->InnerRect.Max.y && !row; y+=5) {
        move({80,y});
        if (ImGui::GetCurrentContext()->HoveredId == slider) row = y+4;
    }
    Require(row > 0, "intensity slider");
    move({60,row}); button(true); for (float x=60; x<150; x+=15) move({x,row}); button(false); paint();
    Require(scene.Light().Intensity() > 3, "drag the slider");
    undo();
    Require(scene.Light().Intensity() == 2, "a slider drag is one step");
    redo();
    const auto* log = ImGui::FindWindowByName("###Debug Log");
    click({log->Pos.x+60,log->InnerRect.Max.y-18});
    Require(io.WantTextInput, "command box");
    const auto typed = scene.Light().Intensity();
    for (const char* cmd : {"light.intensity 4","light.intensity 5"}) {
        io.AddInputCharactersUTF8(cmd); paint(2); tap(ImGuiKey_Enter); paint();
    }
    Require(scene.Light().Intensity() == 5, "typed commands");
    undo();
    Require(scene.Light().Intensity() == 5, "undo while typing");
    click(screen({0,8,-4}));
    undo();
    Require(scene.Light().Intensity() == 4, "typed commands are separate steps");
    undo();
    Require(scene.Light().Intensity() == typed, "undo both commands");
    std::cout << "Undo and redo passed." << std::endl;

    // A double click on a row of the list renames the light.
    run("light.preset warm-cool"); paint(2);
    const auto rowId = [&](int i) { return ImHashStr("###row",0,ImHashData(&i,sizeof(i),controls->ID)); };
    const auto rowAt = [&](int i) {
        ImGui::SetScrollY(controls,0); paint(2);
        for (float y=controls->InnerRect.Min.y; y<controls->InnerRect.Max.y; y+=4) {
            move({160,y});
            if (ImGui::GetCurrentContext()->HoveredId == rowId(i)) return ImVec2(160,y+4);
        }
        Require(false,"light row");
        return ImVec2();
    };
    const auto rename = [&](int i) {
        const auto place = rowAt(i);
        const float usual = io.MouseDoubleClickTime;
        io.MouseDoubleClickTime = 0; click(place);
        io.MouseDoubleClickTime = 60; click(place);
        io.MouseDoubleClickTime = usual;
        paint(2);
        Require(io.WantTextInput, "double click opens the name");
    };
    const auto type = [&](const char* text) { io.AddInputCharactersUTF8(text); paint(2); };
    click(rowAt(1));
    Require(!io.WantTextInput && scene.selected == 1, "one click only picks");
    paint(60);
    const auto plain = scene.lights;
    rename(0);
    type("  Key ###1 ");
    Require(scene.lights == plain, "nothing changes while typing");
    tap(ImGuiKey_Enter); paint();
    Require(scene.lights[0].name == "Key ###1" && !io.WantTextInput && scene.selected == 0, "Enter renames");
    undo();
    Require(scene.lights == plain, "undo a name");
    redo();
    Require(scene.lights[0].name == "Key ###1", "redo a name");
    rowAt(0); // The odd name must not change which row it is.
    rename(0);
    type("Key light");
    click(rowAt(1));
    Require(scene.lights[0].name == "Key light" && scene.selected == 1, "a click elsewhere renames");
    // Esc keeps the old name, and holding it does not reach the program.
    rename(0);
    type("Wrong");
    io.AddKeyEvent(ImGuiKey_Escape,true);
    for (int i=0; i<10; ++i) { paint(); Require(io.WantCaptureKeyboard || ImGui::IsAnyItemActive(), "a held Esc closes the program"); }
    io.AddKeyEvent(ImGuiKey_Escape,false); paint(3);
    Require(scene.lights[0].name == "Key light" && !io.WantTextInput && !io.WantCaptureKeyboard, "Esc keeps the name");
    // Enter without a change leaves the number free to follow the position.
    rename(1);
    tap(ImGuiKey_Enter); paint();
    Require(scene.lights[1].name.empty(), "an untouched number is not a name");
    // Copies count on, a reset keeps the name, and names stay with their light.
    scene.selected = 0;
    run("light.duplicate"); run("light.duplicate");
    Require(scene.lights[2].name == "Key light 2" && scene.lights[3].name == "Key light 3", "copied names");
    run("light.reset");
    Require(scene.lights[3].name == "Key light 3", "reset keeps the name");
    run("light.select 1"); run("light.remove");
    Require(scene.lights[1].name == "Key light 2", "names after a removal");
    scene.selected = 1;
    scene.Light().name = std::string(45,'x')+"\xE7\x81\xAF";
    run("light.duplicate");
    Require(scene.Light().name == std::string(45,'x')+" 2", "long copied name");
    paint(2);
    rename(1);
    io.AddKeyEvent(ImGuiKey_Delete,true); paint(); io.AddKeyEvent(ImGuiKey_Delete,false); paint();
    tap(ImGuiKey_Enter); paint();
    Require(scene.lights[1].name.empty(), "an empty box gives the number back");
    // A box that disappears is forgotten.
    rename(1);
    type("Lost");
    run("light.preset orange-blue"); run("light.remove"); paint(3);
    Require(scene.lights.size() == 1 && scene.lights[0].name.empty() && !io.WantTextInput, "the light went away");
    std::cout << "Light names passed." << std::endl;
}

// The history itself, without a window.
void CheckHistory()
{
    Scene scene;
    SceneHistory history;
    Require(!history.Undo(scene) && !history.Redo(scene) && !history.CanUndo(), "empty history");
    for (int i=0; i<250; ++i) { scene.Light().SetIntensity(i*.01f); history.Record(scene); history.Record(scene); }
    int steps = 0;
    while (history.Undo(scene)) ++steps;
    Require(steps == SceneHistory::MaxSteps && std::abs(scene.Light().Intensity()-1.49f) < 1e-4f, "history limit");
    while (history.Redo(scene)) --steps;
    Require(steps == 0 && std::abs(scene.Light().Intensity()-2.49f) < 1e-4f, "redo everything");
    history.Undo(scene);
    scene.floor.ambient = .5f;
    history.Record(scene);
    Require(!history.CanRedo() && !history.Redo(scene), "a new change drops the redo steps");
    // Views, the picked light and a swinging light are not steps.
    scene.AddLight();
    scene.Light().SetSweeping(true);
    history.Record(scene);
    scene.deferred = false;
    scene.showOcclusion = true;
    scene.selected = 0;
    scene.lights[1].Advance(1);
    history.Record(scene);
    const double phase = scene.lights[1].Phase();
    scene.lights[0].SetIntensity(7);
    history.Record(scene);
    scene.lights[1].Advance(1);
    const double later = scene.lights[1].Phase();
    Require(later > phase && history.Undo(scene), "undo beside a swinging light");
    Require(scene.lights[0].Intensity() != 7 && scene.lights[1].Phase() == later && scene.selected == 0 &&
            !scene.deferred && scene.showOcclusion && scene.lights.size() == 2, "undo keeps the view and the swing");
    history.Undo(scene);
    Require(scene.lights.size() == 1 && scene.selected == 0 && scene.floor.ambient == .5f, "undo a new light");
    std::cout << "Scene history passed." << std::endl;
}

// Titles move by dragging, fold by clicking, and never change a value on the way.
void CheckPanelOrder()
{
    Renderer renderer;
    Require(renderer.Initialize(), "order renderer");
    Scene scene;
    Camera camera;
    InputManager input(camera, scene);
    scene.model = Model::Load("Assets/Models/Torus.obj");
    std::optional<ControlPanel> panel;
    const auto frames = [&](int n) {
        while (n--) panel->DrawFrame(renderer, scene, camera, input, 1280, 820);
        Require(glGetError() == GL_NO_ERROR, "order render error");
    };
    const auto start = [&](const std::string& ini) {
        panel.reset();
        panel.emplace();
        Require(panel->Initialize(nullptr), "order panel");
        ImGui::LoadIniSettingsFromMemory(ini.data(), ini.size());
        frames(4);
    };
    const auto saved = [] {
        const std::string ini = ImGui::SaveIniSettingsToMemory();
        const auto from = ini.find("[PanelOrder]");
        Require(from != std::string::npos, "order is not saved");
        return ini.substr(from, ini.find("\n\n", from)-from);
    };
    const auto controls = [] { return ImGui::FindWindowByName("###Control Panel"); };
    const auto open = [&](const char* name, int value) {
        controls()->StateStorage.SetInt(controls()->GetID((std::string("###")+name).c_str()), value);
    };
    const auto isOpen = [&](const char* name) {
        return controls()->StateStorage.GetInt(controls()->GetID((std::string("###")+name).c_str()), 1) != 0;
    };
    const auto foldAll = [&] {
        for (const char* name : {"Camera", "Area Light", "Shadows & AO", "Floor Material", "Model",
                                 "Post Processing", "Presets"}) open(name, 0);
        ImGui::SetScrollY(controls(), 0);
        frames(3);
    };
    const auto move = [&](float x, float y) { ImGui::GetIO().AddMousePosEvent(x, y); frames(1); };
    const auto press = [&](bool down) { ImGui::GetIO().AddMouseButtonEvent(0, down); frames(1); };
    const auto section = [&](const char* name) { return controls()->GetID((std::string("###")+name).c_str()); };
    const auto group = [&](const char* name, const char* parent = nullptr) {
        const auto seed = parent ? controls()->GetID(parent) : controls()->ID;
        return ImHashStr("##title", 0, ImHashStr(name, 0, seed));
    };
    // The title is where the mouse finds it.
    const auto row = [&](ImGuiID id) {
        for (float y=controls()->InnerRect.Min.y+4; y<controls()->InnerRect.Max.y; y+=6) {
            move(150, y);
            if (ImGui::GetCurrentContext()->HoveredId == id) return y+4;
        }
        Require(false, "panel title not found");
        return 0.f;
    };
    const auto drag = [&](float from, float to, bool release = true) {
        move(150, from);
        press(true);
        for (int i=1; i<=6; ++i) move(150, from+(to-from)*i/6);
        if (release) press(false);
        frames(2);
    };
    const auto capture = [](const char* name) {
        Pixels pixels(1280*820*4);
        glReadBuffer(GL_BACK);
        glReadPixels(0, 0, 1280, 820, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        std::ofstream(name, std::ios::binary).write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
    };

    start("");
    const auto original = saved();
    Require(original.find("Sections=Camera|Area Light|Shadows & AO|Model|Floor Material|Post Processing|Presets\n") !=
            std::string::npos, "default panel order");
    foldAll();

    // A click, even a shaky one, folds and does not move.
    float y = row(section("Model"));
    drag(y, y);
    Require(isOpen("Model"), "click opens a section");
    drag(y, y+3);
    Require(!isOpen("Model") && saved() == original, "shaky click folds a section");

    // A drag moves and does not fold. Letting go near the start changes nothing.
    y = row(section("Camera"));
    drag(y, y+12);
    Require(!isOpen("Camera") && saved() == original, "short drag must not reorder or unfold");
    const float shadows = row(section("Shadows & AO"));
    drag(shadows, y-8, false);
    capture("order-drag.rgba");
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true); frames(3);
    press(false);
    Require(ImGui::IsAnyItemActive(), "a held Esc must not reach the program");
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false); frames(2);
    Require(!ImGui::IsAnyItemActive(), "a canceled drag lets go");
    Require(saved() == original && !isOpen("Shadows & AO"), "Esc cancels a drag");
    // Leaving the program or hiding the panel in the middle of a drag cancels it too.
    drag(shadows, y-8, false);
    ImGui::GetIO().AddFocusEvent(false); frames(1);
    ImGui::GetIO().AddFocusEvent(true); frames(1);
    drag(shadows, y-8, false);
    panel->Toggle(); frames(3);
    panel->Toggle(); frames(3);
    press(false);
    Require(saved() == original, "an interrupted drag must not reorder");
    drag(shadows, y-8);
    Require(saved().find("Sections=Shadows & AO|Camera|Area Light|Model|") != std::string::npos &&
            !isOpen("Shadows & AO"), "drag a section to the top");
    Require(row(section("Shadows & AO")) < row(section("Camera")), "drawn order");
    drag(row(section("Camera")), row(section("Presets"))+20);
    Require(saved().find("|Post Processing|Presets|Camera\n") != std::string::npos, "drag a section to the end");

    // Groups move inside their own section, across sliders that must stay untouched.
    open("Floor Material", 1);
    frames(3);
    ImGui::SetScrollY(controls(), 170);
    frames(3);
    const auto values = [&] {
        const auto& f = scene.floor;
        return std::vector<float>{f.Roughness(), f.metallic, f.f0, f.ambient, f.normalStrength, f.heightScale,
            f.tiling.x, f.tiling.y, f.offset.x, f.offset.y, f.albedoGain, float(f.pom), float(f.fresnel), float(f.refine),
            scene.modelScale, scene.modelRoughness, scene.modelPosition.x, scene.modelPosition.y, scene.modelRotation.x,
            scene.modelTint.x, scene.Light().Width(), scene.shadow.bias, scene.ssao.radius, scene.ssao.strength, scene.post.exposure};
    };
    const auto before = values();
    drag(row(group("Texture maps")), row(group("Surface relief"))-20);
    Require(saved().find("Floor=Texture maps|Surface relief\n") != std::string::npos, "drag a floor group up");
    drag(row(group("Texture maps")), controls()->InnerRect.Max.y-60);
    Require(saved().find("Floor=Surface relief|Texture maps\n") != std::string::npos, "drag a floor group down");
    drag(row(group("Texture maps")), controls()->InnerRect.Min.y+45);
    Require(saved().find("Floor=Texture maps|Surface relief\n") != std::string::npos, "a group stays in its section");
    capture("order-floor.rgba");
    foldAll();
    open("Model", 1);
    frames(3);
    drag(row(group("Material", "Model")), row(group("Transform", "Model"))-10);
    Require(saved().find("Model=Material|Transform") != std::string::npos, "drag a model group");
    foldAll();
    open("Shadows & AO", 1);
    frames(3);
    drag(row(group("SSAO", "Shadows")), row(group("Shadows", "Shadows"))-10);
    Require(saved().find("Shadows=SSAO|Shadows") != std::string::npos, "drag the SSAO group");
    Require(values() == before, "a drag changed a value");

    // The order survives a restart. A damaged line still yields every section once.
    const std::string whole = ImGui::SaveIniSettingsToMemory();
    const auto changed = saved();
    start(whole);
    Require(saved() == changed, "order after restart");
    start("[PanelOrder][Control Panel]\nSections=Presets|Bogus|Presets|Camera\nFloor=\n\n");
    Require(saved().find("Sections=Presets|Camera|Area Light|Shadows & AO|Model|Floor Material|Post Processing\n"
                         "Floor=Surface relief|Texture maps\n") != std::string::npos, "damaged order");
    // View > Reset panel order.
    start(whole);
    move(108, 10);
    press(true);
    press(false);
    frames(1);
    const auto& menus = ImGui::GetCurrentContext()->OpenPopupStack;
    Require(menus.Size == 1 && menus[0].Window, "View menu for the order");
    const auto* popup = menus[0].Window;
    move(popup->Pos.x+35, popup->Pos.y+ImGui::GetStyle().WindowPadding.y+4.5f*ImGui::GetTextLineHeightWithSpacing());
    press(true);
    press(false);
    frames(2);
    Require(saved() == original, "reset panel order");
    std::cout << "Panel order checks passed." << std::endl;
}
// Both render paths share one light, so they must agree on every pixel.
void CheckDeferred()
{
    Renderer renderer;
    Require(renderer.Initialize(), "deferred renderer");
    Camera camera;
    Scene scene;
    CommandParser commands("framecheck-presets");
    auto run = [&](const std::string& line) {
        const auto reply = commands.Execute(line,camera,scene);
        Require(!reply.starts_with("[ERROR]"), "deferred command");
        return reply;
    };
    Require(scene.deferred && run("render.path").ends_with("path=deferred"), "deferred is the default");
    Require(commands.Execute("render.path fast",camera,scene).starts_with("[ERROR]") && scene.deferred,
            "invalid render path");
    run("save path");
    run("render.path forward");
    run("load path");
    Require(!scene.deferred, "presets keep the render path");

    auto frame = [&](bool deferred, int width=960, int height=540) {
        scene.deferred = deferred;
        renderer.Render(scene,camera,width,height);
        Require(glGetError() == GL_NO_ERROR, "render path GL error");
        return ReadFrame();
    };
    // Stored values are rounded, so allow three steps of 255. On a hard edge
    // rounding can also flip a pixel between lit and dark. Allow very few of those.
    auto compare = [&](const char* name) {
        scene.ssao.enabled = false; // Only this path has it. See CheckOcclusion.
        const auto forward = frame(false), deferred = frame(true);
        int largest = 0;
        long changed = 0, flipped = 0;
        for (size_t i=0; i<forward.size(); ++i) {
            const int error = std::abs(int(forward[i])-int(deferred[i]));
            largest = (std::max)(largest,error);
            changed += error > 0;
            flipped += error > 3 && i%4 == 1; // Green only, once per pixel.
        }
        std::cout << "Deferred " << name << ": max " << largest << ", changed "
                  << 100.*changed/forward.size() << "%, flipped pixels " << flipped << std::endl;
        Require(flipped <= 5, "deferred frame differs from forward");
        for (int y=15; y<540; y+=30) for (int x=15; x<960; x+=30) {
            Renderer::Pick a{x,y}, b{x,y};
            scene.deferred = false;
            renderer.Render(scene,camera,960,540,&a);
            scene.deferred = true;
            renderer.Render(scene,camera,960,540,&b);
            Require(a.model == b.model, "deferred picking");
        }
    };
    auto start = [&] { run("reset"); run("light.sweep off"); };
    start(); compare("plain floor");
    for (const char* preset : {"stone","wood","legacy"}) {
        start(); run(std::string("material.preset ")+preset); compare(preset);
    }
    start(); run("material.preset stone"); run("material.ambient 0.3"); run("material.metallic 1");
    run("material.map metallic off"); compare("metal with ambient");
    start(); run("material.fresnel off"); compare("no Fresnel");
    start(); run("model.load Assets/Models/utah_teapot.obj"); run("model.view"); compare("teapot");
    start(); run("model.demo"); compare("vase");
    run("material.ambient 0.05"); compare("vase with ambient"); run("material.reset");
    camera.SetOrbit(-60,35,3); camera.SetTarget(scene.ModelPose().center); compare("vase close");
    camera.SetOrbit(-60,20,30); camera.SetTarget(scene.ModelPose().center); compare("vase far");
    run("light.shape star"); run("light.points 1"); compare("star, hard shadow");
    run("shadow.enabled off"); compare("no shadow");
    start(); camera.SetOrbit(0,-20,10); compare("below the floor");

    // New targets must not replace the lookup tables that are already bound.
    start(); run("model.demo");
    renderer.Render(scene,camera,500,300);
    const auto first = frame(true);
    Require(first == frame(true), "first deferred frame after a resize");
    std::cout << "Deferred rendering checks passed." << std::endl;
}

// Several lights: every light is a pass that adds to the picture.
void CheckLights()
{
    Renderer renderer;
    Require(renderer.Initialize(), "lights renderer");
    Camera camera;
    Scene scene;
    CommandParser commands("framecheck-presets");
    auto run = [&](const std::string& line) {
        Require(!commands.Execute(line,camera,scene).starts_with("[ERROR]"), "lights command");
    };
    auto frame = [&](Renderer::Pick* pick = nullptr) {
        renderer.Render(scene,camera,960,540,pick);
        Require(glGetError() == GL_NO_ERROR, "lights GL error");
        return ReadFrame();
    };
    Require(scene.lights.size() == 1, "one light at the start");
    run("model.load Assets/Models/utah_teapot.obj");
    run("model.view");
    run("light.sweep off");
    run("light.intensity 4");
    run("material.ambient 0.1");
    for (bool deferred : {false, true}) {
        scene.deferred = deferred;
        for (const char* shape : {"rectangle","star"}) {
            run(std::string("light.shape ")+shape);
            run(deferred ? "light.points 1" : "light.points 32");
            const auto one = frame();
            // One light of 4 = 1 + 3. The ambient light must not count twice.
            const auto light = scene.Light();
            scene.lights.assign(2,light);
            scene.lights[0].SetIntensity(1);
            scene.lights[1].SetIntensity(3);
            Renderer::Pick teapot{480,270};
            const auto two = frame(&teapot);
            Require(teapot.model, "picking with two lights");
            // The two emitters lie in the same place and only one shows. Skip bright pixels.
            int largest = 0;
            long compared = 0;
            for (size_t i=0; i<one.size(); ++i) {
                if (one[i-i%4] == 255 || two[i-i%4] == 255 || one[i-i%4] > 200) continue;
                largest = (std::max)(largest,std::abs(int(one[i])-int(two[i])));
                ++compared;
            }
            std::cout << "Lights " << (deferred ? "deferred " : "forward ") << shape << ": max "
                      << largest << " over " << compared/4 << " pixels" << std::endl;
            Require(compared > 4*300000 && largest <= 1, "two lights add up to one");
            // Removing the light must leave nothing behind.
            scene.lights.assign(1,light);
            Require(frame() == one, "one light again");
        }
    }
    // Two different lights: neither may use the corners of the other one.
    run("light.shape rectangle");
    const auto left = scene.Light();
    auto right = left;
    right.Seek(.25);
    right.SetShape(AreaLight::Shape::Star);
    scene.lights = {left,right};
    const auto ab = frame();
    scene.lights = {right,left};
    const auto ba = frame();
    int largest = 0;
    for (size_t i=0; i<ab.size(); ++i) largest = (std::max)(largest,std::abs(int(ab[i])-int(ba[i])));
    scene.lights = {left};
    const auto a = frame();
    Require(largest <= 1 && ab != a, "the order of the lights does not matter");
    // A light that is off counts as deleted, in any place of the list.
    scene.lights = {left,right};
    scene.lights[1].enabled = false;
    Require(frame() == a, "second light off");
    scene.lights = {right,left};
    scene.lights[0].enabled = false;
    Require(frame() == a, "first light off");
    scene.lights[0].enabled = true;
    Require(frame() == ba, "light on again");
    // Everything off leaves the ambient light.
    for (auto& light : scene.lights) light.enabled = false;
    const auto dark = frame();
    scene.lights = {left};
    scene.Light().SetIntensity(0);
    scene.Light().position = {0,40,-40}; // The dark emitter must not hide anything.
    const auto black = frame();
    largest = 0;
    for (size_t i=0; i<dark.size(); ++i) largest = (std::max)(largest,std::abs(int(dark[i])-int(black[i])));
    Require(largest <= 1 && *std::ranges::max_element(dark) > 20, "all lights off");

    // Each light throws a shadow of its own. Light adds up, so in linear light the
    // picture with four lights is the sum of the four pictures with one light.
    for (int points : {1,16}) for (bool deferred : {false,true}) {
        run("reset");
        run("model.load Assets/Models/utah_teapot.obj");
        run("model.view");
        run("material.ambient 0");
        run("post.tone linear");
        run("post.dither off");
        scene.deferred = deferred;
        while (scene.AddLight()) {}
        for (int i=0; i<4; ++i) {
            auto& light = scene.lights[i];
            light.position = {i%2 ? 4.f : -4.f, 3.f+i, i/2 ? 5.f : -2.f};
            light.yaw = i/2 ? 180.f : 0.f;
            light.pitch = 30;
            light.SetIntensity(1);
            light.shadowPoints = points;
            light.color = {i==0 || i==3 ? 1.f : .2f, i==1 || i==3 ? 1.f : .2f, i==2 ? 1.f : .2f};
        }
        const auto linear = [](unsigned char v) { return std::pow(v/255.,2.2); }; // As in display.frag.
        const auto solo = [&](int only, bool shadow) {
            for (int i=0; i<4; ++i) scene.lights[i].enabled = only < 0 || i == only;
            scene.shadow.enabled = shadow;
            return frame();
        };
        const auto all = solo(-1,true);
        std::vector<double> sum(all.size());
        std::vector<bool> skip(all.size());
        for (int i=0; i<4; ++i) {
            const auto one = solo(i,true), open = solo(i,false);
            long shaded = 0;
            for (size_t p=0; p<one.size(); ++p) {
                sum[p] += linear(one[p]);
                skip[p] = skip[p] || one[p] == 255;
                shaded += open[p] > one[p]+8;
            }
            std::cout << "Light " << i+1 << " shades " << shaded << " values" << std::endl;
            Require(shaded > 500, "every light needs a shadow of its own");
        }
        double worst = 0;
        long compared = 0;
        for (size_t p=0; p<all.size(); ++p) {
            if (p%4 == 3 || skip[p] || all[p] == 255) continue;
            worst = (std::max)(worst,std::abs(all[p]-255*std::pow(sum[p],1/2.2)));
            ++compared;
        }
        std::cout << "Four lights, " << points << " points, " << (deferred ? "deferred" : "forward")
                  << ": worst " << worst << " over " << compared/3 << " pixels" << std::endl;
        // Five rounded values.
        Require(compared > 3*200000 && worst < 2, "four lights add up, shadows included");
        // Deleting a light moves the others up. Their shadows must follow.
        solo(-1,true);
        scene.selected = 1;
        scene.RemoveLight();
        const auto three = frame();
        scene.model = Model::Load("Assets/Models/utah_teapot.obj"); // A new model redraws every map.
        Require(frame() == three, "shadows after deleting a light");
    }
    std::cout << "Light list checks passed." << std::endl;
}

// The gray SSAO picture: 255 = open, darker where something is close by.
void CheckOcclusion()
{
    Renderer renderer;
    Require(renderer.Initialize(), "occlusion renderer");
    Camera camera;
    Scene scene;
    CommandParser commands("framecheck-presets");
    auto run = [&](const std::string& line) {
        const auto reply = commands.Execute(line,camera,scene);
        Require(!reply.starts_with("[ERROR]"), "occlusion command");
        return reply;
    };
    auto frame = [&] {
        renderer.Render(scene,camera,960,540);
        Require(glGetError() == GL_NO_ERROR, "occlusion GL error");
        return ReadFrame();
    };
    auto isWhite = [](const Pixels& pixels) { return std::ranges::all_of(pixels, [](auto v) { return v == 255; }); };
    // Mean gray of the pixels that show the floor within a ring around the model.
    auto ring = [&](const Pixels& pixels, float inner, float outer) {
        const auto view = camera.Frame(960.f/540).viewProjection;
        double sum = 0;
        int count = 0;
        for (int i=0; i<72; ++i) for (int j=0; j<4; ++j) {
            const float angle = i*.0872664626f, r = inner+(outer-inner)*(j+.5f)/4;
            const auto p = view*cy::Vec4f(scene.modelPosition.x+r*std::sin(angle),0,
                                          scene.modelPosition.z+r*std::cos(angle),1);
            const int x = int((p.x/p.w*.5f+.5f)*960), y = int((p.y/p.w*.5f+.5f)*540);
            if (p.w <= 0 || x < 0 || y < 0 || x >= 960 || y >= 540) continue;
            Renderer::Pick pick{x,539-y};
            renderer.Render(scene,camera,960,540,&pick);
            if (pick.model) continue;
            sum += pixels[4*(y*960+x)];
            ++count;
        }
        Require(count > 60, "occlusion ring coverage");
        return sum/count;
    };

    Require(!scene.showOcclusion && run("render.view").find("view=final ") != std::string::npos, "final is the default");
    Require(commands.Execute("render.view gray",camera,scene).starts_with("[ERROR]") && !scene.showOcclusion,
            "invalid view");
    run("light.sweep off");
    run("model.demo");
    run("model.view");
    const auto picture = frame();
    run("save view");
    run("render.view ssao");
    run("load view");
    Require(scene.showOcclusion, "presets keep the view");
    const auto gray = frame();
    for (size_t i=0; i<gray.size(); i+=4)
        Require(gray[i] == gray[i+1] && gray[i] == gray[i+2] && gray[i+3] == 255, "the view is gray");
    Require(gray != picture && !isWhite(gray), "the view shows occlusion");
    // Dots make a pixel differ from the mean of its neighbors. Hard outlines of single
    // samples do the same to pixels a few steps away.
    for (const auto& [span,limit] : {std::pair{4,1.},std::pair{12,3.5}}) {
        double grain = 0;
        int pixels = 0;
        for (size_t i=span; i+span<gray.size(); i+=4) {
            if (gray[i-span] == 255 || gray[i] == 255 || gray[i+span] == 255) continue;
            grain += std::abs(gray[i]-(gray[i-span]+gray[i+span])*.5);
            ++pixels;
        }
        std::cout << "Occlusion grain " << span/4 << " apart: " << grain/pixels << std::endl;
        Require(pixels > 1000 && grain/pixels < limit, "dots or steps in the occlusion");
    }
    Renderer::Pick pick{480,270};
    renderer.Render(scene,camera,960,540,&pick);
    Require(pick.model, "picking in the occlusion view");
    // The old path has no G-Buffer and keeps the picture.
    run("render.path forward");
    Require(run("render.view").find("needs path=deferred") != std::string::npos, "occlusion needs the G-Buffer");
    const auto forward = frame();
    run("render.view final");
    Require(forward == frame(), "forward ignores the occlusion view");
    run("render.path deferred");
    Require(picture == frame(), "the view left the picture unchanged");
    run("render.view ssao");

    // Switched off, the picture is the one without the effect, and there is nothing to view.
    run("render.view final");
    run("ssao.strength 0");
    const auto none = frame();
    Require(none != picture, "SSAO changes the picture");
    run("ssao.reset");
    run("ssao.enabled off");
    Require(none == frame(), "SSAO off");
    run("render.view ssao");
    Require(none == frame() && run("render.view").find("needs ssao.enabled=on") != std::string::npos,
            "no occlusion view while SSAO is off");
    run("ssao.reset");
    Require(gray == frame(), "SSAO reset");
    // Strength is a power of the counted value. Radius reaches further.
    run("ssao.strength 2");
    const auto strong = frame();
    for (size_t i=0; i<gray.size(); i+=4)
        Require(std::abs(strong[i]-gray[i]*gray[i]/255.) <= 2, "SSAO strength");
    run("ssao.strength 0");
    Require(isWhite(frame()), "SSAO strength 0");
    run("ssao.reset");
    long dark[2]{};
    for (int i=0; i<2; ++i) {
        run(i ? "ssao.radius 2" : "ssao.radius 0.1");
        for (auto v : frame()) dark[i] += 255-v;
    }
    std::cout << "Occlusion radius 0.1 / 2: darkness " << dark[0] << " / " << dark[1] << std::endl;
    Require(dark[0] > 0 && dark[1] > 4*dark[0], "SSAO radius");
    run("ssao.reset");
    for (const char* bad : {"ssao.radius 0","ssao.radius 2.1","ssao.radius nan","ssao.strength -1","ssao.strength 5","ssao.enabled maybe"})
        Require(commands.Execute(bad,camera,scene).starts_with("[ERROR]"), "invalid SSAO setting");
    Require(run("ssao.info") == "[SSAO] enabled=on radius=0.5 strength=1", "SSAO info");

    // Nothing but the shapes and the camera counts.
    for (const char* change : {"light.phase 0.1","light.size 8 5","light.intensity 0","shadow.enabled off",
                               "material.preset stone","material.ambient 0","post.exposure 3","model.color 1 0 0"}) {
        run(change);
        Require(gray == frame(), "light or material changed the occlusion");
    }

    // An open floor stays white, also at a flat angle, far away and with bumps in its map.
    run("model.clear");
    for (const char* preset : {"wood","stone"}) for (float height : {.05f,.5f,5.f}) for (float pitch : {0.f,3.f,30.f}) {
        run(std::string("material.preset ")+preset);
        camera.SetOrbit(20,pitch,10);
        camera.SetPosition({1.5f,height,10});
        for (const char* radius : {"0.1","0.5","2"}) {
            run(std::string("ssao.radius ")+radius);
            Require(isWhite(frame()), "stripes on the open floor");
        }
    }

    // Dark around the foot, fading with distance, the same picture at every size.
    run("reset");
    run("light.sweep off");
    run("model.load Assets/Models/utah_teapot.obj");
    run("render.view ssao");
    double first = 0;
    for (const char* scale : {"1","0.2","20"}) {
        run(std::string("model.scale ")+scale);
        run("model.position 0 0 0");
        camera.SetOrbit(30,35,3);
        camera.SetPosition(scene.ModelPose().center+
            cy::Vec3f(1.2f,1.7f,2.1f)*scene.modelScale);
        const auto foot = ring(frame(),.45f*scene.modelScale,.6f*scene.modelScale);
        const auto away = ring(frame(),1.9f*scene.modelScale,2.1f*scene.modelScale);
        std::cout << "Occlusion teapot x" << scale << ": near the foot " << foot << ", away " << away << std::endl;
        Require(foot < 215 && away == 255, "occlusion around the foot");
        if (!first) first = foot;
        Require(std::abs(foot-first) < 3, "occlusion follows the model size");
    }
    // Too high above the floor to be near anything.
    run("model.scale 1");
    run("model.position 0 3 0");
    camera.SetOrbit(0,40,9);
    Require(ring(frame(),0,2) == 255, "a floating model darkened the floor");
    // So every gray pixel is the model. The blur must not carry its gray over the edge.
    camera.SetOrbit(30,35,3);
    camera.SetPosition(scene.ModelPose().center+cy::Vec3f(1.2f,1.7f,2.1f));
    const auto floating = frame();
    std::vector<int> rim;
    for (int y=1; y<539; ++y) for (int x=1; x<959; ++x) {
        const int i = y*960+x;
        auto white = [&](int offset) { return floating[4*(i+offset)] == 255; };
        if (!white(0) && (white(-1) || white(1) || white(-960) || white(960))) rim.push_back(i);
    }
    Require(rim.size() > 200, "gray pixels on the rim of the model");
    const size_t step = rim.size()/200;
    for (size_t k=0; k<rim.size(); k+=step) {
        Renderer::Pick edge{rim[k]%960,539-rim[k]/960};
        renderer.Render(scene,camera,960,540,&edge);
        Require(edge.model, "the blur crossed an edge");
    }

    // Ambient light alone: the picture is the forward one times the gray one.
    for (const char* load : {"model.load Assets/Models/utah_teapot.obj","model.demo"}) for (const char* scale : {"1","20"}) {
        run("reset");
        run("light.sweep off");
        run("material.preset stone");
        run(load);
        run(std::string("model.scale ")+scale);
        run("light.intensity 0");
        run("material.ambient 0.5");
        run("post.tone linear");
        run("post.dither off");
        camera.SetOrbit(30,35,3);
        camera.SetPosition(scene.ModelPose().center+cy::Vec3f(1.2f,1.7f,2.1f)*scene.modelScale);
        run("render.view ssao");
        const auto open = frame();
        run("render.view final");
        const auto dimmed = frame();
        run("render.path forward");
        const auto full = frame();
        run("render.path deferred");
        double worst = 0;
        int darker = 0;
        for (size_t i=0; i<full.size(); ++i) {
            if (i%4 == 3) continue;
            worst = (std::max)(worst, std::abs(dimmed[i]-full[i]*std::pow(open[i]/255.,1/2.2)));
            darker += dimmed[i]+5 < full[i];
        }
        std::cout << "Occlusion times ambient, scale " << scale << ": max error " << worst
                  << ", darker " << darker << std::endl;
        Require(worst <= 3 && darker > 10000, "SSAO must multiply the ambient light");
    }
    std::cout << "Occlusion checks passed." << std::endl;
}
void CheckLanguage()
{
    // A translation is used as a format, so it must take the same values in the same order.
    const auto formats = [](std::string_view text) {
        std::string found;
        for (size_t i=0; i+1<text.size(); ++i) {
            if (text[i] != '%') continue;
            const auto end = text[i+1] == '%' ? i+1 : text.find_first_of("dfsc", i);
            Require(end != text.npos, "format in a translation");
            found += text.substr(i, end-i+1);
            i = end;
        }
        return found;
    };
    for (const auto& [english, chinese] : Language::Table())
        Require(formats(english) == formats(chinese), english);

    Renderer renderer;
    Require(renderer.Initialize(), "language renderer");
    Scene scene;
    Camera camera;
    InputManager input(camera, scene);
    std::optional<ControlPanel> panel;
    const auto frames = [&](int n) {
        while (n--) panel->DrawFrame(renderer, scene, camera, input, 1280, 820);
        Require(glGetError() == GL_NO_ERROR, "language render error");
    };
    const auto window = [](const char* name) {
        auto* found = ImGui::FindWindowByName((std::string("###")+name).c_str());
        Require(found && found->DockIsActive, name);
        return found;
    };
    // The panel without the menu bar, which shows the frame rate.
    const auto shot = [&](const char* file = nullptr) {
        ImGui::GetIO().AddMousePosEvent(800, 400);
        frames(3);
        Pixels pixels(1280*820*4);
        glReadBuffer(GL_BACK);
        glReadPixels(0, 0, 1280, 820, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        if (file) std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
        pixels.resize(1280*780*4);
        return pixels;
    };
    const auto choose = [&](int row) {
        auto& io = ImGui::GetIO();
        const auto* bar = ImGui::FindWindowByName("##MainMenuBar");
        const auto id = ImHashStr(Label("Language"), 0, ImHashStr("##MenuBar", 0, bar->ID));
        float x = 5;
        for (; x < 640 && ImGui::GetCurrentContext()->HoveredId != id; x += 6) {
            io.AddMousePosEvent(x, 10);
            frames(1);
        }
        Require(x < 640, "language menu");
        const auto click = [&] {
            io.AddMouseButtonEvent(0, true); frames(1);
            io.AddMouseButtonEvent(0, false); frames(2);
        };
        click();
        const auto& menu = ImGui::GetCurrentContext()->OpenPopupStack;
        Require(menu.Size == 1 && menu[0].Window, "language menu does not open");
        const auto at = menu[0].Window->Pos;
        io.AddMousePosEvent(at.x+30, at.y+ImGui::GetStyle().WindowPadding.y+(row+.5f)*ImGui::GetTextLineHeightWithSpacing());
        frames(1);
        click();
    };

    // A layout from before the editor had languages, with a wide panel and an order of its own.
    const char* file = "framecheck-presets/language.ini";
    std::ofstream(file) <<
        "[Window][Control Panel]\nPos=0,24\nSize=420,796\nCollapsed=0\nDockId=0x00000001,0\n\n"
        "[Window][Viewport]\nPos=424,24\nSize=856,640\nCollapsed=0\nDockId=0x00000003,1\n\n"
        "[Window][Debug Log]\nPos=424,24\nSize=856,640\nCollapsed=0\nDockId=0x00000003,0\n\n"
        "[Docking][Data]\n"
        "DockSpace     ID=0xF1535047 Window=0x1BBC0F80 Pos=0,24 Size=1280,796 Split=X\n"
        "  DockNode    ID=0x00000001 Parent=0xF1535047 SizeRef=420,796 Selected=0xF930105C\n"
        "  DockNode    ID=0x00000003 Parent=0xF1535047 SizeRef=856,796 CentralNode=1 Selected=0x2D9FB795\n\n"
        "[PanelOrder][Control Panel]\nSections=Presets|Camera|Area Light|Shadows & AO|Model|Floor Material|Post Processing\n\n";
    panel.emplace();
    Require(panel->Initialize(file), "language panel");
    frames(5);
    Require(!Language::Chinese(), "English is the default");
    auto* controls = window("Control Panel");
    auto* log = window("Debug Log");
    Require(controls->Size.x == 420 && log->DockNode == window("Viewport")->DockNode, "old layout");
    Require(Language::Available(), "no Chinese font");
    for (const auto& text : Language::Table())
        for (const char* c = text.chinese; *c;) {
            unsigned int code;
            c += ImTextCharFromUtf8(&code, c, nullptr);
            Require(code < 128 || ImGui::GetFont()->FindGlyphNoFallback(ImWchar(code)), text.english);
        }

    controls->StateStorage.SetInt(controls->GetID("###Camera"), 0);
    const auto english = shot("language-en.rgba");
    choose(1);
    Require(Language::Chinese() && std::string(Tr("Camera")) != "Camera" && std::string(Tr("no such text")) == "no such text",
            "choose Chinese");
    const auto chinese = shot("language-zh.rgba");
    Require(chinese != english, "Chinese panel");
    Require(controls == window("Control Panel") && log == window("Debug Log") && controls->Size.x == 420 &&
            controls->StateStorage.GetInt(controls->GetID("###Camera"), 1) == 0, "the language must not touch the layout");
    Require(Language::Line("[INFO] Scene reset.") == std::string("[INFO] ")+Tr("Scene reset.") &&
            Language::Line("[ERROR] x: y") == "[ERROR] x: y", "log lines");

    // The choice survives a restart, next to the order of the sections.
    ImGui::SaveIniSettingsToDisk(file);
    panel.reset();
    panel.emplace();
    Require(panel->Initialize(file), "Chinese panel after a restart");
    frames(5);
    controls = window("Control Panel");
    controls->StateStorage.SetInt(controls->GetID("###Camera"), 0);
    Require(Language::Chinese() && shot() == chinese, "language after a restart");
    choose(0);
    Require(!Language::Chinese() && shot() == english, "back to English");
    std::cout << "Language checks passed." << std::endl;
}
} // namespace

int main(int argc, char** argv)
{
    glutInit(&argc, argv);
    glutInitWindowSize(1280, 820);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA | GLUT_DEPTH);
    const int window = glutCreateWindow("LTC frame check");
    glutHideWindow();
    int result = 0;
    try {
        const HWND hwnd = WindowFromDC(wglGetCurrentDC());
        std::cout << "Window DPI -> " << GetDpiForWindow(hwnd) << std::endl;
        Require(AreDpiAwarenessContextsEqual(GetWindowDpiAwarenessContext(hwnd),
                 DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2), "missing PerMonitorV2 manifest");
        Require(glewInit() == GLEW_OK, "GLEW");
        glGetError(); // Discard any context initialization error.
        std::cout << glGetString(GL_RENDERER) << std::endl;
        CheckControls();
        CheckFlight();
        CheckNavigation();
        CheckCommands();
        CheckReader();
        CheckLtc();
        CheckFrames();
        CheckSweepFrames();
        CheckFloors();
        CheckModel();
        CheckShadows();
        CheckDeferred();
        CheckLights();
        CheckOcclusion();
        CheckPostProcessing();
        CheckPanel();
        CheckHistory();
        CheckLightHandles();
        CheckPanelOrder();
        CheckLanguage();
        std::cout << "Controls and frame checks passed." << std::endl;
    } catch (const std::exception& error) {
        std::cerr << error.what() << std::endl;
        result = 1;
    }
    glutDestroyWindow(window);
    return result;
}
