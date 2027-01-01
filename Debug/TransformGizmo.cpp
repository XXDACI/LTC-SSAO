#include "TransformGizmo.h"
#include "CommandParser.h"
#include "Language.h"
#include "Camera/Camera.h"
#include "Scene/Scene.h"
#include <imgui.h>
#include "Dependencies/ImGuizmo/ImGuizmo.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace {
namespace G = ImGuizmo;
using V = cy::Vec3f;
constexpr float degrees = 180.f / std::numbers::pi_v<float>;

// Two sets of angles describe the same rotation. Take the one closer to the previous values.
V Nearest(V direct, V previous)
{
    V other(direct.x + 180.f, 180.f - direct.y, direct.z + 180.f);
    for (int i=0; i<3; ++i) other[i] = std::remainder(other[i],360.f);
    auto cost = [&](V angles) {
        float sum = 0;
        for (int i=0; i<3; ++i)
            sum += std::abs(std::remainder(angles[i]-previous[i],360.f));
        return sum;
    };
    return cost(other) < cost(direct) ? other : direct;
}

// Invert cy::Matrix3f::RotationXYZ (Rz * Ry * Rx). Keep the Euler branch
// closest to the panel's previous values, including through a 90-degree tilt.
V PanelAngles(const cy::Matrix3f& m, V previous)
{
    const float* a = m.cell;
    const float c = std::hypot(a[0], a[1]);
    const float y = std::atan2(-a[2], c) * degrees;
    if (c < 1.e-5f) {
        const float x = std::atan2(-a[7], a[4]) * degrees;
        return {std::remainder(x + (y > 0 ? previous.z : -previous.z), 360.f), y, previous.z};
    }
    return Nearest({std::atan2(a[5], a[8])*degrees, y, std::atan2(a[1], a[0])*degrees}, previous);
}

// The same for AreaLight: roll, then pitch, then yaw. Columns are width, height, facing.
V LightAngles(const cy::Matrix3f& m, V previous)
{
    const float* a = m.cell;
    const float c = std::hypot(a[1], a[4]);
    const float pitch = std::atan2(-a[7], c) * degrees;
    if (c < 1.e-5f) {
        const float yaw = std::atan2(-a[2], a[0]) * degrees;
        return {std::remainder(yaw + (pitch > 0 ? previous.z : -previous.z), 360.f), pitch, previous.z};
    }
    return Nearest({std::atan2(a[6], a[8])*degrees, pitch, std::atan2(a[1], a[4])*degrees}, previous);
}

bool Finite(V v)
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

float Unit() { return ImGui::GetFontSize() / 16.f; }
}

void TransformGizmo::Release()
{
    if (dragging_) {
        G::Enable(false);
        G::Enable(true);
        dragging_ = false;
    }
}

void TransformGizmo::Picked(Scene& scene, bool model, int light)
{
    if (light >= 0) {
        scene.selected = light;
        ShowLight(scene);
    } else if (model) {
        target_ = Target::Model;
        if (tool_ == Select) tool_ = Move;
    } else tool_ = Select;
}

void TransformGizmo::ShowLight(const Scene& scene)
{
    target_ = Target::Light;
    lightCount_ = scene.lights.size();
    if (tool_ == Select) tool_ = Move;
}

// Writes the matrix that the handles changed back to the light or the model.
void TransformGizmo::Apply(Scene& scene, const cy::Matrix4f& matrix, const V& center, int axis)
{
    const bool onLight = target_ == Target::Light;
    auto& light = scene.Light();
    if (tool_==Move) {
        auto& position = onLight ? light.position : scene.modelPosition;
        const float limit = onLight ? AreaLight::MaxPosition : Scene::MaxPosition;
        const V p = position + (matrix.GetTranslation() - center);
        if (Finite(p))
            for (int i=0; i<3; ++i) position[i] = std::clamp(p[i],-limit,limit);
    } else if (tool_==Rotate) {
        const auto rotation = matrix.GetSubMatrix3();
        if (onLight) {
            const auto angles = LightAngles(rotation,{light.yaw,light.pitch,light.roll});
            if (Finite(angles)) { light.yaw = angles.x; light.pitch = angles.y; light.roll = angles.z; }
        } else {
            const auto angles = PanelAngles(rotation,scene.modelRotation);
            if (Finite(angles)) scene.modelRotation = angles;
        }
    } else {
        const float factor = matrix.GetSubMatrix3().Column(axis).Length();
        if (!std::isfinite(factor)) return;
        if (onLight) {
            // Stop at the size limits without changing the proportions.
            const float w = startLight_.Width(), h = startLight_.Height();
            const float f = std::clamp(factor,AreaLight::MinSize/(std::min)(w,h),AreaLight::MaxSize/(std::max)(w,h));
            light.SetSize(w*f,h*f);
        } else scene.SetModelScale((std::max)(factor,Scene::MinScale));
    }
}

bool TransformGizmo::Manipulate(Scene& scene, const Camera& camera, ImVec2 origin, int width, int height)
{
    const auto frame = camera.Frame(float(width)/height);
    const bool onLight = target_ == Target::Light;
    V place;
    cy::Matrix3f turn;
    if (onLight) {
        const auto [u,v] = scene.Light().Axes();
        place = scene.Light().Center();
        turn.Set(u,v,u.Cross(v));
    } else {
        const auto pose = scene.ModelPose();
        place = pose.center;
        turn = pose.rotation;
    }
    // Rotating and scaling can change the height of the center. Anchor the
    // drag plane until release so ground compensation never feeds back as input.
    const auto center = dragging_ && tool_!=Move ? pivot_ : place;
    const auto clip = frame.viewProjection * cy::Vec4f(center,1.f);
    if (!dragging_ && (clip.z < .001f || clip.z > clip.w)) return false;

    G::SetDrawlist(ImGui::GetWindowDrawList());
    G::SetRect(origin.x,origin.y,float(width),float(height));
    G::SetOrthographic(false);
    G::SetGizmoSizeClipSpace((std::min)(.30f, 154.f*Unit()/(std::max)(width,height)));
    auto& style = G::GetStyle();
    style.TranslationLineThickness = style.ScaleLineThickness = 3.f*Unit();
    style.TranslationLineArrowSize = 7.f*Unit();
    style.RotationLineThickness = 2.6f*Unit();
    style.Colors[G::DIRECTION_X] = {1.f,.29f,.29f,1.f};
    style.Colors[G::DIRECTION_Y] = {.32f,.94f,.48f,1.f};
    style.Colors[G::DIRECTION_Z] = {.25f,.58f,1.f,1.f};
    style.Colors[G::PLANE_X] = {1.f,.29f,.29f,.38f};
    style.Colors[G::PLANE_Y] = {.32f,.94f,.48f,.38f};
    style.Colors[G::PLANE_Z] = {.25f,.58f,1.f,.38f};
    style.CenterCircleSize = 6.f*Unit();
    style.ScaleLineCircleSize = 6.f*Unit();

    const auto op = tool_==Move ? G::TRANSLATE : tool_==Rotate ? G::ROTATE : G::SCALE;
    // Uniform scale: align handles to world axes even on a rotated mesh. A light starts from 1.
    const float size = onLight ? 1.f : dragging_ ? startScale_ : scene.modelScale;
    const auto basis = tool_==Scale ? cy::Matrix3f::Scale(size) : turn;
    cy::Matrix4f matrix(basis,center);
    const auto oldHandle = G::GetActiveHandleType();
    const bool changed = G::Manipulate(frame.view.cell,frame.projection.cell,op,G::WORLD,matrix.cell);
    const bool usingHandle = G::IsUsing();
    const bool consumed = dragging_ || usingHandle;
    if (usingHandle && !dragging_) {
        startPosition_ = scene.modelPosition;
        startRotation_ = scene.modelRotation;
        startScale_ = scene.modelScale;
        startLight_ = scene.Light();
        pivot_ = center;
        // A light that swings on its own would run away from the hand.
        if (onLight) scene.Light().SetSweeping(false);
    }
    dragging_ = usingHandle;
    if (changed && consumed) {
        const auto handle = usingHandle ? G::GetActiveHandleType() : oldHandle;
        Apply(scene,matrix,center,handle==G::MT_SCALE_Y ? 1 : handle==G::MT_SCALE_Z ? 2 : 0);
    }
    return consumed;
}

void TransformGizmo::Toolbar(ImVec2 origin, int width)
{
    static constexpr const char* names[] = {"Select", "Move", "Rotate", "Scale"};
    static constexpr const char* keys[] = {"Pick", "W", "E", "R"};
    static constexpr const char* tips[] = {
        "Click the model or a light to select. Click empty space to deselect.",
        "Move (W) | Drag an axis or a plane. F to focus.",
        "Rotate (E) | Drag a ring. Esc cancels a drag.",
        "Uniform scale (R) | Drag any axis or drag the center horizontally."
    };
    const float u = Unit();
    const float w = (std::min)(76.f*u,(width-32.f*u)/4.f);
    if (w < 31.f*u) return;
    const ImVec2 p(origin.x+9*u,origin.y+9*u);
    auto* list = ImGui::GetWindowDrawList();
    list->AddRectFilled(p, {p.x+4*w+14*u,p.y+36*u}, IM_COL32(12,21,34,235), 6*u);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {2*u,0});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {2*u,2*u});
    ImGui::SetCursorScreenPos({p.x+4*u,p.y+4*u});
    for (int i=0; i<4; ++i) {
        if (i) ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, tool_==i ? IM_COL32(40,101,172,255) : IM_COL32(29,44,64,235));
        if (ImGui::Button(Label(w>=60*u ? names[i] : keys[i]), {w,28*u}) && !dragging_) tool_ = Tool(i);
        ImGui::PopStyleColor();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s",Tr(tips[i]));
    }
    ImGui::PopStyleVar(2);
}

bool TransformGizmo::Draw(Scene& scene, Camera& camera, CommandParser& commands,
                          ImVec2 origin, int width, int height, bool hovered, bool interactive)
{
    // A new model or a changed list of lights ends what was going on with the old one.
    const bool newModel = observed_.lock()!=scene.model;
    if (target_==Target::Light ? scene.lights.size()!=lightCount_ : newModel || !scene.model) {
        Release();
        tool_ = Select;
    }
    observed_ = scene.model;
    if (tool_==Select) {
        // What the keys and the toolbar act on until something is clicked.
        if (newModel || target_==Target::Model) target_ = scene.model ? Target::Model : Target::Light;
        lightCount_ = scene.lights.size();
    }
    if (!interactive) {
        Release();
        return false;
    }
    const auto& io = ImGui::GetIO();
    const bool escape = ImGui::IsKeyPressed(ImGuiKey_Escape,false);
    if (dragging_ && escape) {
        if (target_==Target::Light) scene.Light() = startLight_;
        else {
            scene.modelPosition = startPosition_;
            scene.modelRotation = startRotation_;
            scene.modelScale = startScale_;
        }
        Release();
    }
    if (!dragging_ && (hovered || ImGui::IsWindowFocused()) &&
        !ImGui::IsAnyItemActive() && !io.WantTextInput && !io.KeyMods) {
        if (ImGui::IsKeyPressed(ImGuiKey_W,false)) tool_ = Move;
        if (ImGui::IsKeyPressed(ImGuiKey_E,false)) tool_ = Rotate;
        if (ImGui::IsKeyPressed(ImGuiKey_R,false)) tool_ = Scale;
        if (ImGui::IsKeyPressed(ImGuiKey_Space,false)) tool_ = Tool(tool_%3+1);
        if (ImGui::IsKeyPressed(ImGuiKey_F,false)) commands.Execute("model.view",camera,scene);
    }
    const bool pressed = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    const bool click = hovered && pressed;
    const float u = Unit();
    const auto mouse = io.MousePos;
    const bool overBar = width>=156*u && mouse.x>=origin.x+9*u && mouse.y>=origin.y+9*u &&
        mouse.x<=origin.x+(std::min)(327*u,width-9*u) && mouse.y<=origin.y+45*u;
    bool consumed = false;
    if (tool_!=Select && (dragging_ || !pressed || (hovered && !overBar)))
        consumed = Manipulate(scene,camera,origin,width,height);
    // Scale and rotation may stop receiving events outside the image.
    if (dragging_ && !io.MouseDown[0]) Release();
    Toolbar(origin,width);
    return click && !consumed && !overBar && !ImGui::IsAnyItemActive();
}
