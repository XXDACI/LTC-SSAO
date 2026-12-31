#pragma once
#include <cyVector.h>
#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

struct FloorImage {
    unsigned width, height;
    std::vector<unsigned char> pixels;
};

struct FloorMap {
    bool operator==(const FloorMap&) const = default; // Compares the image pointer, not its pixels.
    std::filesystem::path path;
    std::shared_ptr<const FloorImage> image;
    bool enabled = true;
};

class Material {
public:
    bool operator==(const Material&) const = default;
    enum Slot { Base, Normal, Rough, Metal, AO, Height, Count };
    static constexpr const char* Keys[] = {"base","normal","roughness","metallic","ao","height"};
    static constexpr const char* Labels[] = {"Base color","Normal","Roughness","Metallic","AO","Height"};
    struct Preset {
        const char* key;
        const char* label;
        unsigned rgb;
        float metallic, roughness;
        const char* folder = nullptr;
        float relief = 0.04f;
        float albedoGain = 1, f0 = .04f;
    };
    static const std::vector<Preset>& Presets();
    void Select(std::string_view key);
    void ResetParameters();
    void Import(int slot, const std::filesystem::path& path);
    void Clear(int slot);
    static int FindSlot(std::string_view name);

    static constexpr float MinRoughness = 0.02f;
    float Roughness() const { return roughness_; }
    void SetRoughness(float value);

    // Keep LTC1-4 colors separate so reloading an old scene is lossless.
    bool legacy = false;
    bool refine = true; // Finite-light Fresnel fit and filtered normal variance.
    bool fresnel = true; // Off restores Phase 5 constant-F0 shading.
    cy::Vec3f diffuse{1,1,1}, specular{1,1,1};
    std::string preset = "plain";
    cy::Vec3f base{1,1,1};
    float metallic = 0, f0 = 0.04f, ambient = 0.02f;
    float albedoGain = 1; // Linear base map only. One preserves the source texture.
    float normalStrength = 1, heightScale = 0.04f;
    cy::Vec2f tiling{1,1}, offset{0,0};
    bool pom = false, flipGreen = false;
    std::array<FloorMap,Count> maps;
private:
    float roughness_ = 0.25f;
};
