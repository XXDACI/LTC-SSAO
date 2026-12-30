#define NOMINMAX
// Deterministic area quadrature for a vertical rectangle at z=-d.
// Probe the production linear pass directly, before display mapping.
#include "Renderer/Renderer.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
constexpr double pi = std::numbers::pi;
struct Case {
    const char* name;
    double degrees, roughness;
    double x = 0, y = 2.5, d = 2.5, w = 2.5, h = 2.5;
};
struct Result { double diffuse = 0, ltc = 0, ggx = 0, ggxFresnel = 0; };
void check(bool ok, const char* msg) { if (!ok) throw std::runtime_error(msg); }

// CPU bilinear sampling from DDS bytes, independent of GL sampler setup.
template<int channels>
struct Table {
    std::vector<float> a;
    explicit Table(const char* path) : a(64*64*channels) {
        std::ifstream f(path, std::ios::binary);
        f.seekg(148);
        f.read(reinterpret_cast<char*>(a.data()), a.size()*sizeof(float));
        check(f.good(), "LTC reference DDS read failed");
        for (float v : a) check(std::isfinite(v), "non-finite LUT");
    }
    double sample(double u, double v, int channel) const {
        const double x = 63*u, y = 63*v;
        const int i = std::min(62, int(x)), j = std::min(62, int(y));
        auto row = [&](int r) {
            const int k = (64*r+i)*channels + channel;
            return std::lerp(double(a[k]), double(a[k+channels]), x-i);
        };
        return std::lerp(row(j), row(j+1), y-j);
    }
};

Result integrate(const Case& c, const Table<4>& matrix, const Table<2>& amp, int steps)
{
    Result s;
    const double theta = c.degrees*pi/180, nv = std::cos(theta), vz = std::sin(theta);
    const double r = c.roughness, t = c.degrees/90;
    const double a = matrix.sample(r,t,0), b = matrix.sample(r,t,1);
    const double k = matrix.sample(r,t,2), m = matrix.sample(r,t,3);
    const double scale = amp.sample(r,t,0)*k*(a-b*m)/pi;
    const double alpha2 = r*r*r*r;
    const double sqrtV = std::sqrt(alpha2 + (1-alpha2)*nv*nv);
    const double area = c.w*c.h/(steps*steps);
    for (int j=0; j<steps; ++j) {
        const double y = c.y + c.h*((j+0.5)/steps-0.5);
        if (y <= 0) continue;
        for (int i=0; i<steps; ++i) {
            const double x = c.x + c.w*((i+0.5)/steps-0.5);
            const double len2 = x*x + y*y + c.d*c.d;
            const double invLen = 1/std::sqrt(len2);
            const double nl = y*invLen;
            const double dw = area*c.d*invLen/len2;
            s.diffuse += nl*dw/pi;
            // Evaluate the density directly, with no edge integral or polygon clipping.
            // V lies in the YZ plane, so the local axes are +Z, +X, +Y.
            const double tx = -c.d + m*y, ty = k*x, tz = -b*c.d + a*y;
            const double q = tx*tx + ty*ty + tz*tz;
            if (tz > 0) s.ltc += scale*tz*area*c.d/(q*q);
            // GGX, height-correlated Smith masking, unit Fresnel.
            const double vh2 = 2*(1 + nv*nl - vz*c.d*invLen);
            const double nh2 = (nv+nl)*(nv+nl)/vh2;
            const double denom = 1 + (alpha2-1)*nh2;
            const double D = alpha2/(pi*denom*denom);
            const double sqrtL = std::sqrt(alpha2 + (1-alpha2)*nl*nl);
            const double ggxCell = dw*D*nl/(2*(nl*sqrtV+nv*sqrtL));
            s.ggx += ggxCell;
            const double vh = 0.5*std::sqrt(vh2);
            s.ggxFresnel += ggxCell*(.04+.96*std::pow(1-vh,5));
        }
    }
    return s;
}
} // namespace

void CheckLtc()
{
    constexpr auto matPath = "Assets/LTC/ltc_mat.dds";
    constexpr auto ampPath = "Assets/LTC/ltc_amp.dds";
    Table<4> mat(matPath);
    Table<2> amp(ampPath);
    constexpr auto pairedPath = "Assets/LTC/ltc_fresnel.dds";
    Table<2> paired(pairedPath);
    for (size_t i=0; i<amp.a.size(); i+=2) {
        check(paired.a[i]==amp.a[i] && paired.a[i+1]>=0 && paired.a[i+1]<=paired.a[i],
              "invalid paired Fresnel table");
    }
    check(paired.sample(.02,0,1)<.0001 && paired.sample(.02,80./90,1)>.35,
          "smooth grazing Fresnel response");
    for (int row = 0; row < 63; ++row) {
        double v = row/63.0;
        check(std::abs(std::atan(mat.sample(0,v,3)) - v*pi/2) < 0.0002, "unexpected LUT angle axis");
    }
    check(std::abs(amp.sample(1,0,0)-(1-std::log(2.0))) < 0.0002, "GGX amplitude at normal incidence");
    Texture matrix, magnitude, schlick;
    check(schlick.LoadLtcDDS("Assets/LTC/ltc_schlick.dds", Texture::LtcTable::Matrix),"Schlick matrix");
    using Kind = Texture::LtcTable;
    check(matrix.LoadLtcDDS(matPath, Kind::Matrix) && magnitude.LoadLtcDDS(pairedPath, Kind::Amplitude),
          "load reference textures");
    // The old amplitude texture has no Fresnel fit in the second channel.
    for (size_t i=1; i<amp.a.size(); i+=2) check(amp.a[i]==0, "unexpected amplitude packing");
    std::ifstream f("Shaders/LTC/light.glsl");
    std::string source((std::istreambuf_iterator<char>(f)), {});
    // Array arguments copy every slot for every pixel, which made each frame several times slower.
    check(!source.empty() && source.find("inout vec3") == std::string::npos && source.find("vec3 local[CAP]") == std::string::npos,
          "light polygon is copied between functions");
    const char* vs = R"(#version 330 core
        layout(location=0) in vec3 pos;
        out vec3 vWorldPos, vNormal;
        void main() { gl_Position=vec4(pos,1); vWorldPos=vec3(0); vNormal=vec3(0,1,0); }
    )";
    cy::GLSLProgram program;
    cy::GLSLShader vertex, fragment;
    check(vertex.Compile(vs,GL_VERTEX_SHADER) &&
          fragment.CompileFileEx("Shaders/LTC/area.frag",GL_FRAGMENT_SHADER) &&
          program.Build(&vertex,&fragment), "build LTC probe");
    Mesh mesh;
    const cy::Vec3f verts[]={{-1,-1,0},{3,-1,0},{-1,3,0}};
    mesh.Upload(verts,GL_STATIC_DRAW);
    GLuint fb, rb;
    glGenFramebuffers(1,&fb);
    glBindFramebuffer(GL_FRAMEBUFFER,fb);
    glGenRenderbuffers(1,&rb);
    glBindRenderbuffer(GL_RENDERBUFFER,rb);
    glRenderbufferStorage(GL_RENDERBUFFER,GL_RGBA32F,1,1);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,rb);
    check(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"probe FBO");
    glViewport(0,0,1,1);
    glDisable(GL_DEPTH_TEST);
    program.Bind();
    matrix.Bind(0);
    magnitude.Bind(1);
    schlick.Bind(8);
    program["ltc_schlick"]=8;
    program["ltc_mat"]=0;
    program["ltc_mag"]=1;
    program["drawEmitter"]=0;
    program["lightCount"]=4;
    program["twoSided"]=0;
    program["lightColor"]=cy::Vec3f(1,1,1);
    program["lightIntensity"]=1.0f;
    // One pixel tests both terms separately and their sum.
    program["diffuseColor"]=cy::Vec3f(1,0,1);
    program["specularColor"]=cy::Vec3f(0,1,1);
    auto pixel = [&](Case c, bool reverse=false, float radius=1.f) {
        const double t=c.degrees*pi/180;
        program["cameraPos"]=cy::Vec3f(0,radius*float(std::cos(t)),radius*float(std::sin(t)));
        program["roughness"]=float(c.roughness);
        const float l=float(c.x-c.w/2), r=float(c.x+c.w/2);
        const float b=float(c.y-c.h/2), h=float(c.y+c.h/2), z=float(-c.d);
        cy::Vec3f p[]={{l,b,z},{l,h,z},{r,h,z},{r,b,z}};
        if (reverse) std::swap(p[1],p[3]);
        program.SetUniform("lightCorners[0]",p,4);
        mesh.Draw();
        std::array<float,4> v;
        glReadPixels(0,0,1,1,GL_RGBA,GL_FLOAT,v.data());
        check(glGetError()==GL_NO_ERROR && v[3]==1 && std::isfinite(v[0]+v[1]+v[2]),"probe readback");
        return v;
    };

    // Independent midpoint quadrature on each center fan triangle. This uses
    // area densities, not the GPU's projected edges, clipping or star sectors.
    std::ofstream shapes("shape-integrals.csv");
    shapes<<"shape,pose,vertices,gpu_diff,cpu_diff,gpu_spec,cpu_spec\n"<<std::setprecision(10);
    constexpr double rTest=.55;
    const double ar=mat.sample(rTest,.5,0), ag=mat.sample(rTest,.5,1);
    const double ab=mat.sample(rTest,.5,2), aa=mat.sample(rTest,.5,3);
    const double factor=amp.sample(rTest,.5,0)*ab*(ar-ag*aa)/pi;
    auto numerical = [&](const AreaLight& light, int n) {
        const auto ring=light.GetCorners();
        const auto center=light.Center();
        double diffuse=0, specular=0;
        for (size_t k=0;k<ring.size();++k) {
            auto u=ring[k]-center, v=ring[(k+1)%ring.size()]-center;
            // Our outline is clockwise. The signed Jacobian already includes
            // foreshortening at the source and vanishes on the back face.
            const double det=(u.y*v.z-u.z*v.y)*center.x+(u.z*v.x-u.x*v.z)*center.y+
                             (u.x*v.y-u.y*v.x)*center.z;
            if (det<=0) continue;
            for (int i=0;i<n;++i) {
                const double s=(i+.5)/n;
                const double w=det*(1-s)/(n*n);
                for (int j=0;j<n;++j) {
                    const double t=(1-s)*(j+.5)/n;
                    const double x=center.x+s*u.x+t*v.x, y=center.y+s*u.y+t*v.y, z=center.z+s*u.z+t*v.z;
                    if (y<=0) continue;
                    const double d2=x*x+y*y+z*z;
                    diffuse+=w*y/(pi*d2*d2);
                    const double X=z+aa*y, Y=ab*x, Z=ag*z+ar*y;
                    const double q=X*X+Y*Y+Z*Z;
                    if (Z>0) specular+=factor*Z*w/(q*q);
                }
            }
        }
        return std::array<double,2>{diffuse,specular};
    };
    program["cameraPos"]=cy::Vec3f(0,1,1);
    program["roughness"]=float(rTest);
    double maxShapeError=0;
    for (auto key:AreaLight::Keys) {
        for (int pose=0;pose<4;++pose) {
            AreaLight light;
            light.SetShape(AreaLight::ParseShape(key));
            light.SetSize(pose==2 ? 7.f : 3.f,pose==2 ? 8.f : 2.f);
            if (pose==1) { light.yaw=32; light.pitch=20; light.roll=23; light.Seek(.07); }
            if (pose==2) { light.yaw=-25; light.pitch=15; light.roll=41; }
            if (pose==3) light.yaw=180;
            const auto ring=light.GetCorners();
            program["lightCount"]=int(ring.size());
            program["starLight"]=int(light.shape==AreaLight::Shape::Star);
            program["lightCenter"]=light.Center();
            program.SetUniform("lightCorners[0]",ring.data(),int(ring.size()));
            mesh.Draw();
            std::array<float,4> out;
            glReadPixels(0,0,1,1,GL_RGBA,GL_FLOAT,out.data());
            const auto cpu=numerical(light,256);
            shapes<<key<<','<<pose<<','<<ring.size()<<','<<out[0]<<','<<cpu[0]<<','<<out[1]<<','<<cpu[1]<<'\n';
            for (int i=0;i<2;++i) {
                check(std::isfinite(out[i]) && out[i]>=0,"nonfinite or negative light integral");
                maxShapeError=std::max(maxShapeError,std::abs(out[i]-cpu[i]));
            }
        }
    }
    std::cout<<"Shape integral max error="<<maxShapeError<<std::endl;
    check(maxShapeError<.0005,"rotated light integral mismatch");
    program["starLight"]=0;
    program["lightCount"]=4;
    const Case cases[] = {
        {"normal",0,.5}, {"smooth",45,.25}, {"medium",45,.5}, {"rough",45,.85},
        {"wide",35,.6,0,2.5,2.5,5,1}, {"offset",55,.4,1.5},
        {"grazing",80,.65,0,1,4,3,1.5}, {"horizon",60,.6,0,1,2.5,3,4},
        {"tiny",40,.45,0,2.5,2.5,.2,.2}, {"far",45,.35,0,10,10},
        {"endpoint",30,1}, {"below",45,.5,0,-2.5}
    };
    std::ofstream out("ltc-check.csv");
    out << "case,degrees,roughness,gpu_diff,cpu_diff,gpu_spec,cpu_ltc,cpu_ggx,abs_fit_error,convergence\n"
        << std::setprecision(10);
    double maxDiff=0, maxSpec=0, maxFit=0, maxConvergence=0;
    for (const auto& c : cases) {
        const auto coarse=integrate(c,mat,amp,256), ref=integrate(c,mat,amp,512);
        const auto v=pixel(c);
        const double conv=std::max({std::abs(coarse.diffuse-ref.diffuse),std::abs(coarse.ltc-ref.ltc),
                                    std::abs(coarse.ggx-ref.ggx)});
        const double fit=std::abs(ref.ltc-ref.ggx);
        out << c.name << ',' << c.degrees << ',' << c.roughness << ',' << v[0] << ',' << ref.diffuse
            << ',' << v[1] << ',' << ref.ltc << ',' << ref.ggx << ',' << fit << ',' << conv << std::endl;
        maxDiff=std::max(maxDiff,std::abs(v[0]-ref.diffuse));
        maxSpec=std::max(maxSpec,std::abs(v[1]-ref.ltc));
        maxFit=std::max(maxFit,fit);
        maxConvergence=std::max(maxConvergence,conv);
        check(std::abs(v[0]+v[1]-v[2])<2e-6f,"linear sum mismatch");
    }
    std::cout << "LTC max absolute errors: diffuse=" << maxDiff << " LTC=" << maxSpec
              << " fit=" << maxFit << " grid delta=" << maxConvergence << std::endl;
    check(maxConvergence<0.00005, "reference needs refinement");
    check(maxDiff<0.0001 && maxSpec<0.0005, "linear shader vs quadrature");
    check(maxFit<0.05,"GGX fit regression on reference cases");
    check(pixel(cases[1],true)[2]==0, "one-sided back");
    program["twoSided"]=1;
    check(std::abs(pixel(cases[1],true)[2]-pixel(cases[1])[2])<1e-5f,"two-sided winding");
    program["twoSided"]=0;
    check(pixel({"under",100,.5})[2]==0, "floor seen from below");
    check(pixel({"touch",45,.5,0,-1,2,2,2})[2]==0, "tangent to floor");
    auto mirror = pixel({"mirror",45,.02});
    check(mirror[1] > .99f && mirror[1] <= 1.0001f, "minimum roughness centered reflection");
    check(pixel({"edge",89.99,.5})[1]>=0, "near grazing");
    const auto reference = pixel(cases[2]);
    program["usePbr"]=1;
    program["baseTint"]=cy::Vec3f(1,.5f,0);
    program["dielectricF0"]=.04f;
    const float gray = std::pow((.5f+.055f)/1.055f,2.4f);
    for (float metal : {0.f, .5f, 1.f}) {
        program["metallic"]=metal;
        auto pbr=pixel(cases[2]);
        int channel=0;
        for (float albedo : {1.f,gray,0.f}) {
            const float expected=(1-metal)*albedo*reference[0]
                + std::lerp(.04f,albedo,metal)*reference[1];
            check(std::abs(pbr[channel++]-expected)<1e-5f,"PBR base, metallic or F0");
        }
    }
    // Isolate Fresnel on black dielectric, then test mixed materials in RGB.
    std::ofstream fresnel("fresnel-check.csv");
    fresnel << "case,angle,r,kS,gpu_spec,cpu_ltc_spec,ggx_schlick,max_rgb_error\n"
            << std::setprecision(10);
    program["useFresnel"]=1;
    double maxRgb=0, maxApprox=0;
    for (const auto& c : cases) {
        const double a=paired.sample(c.roughness,c.degrees/90,0);
        const double b=paired.sample(c.roughness,c.degrees/90,1);
        const double ks=.04*a+.96*b;
        const auto ref=integrate(c,mat,amp,512);
        program["baseTint"]=cy::Vec3f(1,.5f,0);
        double error=0, gpuSpec=0;
        for (float metal : {0.f,.5f,1.f}) {
            program["metallic"]=metal;
            auto v=pixel(c);
            if (metal==0) gpuSpec=v[2];
            int channel=0;
            for (double base : {1.,double(gray),0.}) {
                const double f0=std::lerp(.04,base,double(metal));
                const double k=std::clamp(f0*a+(1-f0)*b,0.,1.);
                const double g=mat.sample(c.roughness,c.degrees/90,1);
                const double coverage=.5*(1+1/std::hypot(1.,g));
                const double d=base*(1-metal)*(1-k*coverage);
                check(k*coverage+d<=1.000001 && d>=0 && (metal!=1 || d==0),"energy split");
                const double expected=d*ref.diffuse+k*ref.ltc/a;
                error=std::max(error,std::abs(v[channel++]-expected));
            }
        }
        maxRgb=std::max(maxRgb,error);
        maxApprox=std::max(maxApprox,std::abs(gpuSpec-ref.ggxFresnel));
        fresnel << c.name << ',' << c.degrees << ',' << c.roughness << ',' << ks << ','
                << gpuSpec << ',' << ks*ref.ltc/a << ',' << ref.ggxFresnel << ',' << error << '\n';
    }
    std::cout << "Fresnel max RGB error=" << maxRgb << " GGX spec difference=" << maxApprox << std::endl;
    check(maxRgb<0.0005,"Fresnel GPU/CPU split");
    check(maxApprox<0.05,"Fresnel approximation regression");
    program["metallic"]=0.f;
    // Keep the floor sample and lamp fixed. Only the direction of V changes.
    program["baseTint"]=cy::Vec3f(0,0,0);
    std::ofstream reflection("reflection.csv");
    reflection << "case,angle,old,new,ggx\n" << std::setprecision(10);
    auto compare = [&](Case c) {
        program["refineReflection"]=0;
        const double old=pixel(c)[0];
        program["refineReflection"]=1;
        const double now=pixel(c)[0];
        const double ref=integrate(c,mat,amp,512).ggxFresnel;
        reflection << c.name << ',' << c.degrees << ',' << old << ',' << now << ',' << ref << '\n';
        check(std::abs(now-ref)<std::abs(old-ref) && std::abs(now-ref)<.1*ref,
              "finite-light Fresnel convergence");
    };
    for (double z : {2.,8.,20.,60.})
        compare({"retreat",std::atan2(z,2.)*180/pi,.45,0,2.5,2.5,2.5,2.5});
    // Separate changing distance along one ray from changing the viewing angle.
    Case fixed{"fixed",45,.45};
    const float nearValue=pixel(fixed)[0];
    const float farValue=pixel(fixed,false,32.f)[0];
    fixed.y=fixed.d=10;
    const float farLight=pixel(fixed)[0];
    std::cout << "Distance test: " << nearValue << " vs " << farValue
              << " vs moving lamp " << farLight << std::endl;
    check(std::abs(nearValue-farValue)<1e-6 && farLight<nearValue*.5f,
          "ray radiance invariant vs finite light subtended angle");
    compare(cases[6]); // The low lamp used to look too dim.
    program["baseTint"]=cy::Vec3f(1,1,1);
    program["twoSided"]=1;
    // White furnace: upper half of the unit cube, all faces emit unit radiance.
    // Test the actual polygon integration including clipping, without ambient fill.
    using V=cy::Vec3f;
    const V faces[5][4] = {
        {{-1,1,-1},{-1,1,1},{1,1,1},{1,1,-1}},
        {{-1,0,-1},{-1,1,-1},{1,1,-1},{1,0,-1}},
        {{-1,0,1},{-1,1,1},{1,1,1},{1,0,1}},
        {{-1,0,-1},{-1,1,-1},{-1,1,1},{-1,0,1}},
        {{1,0,-1},{1,1,-1},{1,1,1},{1,0,1}}
    };
    std::ofstream furnace("white-furnace.csv");
    furnace << "angle,roughness,metallic,phase5,refined\n" << std::setprecision(9);
    auto sumFaces = [&](bool enabled) {
        program["useFresnel"]=int(enabled);
        double sum=0;
        for (const auto& face : faces) {
            program.SetUniform("lightCorners[0]",face,4);
            mesh.Draw();
            std::array<float,4> v;
            glReadPixels(0,0,1,1,GL_RGBA,GL_FLOAT,v.data());
            check(glGetError()==GL_NO_ERROR && v[0]>=0 && std::isfinite(v[0]),"furnace readback");
            sum+=v[0];
        }
        return sum;
    };
    double peak=0, oldPeak=0;
    int count=0;
    for (int degree : {0,30,60,75,80,85,89}) {
        const double t=degree*pi/180;
        program["cameraPos"]=V(0,float(std::cos(t)),float(std::sin(t)));
        for (float r : {.02f,.1f,.25f,.5f,.85f,1.f}) {
            program["roughness"]=r;
            for (float m : {0.f,.5f,1.f}) {
                program["metallic"]=m;
                double before=sumFaces(false), after=sumFaces(true);
                oldPeak=std::max(oldPeak,before);
                peak=std::max(peak,after);
                ++count;
                furnace << degree << ',' << r << ',' << m << ',' << before << ',' << after << '\n';
                check(after<=1.0005,"white furnace gained energy");
                if (m==0) check(after>.9995,"white dielectric lost energy");
            }
        }
    }
    check(oldPeak>1.03,"white furnace baseline did not expose the old excess");
    std::cout << std::setprecision(9) << "Furnace samples=" << count
              << " before=" << oldPeak << " after=" << peak << std::endl;
    check(pixel({"below",45,.25,0,-3})[0]==0,"Fresnel light leak");
    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    glDeleteFramebuffers(1,&fb);
    glDeleteRenderbuffers(1,&rb);
}
