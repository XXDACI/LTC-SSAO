#include <GL/glew.h>
#include "Model.h"
#include <format>
#include <algorithm>
#include <numbers>
#include <stdexcept>

std::shared_ptr<const Model> Model::Load(const std::filesystem::path& path)
{
    auto ext=path.extension().wstring();
    for (auto& c:ext) if (c>=L'A' && c<=L'Z') c+=L'a'-L'A';
    if (ext!=L".obj" && ext!=L".fbx") throw std::runtime_error("Select an OBJ or FBX model.");
    const auto data = ext==L".fbx" ? ReadFbx(path) : ReadObj(path);
    // Own all new objects before changing the scene. An exception releases only
    // the candidate. Both command sources execute on the main GL thread.
    std::shared_ptr<Model> next(new Model);
    next->path_=std::filesystem::absolute(path);
    for (const auto& preset : Presets) {
        std::error_code ec;
        if (std::filesystem::equivalent(path,preset.path,ec)) {
            next->preset_=&preset;
            break;
        }
    }
    const auto name=path.filename().u8string();
    next->name_.assign(name.begin(),name.end());
    next->vertices_=data.vertices.size();
    next->dimensions_=data.dimensions;
    next->positions_.reserve(data.vertices.size());
    for (const auto& vertex:data.vertices) next->positions_.push_back(vertex.position);
    next->count_=int(data.indices.size());
    next->generated_=data.generated;
    next->textured_=data.textured;
    glGenVertexArrays(1,&next->vao_);
    glGenBuffers(1,&next->vbo_);
    glGenBuffers(1,&next->ebo_);
    glBindVertexArray(next->vao_);
    glBindBuffer(GL_ARRAY_BUFFER,next->vbo_);
    glBufferData(GL_ARRAY_BUFFER,data.vertices.size()*sizeof(ModelVertex),data.vertices.data(),GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,next->ebo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,data.indices.size()*sizeof(std::uint32_t),data.indices.data(),GL_STATIC_DRAW);
    const auto attribute=[](unsigned location, int count, size_t offset) {
        glEnableVertexAttribArray(location);
        glVertexAttribPointer(location,count,GL_FLOAT,GL_FALSE,sizeof(ModelVertex),
                              reinterpret_cast<const void*>(offset));
    };
    attribute(0,3,offsetof(ModelVertex,position));
    attribute(1,3,offsetof(ModelVertex,normal));
    attribute(2,2,offsetof(ModelVertex,uv));
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER,0);
    if (glGetError()!=GL_NO_ERROR) throw std::runtime_error("Model upload failed.");
    return next;
}

Model::Pose Model::Placement(cy::Vec3f position, cy::Vec3f degrees, float scale) const
{
    const auto angles=degrees*(std::numbers::pi_v<float>/180.f);
    const auto rotation=cy::Matrix3f::RotationXYZ(angles.x,angles.y,angles.z);
    // The world Y of each rotated vertex is dot(up,vertex). Only tilts
    // that change this direction require scanning the original mesh.
    const auto up=rotation.GetRow(1);
    if (up!=cachedUp_) {
        float bottom=up.Dot(positions_.front());
        for (const auto& p:positions_) bottom=(std::min)(bottom,up.Dot(p));
        cachedBottom_=bottom;
        cachedUp_=up;
    }
    // Rotate about the bounding-box center in XZ. Position Y is the
    // elevation of the lowest point, even for an asymmetric mesh.
    const auto offset=rotation*cy::Vec3f(0.f,Height()*.5f*scale,0.f);
    const auto translation=position-cy::Vec3f(offset.x,cachedBottom_*scale,offset.z);
    return {rotation,translation,translation+offset};
}

Model::~Model()
{
    if (vao_) glDeleteVertexArrays(1,&vao_);
    if (vbo_) glDeleteBuffers(1,&vbo_);
    if (ebo_) glDeleteBuffers(1,&ebo_);
}

void Model::Draw() const
{
    glBindVertexArray(vao_);
    glDrawElements(GL_TRIANGLES,count_,GL_UNSIGNED_INT,nullptr);
    glBindVertexArray(0);
}

std::string Model::Info() const
{
    return std::format("[MODEL] {} | {} vertices, {} triangles, {} generated normals, {} UVs | size {:.2f} x {:.2f} x {:.2f}",
                       name_,vertices_,count_/3,generated_,textured_,dimensions_.x,dimensions_.y,dimensions_.z);
}
