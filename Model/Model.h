#pragma once
#include <cyVector.h>
#include <cyMatrix.h>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>
#include <string>

struct ModelVertex {
    cy::Vec3f position, normal;
    cy::Vec2f uv;
};

struct ModelData {
    std::vector<ModelVertex> vertices;
    std::vector<std::uint32_t> indices;
    size_t generated = 0, textured = 0;
    cy::Vec3f dimensions;
};

// Parse/validate without a GL context. Positions are Y-up, centered on the floor.
ModelData ReadObj(const std::filesystem::path& file);

ModelData ReadFbx(const std::filesystem::path& file);

class Model {
public:
    struct Preset { const char* label; const char* path; };
    inline static constexpr Preset Presets[] = {
        {"Vase", "Assets/Models/Flute.obj"},
        {"Utah Teapot", "Assets/Models/utah_teapot.obj"},
        {"Torus", "Assets/Models/Torus.obj"}
    };
    const Preset* Builtin() const { return preset_; }
    const std::filesystem::path& Path() const { return path_; }
    const std::string& Name() const { return name_; }
    static std::shared_ptr<const Model> Load(const std::filesystem::path& path);
    ~Model();
    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;
    struct Pose {
        cy::Matrix3f rotation;
        cy::Vec3f translation, center;
    };
    Pose Placement(cy::Vec3f position, cy::Vec3f degrees, float scale) const;
    void Draw() const;
    std::string Info() const;
    float Height() const { return dimensions_.y; }
    // Bounding sphere around Pose::center, before scaling.
    float Radius() const { return dimensions_.Length()*.5f; }

private:
    Model() = default;
    const Preset* preset_ = nullptr;
    std::filesystem::path path_;
    std::string name_;
    cy::Vec3f dimensions_;
    std::vector<cy::Vec3f> positions_;
    // The renderer and editor both run on the GL thread.
    mutable cy::Vec3f cachedUp_{0.f,1.f,0.f};
    mutable float cachedBottom_=0.f;
    size_t vertices_=0, generated_=0, textured_=0;
    unsigned vao_=0, vbo_=0, ebo_=0;
    int count_=0;
};
