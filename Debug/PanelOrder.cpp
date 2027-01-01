#include "PanelOrder.h"
#include "Language.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <iterator>
#include <sstream>

namespace {
constexpr const char* keys[] = {"Sections", "Floor", "Model", "Shadows"};
const std::vector<std::string> defaults[] = {
    {"Camera", "Area Light", "Shadows & AO", "Model", "Floor Material", "Post Processing", "Presets"},
    {"Surface relief", "Texture maps"},
    {"Transform", "Material"},
    {"Shadows", "SSAO"}
};
static_assert(std::size(keys) == PanelOrder::Count && std::size(defaults) == PanelOrder::Count);
}

void PanelOrder::Reset()
{
    std::copy(std::begin(defaults), std::end(defaults), names_.begin());
    list_ = -1;
    if (ImGui::GetCurrentContext()) ImGui::MarkIniSettingsDirty();
}

void PanelOrder::Parse(List list, const std::string& line)
{
    // A file from another version may miss or repeat names. Keep the known ones
    // and put each missing one behind the title it follows by default.
    const auto& all = defaults[list];
    std::vector<std::string> order;
    std::istringstream in(line);
    for (std::string name; std::getline(in, name, '|'); )
        if (std::ranges::count(all, name) && !std::ranges::count(order, name)) order.push_back(name);
    for (size_t i=0; i<all.size(); ++i) {
        if (std::ranges::count(order, all[i])) continue;
        order.insert(i ? std::ranges::find(order, all[i-1])+1 : order.begin(), all[i]);
    }
    names_[list] = std::move(order);
}

void PanelOrder::Attach()
{
    ImGuiSettingsHandler handler;
    handler.TypeName = "PanelOrder";
    handler.TypeHash = ImHashStr(handler.TypeName);
    handler.UserData = this;
    handler.ReadOpenFn = [](ImGuiContext*, ImGuiSettingsHandler* h, const char*) { return h->UserData; };
    handler.ReadLineFn = [](ImGuiContext*, ImGuiSettingsHandler*, void* self, const char* text) {
        const std::string line = text;
        for (int i=0; i<Count; ++i) {
            const auto key = std::string(keys[i])+"=";
            if (line.starts_with(key)) static_cast<PanelOrder*>(self)->Parse(List(i), line.substr(key.size()));
        }
    };
    handler.WriteAllFn = [](ImGuiContext*, ImGuiSettingsHandler* h, ImGuiTextBuffer* out) {
        out->append("[PanelOrder][Control Panel]\n");
        const auto& self = *static_cast<PanelOrder*>(h->UserData);
        for (int i=0; i<Count; ++i) {
            out->appendf("%s=", keys[i]);
            for (const auto& name : self.names_[i]) out->appendf("%s%s", &name==&self.names_[i][0] ? "" : "|", name.c_str());
            out->append("\n");
        }
        out->append("\n");
    };
    ImGui::AddSettingsHandler(&handler);
}

void PanelOrder::Title(List list, int slot)
{
    if (list_ >= 0 && ImGui::GetFrameCount() > frame_+1) list_ = -1; // The list was hidden while dragging.
    auto& tops = tops_[list];
    if (slot == 0) tops.clear();
    const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
    tops.push_back(min.y);
    // A separator title is plain text. Lay a button over it that can hold the mouse
    // and takes no space of its own.
    if (!ImGui::GetItemID()) {
        const ImRect title(min, max);
        ImGui::PushID(names_[list][slot].c_str());
        const auto id = ImGui::GetID("##title");
        ImGui::PopID();
        bool hovered, held;
        if (ImGui::ItemAdd(title, id)) ImGui::ButtonBehavior(title, id, &hovered, &held);
    }
    const bool dragged = list_ == list && slot_ == slot && !canceled_;
    if (list_ < 0) ImGui::SetItemTooltip("%s", Tr(list == Sections ? "Click to open or close. Drag to reorder." : "Drag to reorder."));

    // Six dots on the right mark a title that can move.
    auto* draw = ImGui::GetWindowDrawList();
    const float u = ImGui::GetFontSize()/16.f, x = max.x-14*u, y = (min.y+max.y)*.5f;
    if (list != Sections) draw->AddRectFilled({x-6*u,min.y}, max, ImGui::GetColorU32(ImGuiCol_WindowBg));
    const auto dots = ImGui::GetColorU32(ImGuiCol_Text, dragged || ImGui::IsItemHovered() ? 1.f : .45f);
    for (int i=0; i<6; ++i) draw->AddCircleFilled({x+(i%2)*5*u, y+(i/2-1)*5*u}, 1.3f*u, dots);
    if (dragged) draw->AddRectFilled(min, max, ImGui::GetColorU32(ImGuiCol_Text, .18f), 3*u);

    // Taking the mouse away from the title keeps the release from folding the section.
    if (list_ < 0 && ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
        std::abs(ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0).y) > 8*u) {
        list_ = list;
        slot_ = slot;
        canceled_ = false;
        frame_ = ImGui::GetFrameCount();
        ImGui::ClearActiveID();
    }
}

void PanelOrder::End(List list)
{
    if (list_ != list) return;
    auto* window = ImGui::GetCurrentWindow();
    const auto& io = ImGui::GetIO();
    frame_ = ImGui::GetFrameCount();
    if (io.AppFocusLost) {
        list_ = -1;
        return;
    }
    // Hold the mouse so that no slider under it reacts. While an item is active Esc
    // does not close the program, so keep it until a canceled drag has let go of both.
    const auto hold = [&] {
        const auto id = window->GetID("##reorder");
        ImGui::SetActiveID(id, window);
        ImGui::KeepAliveID(id);
    };
    canceled_ |= ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    if (canceled_) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left) || ImGui::IsKeyDown(ImGuiKey_Escape)) hold();
        else list_ = -1;
        return;
    }
    // The gap between titles that is nearest to the mouse.
    auto& tops = tops_[list];
    tops.push_back(ImGui::GetCursorScreenPos().y);
    int gap = 0;
    for (int i=1; i<int(tops.size()); ++i)
        if (std::abs(tops[i]-io.MousePos.y) < std::abs(tops[gap]-io.MousePos.y)) gap = i;
    const bool stays = gap == slot_ || gap == slot_+1;

    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        auto first = names_[list].begin();
        if (gap > slot_+1) std::rotate(first+slot_, first+slot_+1, first+gap);
        else if (gap < slot_) std::rotate(first+gap, first+slot_, first+slot_+1);
        if (!stays) ImGui::MarkIniSettingsDirty();
        list_ = -1;
        return;
    }
    hold();
    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
    const float u = ImGui::GetFontSize()/16.f;
    const ImRect view = window->InnerRect;
    if (!stays) {
        const float y = tops[gap]-ImGui::GetStyle().ItemSpacing.y*.5f;
        window->DrawList->AddRectFilled({view.Min.x+4*u, y-1.5f*u}, {view.Max.x-4*u, y+1.5f*u},
                                        ImGui::GetColorU32(ImGuiCol_CheckMark), 1.5f*u);
    }
    ImGui::SetTooltip("%s", Tr(names_[list][slot_].c_str()));
    // Near the top or bottom edge the panel scrolls, faster further out.
    const float edge = 36*u;
    const float past = (std::min)(0.f, io.MousePos.y-view.Min.y-edge) + (std::max)(0.f, io.MousePos.y-view.Max.y+edge);
    if (past != 0) ImGui::SetScrollY(std::clamp(ImGui::GetScrollY()+std::clamp(past*12, -1600*u, 1600*u)*io.DeltaTime,
                                                0.f, ImGui::GetScrollMaxY()));
}
