#pragma once
#include <array>
#include <string>
#include <vector>

// The order of the Control Panel sections and of the titled groups inside them.
// The user drags a title up or down. ImGui saves the order with the layout.
class PanelOrder {
public:
    enum List { Sections, Floor, Model, Shadows, Count };
    PanelOrder() { Reset(); }
    void Attach(); // Before the layout file is read.
    void Reset();
    const std::vector<std::string>& operator[](List list) const { return names_[list]; }

    // Per frame: Title right after drawing each title, End after the whole list.
    void Title(List list, int slot);
    void End(List list);

private:
    void Parse(List list, const std::string& line);
    std::array<std::vector<std::string>, Count> names_;
    std::array<std::vector<float>, Count> tops_;
    int list_ = -1, slot_ = 0, frame_ = 0;
    bool canceled_ = false;
};
