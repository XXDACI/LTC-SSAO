#include "CommandParser.h"
#include "Camera/Camera.h"
#include "Scene/Scene.h"
#include "Model/Model.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace {
namespace fs = std::filesystem;
struct Command {
    std::string_view name;
    std::string_view usage = "";
    size_t count = 0;
};

constexpr Command commands[] = {
    {"help"}, {"history"}, {"info"}, {"reset"}, {"quit"},
    {"save", "<name>", 1}, {"load", "<name>", 1},
    {"model.load", "<file.obj|file.fbx>", 1}, {"model.reload"}, {"model.demo"}, {"model.info"}, {"model.clear"},
    {"model.position","[x y z]",3}, {"model.rotation","[x y z]",3},
    {"model.scale","[0.1 or more]",1}, {"model.transform.reset"}, {"model.material.reset"},
    {"model.view"}, {"model.color", "[r g b]", 3}, {"model.roughness", "[0.02..1]", 1},
    {"post.info"}, {"post.reset"}, {"post.exposure", "[-5..5]", 1},
    {"post.tone", "[reinhard|aces|linear]", 1}, {"post.dither", "[on|off]", 1},
    {"render.path", "[forward|deferred]", 1}, {"render.view", "[final|ssao]", 1},
    {"shadow.info"}, {"shadow.reset"}, {"shadow.enabled", "[on|off]", 1}, {"shadow.bias", "[0..10]", 1},
    {"ssao.info"}, {"ssao.reset"}, {"ssao.enabled", "[on|off]", 1},
    {"ssao.radius", "[0.1..2]", 1}, {"ssao.strength", "[0..4]", 1},
    {"light.list"}, {"light.preset", "[warm-cool|orange-blue]", 1}, {"light.add"}, {"light.duplicate"}, {"light.remove"}, {"light.select", "[1..4]", 1},
    {"light.enabled", "[on|off]", 1}, {"light.position", "[x y z]", 3},
    {"light.info"}, {"light.reset"}, {"light.demo"},
    {"light.shape","[rectangle|disk|ellipse|triangle|polygon|star]",1},
    {"light.radius","[0.1..5]",1}, {"light.inner","[star inner radius]",1},
    {"light.radii","[ellipse radiusX radiusY]",2}, {"light.sides","[3..32]",1},
    {"light.rotation","[yaw pitch roll]",3}, {"light.rotation.reset"},
    {"light.yaw","[-180..180]",1}, {"light.pitch","[-180..180]",1}, {"light.roll","[-180..180]",1},
    {"light.width", "[0.2..10]", 1}, {"light.height", "[0.2..10]", 1},
    {"light.size", "[width height]", 2}, {"light.intensity", "[0..10]", 1},
    {"light.points", "[1..64]", 1},
    {"material.info"}, {"material.reset"},
    {"material.list"}, {"material.demo"}, {"material.preset","[key]",1},
    {"material.base","[r g b]",3}, {"material.metallic","[0..1]",1},
    {"material.fresnel","[on|off]",1}, {"material.refine","[on|off]",1},
    {"material.gain","[1..6]",1}, {"material.f0","[0..0.16]",1}, {"material.ambient","[0..1]",1},
    {"material.strength","[0..4]",1}, {"material.depth","[0..0.15]",1},
    {"material.pom","[on|off]",1}, {"material.flipy","[on|off]",1},
    {"material.tiling","[u v]",2}, {"material.offset","[u v]",2},
    {"material.import","<slot> <file path>",2}, {"material.clear","<slot|all>",1},
    {"material.map","[slot on|off]",2},
    {"material.roughness", "[0.02..1]", 1},
    {"light.sweep", "[on|off]", 1}, {"light.phase", "[0..1]", 1},
    {"light.color", "[r g b]", 3}, {"material.diffuse", "[r g b]", 3},
    {"material.specular", "[r g b]", 3},
    {"camera.info"}, {"camera.reset"}, {"camera.rotation", "[yaw pitch]", 2},
    {"camera.yaw", "[degrees]", 1}, {"camera.pitch", "[-89..89]", 1},
    {"camera.speed", "[0.1..100]", 1}, {"camera.position", "[x y z]", 3},
    {"camera.radius", "[2..30]", 1}, {"camera.fov", "[30..100]", 1},
    {"camera.sensitivity", "[0.005..0.5]", 1}, {"camera.mode", "[walk|fly]", 1},
    {"camera.smoothing", "[on|off]", 1}, {"camera.inverty", "[on|off]", 1}
};

float Checked(float value, float low, float high)
{
    if (!std::isfinite(value) || value < low || value > high)
        throw std::invalid_argument(std::format("Expected a number in [{}, {}].", low, high));
    return value;
}

float Number(const std::string& text, float low, float high)
{
    float value = 0;
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(value))
        throw std::invalid_argument("Expected a finite number.");
    return Checked(value, low, high);
}

int Whole(const std::string& text, int low, int high)
{
    const float value = Number(text, float(low), float(high));
    if (value != std::floor(value)) throw std::invalid_argument("Expected a whole number.");
    return int(value);
}

PostSettings::Tone ParseTone(const std::string& key)
{
    for (int i=0; i<std::size(PostSettings::Keys); ++i)
        if (key==PostSettings::Keys[i]) return PostSettings::Tone(i);
    throw std::invalid_argument("Expected reinhard, aces or linear.");
}

bool Flag(const std::string& text)
{
    if (text == "on" || text == "true" || text == "1") return true;
    if (text == "off" || text == "false" || text == "0") return false;
    throw std::invalid_argument("Expected on or off.");
}

fs::path PresetPath(const fs::path& directory, const std::string& name)
{
    if (name.empty() || name.size() > 48 ||
        name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")
            != std::string::npos)
        throw std::invalid_argument("Use 1-48 letters, digits, '-' or '_' for a preset name.");
    return directory / ("ltc-" + name + ".txt");
}

std::string Utf8(const fs::path& path)
{
    const auto s = path.u8string();
    return {reinterpret_cast<const char*>(s.data()),s.size()};
}

void WriteFloor(std::ostream& file, const Material& m)
{
    file << m.preset << ' ' << m.legacy << ' ' << m.base.x << ' ' << m.base.y << ' ' << m.base.z
         << ' ' << m.metallic << ' ' << m.f0 << ' ' << m.ambient << '\n'
         << m.normalStrength << ' ' << m.heightScale << ' ' << m.pom << ' ' << m.flipGreen
         << ' ' << m.tiling.x << ' ' << m.tiling.y << ' ' << m.offset.x << ' ' << m.offset.y << '\n';
    for (const auto& map : m.maps)
        file << map.enabled << ' ' << std::quoted(Utf8(map.path)) << '\n';
}

std::string ReadFloor(std::istream& file, Material& m)
{
    std::string key, warnings;
    if (!(file >> key >> m.legacy >> m.base.x >> m.base.y >> m.base.z >> m.metallic >> m.f0 >> m.ambient
          >> m.normalStrength >> m.heightScale >> m.pom >> m.flipGreen
          >> m.tiling.x >> m.tiling.y >> m.offset.x >> m.offset.y))
        throw std::runtime_error("Incomplete floor material.");
    const auto& items = Material::Presets();
    if (key!="custom" && std::none_of(items.begin(),items.end(),[&](const auto& p){return key==p.key;}))
        throw std::runtime_error("Invalid material name.");
    for (float x : {m.base.x,m.base.y,m.base.z,m.metallic,m.ambient}) Checked(x,0,1);
    Checked(m.f0,0,.16f);
    Checked(m.normalStrength,0,4);
    Checked(m.heightScale,0,.15f);
    for (float t : {m.tiling.x,m.tiling.y}) Checked(t,.1f,32);
    for (float t : {m.offset.x,m.offset.y}) Checked(t,-10,10);

    const bool legacy = m.legacy;
    for (int i=0; i<Material::Count; ++i) {
        std::string raw;
        bool on;
        if (!(file>>on>>std::quoted(raw)) || raw.size()>32767 || raw.find_first_of("\r\n")!=std::string::npos)
            throw std::runtime_error("Invalid texture reference.");
        auto& slot = m.maps[i];
        if (!raw.empty()) {
            const fs::path path(std::u8string(raw.begin(),raw.end()));
            if (path.is_relative() && path.parent_path() != fs::path("Assets/Floors"))
                throw std::runtime_error("Invalid relative map path.");
            try { m.Import(i,path); }
            catch (const std::runtime_error&) {
                warnings += std::format("[WARN] Missing/unreadable {} map. Using fallback.\n",Material::Keys[i]);
            }
            slot.path = path;
        }
        slot.enabled = on;
    }
    m.preset = key;
    m.legacy = legacy;
    return warnings;
}

void WriteShape(std::ostream& file, const AreaLight& l)
{
    file << AreaLight::Keys[int(l.shape)] << ' ' << l.sides << ' ' << l.innerRatio << ' '
         << l.yaw << ' ' << l.pitch << ' ' << l.roll << '\n';
}

void ReadShape(std::istream& file, AreaLight& l)
{
    std::string key;
    if (!(file >> key >> l.sides >> l.innerRatio >> l.yaw >> l.pitch >> l.roll)
        || l.sides<3 || l.sides>AreaLight::MaxVertices)
        throw std::runtime_error("Invalid light geometry.");
    const float w=l.Width(), h=l.Height();
    l.shape=AreaLight::ParseShape(key);
    if (l.Radial() && w!=h) throw std::runtime_error("Invalid radial light diameter.");
    Checked(l.innerRatio,AreaLight::MinInner,AreaLight::MaxInner);
    for (float angle : {l.yaw,l.pitch,l.roll}) Checked(angle,-180,180);
}

void ReadPhase(std::istream& file, AreaLight& l)
{
    double phase;
    if (!(file >> phase) || !std::isfinite(phase) || phase < 0 || phase > 1)
        throw std::runtime_error("Invalid light phase.");
    l.Seek(phase);
}

void ReadPoints(std::istream& file, AreaLight& l)
{
    if (!(file >> l.shadowPoints) || l.shadowPoints < 1 || l.shadowPoints > AreaLight::MaxShadowPoints)
        throw std::runtime_error("Invalid shadow points.");
}

// Since LTC14. The lines above it already hold the rest of the first light.
void WriteLights(std::ostream& file, const std::vector<AreaLight>& lights)
{
    file << lights.size() << '\n';
    for (const auto& l : lights) {
        file << l.enabled << ' ' << l.position.x << ' ' << l.position.y << ' ' << l.position.z << '\n';
        if (&l == &lights.front()) continue;
        file << l.Width() << ' ' << l.Height() << ' ' << l.Intensity() << ' ' << l.Phase() << ' '
             << l.color.x << ' ' << l.color.y << ' ' << l.color.z << ' ' << l.shadowPoints << '\n';
        WriteShape(file,l);
    }
    // Since LTC15.
    for (const auto& l : lights) file << std::quoted(l.name) << '\n';
}

void ReadLights(std::istream& file, std::vector<AreaLight>& lights, bool names)
{
    int count;
    if (!(file >> count) || count < 1 || count > Scene::MaxLights)
        throw std::runtime_error("Invalid number of lights.");
    lights.resize(count);
    for (auto& l : lights) {
        if (!(file >> l.enabled >> l.position.x >> l.position.y >> l.position.z))
            throw std::runtime_error("Invalid light position.");
        for (int i=0; i<3; ++i) Checked(l.position[i],-AreaLight::MaxPosition,AreaLight::MaxPosition);
        if (&l == &lights.front()) continue;
        float w, h, intensity;
        if (!(file >> w >> h >> intensity)) throw std::runtime_error("Invalid light.");
        l.SetSize(Checked(w,AreaLight::MinSize,AreaLight::MaxSize),Checked(h,AreaLight::MinSize,AreaLight::MaxSize));
        l.SetIntensity(Checked(intensity,0,AreaLight::MaxIntensity));
        ReadPhase(file,l);
        for (int i=0; i<3; ++i) {
            if (!(file >> l.color[i])) throw std::runtime_error("Invalid light color.");
            Checked(l.color[i],0,1);
        }
        ReadPoints(file,l);
        ReadShape(file,l);
    }
    if (names) for (auto& l : lights) {
        if (!((file >> std::ws).peek() == '"' && file >> std::quoted(l.name)) || l.name.size() > AreaLight::MaxName ||
            std::ranges::any_of(l.name,[](unsigned char c) { return c < 32; }))
            throw std::runtime_error("Invalid light name.");
    }
}

void Save(const fs::path& path, const Camera& camera, const Scene& scene)
{
    fs::create_directories(path.parent_path());
    std::ofstream file(path);
    const auto& light = scene.lights.front();
    file << std::setprecision(std::numeric_limits<float>::max_digits10);
    file << "LTC15\n" << light.Width() << ' ' << light.Height() << ' '
         << light.Intensity() << ' ' << scene.floor.Roughness() << '\n'
         << camera.Yaw() << ' ' << camera.Pitch() << ' ' << camera.Radius() << '\n'
         << camera.Position().x << ' ' << camera.Position().y << ' ' << camera.Position().z
         << ' ' << camera.Speed() << '\n'
         << camera.Fov() << ' ' << camera.Sensitivity() << ' '
         << (camera.mode == Camera::Mode::Fly) << ' ' << camera.smoothing << ' ' << camera.invertY << '\n';
    // Snapshots always reload paused at the exact point of capture.
    file << std::setprecision(std::numeric_limits<double>::max_digits10)
         << light.Phase() << '\n';
    for (const auto& rgb : {light.color, scene.floor.diffuse, scene.floor.specular})
        file << rgb.x << ' ' << rgb.y << ' ' << rgb.z << '\n';
    WriteFloor(file,scene.floor);
    file << scene.floor.fresnel << '\n' << scene.floor.refine << '\n' << scene.floor.albedoGain << '\n';
    WriteShape(file,light);
    file << scene.post.exposure << ' ' << PostSettings::Keys[int(scene.post.tone)]
         << ' ' << scene.post.dithering << '\n';
    file << scene.shadow.enabled << ' ' << scene.shadow.bias << ' ' << light.shadowPoints << '\n';
    file << scene.ssao.enabled << ' ' << scene.ssao.radius << ' ' << scene.ssao.strength << '\n';
    WriteLights(file,scene.lights);
    file.close();
    if (!file) throw std::runtime_error("Could not write preset.");
}

std::string Load(const fs::path& path, Camera& camera, Scene& scene)
{
    std::ifstream file(path);
    if (!file) throw std::runtime_error("Cannot open preset.");
    std::string tag;
    float w, h, intensity, roughness, yaw, pitch, radius;
    if (!(file >> tag >> w >> h >> intensity >> roughness >> yaw >> pitch >> radius)
        || (tag != "LTC1" && tag != "LTC2" && tag != "LTC3" && tag != "LTC4" && tag != "LTC5" && tag != "LTC6" && tag != "LTC7" && tag != "LTC8" && tag != "LTC9" && tag != "LTC10" && tag != "LTC11" && tag != "LTC12" && tag != "LTC13" && tag != "LTC14" && tag != "LTC15"))
        throw std::runtime_error("Invalid preset header.");

    Camera view;
    if (!std::isfinite(yaw)) throw std::runtime_error("Invalid preset yaw.");
    view.SetOrbit(yaw, Checked(pitch, -Camera::MaxPitch, Camera::MaxPitch),
                  Checked(radius, Camera::MinRadius, Camera::MaxRadius));
    if (tag != "LTC1") {
        float x, y, z, speed;
        if (!(file >> x >> y >> z >> speed)) throw std::runtime_error("Invalid preset camera.");
        view.SetPosition({Checked(x, -100000, 100000), Checked(y, -100000, 100000),
                          Checked(z, -100000, 100000)});
        view.SetSpeed(Checked(speed, Camera::MinSpeed, Camera::MaxSpeed));
    }

    const bool hasOcclusion = tag=="LTC13" || tag=="LTC14" || tag=="LTC15";
    const bool hasPoints = tag=="LTC12" || hasOcclusion;
    const bool hasShadow = tag=="LTC11" || hasPoints;
    const bool hasShape = tag=="LTC9" || tag=="LTC10" || hasShadow;
    const bool hasGain = tag=="LTC8" || hasShape;
    const bool hasRefine = tag=="LTC7" || hasGain;
    const bool hasFresnel = tag=="LTC6" || hasRefine;
    const bool snapshot = tag=="LTC4" || tag=="LTC5" || hasFresnel;
    if (tag == "LTC3" || snapshot) {
        float fov, sensitivity;
        bool fly;
        if (!(file >> fov >> sensitivity >> fly >> view.smoothing >> view.invertY))
            throw std::runtime_error("Invalid camera controls.");
        view.SetFov(Checked(fov, Camera::MinFov, Camera::MaxFov));
        view.SetSensitivity(Checked(sensitivity, Camera::MinSensitivity, Camera::MaxSensitivity));
        view.mode = fly ? Camera::Mode::Fly : Camera::Mode::Walk;
    } else {
        // Preserve the framing and navigation of scenes saved before Phase 2.1.
        view.SetFov(40);
        view.SetSensitivity(0.15f);
        view.mode = Camera::Mode::Fly;
        if (tag == "LTC1") view.SetSpeed(5);
    }

    // Apply only after the entire snapshot has passed validation.
    Scene next;
    next.Light().SetSize(Checked(w, AreaLight::MinSize, AreaLight::MaxSize),
                       Checked(h, AreaLight::MinSize, AreaLight::MaxSize));
    next.Light().SetIntensity(Checked(intensity, 0, AreaLight::MaxIntensity));
    next.floor.SetRoughness(Checked(roughness, Material::MinRoughness, 1));
    const auto readColor = [&](cy::Vec3f& rgb, bool legacy) {
        bool discarded = false;
        for (int i = 0; i < 3; ++i) {
            if (!(file >> rgb[i]) || (legacy && !(file >> discarded)))
                throw std::runtime_error("Invalid preset color.");
            Checked(rgb[i], 0, 1);
        }
        // LTC1-3 interleave each channel with a direction flag and end with a play flag.
        if (legacy && !(file >> discarded)) throw std::runtime_error("Invalid legacy color.");
    };
    if (snapshot) {
        ReadPhase(file,next.Light());
        readColor(next.Light().color, false);
    }
    readColor(next.floor.diffuse, !snapshot);
    readColor(next.floor.specular, !snapshot);
    next.floor.legacy = true;
    next.floor.preset = "legacy";
    next.floor.ambient = 0; // LTC1-4 files are older than the ambient setting.
    const std::string warnings = (tag=="LTC5" || hasFresnel) ? ReadFloor(file,next.floor) : "";
    if (tag=="LTC5") next.floor.fresnel = false;
    if (hasFresnel && !(file >> next.floor.fresnel))
        throw std::runtime_error("Invalid Fresnel setting.");
    next.floor.refine = true;
    if (hasRefine && !(file >> next.floor.refine))
        throw std::runtime_error("Invalid reflection refinement setting.");
    if (hasGain) {
        if (!(file >> next.floor.albedoGain)) throw std::runtime_error("Missing albedo gain.");
        Checked(next.floor.albedoGain,1,6);
    }
    if (hasShape) ReadShape(file,next.Light());
    if (tag=="LTC10" || hasShadow) {
        std::string tone;
        if (!(file >> next.post.exposure >> tone >> next.post.dithering))
            throw std::runtime_error("Invalid display settings.");
        Checked(next.post.exposure, PostSettings::MinEV, PostSettings::MaxEV);
        next.post.tone = ParseTone(tone);
    }
    // Older files have no shadow settings. Keep the current ones.
    next.shadow = scene.shadow;
    next.Light().shadowPoints = scene.lights.front().shadowPoints;
    if (hasShadow) {
        if (!(file >> next.shadow.enabled >> next.shadow.bias))
            throw std::runtime_error("Invalid shadow settings.");
        Checked(next.shadow.bias, 0, ShadowSettings::MaxBias);
    }
    if (hasPoints) ReadPoints(file,next.Light());
    // The same for SSAO.
    next.ssao = scene.ssao;
    if (hasOcclusion) {
        if (!(file >> next.ssao.enabled >> next.ssao.radius >> next.ssao.strength))
            throw std::runtime_error("Invalid SSAO settings.");
        Checked(next.ssao.radius, OcclusionSettings::MinRadius, OcclusionSettings::MaxRadius);
        Checked(next.ssao.strength, 0, OcclusionSettings::MaxStrength);
    }
    // Older files hold one light.
    if (tag=="LTC14" || tag=="LTC15") ReadLights(file,next.lights,tag=="LTC15");
    if (!(file >> std::ws).eof()) throw std::runtime_error("Invalid preset data.");
    // Snapshots never contain the model or the render path.
    next.model = scene.model;
    next.deferred = scene.deferred;
    next.showOcclusion = scene.showOcclusion;
    next.modelPosition = scene.modelPosition;
    next.modelRotation = scene.modelRotation;
    next.modelScale = scene.modelScale;
    next.modelDemoMaterial = scene.modelDemoMaterial;
    next.modelTint = scene.modelTint;
    next.modelRoughness = scene.modelRoughness;
    scene = next;
    camera = view;
    return warnings;
}
} // namespace

CommandParser::CommandParser(std::filesystem::path directory)
    : directory_(std::move(directory)) {}

std::string CommandParser::Execute(const std::string& line, Camera& camera, Scene& scene)
{
    if (line.size() > 1024) return "[ERROR] Line too long.";
    std::istringstream input(line);
    std::string name;
    if (!(input >> name)) return {};
    if (name != "history") {
        if (history_.size() == 32) history_.pop_front();
        history_.push_back(line);
    }
    const auto* cmd = std::find_if(std::begin(commands), std::end(commands),
        [&](const Command& item) { return item.name == name; });
    if (cmd == std::end(commands)) return "[ERROR] Unknown command. Type help.";

    std::vector<std::string> args;
    if (name=="material.import" || name=="model.load") {
        std::string slot,path;
        if (name=="material.import" && (input >> slot)) args.push_back(slot);
        if (std::getline(input >> std::ws,path)) {
            if (path.size()>=2 && path.front()=='"' && path.back()=='"') path=path.substr(1,path.size()-2);
            if (!path.empty()) args.push_back(path);
        }
    } else for (std::string token; input >> token;) args.push_back(token);
    const bool preset = name == "save" || name == "load" || name == "model.load";
    if (args.size() != cmd->count && (preset || !args.empty()))
        return std::format("[ERROR] Usage: {} {}", name, cmd->usage);

    if (name == "help") {
        std::string result = "Omit optional values to query. Angles are in degrees.\n";
        for (const auto& item : commands)
            result += std::format("  {} {}\n", item.name, item.usage);
        return result;
    }
    if (name == "history") {
        std::string result;
        for (const auto& entry : history_) result += entry + '\n';
        return result.empty() ? "No history." : result;
    }
    if (name == "quit") {
        quit_ = true;
        return "Closing renderer.";
    }

    auto& light = scene.Light();
    auto& floor = scene.floor;
    const auto size = [&](size_t i) { return Number(args[i], AreaLight::MinSize, AreaLight::MaxSize); };
    const auto rgb = [&] { return cy::Vec3f(Number(args[0], 0, 1), Number(args[1], 0, 1),
                                          Number(args[2], 0, 1)); };
    const auto yaw = [&] { return Number(args[0], std::numeric_limits<float>::lowest(), std::numeric_limits<float>::max()); };
    const auto pitch = [&](size_t i) { return Number(args[i], -Camera::MaxPitch, Camera::MaxPitch); };
    std::string prefix;
    try {
        if (name.starts_with("model.")) {
            if (name=="model.clear") {
                scene.model.reset();
                return "[MODEL] Cleared.";
            }
            if (name=="model.load" || name=="model.demo") {
                const bool demo=name=="model.demo";
                const auto path=demo ? fs::path(Model::Presets[0].path) :
                    fs::path(std::u8string(args[0].begin(),args[0].end()));
                auto candidate=Model::Load(path);
                if (demo) {
                    auto& lamp=scene.OnlyLight();
                    lamp.SetIntensity(6);
                    lamp.Seek(.84f); // Keep the demo light off-axis from the startup view.
                    floor={};
                    floor.base={.24f,.26f,.30f};
                    floor.SetRoughness(.36f);
                    scene.post={};
                }
                scene.model=std::move(candidate);
                scene.modelDemoMaterial=demo;
                scene.ResetModelTransform();
                scene.ResetModelMaterial();
            }
            if (name=="model.view") {
                if (!scene.model) throw std::runtime_error("Load a model first.");
                // A normalized mesh fits a sphere of radius sqrt(3). Leave extra
                // vertical margin at narrow FOVs without changing the user's lens.
                const float halfFov = camera.Fov() * (3.14159265f / 360.f);
                const float distance = scene.modelScale * (std::max)(5.5f, 2.f / std::sin(halfFov));
                auto view=camera;
                view.SetOrbit(-114,17,distance);
                const auto center=scene.ModelPose().center;
                view.SetTarget(center);
                // Far from the origin, float rounding swallows the eye offset and
                // the view direction collapses. Keep the current camera instead.
                if (!(std::abs((view.Position()-center).Length()-view.Radius())<.01f*view.Radius()))
                    throw std::runtime_error("The model is too large to focus. Reduce its scale.");
                camera=view;
            }
            if (!scene.model) return "[MODEL] Empty. Try model.demo or model.load <file.obj|file.fbx>.";
            if (name=="model.reload") scene.model=Model::Load(scene.model->Path());
            if (name=="model.transform.reset") scene.ResetModelTransform();
            if (name=="model.material.reset") scene.ResetModelMaterial();
            if (name=="model.scale" && !args.empty())
                if (!scene.SetModelScale(Number(args[0],std::numeric_limits<float>::lowest(),
                                                (std::numeric_limits<float>::max)())))
                    throw std::invalid_argument(std::format(
                        "Expected a finite scale of at least {}.",Scene::MinScale));
            if (!args.empty() && (name=="model.position" || name=="model.rotation")) {
                const bool position=name=="model.position";
                const float limit=position ? Scene::MaxPosition : 180.f;
                const auto component=[&](int i) { return Number(args[i],-limit,limit); };
                const cy::Vec3f value{component(0),component(1),component(2)};
                (position ? scene.modelPosition : scene.modelRotation)=value;
            }
            if (name=="model.color" && !args.empty()) scene.modelTint=rgb();
            if (name=="model.roughness" && !args.empty())
                scene.modelRoughness=Number(args[0],Material::MinRoughness,1.f);
            const auto& t=scene.modelTint;
            const auto& p=scene.modelPosition;
            const auto& r=scene.modelRotation;
            return scene.model->Info()+std::format(" | color=({},{},{}) roughness={}"
                " | position=({},{},{}) rotation=({},{},{}) scale={}",
                t.x,t.y,t.z,scene.modelRoughness,p.x,p.y,p.z,r.x,r.y,r.z,scene.modelScale);
        }
        if (name == "save") {
            Save(PresetPath(directory_, args[0]), camera, scene);
            return "[SAVED] " + args[0] + (scene.model ? " | Model is session-only." : "");
        }
        if (name == "load") {
            const auto warnings = Load(PresetPath(directory_, args[0]), camera, scene);
            prefix = "[LOADED] " + args[0] + '\n' + warnings;
        } else if (name == "reset") {
            camera = {};
            scene = {};
        } else if (name == "light.add") {
            if (!scene.AddLight()) throw std::runtime_error(std::format("At most {} lights.",Scene::MaxLights));
        } else if (name == "light.duplicate") {
            if (!scene.DuplicateLight()) throw std::runtime_error(std::format("At most {} lights.",Scene::MaxLights));
        } else if (name == "light.remove") {
            if (!scene.RemoveLight()) throw std::runtime_error("The last light stays. Use light.enabled off.");
        } else if (name == "light.reset") light = scene.FreshLight(scene.selected);
        else if (name == "light.rotation.reset") light.ResetRotation();
        else if (name == "post.reset") scene.post = {};
        else if (name == "shadow.reset") scene.shadow = {};
        else if (name == "ssao.reset") scene.ssao = {};
        else if (name == "material.reset") floor.ResetParameters();
        else if (name == "camera.reset") camera = {};
        else if (name=="material.list") {
            std::string list = "[MATERIAL]";
            for (const auto& item : Material::Presets()) list += std::string(" ")+item.key;
            return list;
        } else if (name=="light.demo") {
            auto& star=scene.OnlyLight();
            star.SetShape(AreaLight::Shape::Star);
            star.SetRadius(1.5f);
            star.innerRatio=.62f/1.5f;
            star.SetIntensity(5);
            floor.Select("polished");
            floor.SetRoughness(.04f);
            camera.SetFov(60);
            camera.SetOrbit(0,9,12);
            camera.SetPosition({0,3,9});
            return "[DEMO] Star | Change Shape, Roll and Roughness to compare the reflection.";
        } else if (name=="material.demo") {
            floor.Select("stone");
            floor.SetRoughness(.17f);
            floor.tiling = {.65f,.65f};
            floor.normalStrength = 1.25f;
            auto& lamp = scene.OnlyLight();
            lamp.SetSize(4.5f,2.5f);
            lamp.SetIntensity(5);
            camera.SetOrbit(19,36,4);
            camera.SetPosition({1.45f,1.45f,2.2f});
            camera.SetFov(56);
            return "[DEMO] Paving stone | Compare Normal and POM in Floor Material.";
        } else if (name=="material.clear") {
            if (args.empty()) throw std::invalid_argument("Specify a map or all.");
            if (args[0]=="all") for (int i=0; i<Material::Count; ++i) floor.Clear(i);
            else floor.Clear(Material::FindSlot(args[0]));
        } else if (name=="material.import") {
            if (args.empty()) throw std::invalid_argument("Specify a map and a file path.");
            floor.Import(Material::FindSlot(args[0]),fs::path(std::u8string(args[1].begin(),args[1].end())));
        } else if (!args.empty() && name.starts_with("material.")) {
            if (name=="material.preset") floor.Select(args[0]);
            else if (name=="material.diffuse" || name=="material.specular") {
                (name=="material.diffuse" ? floor.diffuse : floor.specular) = rgb();
                floor.legacy = true;
                floor.preset = "legacy";
            } else if (name=="material.roughness") {
                floor.SetRoughness(Number(args[0],Material::MinRoughness,1));
            } else {
                if (name=="material.base") floor.base = rgb();
                else if (name=="material.metallic") floor.metallic = Number(args[0],0,1);
                else if (name=="material.refine") floor.refine = Flag(args[0]);
                else if (name=="material.fresnel") floor.fresnel = Flag(args[0]);
                else if (name=="material.gain") floor.albedoGain = Number(args[0],1,6);
                else if (name=="material.f0") floor.f0 = Number(args[0],0,.16f);
                else if (name=="material.ambient") floor.ambient = Number(args[0],0,1);
                else if (name=="material.strength") floor.normalStrength = Number(args[0],0,4);
                else if (name=="material.depth") floor.heightScale = Number(args[0],0,.15f);
                else if (name=="material.pom") floor.pom = Flag(args[0]);
                else if (name=="material.flipy") floor.flipGreen = Flag(args[0]);
                else if (name=="material.map") floor.maps[Material::FindSlot(args[0])].enabled = Flag(args[1]);
                else if (name=="material.tiling") floor.tiling = cy::Vec2f(Number(args[0],.1f,32),Number(args[1],.1f,32));
                else if (name=="material.offset") floor.offset = cy::Vec2f(Number(args[0],-10,10),Number(args[1],-10,10));
                if (floor.legacy) floor.preset = "custom";
                floor.legacy = false;
            }
        }
        else if (!args.empty()) {
            using Shape=AreaLight::Shape;
            const auto angle=[&](int i){ return Number(args[i],-180,180); };
            if (name=="light.preset") {
                const auto* pair=std::find(std::begin(Scene::PairKeys),std::end(Scene::PairKeys),args[0]);
                if (pair==std::end(Scene::PairKeys)) throw std::invalid_argument("Expected warm-cool or orange-blue.");
                scene.SetLightPair(int(pair-Scene::PairKeys),camera.Position());
            } else if (name=="light.select") scene.selected=Whole(args[0],1,int(scene.lights.size()))-1;
            else if (name=="light.enabled") light.enabled=Flag(args[0]);
            else if (name=="light.position") {
                const auto part=[&](int i){ return Number(args[i],-AreaLight::MaxPosition,AreaLight::MaxPosition); };
                light.position={part(0),part(1),part(2)};
            } else if (name=="light.shape") light.SetShape(AreaLight::ParseShape(args[0]));
            else if (name=="light.rotation") {
                const float y=angle(0), p=angle(1), r=angle(2);
                light.yaw=y; light.pitch=p; light.roll=r;
            } else if (name=="light.yaw") light.yaw=angle(0);
            else if (name=="light.pitch") light.pitch=angle(0);
            else if (name=="light.roll") light.roll=angle(0);
            else if (name=="light.radius") {
                if (!light.Radial()) throw std::invalid_argument("Select disk, polygon or star.");
                light.SetRadius(Number(args[0],.1f,5));
            } else if (name=="light.radii") {
                if (light.shape!=Shape::Ellipse) throw std::invalid_argument("Select ellipse.");
                light.SetSize(2*Number(args[0],.1f,5),2*Number(args[1],.1f,5));
            } else if (name=="light.inner") {
                if (light.shape!=Shape::Star) throw std::invalid_argument("Select star.");
                const float r=light.Radius();
                const float inner=Number(args[0],r*AreaLight::MinInner,r*AreaLight::MaxInner);
                light.innerRatio=std::clamp(inner/r,AreaLight::MinInner,AreaLight::MaxInner);
            } else if (name=="light.sides") {
                if (light.shape!=Shape::Polygon) throw std::invalid_argument("Select polygon.");
                int sides;
                const auto end=args[0].data()+args[0].size();
                auto parsed=std::from_chars(args[0].data(),end,sides);
                if (parsed.ec!=std::errc{} || parsed.ptr!=end || sides<3 || sides>AreaLight::MaxVertices)
                    throw std::invalid_argument("Expected an integer from 3 to 32.");
                light.sides=sides;
            } else if (name == "light.width") light.SetSize(size(0), light.Height());
            else if (name == "light.height") light.SetSize(light.Radial()?size(0):light.Width(),size(0));
            else if (name == "light.size") {
                if (light.Radial() && size(0)!=size(1)) throw std::invalid_argument("Use equal diameters or light.radius.");
                light.SetSize(size(0), size(1));
            }
            else if (name == "light.intensity")
                light.SetIntensity(Number(args[0], 0, AreaLight::MaxIntensity));
            else if (name == "shadow.enabled") scene.shadow.enabled = Flag(args[0]);
            else if (name == "shadow.bias")
                scene.shadow.bias = Number(args[0], 0, ShadowSettings::MaxBias);
            else if (name == "ssao.enabled") scene.ssao.enabled = Flag(args[0]);
            else if (name == "ssao.radius")
                scene.ssao.radius = Number(args[0], OcclusionSettings::MinRadius, OcclusionSettings::MaxRadius);
            else if (name == "ssao.strength")
                scene.ssao.strength = Number(args[0], 0, OcclusionSettings::MaxStrength);
            else if (name == "post.dither") scene.post.dithering = Flag(args[0]);
            else if (name == "render.path") {
                if (args[0] != "forward" && args[0] != "deferred")
                    throw std::invalid_argument("Expected forward or deferred.");
                scene.deferred = args[0] == "deferred";
            } else if (name == "render.view") {
                if (args[0] != "final" && args[0] != "ssao")
                    throw std::invalid_argument("Expected final or ssao.");
                scene.showOcclusion = args[0] == "ssao";
            } else if (name == "post.tone") scene.post.tone = ParseTone(args[0]);
            else if (name == "post.exposure")
                scene.post.exposure = Number(args[0],PostSettings::MinEV,PostSettings::MaxEV);
            else if (name == "light.points") light.shadowPoints = Whole(args[0], 1, AreaLight::MaxShadowPoints);
            else if (name == "light.sweep") light.SetSweeping(Flag(args[0]));
            else if (name == "light.phase") light.Seek(Number(args[0], 0, 1));
            else if (name == "light.color") light.color = rgb();
            else if (name == "camera.rotation") camera.SetOrbit(yaw(), pitch(1), camera.Radius());
            else if (name == "camera.yaw") camera.SetOrbit(yaw(), camera.Pitch(), camera.Radius());
            else if (name == "camera.pitch") camera.SetOrbit(camera.Yaw(), pitch(0), camera.Radius());
            else if (name == "camera.fov")
                camera.SetFov(Number(args[0], Camera::MinFov, Camera::MaxFov));
            else if (name == "camera.sensitivity")
                camera.SetSensitivity(Number(args[0], Camera::MinSensitivity, Camera::MaxSensitivity));
            else if (name == "camera.mode") {
                if (args[0] == "walk") camera.mode = Camera::Mode::Walk;
                else if (args[0] == "fly") camera.mode = Camera::Mode::Fly;
                else throw std::invalid_argument("Expected walk or fly.");
            } else if (name == "camera.smoothing") camera.smoothing = Flag(args[0]);
            else if (name == "camera.inverty") camera.invertY = Flag(args[0]);
            else if (name == "camera.speed")
                camera.SetSpeed(Number(args[0], Camera::MinSpeed, Camera::MaxSpeed));
            else if (name == "camera.position")
                camera.SetPosition({Number(args[0], -100000, 100000), Number(args[1], -100000, 100000),
                                    Number(args[2], -100000, 100000)});
            else if (name == "camera.radius")
                camera.SetOrbit(camera.Yaw(), camera.Pitch(),
                                Number(args[0], Camera::MinRadius, Camera::MaxRadius));
        }
    } catch (const std::exception& error) {
        return std::format("[ERROR] {}: {}", name, error.what());
    }
    const auto formatColor = [](const cy::Vec3f& c) { return std::format("({},{},{})", c.x, c.y, c.z); };
    const auto describe = [&](int index) {
        const auto& l = scene.lights[index];
        auto text = std::format("[LIGHT] width={} height={} intensity={} color={} sweep={} phase={:.6f} x={:.3f}",
            l.Width(), l.Height(), l.Intensity(), formatColor(l.color),
            l.Sweeping() ? "on" : "off", l.Phase(), l.Center().x);
        text += std::format(" shape={} yaw={} pitch={} roll={}",AreaLight::Keys[int(l.shape)],l.yaw,l.pitch,l.roll);
        text += std::format(" points={}",l.shadowPoints);
        if (!l.name.empty()) text+=std::format(" name=\"{}\"",l.name);
        if (l.Radial()) text+=std::format(" radius={}",l.Radius());
        if (l.shape==AreaLight::Shape::Star) text+=std::format(" inner={}",l.Radius()*l.innerRatio);
        if (l.shape==AreaLight::Shape::Polygon) text+=std::format(" sides={}",l.sides);
        if (l.shape==AreaLight::Shape::Ellipse) text+=std::format(" radii=({},{})",l.Radius(),l.Height()*.5f);
        return text+std::format(" position={} enabled={} light={}/{}",formatColor(l.position),
                                l.enabled ? "on" : "off",index+1,scene.lights.size());
    };
    std::string lightInfo;
    if (name.starts_with("light.") && name != "light.list") lightInfo = describe(scene.selected);
    else for (int i=0; i<int(scene.lights.size()); ++i) lightInfo += (i ? "\n" : "")+describe(i);
    auto materialInfo = std::format("[MATERIAL] {} roughness={} base={} metallic={} f0={} ambient={} "
        "normalStrength={} depth={} pom={} flipY={} tiling=({},{}) offset=({},{})",
        floor.preset, floor.Roughness(), formatColor(floor.base), floor.metallic, floor.f0, floor.ambient,
        floor.normalStrength,floor.heightScale,floor.pom,floor.flipGreen,
        floor.tiling.x,floor.tiling.y,floor.offset.x,floor.offset.y);
    if (!floor.legacy) materialInfo += std::format(" gain={}",floor.albedoGain);
    if (!floor.legacy) materialInfo += floor.fresnel ? " fresnel=on" : " fresnel=off";
    if (!floor.legacy && floor.fresnel) materialInfo += floor.refine ? " refine=on" : " refine=off";
    if (floor.legacy) materialInfo += " legacy diffuse="+formatColor(floor.diffuse)+" specular="+formatColor(floor.specular);
    if (name=="info" || name=="material.info" || name=="material.map" || name=="material.import") {
      for (int i=0; i<Material::Count; ++i) {
        const auto& map = floor.maps[i];
        materialInfo += std::format("\n  {} {} {}", Material::Keys[i], map.enabled ? "on":"off",
            map.image ? Utf8(map.path) : map.path.empty() ? "-" : "(missing)");
    }
    }
    const auto& pos = camera.Position();
    const auto cameraInfo = std::format("[CAMERA] yaw={} pitch={} radius={} position=({},{},{}) speed={} "
        "fov={} sensitivity={} mode={} smoothing={} invertY={}",
        camera.Yaw(), camera.Pitch(), camera.Radius(), pos.x, pos.y, pos.z, camera.Speed(),
        camera.Fov(), camera.Sensitivity(), camera.mode == Camera::Mode::Walk ? "walk" : "fly",
        camera.smoothing, camera.invertY);
    const auto postInfo = std::format("[POST] HDR RGBA16F | exposure={} EV tone={} dither={}",
        scene.post.exposure, PostSettings::Keys[int(scene.post.tone)], scene.post.dithering ? "on" : "off");
    const auto shadowInfo = std::format("[SHADOW] enabled={} bias={} texels",
        scene.shadow.enabled ? "on" : "off", scene.shadow.bias);
    const auto ssaoInfo = std::format("[SSAO] enabled={} radius={} strength={}{}",
        scene.ssao.enabled ? "on" : "off", scene.ssao.radius, scene.ssao.strength,
        scene.deferred ? "" : " (needs path=deferred)");
    const auto renderInfo = std::format("[RENDER] view={} path={}",
        !scene.showOcclusion ? "final" : !scene.deferred ? "ssao (needs path=deferred)" :
        scene.ssao.enabled ? "ssao" : "ssao (needs ssao.enabled=on)",
        scene.deferred ? "deferred" : "forward");
    if (name.starts_with("render.")) return renderInfo;
    if (name.starts_with("shadow.")) return shadowInfo;
    if (name.starts_with("ssao.")) return ssaoInfo;
    if (name.starts_with("post.")) return postInfo;
    if (name.starts_with("light.")) return lightInfo;
    if (name.starts_with("material.")) return materialInfo;
    if (name.starts_with("camera.")) return cameraInfo;
    return prefix + lightInfo + '\n' + materialInfo + '\n' + cameraInfo + '\n' + postInfo + '\n' + shadowInfo + '\n' + ssaoInfo + '\n' + renderInfo;
}
