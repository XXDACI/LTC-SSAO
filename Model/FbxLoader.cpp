#include "Model.h"
#include "Dependencies/ufbx/ufbx.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>

namespace {
using V = cy::Vec3d;
constexpr size_t MaxIndices = 9000000, MaxVertices = 2000000;

bool Finite(ufbx_vec3 v)
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

struct StaticMesh {
    ModelData data;
    std::vector<V> positions;
    V lo{1e30}, hi{-1e30};

    void Append(const ufbx_node& node)
    {
        const auto* mesh = node.mesh;
        if (!mesh || !mesh->num_triangles) return;
        if (mesh->num_indices > MaxIndices ||
            mesh->num_triangles > (MaxIndices - data.indices.size()) / 3)
            throw std::runtime_error("FBX exceeds the triangle limit.");
        const auto& world = node.geometry_to_world;
        const auto normalMatrix = ufbx_matrix_for_normals(&world);
        const bool mirrored = ufbx_matrix_determinant(&world) < 0;
        // FBX normals and UVs belong to polygon corners, not control points.
        std::vector<uint32_t> remap(mesh->num_indices, UINT32_MAX);
        std::vector<uint32_t> tri(mesh->max_face_triangles * 3);
        auto emit = [&](uint32_t corner) {
            auto& index = remap.at(corner);
            if (index == UINT32_MAX) {
                if (data.vertices.size() >= MaxVertices)
                    throw std::runtime_error("FBX exceeds the vertex limit.");
                const auto p = ufbx_transform_position(&world,
                    ufbx_get_vertex_vec3(&mesh->vertex_position,corner));
                const auto n = ufbx_transform_direction(&normalMatrix,
                    ufbx_get_vertex_vec3(&mesh->vertex_normal,corner));
                const V pos(p.x,p.y,p.z), normal(n.x,n.y,n.z);
                if (!Finite(p) || !Finite(n) || normal.LengthSquared() <= 0 ||
                    !std::isfinite(normal.LengthSquared()))
                    throw std::runtime_error("Invalid FBX position or normal.");
                for (int i=0;i<3;++i) {
                    if (std::abs(pos[i]) > 1e20) throw std::runtime_error("FBX coordinate out of range.");
                    lo[i]=std::min(lo[i],pos[i]);
                    hi[i]=std::max(hi[i],pos[i]);
                }
                cy::Vec2f uv(0.f,0.f);
                if (mesh->vertex_uv.exists) {
                    const auto t = ufbx_get_vertex_vec2(&mesh->vertex_uv,corner);
                    uv = cy::Vec2f(float(t.x),float(t.y));
                    if (!std::isfinite(uv.x) || !std::isfinite(uv.y))
                        throw std::runtime_error("Invalid FBX UV.");
                    ++data.textured;
                }
                if (mesh->generated_normals) ++data.generated;
                index=uint32_t(data.vertices.size());
                positions.push_back(pos);
                data.vertices.push_back({cy::Vec3f(0.f),cy::Vec3f(normal.GetNormalized()),uv});
            }
            data.indices.push_back(index);
        };
        for (const auto face : mesh->faces) {
            if (face.num_indices < 3) continue;
            const auto count = ufbx_triangulate_face(tri.data(),tri.size(),mesh,face);
            if (!count) throw std::runtime_error("Failed to triangulate FBX face.");
            for (size_t i=0;i<3*count;i+=3) {
                emit(tri[i]);
                emit(tri[i+(mirrored ? 2 : 1)]);
                emit(tri[i+(mirrored ? 1 : 2)]);
            }
        }
    }

    ModelData Finish()
    {
        const V extent=hi-lo;
        if (data.indices.empty() || extent.Max() < 1e-20)
            throw std::runtime_error("No usable FBX mesh.");
        // Normalize the full assembly once to retain the relative placement of parts.
        const double scale=2./extent.Max();
        V pivot=(lo+hi)*.5;
        pivot.y=lo.y;
        data.dimensions=cy::Vec3f(extent*scale);
        for (size_t i=0;i<positions.size();++i)
            data.vertices[i].position=cy::Vec3f((positions[i]-pivot)*scale);
        return std::move(data);
    }
};
}

ModelData ReadFbx(const std::filesystem::path& file)
{
    std::ifstream input(file,std::ios::binary|std::ios::ate);
    if (!input) throw std::runtime_error("Cannot open FBX.");
    const auto size=input.tellg();
    if (size<=0 || size>128*1024*1024) throw std::runtime_error("Empty FBX or over 128 MiB.");
    std::vector<char> bytes(static_cast<size_t>(size));
    input.seekg(0);
    if (!input.read(bytes.data(),bytes.size())) throw std::runtime_error("Cannot read FBX.");
    ufbx_load_opts opts{};
    opts.file_format=UFBX_FILE_FORMAT_FBX;
    opts.target_axes=ufbx_axes_right_handed_y_up;
    opts.generate_missing_normals=true;
    opts.ignore_animation=true;
    opts.ignore_embedded=true;
    opts.load_external_files=false;
    opts.node_depth_limit=256;
    opts.temp_allocator.memory_limit=256*1024*1024;
    opts.result_allocator.memory_limit=512*1024*1024;
    ufbx_error error{};
    std::unique_ptr<ufbx_scene,decltype(&ufbx_free_scene)> scene(
        ufbx_load_memory(bytes.data(),bytes.size(),&opts,&error),ufbx_free_scene);
    if (!scene) {
        char reason[512]{};
        ufbx_format_error(reason,sizeof reason,&error);
        throw std::runtime_error(std::string("FBX: ")+reason);
    }
    StaticMesh result;
    for (auto* node : scene->nodes) result.Append(*node);
    return result.Finish();
}
