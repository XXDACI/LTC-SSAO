#include "ControlPanel.h"
#include "Language.h"
#include "Renderer/Renderer.h"
#include "Input/InputManager.h"
#include <GL/freeglut.h>
#include "Camera/Camera.h"
#include "Scene/Scene.h"
#include "Model/Model.h"
#include <imgui.h>
#include "Dependencies/ImGuizmo/ImGuizmo.h"
#include <imgui_internal.h>
#include <sstream>
#include <backends/imgui_impl_glut.h>
#include <backends/imgui_impl_opengl3.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <Windows.h>
#include <commdlg.h>

namespace {
constexpr const char* titles[] = {"Control Panel", "Viewport", "Debug Log"};
enum { ControlTitle, ViewportTitle, LogTitle };

// The part after ### is the identity, the same in every language.
std::string Title(int window) { return std::string(Tr(titles[window]))+"###"+titles[window]; }

// Layouts saved before the editor had languages know the windows by their plain titles.
void LoadLayout(const char* file)
{
    std::ifstream in(file, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(in), {}};
    bool old = false;
    for (const std::string name : titles) {
        const auto plain = "[Window]["+name+"]";
        if (const auto at = text.find(plain); at != std::string::npos) {
            text.replace(at, plain.size(), "[Window][###"+name+"]");
            old = true;
        }
    }
    if (old) ImGui::LoadIniSettingsFromMemory(text.c_str(), text.size());
}

// Widget dimensions are in 96-DPI units. Mouse and framebuffer stay in pixels.
float Ui(float value) { return value * ImGui::GetFontSize() / 16.0f; }

void Theme()
{
    auto& style = ImGui::GetStyle();
    style.WindowPadding = {11, 9};
    style.DockingSeparatorSize = 4;
    style.TabRounding = 3;
    style.WindowMinSize = {110, 60};
    style.ItemSpacing = {8, 5};
    style.ItemInnerSpacing = {9, 4};
    style.FramePadding = {7, 3};
    style.GrabMinSize = 11;
    style.FrameRounding = style.GrabRounding = 3;
    style.WindowBorderSize = 0;
    style.ScrollbarSize = 10;
    auto* c = style.Colors;
    c[ImGuiCol_WindowBg] = {0.061f,0.068f,0.083f,1};
    c[ImGuiCol_PopupBg] = {0.085f,0.102f,0.132f,1};
    c[ImGuiCol_Border] = {0.18f,0.22f,0.28f,1};
    c[ImGuiCol_Text] = {0.91f,0.93f,0.97f,1};
    c[ImGuiCol_TextDisabled] = {0.62f,0.69f,0.78f,1};
    c[ImGuiCol_FrameBg] = {0.105f,0.178f,0.272f,1};
    c[ImGuiCol_FrameBgHovered] = {0.14f,0.26f,0.42f,1};
    c[ImGuiCol_FrameBgActive] = {0.16f,0.31f,0.49f,1};
    c[ImGuiCol_Header] = {0.109f,0.196f,0.305f,1};
    c[ImGuiCol_HeaderHovered] = {0.16f,0.30f,0.46f,1};
    c[ImGuiCol_HeaderActive] = {0.17f,0.37f,0.58f,1};
    c[ImGuiCol_Button] = {0.14f,0.23f,0.34f,1};
    c[ImGuiCol_ButtonHovered] = {0.17f,0.36f,0.57f,1};
    c[ImGuiCol_ButtonActive] = {0.18f,0.43f,0.70f,1};
    c[ImGuiCol_DockingEmptyBg] = {0.055f, 0.065f, 0.078f, 1};
    c[ImGuiCol_TabSelected] = {0.12f, 0.32f, 0.55f, 1};
    c[ImGuiCol_TabDimmedSelected] = {0.10f, 0.19f, 0.30f, 1};
    c[ImGuiCol_TabDimmedSelectedOverline] = {0.23f, 0.48f, 0.75f, 1};
    c[ImGuiCol_CheckMark] = c[ImGuiCol_SliderGrab] = {0.28f,0.62f,1.0f,1};
    c[ImGuiCol_SliderGrabActive] = {0.56f,0.81f,1,1};
}

// Scope the palette to the title bar. Combo items and nested trees use the editor theme.
bool SectionHeader(const char* label, ImU32 color)
{
    const ImVec4 base = ImGui::ColorConvertU32ToFloat4(color);
    const auto brighter = [base](float amount) {
        return ImVec4(base.x + amount, base.y + amount, base.z + amount, base.w);
    };
    ImGui::PushStyleColor(ImGuiCol_Header, base);
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, brighter(0.06f));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, brighter(0.095f));
    const bool open = ImGui::CollapsingHeader(label, ImGuiTreeNodeFlags_DefaultOpen);
    ImGui::PopStyleColor(3);
    return open;
}

// What the item above does, shown while the mouse is on it.
void Tip(const char* english)
{
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", Tr(english));
}

// A list of fixed names, in the language of the editor.
template<size_t N>
bool Choice(const char* label, int& value, const char* const (&names)[N])
{
    const char* shown[N];
    for (size_t i=0; i<N; ++i) shown[i] = Tr(names[i]);
    return ImGui::Combo(Label(label), &value, shown, int(N));
}

bool Slider(const char* label, float& value, float lo, float hi)
{
    return ImGui::SliderFloat(Label(label), &value, lo, hi, "%.2f", ImGuiSliderFlags_AlwaysClamp);
}

void ModelAxes(const char* label, cy::Vec3f& value, float speed, float limit, bool degrees)
{
    ImGui::PushID(label);
    ImGui::TextUnformatted(Tr(label));
    const float width=(ImGui::GetContentRegionAvail().x-2*ImGui::GetStyle().ItemSpacing.x)/3;
    for (int i=0;i<3;++i) {
        if (i) ImGui::SameLine();
        ImGui::PushID(i);
        ImGui::SetNextItemWidth(width);
        const char* positions[]={"X %.2f","Y %.2f","Z %.2f"};
        const char* rotations[]={"X %.1f","Y %.1f","Z %.1f"};
        ImGui::DragFloat("##axis",&value[i],speed,-limit,limit,
                         degrees ? rotations[i] : positions[i],ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip(Tr("Drag to adjust %c. Ctrl + click to type."),'X'+i);
        ImGui::PopID();
    }
    ImGui::PopID();
}

void CameraControls(Camera& camera, bool& showTiming)
{
    auto position = camera.Position();
    if (ImGui::DragFloat3(Label("Position"), &position.x, 0.05f, -100000, 100000, "%.2f", ImGuiSliderFlags_AlwaysClamp))
        camera.SetPosition(position);
    float speed = camera.Speed();
    if (ImGui::SliderFloat(Label("Speed"), &speed, Camera::MinSpeed, Camera::MaxSpeed, "%.2f",
                           ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp))
        camera.SetSpeed(speed);
    Tip("How fast WASD moves.\nThe wheel changes it while the right mouse button is down.");
    float fov = camera.Fov(), sensitivity = camera.Sensitivity();
    if (Slider("FOV (Y)", fov, Camera::MinFov, Camera::MaxFov)) camera.SetFov(fov);
    Tip("How much the camera sees from top to bottom, in degrees.\nLarger: a wider view, and things look smaller.");
    if (ImGui::SliderFloat(Label("Sensitivity"), &sensitivity, Camera::MinSensitivity,
                           Camera::MaxSensitivity, "%.3f", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp))
        camera.SetSensitivity(sensitivity);
    Tip("How far the view turns when the mouse moves.");
    int mode = camera.mode == Camera::Mode::Walk ? 0 : 1;
    if (Choice("Movement", mode, {"Walk", "Fly"}))
        camera.mode = mode == 0 ? Camera::Mode::Walk : Camera::Mode::Fly;
    Tip("Walk: W and S keep the height.\nFly: W and S follow the view, also up and down.");
    ImGui::Checkbox(Label("Smoothing"), &camera.smoothing);
    Tip("Evens out the turning of the view. It follows the mouse slightly later.");
    ImGui::SameLine();
    ImGui::Checkbox(Label("Invert Y"), &camera.invertY);
    Tip("Moving the mouse up looks down.");
    const bool orbit = ImGui::TreeNode("Orbit controls", "%s", Tr("Orbit controls"));
    Tip("Turns the camera around a point in front of it.");
    if (orbit) {
        float yaw = camera.Yaw(), pitch = camera.Pitch(), radius = camera.Radius();
        ImGui::PushItemWidth((std::max)(Ui(130), ImGui::GetContentRegionAvail().x - Ui(88)));
        bool changed = Slider("Yaw", yaw, -180, 180);
        changed |= Slider("Pitch", pitch, -Camera::MaxPitch, Camera::MaxPitch);
        changed |= Slider("Distance", radius, Camera::MinRadius, Camera::MaxRadius);
        if (changed) camera.SetOrbit(yaw, pitch, radius);
        ImGui::PopItemWidth();
        ImGui::TreePop();
    }
    if (ImGui::Button(Label("Reset camera"))) camera = {};
    ImGui::SameLine();
    ImGui::Checkbox(Label("Frame time"), &showTiming);
    Tip("A graph of how long each frame takes. Lower is faster.\nThe yellow line is 60 frames per second.");
}

std::string DefaultName(int index) { return Tr("Light")+(' '+std::to_string(index+1)); }

// The text box in place of a name. Enter or a click elsewhere keeps the text, Esc drops it.
void RenameLight(Scene& scene, LightRename& rename)
{
    auto& light=scene.lights[rename.index];
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (rename.focus) ImGui::SetKeyboardFocusHere();
    rename.focus=false;
    ImGui::InputText("##name",rename.text,sizeof(rename.text),ImGuiInputTextFlags_AutoSelectAll);
    if (!ImGui::IsItemDeactivated()) return;
    rename.escape=ImGui::IsKeyDown(ImGuiKey_Escape);
    std::string text=rename.text;
    text.erase(0,text.find_first_not_of(' '));
    text.erase(text.find_last_not_of(' ')+1);
    // An empty box and the untouched number both mean no name.
    if (!rename.escape) light.name=text==DefaultName(rename.index) ? "" : text;
    rename.index=-1;
}

// One row per light. A click picks the one that the controls below change, a double click renames it.
// Returns true when the user picks or makes a light, so the viewport can show its handles.
bool LightList(Scene& scene, LightRename& rename)
{
    // Forget a box that was hidden or whose light is gone.
    if (rename.index>=int(scene.lights.size()) || rename.frame!=ImGui::GetFrameCount()-1) rename.index=-1;
    rename.frame=ImGui::GetFrameCount();
    bool picked=false;
    for (int i=0; i<int(scene.lights.size()); ++i) {
        auto& light=scene.lights[i];
        ImGui::PushID(i);
        ImGui::Checkbox("##enabled",&light.enabled);
        ImGui::SetItemTooltip(Tr("Turn this light on or off."));
        ImGui::SameLine();
        const float side=ImGui::GetFrameHeight();
        const ImVec4 color(light.color.x,light.color.y,light.color.z,1);
        if (ImGui::ColorButton("##color",color,ImGuiColorEditFlags_NoTooltip|ImGuiColorEditFlags_NoDragDrop,{side,side})) {
            scene.selected=i;
            picked=true;
        }
        ImGui::SameLine();
        if (rename.index==i) RenameLight(scene,rename);
        else {
            const auto name=light.name.empty() ? DefaultName(i) : light.name;
            const float x=ImGui::GetCursorPosX();
            if (ImGui::Selectable("###row",scene.selected==i)) {
                scene.selected=i;
                picked=true;
            }
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                rename.index=i;
                rename.focus=true;
                name.copy(rename.text,AreaLight::MaxName);
                rename.text[(std::min)(name.size(),size_t(AreaLight::MaxName))]=0;
            }
            ImGui::SetItemTooltip(Tr("Double-click to rename."));
            // Drawn on top, because a # in a label has a meaning of its own.
            ImGui::SameLine();
            ImGui::SetCursorPosX(x);
            ImGui::TextUnformatted((name+"   "+Tr(AreaLight::Names[int(light.shape)])+(light.enabled ? "" : Tr("   (off)"))).c_str());
        }
        ImGui::PopID();
    }
    ImGui::BeginDisabled(int(scene.lights.size())==Scene::MaxLights);
    if (ImGui::Button(Label("Add light"))) picked|=scene.AddLight();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip(Tr("Up to %d lights. Each one has its own shadow\nand is one more pass over the picture."),Scene::MaxLights);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(scene.lights.size()==1);
    if (ImGui::Button(Label("Delete light"))) scene.RemoveLight();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip(Tr("Deletes the selected light. The last one stays."));
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(int(scene.lights.size())==Scene::MaxLights);
    if (ImGui::Button(Label("Duplicate"))) picked|=scene.DuplicateLight();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip(Tr("Puts a copy of the selected light beside it. Up to %d lights."),Scene::MaxLights);
    ImGui::EndDisabled();
    // Esc also closes the program. A key that is still held must not get there.
    if (rename.escape && (rename.escape=ImGui::IsKeyDown(ImGuiKey_Escape))) ImGui::SetNextFrameWantCaptureKeyboard(true);
    return picked;
}

void AmbientControl(Material& floor)
{
    ImGui::SliderFloat(Label("Ambient"),&floor.ambient,0,1,"%.3f",ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(Tr("Diffuse ambient fill for the floor and the model. AO affects only this term.\nThe legacy floor takes none."));
}

// The light from everywhere first, then the lights that LTC computes.
bool LightControls(Scene& scene, const Camera& camera, LightRename& rename)
{
    ImGui::SeparatorText(Tr("Ambient light"));
    AmbientControl(scene.floor);
    ImGui::SeparatorText(Tr("LTC area lights"));
    const bool picked=LightList(scene,rename);
    for (int i=0; i<int(std::size(Scene::PairNames)); ++i) {
        if (i) ImGui::SameLine();
        if (ImGui::Button(Label(Scene::PairNames[i]))) scene.SetLightPair(i,camera.Position());
        ImGui::SetItemTooltip(Tr("Replaces all lights with two behind the model, left and right from here."));
    }
    auto& light=scene.Light();
    const bool shadows=scene.shadow.enabled;
    using Shape=AreaLight::Shape;
    int shape=int(light.shape);
    if (Choice("Shape",shape,AreaLight::Names))
        light.SetShape(Shape(shape));
    float power = light.Intensity();
    if (light.Radial()) {
        float radius=light.Radius();
        if (Slider(light.shape==Shape::Star ? "Outer radius" : "Radius",radius,.1f,5))
            light.SetRadius(radius);
        if (light.shape==Shape::Star) {
            float inner=radius*light.innerRatio;
            if (ImGui::SliderFloat(Label("Inner radius"),&inner,radius*AreaLight::MinInner,
                    radius*AreaLight::MaxInner,"%.3f",ImGuiSliderFlags_AlwaysClamp))
                light.innerRatio=std::clamp(inner/radius,AreaLight::MinInner,AreaLight::MaxInner);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(Tr("Smaller inner radius makes sharper points."));
        } else if (light.shape==Shape::Polygon)
            ImGui::SliderInt(Label("Sides"),&light.sides,3,AreaLight::MaxVertices,"%d",ImGuiSliderFlags_AlwaysClamp);
    } else if (light.shape==Shape::Ellipse) {
        float x=light.Width()*.5f, y=light.Height()*.5f;
        bool resized=Slider("Radius X",x,.1f,5);
        resized |= Slider("Radius Y",y,.1f,5);
        if (resized) light.SetSize(2*x,2*y);
    } else {
        float width=light.Width(), height=light.Height();
        bool resized=Slider("Width",width,AreaLight::MinSize,AreaLight::MaxSize);
        resized |= Slider("Height",height,AreaLight::MinSize,AreaLight::MaxSize);
        if (resized) light.SetSize(width,height);
    }
    if (Slider("Intensity", power, 0, AreaLight::MaxIntensity)) light.SetIntensity(power);
    Tip("Brightness of this light. Exposure changes the whole picture instead.");
    ImGui::ColorEdit3(Label("Light color"), &light.color.x, ImGuiColorEditFlags_NoOptions);
    ImGui::BeginDisabled(!shadows);
    ImGui::SliderInt(Label("Shadow points"),&light.shadowPoints,1,AreaLight::MaxShadowPoints,"%d",ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip(Tr("Points on the light that look for shadows.\n1: hard shadow from the center. More: smoother edges.\nThe model is drawn once per point when it or the light moves."));
    int all=0;
    for (const auto& l : scene.lights) if (l.enabled) all+=ShadowSettings::MemoryMiB(l.shadowPoints);
    const int own=ShadowSettings::MemoryMiB(light.shadowPoints), size=ShadowSettings::MapSize(light.shadowPoints);
    if (scene.lights.size()==1) ImGui::TextDisabled(Tr("%d x %d px depth, %d MiB"),light.shadowPoints,size,own);
    else ImGui::TextDisabled(Tr("%d x %d px, %d MiB. All: %d MiB"),light.shadowPoints,size,own,all);
    ImGui::EndDisabled();
    ModelAxes("Position",light.position,.02f,AreaLight::MaxPosition,false);
    float phase = float(light.Phase()) * 100;
    if (ImGui::SliderFloat(Label("Cycle"), &phase, 0, 100, "%.1f%%", ImGuiSliderFlags_AlwaysClamp))
        light.Seek(phase / 100.0);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(Tr("Drag to pause. Center 0%%, right 25%%, left 75%%."));
    if (ImGui::Button(Label(light.Sweeping() ? "Pause sweep" : "Play sweep"), {Ui(100),0}))
        light.SetSweeping(!light.Sweeping());
    Tip("Moves the light left and right by itself.");
    ImGui::SameLine();
    if (ImGui::Button(Label("Center"))) light.Seek(0);
    Tip("Stops the sweep and puts the light back in the middle.");
    ImGui::SameLine();
    ImGui::TextDisabled("X %+.2f", light.Center().x);
    ImGui::PushID("LightRotation");
    ImGui::SliderFloat(Label("Yaw"),&light.yaw,-180,180,Tr("%.1f deg"),ImGuiSliderFlags_AlwaysClamp);
    Tip("Turns the light left or right.");
    ImGui::SliderFloat(Label("Pitch"),&light.pitch,-180,180,Tr("%.1f deg"),ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(Tr("Positive pitch tilts the emitting face down."));
    ImGui::SliderFloat(Label("Roll"),&light.roll,-180,180,Tr("%.1f deg"),ImGuiSliderFlags_AlwaysClamp);
    Tip("Spins the light around the direction it faces.");
    if (ImGui::Button(Label("Reset rotation"))) light.ResetRotation();
    ImGui::PopID();
    ImGui::SameLine();
    if (ImGui::Button(Label("Reset light"))) light = scene.FreshLight(scene.selected);
    Tip("Puts this light back to the default settings. Its name stays.");
    return picked;
}

void ShadowControls(ShadowSettings& shadow)
{
    ImGui::Checkbox(Label("Enable shadows"), &shadow.enabled);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(Tr("Depth maps from the light. Shadow points in Area Light sets how many."));
    ImGui::BeginDisabled(!shadow.enabled);
    Slider("Bias", shadow.bias, 0, ShadowSettings::MaxBias);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip(Tr("In shadow map texels. Too low: stripes on the model.\nToo high: thin shadows disappear."));
    ImGui::EndDisabled();
    if (ImGui::Button(Label("Reset shadows"))) shadow = {};
}

void OcclusionControls(OcclusionSettings& ssao, bool deferred)
{
    if (!deferred) ImGui::TextDisabled(Tr("Needs View > Deferred rendering"));
    ImGui::BeginDisabled(!deferred);
    ImGui::Checkbox(Label("Enable SSAO"), &ssao.enabled);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(Tr("Dims the ambient light in narrow places.\nView > Show SSAO only shows where."));
    ImGui::BeginDisabled(!ssao.enabled);
    Slider("Radius", ssao.radius, OcclusionSettings::MinRadius, OcclusionSettings::MaxRadius);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip(Tr("How far to look for things in the way. Follows the model scale.\n0.5 is a quarter of the longest side of the model."));
    Slider("Strength", ssao.strength, 0, OcclusionSettings::MaxStrength);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip(Tr("0: no effect. 1: as counted. More: darker, but open places stay as they are.\nRaise Ambient in Area Light to see more of it."));
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    if (ImGui::Button(Label("Reset SSAO"))) ssao = {};
}

// Both groups decide where the scene gets darker.
void DarkControls(Scene& scene, PanelOrder& order)
{
    ImGui::PushID("Shadows");
    for (int i=0; i<int(order[PanelOrder::Shadows].size()); ++i) {
        const auto name = order[PanelOrder::Shadows][i];
        ImGui::SeparatorText(Tr(name.c_str()));
        order.Title(PanelOrder::Shadows, i);
        if (name == "Shadows") ShadowControls(scene.shadow);
        else OcclusionControls(scene.ssao, scene.deferred);
    }
    order.End(PanelOrder::Shadows);
    ImGui::PopID();
}

struct FileType { const char* name; const wchar_t* pattern; };

std::filesystem::path PickFile(const char* title, std::initializer_list<FileType> types)
{
    const auto wide = [](const char* text) {
        return std::filesystem::path(reinterpret_cast<const char8_t*>(Tr(text))).wstring();
    };
    const std::wstring caption = wide(title);
    std::wstring filter;
    for (const auto& type : types) filter += wide(type.name)+L'\0'+type.pattern+L'\0';
    std::wstring filename(32768,L'\0');
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = WindowFromDC(wglGetCurrentDC());
    dialog.lpstrTitle = caption.c_str();
    dialog.lpstrFilter = filter.c_str();
    dialog.lpstrFile = filename.data();
    dialog.nMaxFile = DWORD(filename.size());
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (GetOpenFileNameW(&dialog)) return filename.c_str();
    if (CommDlgExtendedError()) throw std::runtime_error("Could not open the file chooser.");
    return {};
}

void ReliefControls(Material& floor)
{
    ImGui::Checkbox(Label("Normal"),&floor.maps[Material::Normal].enabled);
    Tip("Lights the surface as if it had small bumps. It stays flat.");
    ImGui::SameLine();
    ImGui::Checkbox("POM",&floor.pom);
    Tip("Shifts the texture by its depth, so grooves look carved in.\nNeeds a height map.");
    ImGui::SameLine();
    ImGui::Checkbox(Label("Flip Y"),&floor.flipGreen);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(Tr("Enable for DirectX normal maps."));
    Slider("Strength",floor.normalStrength,0,4);
    Tip("How strong the bumps of the normal map look.");
    ImGui::SliderFloat(Label("Depth"),&floor.heightScale,0,.15f,"%.3f",ImGuiSliderFlags_AlwaysClamp);
    Tip("How deep the grooves of POM look.");
    const auto& height = floor.maps[Material::Height];
    if (floor.pom && !(height.image && height.enabled)) ImGui::TextDisabled(Tr("POM needs an active Height map."));
    ImGui::DragFloat2(Label("Tiling"),&floor.tiling.x,.02f,.1f,32,"%.2f",ImGuiSliderFlags_AlwaysClamp);
    Tip("How often the texture repeats. Larger: a finer pattern.");
    ImGui::DragFloat2(Label("UV offset"),&floor.offset.x,.005f,-10,10,"%.3f",ImGuiSliderFlags_AlwaysClamp);
    Tip("Slides the texture across the floor.");
}

void MapControls(Material& floor, std::string& status)
{
    const auto& baseMap = floor.maps[Material::Base];
    ImGui::BeginDisabled(!baseMap.image || !baseMap.enabled);
    Slider("Albedo gain",floor.albedoGain,1,6);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(Tr("Lighten the base texture in linear space. 1 keeps the original map."));
    ImGui::EndDisabled();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled(Tr("Brightens the base map. 1 = original."));
    ImGui::PopTextWrapPos();
    for (int i=0; i<Material::Count; ++i) {
        auto& slot = floor.maps[i];
        ImGui::PushID(i);
        ImGui::Checkbox(Label(Material::Labels[i]),&slot.enabled);
        if (ImGui::IsItemHovered()) {
            auto path = slot.path.u8string();
            ImGui::SetTooltip("%s",path.empty() ? Tr("No image") : reinterpret_cast<const char*>(path.c_str()));
        }
        ImGui::SameLine(Ui(125));
        if (ImGui::Button(Label(slot.image ? "Replace" : "Load"),{Ui(72),0})) {
            try {
                auto path=PickFile("Choose a floor texture",
                    {{"Images (PNG, JPEG, BMP, TIFF)", L"*.png;*.jpg;*.jpeg;*.bmp;*.tif;*.tiff"}});
                if (!path.empty()) {
                    floor.Import(i,path);
                    status=std::string("[IMPORTED] ")+Material::Keys[i];
                }
            } catch (const std::exception& e) { status=std::string("[ERROR] ")+e.what(); }
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(slot.path.empty());
        if (ImGui::Button(Label("Clear"))) floor.Clear(i);
        ImGui::EndDisabled();
        ImGui::PopID();
    }
}

std::string MaterialControls(Material& floor, PanelOrder& order)
{
    std::string status;
    const float ambient = floor.ambient; // Set in Area Light, so another floor must not change it.
    const char* label = "Custom";
    for (const auto& p : Material::Presets()) if (floor.preset==p.key) label = p.label;
    if (ImGui::BeginCombo(Label("Surface"),Tr(label))) {
        for (const auto& p : Material::Presets()) {
            if (ImGui::Selectable(Label(p.label),floor.preset==p.key)) {
                try {
                    floor.Select(p.key);
                    floor.ambient = ambient;
                    status = std::string("[MATERIAL] ")+p.label;
                } catch (const std::exception& e) { status = std::string("[ERROR] ")+e.what(); }
            }
        }
        ImGui::EndCombo();
    }
    Tip("Ready-made floors. A new one replaces the color, maps and sliders below.");
    float roughness = floor.Roughness();
    if (Slider("Roughness",roughness,Material::MinRoughness,1)) floor.SetRoughness(roughness);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(Tr("With a roughness map, 0.50 preserves the texture values."));
    if (floor.legacy) {
        ImGui::ColorEdit3(Label("Diffuse"),&floor.diffuse.x,ImGuiColorEditFlags_NoOptions);
        ImGui::ColorEdit3(Label("Specular"),&floor.specular.x,ImGuiColorEditFlags_NoOptions);
        if (ImGui::Button(Label("Switch to PBR"))) { floor.legacy=false; floor.preset="custom"; }
    } else {
        ImGui::ColorEdit3(Label("Base color"),&floor.base.x,ImGuiColorEditFlags_NoOptions);
        const auto& metal = floor.maps[Material::Metal];
        ImGui::BeginDisabled(metal.image && metal.enabled);
        Slider("Metallic",floor.metallic,0,1);
        Tip("0: stone, wood or plastic. 1: metal, with reflections in its own color.");
        ImGui::EndDisabled();
        if (metal.image && metal.enabled) ImGui::TextDisabled(Tr("Metallic driven by map"));
        Slider("F0",floor.f0,0,.16f);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled(Tr("Head-on reflectance for nonmetals."));
        ImGui::PopTextWrapPos();
        ImGui::Checkbox(Label("Fresnel + energy balance"), &floor.fresnel);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip(Tr("ON: integrated Schlick and diffuse energy sharing.\nOFF: Phase 5 constant F0 for comparison."));
        ImGui::SameLine();
        ImGui::BeginDisabled(!floor.fresnel);
        ImGui::Checkbox(Label("Refine"), &floor.refine);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip(Tr("Separate Fresnel lobe for finite lights + normal-map specular filtering."));
        ImGui::EndDisabled();
        for (int i=0; i<int(order[PanelOrder::Floor].size()); ++i) {
            const auto name = order[PanelOrder::Floor][i];
            ImGui::SeparatorText(Tr(name.c_str()));
            order.Title(PanelOrder::Floor, i);
            if (name == "Surface relief") ReliefControls(floor);
            else MapControls(floor, status);
        }
        order.End(PanelOrder::Floor);
        if (ImGui::Button(Label("Clear all maps")))
            for (int i=0;i<Material::Count;++i) floor.Clear(i);
        ImGui::SameLine();
    }
    if (ImGui::Button(Label("Reset material"))) {
        floor.ResetParameters();
        floor.ambient = ambient;
    }
    Tip("Puts the sliders back to the values of this surface. The images stay.");
    return status;
}

constexpr const char* bandingTip = "Dark gradients can show rings of color.\nThis nudges each pixel by an invisible amount to break them up.";

void PostControls(PostSettings& post)
{
    ImGui::TextDisabled("HDR 16F  >  SDR 8-bit");
    ImGui::SliderFloat(Label("Exposure"), &post.exposure, PostSettings::MinEV, PostSettings::MaxEV,
                       "%+.2f EV", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(Tr("+1 EV doubles brightness before tone mapping."));
    int tone = int(post.tone);
    if (Choice("Tone map", tone, {"Reinhard", "ACES fit", "Linear (clip)"}))
        post.tone = PostSettings::Tone(tone);
    Tip("How bright light is squeezed into what the screen can show.\nLinear (clip) just cuts it off.");
    ImGui::Checkbox(Label("Remove color banding"), &post.dithering);
    Tip(bandingTip);
    ImGui::SameLine();
    if (ImGui::Button(Label("Reset post"))) post = {};
}
} // namespace

bool ControlPanel::Initialize(const char* layout)
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    order_.Attach();
    Language::Attach();
    auto& io = ImGui::GetIO();
    io.IniFilename = layout;
    if (layout) LoadLayout(layout);
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    Append("[INFO] Scene > Floor demo for a close view. Floor Material > Surface changes the finish.");
    Append("[INFO] Click the model or a light. W/E/R tools, Space cycle, F focus. Esc cancels a drag.");
    Append("[INFO] Hold RMB to look. WASD moves, Q/E down/up, wheel adjusts speed.");
    Append("[INFO] Area Light > Play sweep moves the lamp. Drag Cycle to pause. F1 toggles the viewport.");
    SetUiScale(1.0f);
    ImGui_ImplGLUT_Init();
    return ImGui_ImplOpenGL3_Init("#version 330");
}

void ControlPanel::SetUiScale(float scale)
{
    if (scale <= 0 || scale == uiScale_) return;
    auto& io = ImGui::GetIO();
    if (uiScale_ > 0) ImGui_ImplOpenGL3_DestroyFontsTexture();
    uiScale_ = scale;
    io.Fonts->Clear();
    ImGui::GetStyle() = ImGuiStyle{};
    char windows[MAX_PATH]{};
    if (GetWindowsDirectoryA(windows, MAX_PATH)) {
        const std::string font = std::string(windows) + "/Fonts/segoeui.ttf";
        if (GetFileAttributesA(font.c_str()) != INVALID_FILE_ATTRIBUTES)
            io.Fonts->AddFontFromFileTTF(font.c_str(), 16.0f * scale);
    }
    Language::AddFont(16.0f * scale);
    Theme();
    ImGui::GetStyle().ScaleAllSizes(scale);
}

void ControlPanel::ReleaseCursor(bool restore)
{
    raw_.Stop();
    if (!cursorHidden_) return;
    if (restore && GetFocus() && GetFocus() == WindowFromDC(wglGetCurrentDC()))
        glutWarpPointer(returnX_, returnY_);
    glutSetCursor(GLUT_CURSOR_INHERIT);
    cursorHidden_ = false;
}

void ControlPanel::SetWindowActive(bool active, InputManager& input)
{
    if (active == windowActive_) return;
    windowActive_ = active;
    lastFrame_ = {};
    nextSample_ = sampleCount_ = 0;
    ImGui::GetIO().AddFocusEvent(active);
    if (!active) {
        gizmo_.Release();
        input.EndFlight();
        ReleaseCursor(false);
    }
}

ControlPanel::~ControlPanel()
{
    gizmo_.Release();
    ReleaseCursor(false);
    if (ImGui::GetIO().BackendRendererUserData) ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGLUT_Shutdown();
    ImGui::DestroyContext();
}

void ControlPanel::RefreshPresets()
{
    namespace fs = std::filesystem;
    presets_.clear();
    std::error_code error;
    fs::directory_iterator it("presets", error);
    for (; !error && it != fs::directory_iterator(); it.increment(error)) {
        if (!it->is_regular_file(error) || it->path().extension() != ".txt") continue;
        auto stem = it->path().stem().u8string();
        if (stem.starts_with(u8"ltc-") && stem.size() > 4 && stem.size() <= 52)
            presets_.emplace_back(stem.begin() + 4, stem.end());
    }
    std::sort(presets_.begin(), presets_.end());
}

void ControlPanel::Presets(Scene& scene, Camera& camera)
{
    if (ImGui::BeginCombo(Label("Saved"), Tr("Choose a preset"))) {
        if (ImGui::IsWindowAppearing()) RefreshPresets();
        if (presets_.empty()) ImGui::TextDisabled(Tr("No saved presets"));
        for (const auto& preset : presets_) {
            if (ImGui::Selectable(preset.c_str())) {
                std::snprintf(name_, sizeof(name_), "%s", preset.c_str());
                status_.clear();
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::InputText(Label("Name"), name_, sizeof(name_))) status_.clear();
    const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
    const bool save = ImGui::Button(Label("Save"), {half,0});
    Tip("Saves the camera, lights, floor and effects under this name.\nThe model is not included.");
    ImGui::SameLine();
    const bool load = ImGui::Button(Label("Load"), {half,0});
    if (save || load) {
        status_ = commands_.Execute(std::string(save ? "save " : "load ") + name_, camera, scene);
        Append(status_);
        status_ = status_.substr(0, status_.find('\n'));
    }
    if (!status_.empty()) ImGui::TextWrapped("%s", Language::Line(status_).c_str());
}

void ControlPanel::Undo(Scene& scene, bool redo)
{
    if (redo) history_.Redo(scene);
    else history_.Undo(scene);
}

void ControlPanel::UndoKeys(Scene& scene, const InputManager& input)
{
    // A text field has an undo of its own. A drag must end first.
    if (ImGui::GetIO().WantTextInput || ImGui::IsAnyItemActive() || gizmo_.Dragging() || input.Flying()) return;
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z)) Undo(scene,false);
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Y)) Undo(scene,true);
}

// One step per drag, click, command or key press, however many frames it takes.
void ControlPanel::RecordStep(const Scene& scene)
{
    if (gizmo_.Dragging() || (ImGui::IsAnyItemActive() && !typingCommand_)) return;
    for (auto key : {ImGuiKey_LeftArrow, ImGuiKey_RightArrow, ImGuiKey_UpArrow, ImGuiKey_DownArrow,
                     ImGuiKey_PageUp, ImGuiKey_PageDown, ImGuiKey_LeftBracket, ImGuiKey_RightBracket})
        if (ImGui::IsKeyDown(key)) return;
    history_.Record(scene);
}

void ControlPanel::Layout(Scene& scene, Camera& camera)
{
    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu(Label("Scene"))) {
            if (ImGui::MenuItem(Label("Floor demo"))) {
                Append(commands_.Execute("material.demo",camera,scene));
                focusFloor_ = true;
            }
            Tip("Paving stone, one light and a close camera.\nReplaces the floor, the lights and the view.");
            if (ImGui::MenuItem(Label("Star demo"))) {
                Append(commands_.Execute("light.demo",camera,scene));
                focusLight_ = true;
            }
            Tip("A star light above polished metal.\nReplaces the floor, the lights and the view.");
            if (ImGui::MenuItem(Label("Model demo"))) {
                const auto result=commands_.Execute("model.demo",camera,scene);
                Append(result);
                if (!result.starts_with("[ERROR]"))
                    Append("[MODEL] Camera unchanged. Scene > Focus model or model.view to frame it.");
            }
            Tip("A vase and one light.\nReplaces the model, the floor and the lights, not the view.");
            if (ImGui::MenuItem(Label("Focus model"), nullptr, false, bool(scene.model)))
                Append(commands_.Execute("model.view",camera,scene));
            Tip("Moves the camera to where it sees the whole model.");
            if (ImGui::MenuItem(Label("Reset all"), "Ctrl+Shift+R")) Append(commands_.Execute("reset", camera, scene));
            if (ImGui::MenuItem(Label("Exit"), "Esc")) commands_.Execute("quit", camera, scene);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(Label("Edit"))) {
            if (ImGui::MenuItem(Label("Undo"), "Ctrl+Z", false, history_.CanUndo())) Undo(scene,false);
            if (ImGui::MenuItem(Label("Redo"), "Ctrl+Y", false, history_.CanRedo())) Undo(scene,true);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(Label("View"))) {
            if (ImGui::MenuItem(Label(focused_ ? "Back to editor" : "Viewport only"), "F1")) Toggle();
            Tip("Hides the panels or brings them back.");
            if (ImGui::MenuItem(Label("Fullscreen"), "F11", glutGet(GLUT_FULL_SCREEN) != 0))
                glutFullScreenToggle();
            ImGui::MenuItem(Label("Frame time"), nullptr, &showTiming_);
            Tip("A graph of how long each frame takes. Lower is faster.\nThe yellow line is 60 frames per second.");
            if (ImGui::MenuItem(Label("Reset layout"), "F2")) ResetLayout();
            Tip("Puts the windows back where they were at first.");
            if (ImGui::MenuItem(Label("Reset panel order"))) order_.Reset();
            Tip("Puts the sections of the Control Panel back in their first order.");
            ImGui::MenuItem(Label("Deferred rendering"), nullptr, &scene.deferred);
            Tip("On: stores the visible surfaces first, then lights them. SSAO needs it.\nOff: lights while drawing, for comparison.");
            ImGui::MenuItem(Label("Show SSAO only"), nullptr, &scene.showOcclusion, scene.deferred && scene.ssao.enabled);
            Tip("White is open. Darker is more closed in.");
            ImGui::MenuItem(Label("Remove color banding"), nullptr, &scene.post.dithering);
            Tip(bandingTip);
            ImGui::EndMenu();
        }
        // Each language names itself, so it can be found from the other one.
        if (ImGui::BeginMenu(Label("Language"))) {
            const bool chinese = Language::Chinese();
            if (ImGui::MenuItem("English", nullptr, !chinese)) Language::Choose(false);
            if (ImGui::MenuItem(Language::NativeName, nullptr, chinese, Language::Available())) Language::Choose(true);
            ImGui::EndMenu();
        }
        if (ImGui::GetWindowWidth() > Ui(560)) {
            ImGui::SameLine(ImGui::GetWindowWidth() - Ui(298));
            ImGui::TextDisabled(Tr("LTC Area Light    |    %d x %d    |    %.0f FPS"),
                                viewWidth_, viewHeight_, ImGui::GetIO().Framerate);
        }
        ImGui::EndMainMenuBar();
    }

    const auto root = ImHashStr("LTC.Editor");
    const auto* screen = ImGui::GetMainViewport();
    // Rebuild only on first use or explicit reset. Splits and tabs otherwise belong to the user.
    if (!focused_ && (resetLayout_ || !ImGui::DockBuilderGetNode(root))) {
        ImGui::DockBuilderRemoveNode(root);
        ImGui::DockBuilderAddNode(root, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(root, screen->Size);
        const float panel = std::clamp(screen->Size.x * 0.18f, 316.0f*uiScale_, 440.0f*uiScale_);
        const float log = std::clamp(screen->Size.y * 0.15f, 124.0f*uiScale_, 230.0f*uiScale_);
        ImGuiID right, view;
        const auto left = ImGui::DockBuilderSplitNode(root, ImGuiDir_Left,
            (std::min)(0.48f, panel / screen->Size.x), nullptr, &right);
        const auto bottom = ImGui::DockBuilderSplitNode(right, ImGuiDir_Down,
            (std::min)(0.42f, log / screen->Size.y), nullptr, &view);
        ImGui::DockBuilderDockWindow(Title(ControlTitle).c_str(), left);
        ImGui::DockBuilderDockWindow(Title(ViewportTitle).c_str(), view);
        ImGui::DockBuilderDockWindow(Title(LogTitle).c_str(), bottom);
        ImGui::DockBuilderFinish(root);
        resetLayout_ = false;
    }
    ImGui::DockSpaceOverViewport(root, screen, focused_ ? ImGuiDockNodeFlags_KeepAliveOnly : 0);
}

void ControlPanel::ModelControls(Scene& scene, Camera& camera)
{
    ImGui::PushID("Model");
    const auto* preset = scene.model ? scene.model->Builtin() : nullptr;
    const bool custom = scene.model && !preset;
    const char* label = preset ? preset->label : custom ? "Custom" : "None";
    auto run = [&](const std::string& cmd) { Append(commands_.Execute(cmd,camera,scene)); };
    bool browse = false;
    if (ImGui::BeginCombo(Label("Source"),Tr(label))) {
        if (ImGui::Selectable(Label("None"),!scene.model) && scene.model) run("model.clear");
        for (const auto& item : Model::Presets) {
            if (ImGui::Selectable(Label(item.label),preset==&item) && preset!=&item)
                run(std::string("model.load ")+item.path);
        }
        ImGui::Separator();
        browse = ImGui::Selectable(Label("Custom...  (OBJ / FBX)"), custom);
        ImGui::EndCombo();
    }
    const float width = ImGui::GetContentRegionAvail().x;
    if (ImGui::Button(Label("Import OBJ / FBX..."),{width,0}) || browse) {
        try {
            const auto file = PickFile("Choose a 3D model",
                {{"3D models (*.obj, *.fbx)", L"*.obj;*.fbx"}, {"Wavefront OBJ", L"*.obj"}, {"FBX", L"*.fbx"}});
            if (!file.empty()) {
                const auto utf8=file.u8string();
                run("model.load \""+std::string(utf8.begin(),utf8.end())+"\"");
            }
        } catch (const std::exception& e) { Append(std::string("[ERROR] ")+e.what()); }
    }
    if (scene.model) {
        if (!scene.model->Builtin()) {
            ImGui::TextWrapped("%s",scene.model->Name().c_str());
            if (ImGui::IsItemHovered()) {
                const auto path = scene.model->Path().u8string();
                ImGui::SetTooltip("%s",reinterpret_cast<const char*>(path.c_str()));
            }
        }
        const float w = (width-2*ImGui::GetStyle().ItemSpacing.x)/3;
        if (ImGui::Button(Label("Focus"),{w,0})) run("model.view");
        Tip("Moves the camera to where it sees the whole model.");
        ImGui::SameLine();
        if (ImGui::Button(Label("Reload"),{w,0})) run("model.reload");
        Tip("Reads the file again, for example after a change in another program.");
        ImGui::SameLine();
        if (ImGui::Button(Label("Clear"),{w,0})) run("model.clear");
    }
    if (scene.model) {
        const auto transform=[&] {
            ModelAxes("Position",scene.modelPosition,.02f,Scene::MaxPosition,false);
            ModelAxes("Rotation (degrees)",scene.modelRotation,.5f,180.f,true);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(Tr("Scale"));
            ImGui::SameLine();
            const float stepWidth=Ui(28), resetWidth=Ui(36);
            const float stretch=ImGui::GetContentRegionAvail().x-2*stepWidth-resetWidth
                                -3*ImGui::GetStyle().ItemSpacing.x;
            if (ImGui::Button("-",{stepWidth,0}))
                scene.SetModelScale((std::max)(Scene::MinScale,scene.modelScale-.1f));
            ImGui::SameLine();
            ImGui::SetNextItemWidth((std::max)(Ui(52),stretch));
            // A slider needs a fixed range. Drag in proportion to the current size.
            float scale=scene.modelScale;
            if (ImGui::DragFloat("##scale",&scale,(std::max)(.01f,scale*.01f),Scene::MinScale,
                                 (std::numeric_limits<float>::max)(),scale<1e6f ? "%.2fx" : "%.3ex",
                                 ImGuiSliderFlags_AlwaysClamp))
                scene.SetModelScale(scale);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(Tr("Drag to adjust. Ctrl + click to type. No upper limit."));
            ImGui::SameLine();
            if (ImGui::Button("+",{stepWidth,0}))
                scene.SetModelScale(scene.modelScale+.1f);
            ImGui::SameLine();
            if (ImGui::Button("1x",{resetWidth,0})) scene.modelScale=1.f;
            if (ImGui::Button(Label("Ground"))) scene.modelPosition.y=0.f;
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(Tr("Place the lowest point on the floor."));
            ImGui::SameLine();
            if (ImGui::Button(Label("Reset transform"))) run("model.transform.reset");
        };
        const auto material=[&] {
            ImGui::ColorEdit3(Label("Base color"), &scene.modelTint.x, ImGuiColorEditFlags_NoOptions);
            Slider("Roughness",scene.modelRoughness,Material::MinRoughness,1.f);
            Tip("Low: sharp reflections. High: dull and spread out.");
            if (ImGui::Button(Label("Reset material"))) run("model.material.reset");
        };
        for (int i=0; i<int(order_[PanelOrder::Model].size()); ++i) {
            const auto name=order_[PanelOrder::Model][i];
            ImGui::SeparatorText(Tr(name.c_str()));
            order_.Title(PanelOrder::Model,i);
            if (name=="Transform") transform();
            else material();
        }
        order_.End(PanelOrder::Model);
    }
    ImGui::PopID();
}

void ControlPanel::Section(const std::string& name, int slot, Scene& scene, Camera& camera)
{
    struct Style { const char* name; ImU32 color; };
    static constexpr Style styles[] = {
        {"Camera", IM_COL32(34, 78, 131, 255)}, {"Area Light", IM_COL32(120, 72, 16, 255)},
        {"Shadows & AO", IM_COL32(78, 86, 100, 255)}, {"Floor Material", IM_COL32(20, 88, 78, 255)},
        {"Model", IM_COL32(85, 61, 132, 255)}, {"Post Processing", IM_COL32(126, 50, 78, 255)},
        {"Presets", IM_COL32(75, 85, 37, 255)}
    };
    // A demo opens its own section and folds the ones that usually sit above it.
    if (focusFloor_ || focusLight_) {
        const bool target = name == (focusLight_ ? "Area Light" : "Floor Material");
        if (target || name == "Floor Material") ImGui::SetNextItemOpen(true);
        else if (name == "Camera" || name == "Area Light" || (focusFloor_ && (name == "Shadows & AO" || name == "Model")))
            ImGui::SetNextItemOpen(false);
        if (target) {
            const float y = ImGui::GetCursorPosY();
            ImGui::SetScrollY(y < ImGui::GetWindowHeight()*.5f ? 0 : y);
        }
    }
    // The number follows the position. The part after ### keeps the identity.
    const auto label = std::to_string(slot+1)+".  "+Tr(name.c_str())+"###"+name;
    const auto* style = std::ranges::find(styles, name, [](const Style& s) { return std::string(s.name); });
    const bool open = SectionHeader(label.c_str(), style->color);
    order_.Title(PanelOrder::Sections, slot);
    if (!open) return;
    if (name == "Camera") CameraControls(camera, showTiming_);
    else if (name == "Area Light") {
        if (LightControls(scene, camera, rename_)) gizmo_.ShowLight(scene);
    }
    else if (name == "Shadows & AO") DarkControls(scene, order_);
    else if (name == "Floor Material") {
        const auto update = MaterialControls(scene.floor, order_);
        if (!update.empty()) Append(update);
    }
    else if (name == "Model") ModelControls(scene, camera);
    else if (name == "Post Processing") PostControls(scene.post);
    else Presets(scene, camera);
}

void ControlPanel::Controls(Scene& scene, Camera& camera)
{
    if (ImGui::Begin(Title(ControlTitle).c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar)) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled(Tr("Scene controls"));
        ImGui::SameLine((std::max)(Ui(133), ImGui::GetWindowWidth() - Ui(100)));
        if (ImGui::Button(Label("Reset all"), {Ui(76),0})) {
            camera = {};
            scene = {};
            status_.clear();
            Append("[INFO] Scene reset.");
        }
        ImGui::Separator();
        ImGui::PushItemWidth((std::max)(Ui(165), ImGui::GetContentRegionAvail().x - Ui(88)));
        const auto& sections = order_[PanelOrder::Sections];
        for (int i=0; i<int(sections.size()); ++i) {
            if (i) ImGui::Spacing();
            Section(sections[i], i, scene, camera);
        }
        focusFloor_ = focusLight_ = false;
        order_.End(PanelOrder::Sections);
        ImGui::PopItemWidth();
        ImGui::Spacing();
        ImGui::TextDisabled(Tr("Ctrl + click to enter a value"));
    }
    ImGui::End();
}

void ControlPanel::Append(const std::string& message)
{
    std::istringstream lines(message);
    for (std::string line; std::getline(lines, line); ) {
        if (log_.size() == 256) log_.pop_front();
        log_.push_back(std::move(line));
    }
    scroll_ = true;
}

void ControlPanel::LogWindow(Scene& scene, Camera& camera)
{
    typingCommand_ = false;
    if (ImGui::Begin(Title(LogTitle).c_str())) {
        const float footer = ImGui::GetFrameHeightWithSpacing();
        if (ImGui::BeginChild("Messages", {0,-footer})) {
            for (const auto& line : log_) {
                const ImVec4 color = line.starts_with("[ERROR]") ? ImVec4(1,0.48f,0.42f,1) :
                    line.starts_with(">") ? ImVec4(0.42f,0.78f,1,1) : ImVec4(0.79f,0.84f,0.92f,1);
                ImGui::PushStyleColor(ImGuiCol_Text, color);
                ImGui::TextWrapped("%s", Language::Line(line).c_str());
                ImGui::PopStyleColor();
            }
            if (scroll_) ImGui::SetScrollHereY(1);
            scroll_ = false;
        }
        ImGui::EndChild();
        ImGui::SetNextItemWidth(-Ui(121));
        const bool enter = ImGui::InputTextWithHint("##command", Tr("Enter a command, e.g. light.width 4"),
            command_, sizeof(command_), ImGuiInputTextFlags_EnterReturnsTrue);
        typingCommand_ = ImGui::IsItemActive();
        if (enter) ImGui::SetKeyboardFocusHere(-1);
        ImGui::SameLine();
        const bool run = ImGui::Button(Label("Run"), {Ui(48),0});
        ImGui::SameLine();
        if (ImGui::Button(Label("Clear"), {Ui(56),0})) log_.clear();
        if ((enter || run) && command_[0]) {
            Append(std::string("> ") + command_);
            Append(commands_.Execute(command_, camera, scene));
            command_[0] = '\0';
        }
    }
    ImGui::End();
}

void ControlPanel::DrawViewport(Renderer& renderer, Scene& scene, Camera& camera, InputManager& input)
{
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar |
                             ImGuiWindowFlags_NoScrollWithMouse;
    if (focused_) {
        const auto* screen = ImGui::GetMainViewport();
        // Keep the menu accessible even while both tool windows are hidden.
        ImGui::SetNextWindowPos(screen->WorkPos);
        ImGui::SetNextWindowSize(screen->WorkSize);
        flags |= ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking |
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
    } else {
        // Docked titles belong to the node. Keep tabs only when needed to switch panels.
        const auto* view = ImGui::FindWindowByName(Title(ViewportTitle).c_str());
        ImGuiWindowClass sceneWindow;
        if (!view || !view->DockNode || view->DockNode->Windows.Size <= 1)
            sceneWindow.DockNodeFlagsOverrideSet = ImGuiDockNodeFlags_NoTabBar;
        ImGui::SetNextWindowClass(&sceneWindow);
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0,0});
    const bool active = ImGui::Begin(focused_ ? "##FocusView" : Title(ViewportTitle).c_str(), nullptr, flags);
    ImGui::PopStyleVar();
    const auto size = ImGui::GetContentRegionAvail();
    viewWidth_ = active ? int(size.x) : 0;
    viewHeight_ = active ? int(size.y) : 0;
    const bool draw = viewWidth_ > 0 && viewHeight_ > 0 && target_.Resize(viewWidth_, viewHeight_);
    if (draw) {
        // ImGui submits the texture later, after the renderer has filled it.
        ImGui::Image(ImTextureID(target_.Color()), {float(viewWidth_),float(viewHeight_)}, {0,1}, {1,0});
    } else if (active && viewWidth_ > 0 && viewHeight_ > 0) {
        ImGui::TextUnformatted(Tr("Viewport framebuffer unavailable"));
    }

    // A press must originate on the image. Entering from a tab or slider never starts flight.
    auto& io = ImGui::GetIO();
    const auto pos = io.MousePos;
    const bool held = draw && !gizmo_.Dragging() && windowActive_ && ImGui::IsMousePosValid(&pos) &&
                      ImGui::IsMouseDown(ImGuiMouseButton_Right) &&
                      !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
    const bool pressedHere = held && ImGui::IsMouseClicked(ImGuiMouseButton_Right) &&
        ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    // A deliberate viewport click can return focus from the command field.
    if (pressedHere && io.WantTextInput && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
        ImGui::ClearActiveID();
    if (!held || ImGui::IsAnyItemActive()) {
        input.EndFlight();
    } else if (pressedHere) {
        ImGui::SetWindowFocus();
        input.BeginFlight();
        if (capturePointer_) raw_.Start(WindowFromDC(wglGetCurrentDC()));
        returnX_ = lastX_ = int(pos.x);
        returnY_ = lastY_ = int(pos.y);
    }
    if (input.Flying()) {
        const float forward = float(ImGui::IsKeyDown(ImGuiKey_W) - ImGui::IsKeyDown(ImGuiKey_S));
        const float right = float(ImGui::IsKeyDown(ImGuiKey_D) - ImGui::IsKeyDown(ImGuiKey_A));
        const float up = float(ImGui::IsKeyDown(ImGuiKey_E) - ImGui::IsKeyDown(ImGuiKey_Q));
        float dx = pos.x - lastX_, dy = pos.y - lastY_;
        const bool relative = raw_.Read(dx, dy);
        input.UpdateFlight(dx, dy, forward, right, io.MouseWheel, io.DeltaTime, up);
        lastX_ = int(pos.x);
        lastY_ = int(pos.y);
        // In raw mode only keep the hidden pointer away from the edges. Warps do not drive Look.
        if (capturePointer_ && GetFocus() && GetFocus() == WindowFromDC(wglGetCurrentDC())) {
            if (!cursorHidden_) glutSetCursor(GLUT_CURSOR_NONE);
            cursorHidden_ = true;
            const auto origin = ImGui::GetItemRectMin();
            const int x = int(origin.x) + viewWidth_ / 2;
            const int y = int(origin.y) + viewHeight_ / 2;
            const bool nearEdge = std::abs(lastX_ - x) > viewWidth_ / 3 ||
                                  std::abs(lastY_ - y) > viewHeight_ / 3;
            if ((!relative || nearEdge) && (lastX_ != x || lastY_ != y)) {
                glutWarpPointer(x, y);
                io.AddMousePosEvent(float(x), float(y));
                lastX_ = x;
                lastY_ = y;
            }
        }
        char speed[64];
        std::snprintf(speed, sizeof(speed), Tr("%s   |   %.2f units/s   |   %s"),
            Tr(camera.mode == Camera::Mode::Walk ? "Walk" : "Fly"), camera.Speed(), Tr(relative ? "Raw" : "Cursor"));
        auto* list = ImGui::GetWindowDrawList();
        const auto corner = ImGui::GetItemRectMin();
        const ImVec2 p(corner.x + 12, corner.y + 12);
        const auto text = ImGui::CalcTextSize(speed);
        list->AddRectFilled(p, {p.x + text.x + 20, p.y + text.y + 12}, IM_COL32(12, 25, 40, 220), 4);
        list->AddText({p.x + 10, p.y + 6}, IM_COL32(164, 218, 255, 255), speed);
    } else {
        ReleaseCursor(windowActive_);
    }
    if (draw && showTiming_ && viewWidth_ >= Ui(285) && viewHeight_ >= Ui(150) && sampleCount_ >= 2) {
        // A draw-list overlay leaves the image as the input target for the entire viewport.
        const auto pos0 = ImGui::GetItemRectMin();
        const ImVec2 p(pos0.x + viewWidth_ - Ui(272), pos0.y + viewHeight_ - Ui(100));
        auto* list = ImGui::GetWindowDrawList();
        list->AddRectFilled(p, {p.x + Ui(260), p.y + Ui(88)}, IM_COL32(10, 19, 32, 220), 5);
        const float peak = *std::max_element(frameMs_.begin(), frameMs_.begin() + sampleCount_);
        const float ceiling = (std::max)(20.0f, peak);
        const auto sample = [&](int i) {
            return frameMs_[(nextSample_ + int(frameMs_.size()) - sampleCount_ + i) % frameMs_.size()];
        };
        char label[80];
        std::snprintf(label, sizeof(label), Tr("Frame %.2f ms    Peak %.2f ms"), sample(sampleCount_ - 1), peak);
        list->AddText({p.x + 10,p.y + 6}, IM_COL32(221, 236, 253, 255), label);
        const auto y = [&](float ms) { return p.y + Ui(78 - 48 * ms / ceiling); };
        list->AddLine({p.x+Ui(10),y(16.67f)}, {p.x+Ui(250),y(16.67f)}, IM_COL32(213, 166, 78, 170));
        auto point = [&](int i) { return ImVec2(p.x + Ui(10 + 240.0f*i/(sampleCount_-1)), y(sample(i))); };
        for (int i=1; i<sampleCount_; ++i)
            list->AddLine(point(i-1), point(i), IM_COL32(91, 201, 255, 255), 1.5f);
    }
    if (draw) {
        const auto origin = ImGui::GetItemRectMin();
        const bool interactive = windowActive_ && !input.Flying() &&
            (!ImGui::IsMouseDown(ImGuiMouseButton_Right) || gizmo_.Dragging()) &&
            !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
        const bool pick = gizmo_.Draw(scene,camera,commands_,origin,viewWidth_,viewHeight_,
                                      ImGui::IsItemHovered(),interactive);
        Renderer::Pick query{};
        if (pick) {
            query.x = int(pos.x - origin.x);
            query.y = int(pos.y - origin.y);
        }
        target_.Bind();
        renderer.Render(scene, camera, viewWidth_, viewHeight_, pick ? &query : nullptr);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if (pick) gizmo_.Picked(scene,query.model,query.light);
    } else {
        gizmo_.Release();
    }
    ImGui::End();
}

void ControlPanel::DrawFrame(Renderer& renderer, Scene& scene, Camera& camera,
                             InputManager& input, int width, int height)
{
    if (width <= 0 || height <= 0) return;
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGLUT_NewFrame();
    // GLUT rounds to whole milliseconds. Use the same high-resolution interval for UI and motion.
    const auto now = std::chrono::steady_clock::now();
    if (lastFrame_ != std::chrono::steady_clock::time_point{}) {
        const float dt = std::chrono::duration<float>(now - lastFrame_).count();
        if (dt > 0) {
            ImGui::GetIO().DeltaTime = dt;
            frameMs_[nextSample_] = dt * 1000.0f;
            nextSample_ = (nextSample_ + 1) % int(frameMs_.size());
            sampleCount_ = (std::min)(sampleCount_ + 1, int(frameMs_.size()));
        }
    } else {
        ImGui::GetIO().DeltaTime = 1.0f / 60;
    }
    // Advance once per rendered frame, independent of the camera and panel visibility.
    if (windowActive_ && lastFrame_ != std::chrono::steady_clock::time_point{})
        for (auto& light : scene.lights)
            light.Advance(std::chrono::duration<double>(now - lastFrame_).count());
    lastFrame_ = now;
    ImGui::GetIO().DisplaySize = {float(width), float(height)};
    ImGui::NewFrame();
    UndoKeys(scene, input);
    Layout(scene, camera);
    ImGuizmo::BeginFrame();
    if (!focused_) {
        Controls(scene, camera);
        LogWindow(scene, camera);
    }
    DrawViewport(renderer, scene, camera, input);
    RecordStep(scene);
    ImGui::Render();
    glViewport(0, 0, width, height);
    glClearColor(0.05f, 0.06f, 0.07f, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}
