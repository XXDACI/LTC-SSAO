#include "Model.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <tuple>

namespace {
using V = cy::Vec3d;
using Index = std::uint32_t;
constexpr size_t MaxVertices=2000000;
constexpr size_t MaxIndices=9000000;

int Integer(std::string_view token)
{
    if (token.starts_with('+')) token.remove_prefix(1);
    int value{};
    const auto end=token.data()+token.size();
    auto r=std::from_chars(token.data(),end,value);
    if (r.ec!=std::errc{} || r.ptr!=end) throw std::runtime_error("Expected integer.");
    return value;
}

int Resolve(std::string_view text, size_t count)
{
    const int raw=Integer(text);
    const int index=raw>0 ? raw-1 : int(count)+raw;
    if (index<0 || index>=int(count)) throw std::runtime_error("OBJ index out of range.");
    return index;
}

double Number(std::istringstream& in)
{
    std::string token;
    double x{};
    if (!(in>>token)) throw std::runtime_error("Missing coordinate.");
    const auto end=token.data()+token.size();
    auto r=std::from_chars(token.data()+(token[0]=='+'),end,x);
    if (r.ec!=std::errc{} || r.ptr!=end || !std::isfinite(x) || std::abs(x)>1e20)
        throw std::runtime_error("Invalid coordinate.");
    return x;
}

struct Corner {
    int p, uv=-1, n=-1;
};

struct Obj {
    std::vector<V> positions,normals;
    std::vector<cy::Vec2f> uvs;
    // OBJ has independent position, UV and normal indices. The GPU needs one.
    std::map<std::tuple<int,int,int,int>,Index> lookup;
    std::map<std::pair<int,int>,V> generated;
    std::vector<Corner> face;
    ModelData data;
    int smoothing=0, line=0;
    V minimum{1e30},maximum{-1e30};

    Corner ParseCorner(std::string_view field) const
    {
        auto slash=field.find('/');
        Corner c{Resolve(field.substr(0,slash),positions.size())};
        if (slash==field.npos) return c;
        field.remove_prefix(slash+1);
        slash=field.find('/');
        if (slash!=0) c.uv=Resolve(field.substr(0,slash),uvs.size());
        if (slash!=field.npos) c.n=Resolve(field.substr(slash+1),normals.size());
        return c;
    }

    void AddFace()
    {
        if (face.size()<3) throw std::runtime_error("Face needs three corners.");
        if (data.indices.size()+3*(face.size()-2)>MaxIndices)
            throw std::runtime_error("Too many triangles.");
        const auto origin=positions[face[0].p];
        V area(0.);
        for (size_t i=2;i<face.size();++i)
            area+=(positions[face[i-1].p]-origin).Cross(positions[face[i].p]-origin);
        if (!(area.LengthSquared()>0)) throw std::runtime_error("Degenerate face.");

        std::vector<Index> ring;
        ring.reserve(face.size());
        for (const auto& c : face) {
            const auto& p=positions[c.p];
            const int group=c.n>=0 ? 0 : (smoothing>0 ? smoothing : -line);
            if (group) generated.try_emplace({c.p,group},V(0.)).first->second+=area;
            auto [it,fresh]=lookup.try_emplace({c.p,c.uv,c.n,group},Index(data.vertices.size()));
            if (fresh) {
                if (data.vertices.size()>=MaxVertices) throw std::runtime_error("Too many vertices.");
                for (int k=0;k<3;++k) {
                    minimum[k]=std::min(minimum[k],p[k]);
                    maximum[k]=std::max(maximum[k],p[k]);
                }
                data.vertices.push_back({{}, {}, c.uv<0 ? cy::Vec2f(0.f) : uvs[c.uv]});
                data.generated+=group!=0;
                data.textured+=c.uv>=0;
            }
            ring.push_back(it->second);
        }
        // Ear clipping in the plane perpendicular to the face normal. Use
        // the original 3D points for the sign test, preserving winding.
        auto side=[&](size_t a,size_t b,size_t c) {
            const auto& p=positions[face[a].p];
            return (positions[face[b].p]-p).Cross(positions[face[c].p]-p).Dot(area);
        };
        while (ring.size()>3) {
            const size_t n=ring.size();
            bool found=false;
            for (size_t i=0;i<n && !found;++i) {
                const size_t a=(i+n-1)%n,b=i,c=(i+1)%n;
                if (side(a,b,c)<=0) continue;
                bool contains=false;
                for (size_t j=0;j<n;++j) {
                    if (j==a || j==b || j==c) continue;
                    if (side(a,b,j)>=0 && side(b,c,j)>=0 && side(c,a,j)>=0) {
                        contains=true;
                        break;
                    }
                }
                if (contains) continue;
                data.indices.insert(data.indices.end(),{ring[a],ring[b],ring[c]});
                face.erase(face.begin()+i);
                ring.erase(ring.begin()+i);
                found=true;
            }
            if (!found) throw std::runtime_error("Cannot triangulate face.");
        }
        if (side(0,1,2)<=0) throw std::runtime_error("Invalid triangle.");
        data.indices.insert(data.indices.end(),ring.begin(),ring.end());
    }

    void Parse(std::istream& file)
    {
        std::string text,op;
        std::istringstream in;
        while (std::getline(file,text)) {
            ++line;
            if (text.size()>1024*1024) throw std::runtime_error("OBJ line too long.");
            if (line==1 && text.starts_with("\xef\xbb\xbf")) text.erase(0,3);
            if (auto hash=text.find('#');hash!=text.npos) text.resize(hash);
            in.clear();
            in.str(text);
            if (!(in>>op)) continue;
            if (op=="v" || op=="vn") {
                V v{Number(in),Number(in),Number(in)};
                if (op=="v") positions.push_back(v);
                else normals.push_back(v);
            } else if (op=="vt") {
                const float u=float(Number(in));
                in>>std::ws;
                uvs.emplace_back(u,in.eof() ? 0.f : float(Number(in)));
            } else if (op=="s") {
                std::string token;
                in>>token;
                smoothing=token=="off" ? 0 : token=="on" ? 1 : Integer(token);
                if (smoothing<0) throw std::runtime_error("Invalid smoothing group.");
            } else if (op=="f") {
                face.clear();
                std::string field;
                while (in>>field) {
                    if (face.size()>=256) throw std::runtime_error("Split faces larger than 256 corners.");
                    face.push_back(ParseCorner(field));
                }
                AddFace();
            }
            if (std::max({positions.size(),normals.size(),uvs.size()})>MaxVertices)
                throw std::runtime_error("Too many source attributes.");
        }
        if (file.bad() || data.indices.empty()) throw std::runtime_error("No readable mesh faces.");
        V extent=maximum-minimum;
        const double scale=2./extent.Max();
        V pivot=(minimum+maximum)*.5;
        pivot.y=minimum.y;
        data.dimensions=cy::Vec3f(extent*scale);
        for (const auto& [key,id] : lookup) {
            const auto [p,uv,n,group]=key;
            V direction=group ? generated.at({p,group}) : normals[n];
            if (!(direction.LengthSquared()>0)) throw std::runtime_error("Zero normal. Check face winding.");
            data.vertices[id].position=cy::Vec3f((positions[p]-pivot)*scale);
            data.vertices[id].normal=cy::Vec3f(direction.GetNormalized());
        }
    }
};
} // namespace

ModelData ReadObj(const std::filesystem::path& file)
{
    auto ext=file.extension().wstring();
    for (auto& c:ext) if (c>=L'A' && c<=L'Z') c+=L'a'-L'A';
    if (ext!=L".obj") throw std::runtime_error("Expected a Wavefront .obj file.");
    if (!std::filesystem::is_regular_file(file)) throw std::runtime_error("OBJ file not found.");
    if (std::filesystem::file_size(file)>128*1024*1024)
        throw std::runtime_error("OBJ exceeds 128 MiB.");
    std::ifstream input(file,std::ios::binary);
    if (!input) throw std::runtime_error("Cannot open OBJ.");
    Obj obj;
    try { obj.Parse(input); }
    catch (const std::runtime_error& e) {
        throw std::runtime_error(std::format("OBJ line {}: {}",obj.line,e.what()));
    }
    return std::move(obj.data);
}
