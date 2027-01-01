#include "Language.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <Windows.h>
#include <string_view>
#include <unordered_map>

// This file is UTF-8. The project compiles it with /utf-8.
namespace {
constexpr Language::Text table[] = {
    // Menus and windows
    {"Scene", "场景"},
    {"Floor demo", "地板演示"},
    {"Star demo", "星形灯演示"},
    {"Model demo", "模型演示"},
    {"Focus model", "对准模型"},
    {"Reset all", "全部重置"},
    {"Exit", "退出"},
    {"Edit", "编辑"},
    {"Undo", "撤销"},
    {"Redo", "重做"},
    {"View", "视图"},
    {"Back to editor", "回到编辑器"},
    {"Viewport only", "只看视口"},
    {"Fullscreen", "全屏"},
    {"Frame time", "帧时间"},
    {"Reset layout", "重置布局"},
    {"Reset panel order", "重置栏目顺序"},
    {"Deferred rendering", "延迟渲染"},
    {"Show SSAO only", "只显示 SSAO"},
    {"Remove color banding", "消除色带"},
    {"Language", "语言 / Language"},
    {"LTC Area Light    |    %d x %d    |    %.0f FPS", "LTC 面光源    |    %d x %d    |    %.0f FPS"},
    {"Control Panel", "控制面板"},
    {"Viewport", "视口"},
    {"Debug Log", "调试日志"},
    {"Scene controls", "场景控制"},
    {"Ctrl + click to enter a value", "Ctrl + 单击可以直接输入数值"},
    {"Click to open or close. Drag to reorder.", "单击展开或收起，拖动调整顺序。"},
    {"Drag to reorder.", "拖动调整顺序。"},
    {"Hide tab bar", "隐藏标签栏"},
    {"Click and drag to move or undock whole node.", "按住拖动，可以移动或拆出整组窗口。"},
    {"Paving stone, one light and a close camera.\nReplaces the floor, the lights and the view.",
     "铺路石、一盏灯，相机靠近地面。\n会换掉现在的地板、灯和视角。"},
    {"A star light above polished metal.\nReplaces the floor, the lights and the view.",
     "抛光金属上方的一盏星形灯。\n会换掉现在的地板、灯和视角。"},
    {"A vase and one light.\nReplaces the model, the floor and the lights, not the view.",
     "一个花瓶和一盏灯。\n会换掉现在的模型、地板和灯，视角不变。"},
    {"Moves the camera to where it sees the whole model.",
     "把相机移到能看到整个模型的位置。"},
    {"Hides the panels or brings them back.",
     "隐藏面板，或者让它们回来。"},
    {"A graph of how long each frame takes. Lower is faster.\nThe yellow line is 60 frames per second.",
     "显示每一帧花了多久，越低越快。\n黄线是每秒 60 帧。"},
    {"Puts the windows back where they were at first.",
     "把各个窗口放回最初的位置。"},
    {"Puts the sections of the Control Panel back in their first order.",
     "把控制面板的栏目恢复成最初的顺序。"},
    {"On: stores the visible surfaces first, then lights them. SSAO needs it.\nOff: lights while drawing, for comparison.",
     "开：先记下看得见的表面，再统一算光。SSAO 需要它。\n关：边画边算光，用来对比。"},
    {"White is open. Darker is more closed in.",
     "白色是开阔的地方，越暗越狭窄。"},

    // Sections and titled groups
    {"Camera", "相机"},
    {"Area Light", "面光源"},
    {"Shadows & AO", "阴影与 AO"},
    {"Model", "模型"},
    {"Floor Material", "地板材质"},
    {"Post Processing", "后处理"},
    {"Presets", "预设"},
    {"Ambient light", "环境光"},
    {"LTC area lights", "LTC 面光源"},
    {"Shadows", "阴影"},
    {"Transform", "变换"},
    {"Material", "材质"},
    {"Surface relief", "表面起伏"},
    {"Texture maps", "贴图"},

    // Camera
    {"Position", "位置"},
    {"Speed", "速度"},
    {"FOV (Y)", "视野 (Y)"},
    {"Sensitivity", "灵敏度"},
    {"Movement", "移动方式"},
    {"Walk", "行走"},
    {"Fly", "飞行"},
    {"Smoothing", "平滑"},
    {"Invert Y", "反转 Y"},
    {"Orbit controls", "环绕控制"},
    {"Yaw", "偏航"},
    {"Pitch", "俯仰"},
    {"Distance", "距离"},
    {"Reset camera", "重置相机"},
    {"How fast WASD moves.\nThe wheel changes it while the right mouse button is down.",
     "WASD 移动的快慢。\n按住鼠标右键时，滚轮也能调。"},
    {"How much the camera sees from top to bottom, in degrees.\nLarger: a wider view, and things look smaller.",
     "相机上下能看到多宽，单位是度。\n越大：看得越广，东西显得越小。"},
    {"How far the view turns when the mouse moves.",
     "鼠标移动时，视角转多少。"},
    {"Walk: W and S keep the height.\nFly: W and S follow the view, also up and down.",
     "行走：W 和 S 不改变高度。\n飞行：W 和 S 朝着看的方向走，也会上下移动。"},
    {"Evens out the turning of the view. It follows the mouse slightly later.",
     "让视角转动更平稳，会比鼠标稍慢一点。"},
    {"Moving the mouse up looks down.",
     "鼠标往上移，视角往下看。"},
    {"Turns the camera around a point in front of it.",
     "让相机绕着前方的一个点转。"},

    // Lights
    {"Ambient", "环境光"},
    {"Diffuse ambient fill for the floor and the model. AO affects only this term.\nThe legacy floor takes none.",
     "补到地板和模型上的漫反射环境光，AO 只影响这一项。\n旧版地板不受它影响。"},
    {"Light", "灯"},
    {"   (off)", "   （关）"},
    {"Turn this light on or off.", "打开或关闭这盏灯。"},
    {"Double-click to rename.", "双击改名。"},
    {"Add light", "添加灯"},
    {"Up to %d lights. Each one has its own shadow\nand is one more pass over the picture.",
     "最多 %d 盏。每盏灯有自己的影子，\n整个画面也要多算一遍。"},
    {"Delete light", "删除灯"},
    {"Deletes the selected light. The last one stays.", "删除选中的灯，最后一盏会留下。"},
    {"Duplicate", "复制"},
    {"Puts a copy of the selected light beside it. Up to %d lights.", "在选中的灯旁边放一盏一样的，最多 %d 盏。"},
    {"Warm / cool", "暖 / 冷"},
    {"Orange / blue", "橙 / 蓝"},
    {"Replaces all lights with two behind the model, left and right from here.",
     "把所有灯换成模型后面的两盏，从现在的视角看一左一右。"},
    {"Shape", "形状"},
    {"Rectangle", "矩形"},
    {"Disk", "圆形"},
    {"Ellipse", "椭圆"},
    {"Triangle", "三角形"},
    {"Polygon", "多边形"},
    {"Star", "星形"},
    {"Radius", "半径"},
    {"Outer radius", "外半径"},
    {"Inner radius", "内半径"},
    {"Smaller inner radius makes sharper points.", "内半径越小，角越尖。"},
    {"Sides", "边数"},
    {"Radius X", "半径 X"},
    {"Radius Y", "半径 Y"},
    {"Width", "宽度"},
    {"Height", "高度"},
    {"Intensity", "亮度"},
    {"Light color", "灯光颜色"},
    {"Shadow points", "阴影采样点"},
    {"Points on the light that look for shadows.\n1: hard shadow from the center. More: smoother edges.\nThe model is drawn once per point when it or the light moves.",
     "灯面上用来找影子的点。\n1：从中心投出硬影子。越多：边缘越平滑。\n模型或灯移动时，每个点都要把模型画一遍。"},
    {"%d x %d px depth, %d MiB", "%d x %d 像素深度图，%d MiB"},
    {"%d x %d px, %d MiB. All: %d MiB", "%d x %d 像素，%d MiB。总共 %d MiB"},
    {"Cycle", "周期"},
    {"Drag to pause. Center 0%%, right 25%%, left 75%%.", "拖动会暂停。中间 0%%，右 25%%，左 75%%。"},
    {"Pause sweep", "暂停摆动"},
    {"Play sweep", "开始摆动"},
    {"Center", "居中"},
    {"%.1f deg", "%.1f 度"},
    {"Positive pitch tilts the emitting face down.", "俯仰为正时，发光面朝下倾。"},
    {"Roll", "翻滚"},
    {"Reset rotation", "重置旋转"},
    {"Reset light", "重置灯"},
    {"Brightness of this light. Exposure changes the whole picture instead.",
     "这盏灯的亮度。要改整个画面的明暗，用“曝光”。"},
    {"Moves the light left and right by itself.",
     "让灯自己左右来回移动。"},
    {"Stops the sweep and puts the light back in the middle.",
     "停止摆动，让灯回到中间。"},
    {"Turns the light left or right.",
     "让灯向左或向右转。"},
    {"Spins the light around the direction it faces.",
     "让灯绕着它朝向的方向旋转。"},
    {"Puts this light back to the default settings. Its name stays.",
     "把这盏灯恢复成默认设置，名字保留。"},

    // Shadows and SSAO
    {"Enable shadows", "启用阴影"},
    {"Depth maps from the light. Shadow points in Area Light sets how many.",
     "从灯的位置画的深度图。数量由“面光源”里的“阴影采样点”决定。"},
    {"Bias", "偏移"},
    {"In shadow map texels. Too low: stripes on the model.\nToo high: thin shadows disappear.",
     "单位是阴影图的像素。太小：模型上出现条纹。\n太大：细的影子会消失。"},
    {"Reset shadows", "重置阴影"},
    {"Needs View > Deferred rendering", "需要打开 视图 > 延迟渲染"},
    {"Enable SSAO", "启用 SSAO"},
    {"Dims the ambient light in narrow places.\nView > Show SSAO only shows where.",
     "让狭窄处的环境光变暗。\n视图 > 只显示 SSAO 可以看到是哪些地方。"},
    {"How far to look for things in the way. Follows the model scale.\n0.5 is a quarter of the longest side of the model.",
     "在多远的范围内找遮挡物，跟着模型缩放变化。\n0.5 是模型最长边的四分之一。"},
    {"Strength", "强度"},
    {"0: no effect. 1: as counted. More: darker, but open places stay as they are.\nRaise Ambient in Area Light to see more of it.",
     "0：没有效果。1：按算出来的结果。更大：更暗，但开阔处不变。\n调高“面光源”里的“环境光”会更明显。"},
    {"Reset SSAO", "重置 SSAO"},

    // Model
    {"Source", "来源"},
    {"None", "无"},
    {"Vase", "花瓶"},
    {"Utah Teapot", "犹他茶壶"},
    {"Torus", "圆环"},
    {"Custom", "自定义"},
    {"Custom...  (OBJ / FBX)", "自定义...  (OBJ / FBX)"},
    {"Import OBJ / FBX...", "导入 OBJ / FBX..."},
    {"Focus", "对准"},
    {"Reload", "重新载入"},
    {"Clear", "清除"},
    {"Drag to adjust %c. Ctrl + click to type.", "拖动调整 %c。Ctrl + 单击可以输入数值。"},
    {"Rotation (degrees)", "旋转（度）"},
    {"Scale", "缩放"},
    {"Drag to adjust. Ctrl + click to type. No upper limit.", "拖动调整。Ctrl + 单击可以输入数值。没有上限。"},
    {"Ground", "贴地"},
    {"Place the lowest point on the floor.", "把最低点放到地板上。"},
    {"Reset transform", "重置变换"},
    {"Reset material", "重置材质"},
    {"Reads the file again, for example after a change in another program.",
     "重新读取文件，比如在别的软件里改过模型之后。"},
    {"Low: sharp reflections. High: dull and spread out.",
     "低：反光清晰。高：反光模糊、散开。"},

    // Materials
    {"Surface", "表面"},
    {"Plain", "素色"},
    {"Paving stone", "铺路石"},
    {"Wood deck", "木地板"},
    {"Floor tiles", "地砖"},
    {"Concrete", "混凝土"},
    {"White plastic", "白色塑料"},
    {"Black plastic", "黑色塑料"},
    {"Rubber", "橡胶"},
    {"Ceramic", "陶瓷"},
    {"Gold", "金"},
    {"Copper", "铜"},
    {"Aluminum", "铝"},
    {"Iron", "铁"},
    {"Polished metal", "抛光金属"},
    {"Rough metal", "粗糙金属"},
    {"Legacy (LTC4)", "旧版 (LTC4)"},
    {"Roughness", "粗糙度"},
    {"With a roughness map, 0.50 preserves the texture values.", "有粗糙度贴图时，0.50 保持贴图原来的数值。"},
    {"Diffuse", "漫反射"},
    {"Specular", "镜面反射"},
    {"Switch to PBR", "切换到 PBR"},
    {"Base color", "基础颜色"},
    {"Metallic", "金属度"},
    {"Metallic driven by map", "金属度由贴图决定"},
    {"Head-on reflectance for nonmetals.", "非金属正对着看时的反射率。"},
    {"Fresnel + energy balance", "菲涅耳 + 能量平衡"},
    {"ON: integrated Schlick and diffuse energy sharing.\nOFF: Phase 5 constant F0 for comparison.",
     "开：积分过的 Schlick，漫反射和镜面反射分配能量。\n关：Phase 5 的固定 F0，用来对比。"},
    {"Refine", "细化"},
    {"Separate Fresnel lobe for finite lights + normal-map specular filtering.",
     "为有限大小的灯单独算菲涅耳波瓣，并过滤法线贴图的高光。"},
    {"Normal", "法线"},
    {"Flip Y", "翻转 Y"},
    {"Enable for DirectX normal maps.", "使用 DirectX 法线贴图时打开。"},
    {"Depth", "深度"},
    {"POM needs an active Height map.", "POM 需要启用高度贴图。"},
    {"Tiling", "平铺"},
    {"UV offset", "UV 偏移"},
    {"Albedo gain", "底色增亮"},
    {"Lighten the base texture in linear space. 1 keeps the original map.", "在线性空间里提亮底色贴图。1 保持原图。"},
    {"Brightens the base map. 1 = original.", "提亮底色贴图。1 = 原图。"},
    {"No image", "没有图片"},
    {"Replace", "替换"},
    {"Load", "载入"},
    {"Clear all maps", "清除所有贴图"},
    {"Ready-made floors. A new one replaces the color, maps and sliders below.",
     "现成的地板。换一种，下面的颜色、贴图和滑条都会跟着换。"},
    {"0: stone, wood or plastic. 1: metal, with reflections in its own color.",
     "0：石头、木头、塑料。1：金属，反光带有自己的颜色。"},
    {"Lights the surface as if it had small bumps. It stays flat.",
     "按有小凹凸的样子算光，表面本身还是平的。"},
    {"Shifts the texture by its depth, so grooves look carved in.\nNeeds a height map.",
     "按深浅错开贴图，让缝隙看起来真的凹下去。\n需要高度贴图。"},
    {"How strong the bumps of the normal map look.",
     "法线贴图的凹凸有多明显。"},
    {"How deep the grooves of POM look.",
     "POM 的缝隙看起来有多深。"},
    {"How often the texture repeats. Larger: a finer pattern.",
     "贴图重复的次数。越大：花纹越细密。"},
    {"Slides the texture across the floor.",
     "让贴图在地板上平移。"},
    {"Puts the sliders back to the values of this surface. The images stay.",
     "把滑条恢复成这种表面原来的数值，图片保留。"},

    // Post processing
    {"Exposure", "曝光"},
    {"+1 EV doubles brightness before tone mapping.", "+1 EV 会在色调映射之前让亮度翻倍。"},
    {"Tone map", "色调映射"},
    {"ACES fit", "ACES 拟合"},
    {"Linear (clip)", "线性（截断）"},
    {"Dark gradients can show rings of color.\nThis nudges each pixel by an invisible amount to break them up.", "暗处的渐变容易出现一圈一圈的色带。\n打开后，每个像素加一点看不出的明暗差，把色带打散。"},
    {"Reset post", "重置后处理"},
    {"How bright light is squeezed into what the screen can show.\nLinear (clip) just cuts it off.",
     "怎样把很亮的光压进屏幕能显示的范围。\n线性（截断）会直接切掉超出的部分。"},

    // Presets
    {"Saved", "已保存"},
    {"Choose a preset", "选择预设"},
    {"No saved presets", "还没有保存的预设"},
    {"Name", "名称"},
    {"Save", "保存"},
    {"Saves the camera, lights, floor and effects under this name.\nThe model is not included.",
     "用这个名称保存相机、灯、地板和效果。\n模型不会一起保存。"},

    // Viewport
    {"Select", "选择"},
    {"Move", "移动"},
    {"Rotate", "旋转"},
    {"Pick", "选"},
    {"Click the model or a light to select. Click empty space to deselect.", "单击模型或灯来选中，单击空白处取消。"},
    {"Move (W) | Drag an axis or a plane. F to focus.", "移动 (W) | 拖动轴或平面，按 F 对准。"},
    {"Rotate (E) | Drag a ring. Esc cancels a drag.", "旋转 (E) | 拖动圆环，按 Esc 取消拖动。"},
    {"Uniform scale (R) | Drag any axis or drag the center horizontally.", "等比缩放 (R) | 拖动任意一根轴，或左右拖动中心。"},
    {"%s   |   %.2f units/s   |   %s", "%s   |   %.2f 单位/秒   |   %s"},
    {"Raw", "原始输入"},
    {"Cursor", "光标"},
    {"Frame %.2f ms    Peak %.2f ms", "当前 %.2f ms    最高 %.2f ms"},
    {"Viewport framebuffer unavailable", "视口的帧缓冲不可用"},

    // Log. Replies to commands repeat the command names and stay English.
    {"Enter a command, e.g. light.width 4", "输入命令，例如 light.width 4"},
    {"Run", "运行"},
    {"Scene > Floor demo for a close view. Floor Material > Surface changes the finish.",
     "场景 > 地板演示 可以近看地板。地板材质 > 表面 可以换材质。"},
    {"Click the model or a light. W/E/R tools, Space cycle, F focus. Esc cancels a drag.",
     "单击模型或灯。W/E/R 选工具，空格切换，F 对准，Esc 取消拖动。"},
    {"Hold RMB to look. WASD moves, Q/E down/up, wheel adjusts speed.",
     "按住鼠标右键转动视角。WASD 移动，Q/E 下降和上升，滚轮调整速度。"},
    {"Area Light > Play sweep moves the lamp. Drag Cycle to pause. F1 toggles the viewport.",
     "面光源 > 开始摆动 让灯来回移动，拖动“周期”会暂停。F1 切换只看视口。"},
    {"Scene reset.", "场景已重置。"},
    {"Camera unchanged. Scene > Focus model or model.view to frame it.",
     "相机没有动。用 场景 > 对准模型 或 model.view 对准它。"},
    {"Cleared.", "已清除。"},

    // File choosers
    {"Choose a floor texture", "选择地板贴图"},
    {"Images (PNG, JPEG, BMP, TIFF)", "图片 (PNG, JPEG, BMP, TIFF)"},
    {"Choose a 3D model", "选择 3D 模型"},
    {"3D models (*.obj, *.fbx)", "3D 模型 (*.obj, *.fbx)"},
    {"Could not open the file chooser.", "无法打开文件选择窗口。"},
    {"Cannot read image. Choose a valid PNG, JPEG, BMP or TIFF.", "无法读取图片。请选择有效的 PNG、JPEG、BMP 或 TIFF。"},
    {"Image exceeds 16 megapixels or 8192 pixels on one axis.", "图片超过 1600 万像素，或有一边超过 8192 像素。"},
};

struct Entry { std::string text, label; };

const auto& Entries()
{
    static const auto entries = [] {
        std::unordered_map<std::string_view, Entry> map;
        for (const auto& [english, chinese] : table)
            map[english] = {chinese, std::string(chinese)+"###"+english};
        return map;
    }();
    return entries;
}

const Entry* Find(std::string_view english)
{
    if (!Language::Chinese()) return nullptr;
    const auto it = Entries().find(english);
    return it == Entries().end() ? nullptr : &it->second;
}

bool chosen = false, available = false;

// The two texts that ImGui shows by itself.
void Docking()
{
    const ImGuiLocEntry own[] = {
        {ImGuiLocKey_DockingHideTabBar, Label("Hide tab bar")},
        {ImGuiLocKey_DockingDragToUndockOrMoveNode, Tr("Click and drag to move or undock whole node.")}
    };
    ImGui::LocalizeRegisterEntries(own, IM_ARRAYSIZE(own));
}
}

std::span<const Language::Text> Language::Table() { return table; }
const char* const Language::NativeName = "中文";
bool Language::Available() { return available; }
bool Language::Chinese() { return chosen && available; }

void Language::Choose(bool chinese)
{
    if (chosen != chinese) ImGui::MarkIniSettingsDirty();
    chosen = chinese;
    Docking();
}

void Language::Attach()
{
    chosen = false;
    ImGuiSettingsHandler handler;
    handler.TypeName = "Language";
    handler.TypeHash = ImHashStr(handler.TypeName);
    handler.ReadOpenFn = [](ImGuiContext*, ImGuiSettingsHandler*, const char*) { return static_cast<void*>(&chosen); };
    handler.ReadLineFn = [](ImGuiContext*, ImGuiSettingsHandler*, void*, const char* line) {
        if (std::string_view(line) == "Language=zh") Choose(true);
        else if (std::string_view(line) == "Language=en") Choose(false);
    };
    handler.WriteAllFn = [](ImGuiContext*, ImGuiSettingsHandler*, ImGuiTextBuffer* out) {
        out->appendf("[Language][Control Panel]\nLanguage=%s\n\n", chosen ? "zh" : "en");
    };
    ImGui::AddSettingsHandler(&handler);
}

void Language::AddFont(float size)
{
    // Only the characters of the table, so the font texture stays small.
    static const auto ranges = [] {
        ImFontGlyphRangesBuilder builder;
        for (const auto& line : table) builder.AddText(line.chinese);
        builder.AddText(Language::NativeName);
        ImVector<ImWchar> list;
        builder.BuildRanges(&list);
        return list;
    }();
    available = false;
    char windows[MAX_PATH]{};
    if (!GetWindowsDirectoryA(windows, MAX_PATH)) return;
    for (const char* name : {"msyh.ttc", "Deng.ttf", "simsun.ttc"}) { // Microsoft YaHei first.
        const std::string font = std::string(windows)+"/Fonts/"+name;
        if (GetFileAttributesA(font.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        auto* fonts = ImGui::GetIO().Fonts;
        if (fonts->Fonts.empty()) fonts->AddFontDefault();
        ImFontConfig config;
        config.MergeMode = true;
        available = fonts->AddFontFromFileTTF(font.c_str(), size, &config, ranges.Data) != nullptr;
        if (available) break;
    }
    Docking();
}

std::string Language::Line(const std::string& text)
{
    if (const auto* entry = Find(text)) return entry->text;
    const auto tag = text.starts_with('[') ? text.find("] ") : std::string::npos;
    if (tag == std::string::npos) return text;
    const auto* entry = Find(std::string_view(text).substr(tag+2));
    return entry ? text.substr(0, tag+2)+entry->text : text;
}

const char* Tr(const char* english)
{
    const auto* entry = Find(english);
    return entry ? entry->text.c_str() : english;
}

const char* Label(const char* english)
{
    const auto* entry = Find(english);
    return entry ? entry->label.c_str() : english;
}
