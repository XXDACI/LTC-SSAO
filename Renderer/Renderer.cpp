#include "Renderer.h"
#include "Model/Model.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

// Aim a camera at the occluder from any point on the light. Only the model
// casts shadows, so a tight frustum spends every texel on it.
Renderer::LightView Renderer::ViewFrom(const cy::Vec3f& eye, const cy::Vec3f& facing,
                                       const cy::Vec3f& center, float radius, int size)
{
    auto forward = center - eye;
    const float distance = forward.Length();
    float slope = 4.f; // tan(76 degrees), used when the light is inside the model bounds.
    if (distance > 1.05f*radius) {
        const float s = radius/distance;
        slope = 1.02f*s/std::sqrt(1.f-s*s);
    } else {
        forward = facing;
    }
    forward.Normalize();
    const float farPlane = distance+radius;
    const float nearPlane = (std::max)(distance-radius, 1e-4f*farPlane);
    const cy::Vec3f up = std::abs(forward.y) > .99f ? cy::Vec3f(0,0,1) : cy::Vec3f(0,1,0);
    return {cy::Matrix4f::PerspectiveTan(slope,1.f,nearPlane,farPlane) *
            cy::Matrix4f::View(eye,eye+forward,up), eye, 2.f*slope/size};
}

bool Renderer::Initialize()
{
    if (!program_.BuildFilesEx("Shaders/LTC/area.vert", "Shaders/LTC/area.frag"))
        return false;
    if (!ltcMatrix_.LoadLtcDDS("Assets/LTC/ltc_mat.dds", Texture::LtcTable::Matrix) ||
        !ltcSchlick_.LoadLtcDDS("Assets/LTC/ltc_schlick.dds", Texture::LtcTable::Matrix) ||
        !ltcAmplitude_.LoadLtcDDS("Assets/LTC/ltc_fresnel.dds", Texture::LtcTable::Amplitude))
        return false;

    if (!depth_.BuildFiles("Shaders/Shadow/depth.vert", "Shaders/Shadow/depth.frag"))
        return false;

    if (!post_.BuildFiles("Shaders/Post/display.vert", "Shaders/Post/display.frag"))
        return false;
    const cy::Vec3f triangle[] = {{-1,-1,0}, {3,-1,0}, {-1,3,0}};
    fullScreen_.Upload(triangle, GL_STATIC_DRAW);
    post_.Bind();
    post_["hdrScene"] = 0;

    const cy::Vec3f vertices[] = {
        {-50, 0, -50}, {50, 0, -50}, {50, 0, 50},
        {-50, 0, -50}, {50, 0, 50}, {-50, 0, 50}
    };
    floor_.Upload(vertices, GL_STATIC_DRAW);
    program_.Bind();
    program_["ltc_mat"] = 0;
    program_["ltc_mag"] = 1;
    program_["ltc_schlick"] = 8;
    program_["shadowMaps"] = 9;
    program_["shadowDepth"] = 10;
    program_["twoSided"] = 0;
    const char* samplers[]={"baseTex","normalTex","roughTex","metalTex","aoTex","heightTex"};
    for (int i=0; i<Material::Count; ++i) program_[samplers[i]] = 2+i;
    return true;
}

void Renderer::UpdatePanel(const AreaLight& light)
{
    if (uploadedLight_) {
        const auto& old=*uploadedLight_;
        if (old.shape==light.shape && old.Width()==light.Width() && old.Height()==light.Height() &&
            old.yaw==light.yaw && old.pitch==light.pitch && old.roll==light.roll &&
            old.sides==light.sides && old.innerRatio==light.innerRatio && old.Phase()==light.Phase())
            return;
    }
    const auto corners=light.GetCorners();
    const auto center=light.Center();
    const bool star=light.shape==AreaLight::Shape::Star;
    // Reverse clockwise edges for GL's CCW front. Every star edge sees its center.
    std::vector<cy::Vec3f> triangles;
    triangles.reserve(3*corners.size());
    if (star) {
        for (size_t i=0; i<corners.size(); ++i)
            triangles.insert(triangles.end(),{center,corners[(i+1)%corners.size()],corners[i]});
    } else {
        for (size_t i=corners.size()-1; i>1; --i)
            triangles.insert(triangles.end(),{corners[0],corners[i],corners[i-1]});
    }
    panel_.Upload(triangles,GL_DYNAMIC_DRAW);
    static_assert(sizeof(cy::Vec3f)==3*sizeof(float));
    program_.SetUniform("lightCorners[0]",corners.data(),int(corners.size()));
    program_["lightCount"]=int(corners.size());
    program_["starLight"]=int(star);
    program_["lightCenter"]=center;
    uploadedLight_=light;
}

void Renderer::BindFloor(const Material& m)
{
    int mask = 0;
    for (int i=0; i<Material::Count; ++i) {
        const auto& map = m.maps[i];
        auto& gpu = floorMaps_[i];
        glActiveTexture(GL_TEXTURE0+2+i);
        if (gpu.uploaded != bool(map.image) || gpu.source.lock() != map.image) {
            gpu.texture.UploadFloor(map.image.get(),i==Material::Base || i==Material::Normal,
                                    i==Material::Base);
            gpu.source = map.image;
            gpu.uploaded = bool(map.image);
        }
        gpu.texture.Bind(2+i);
        if (map.enabled && map.image && !m.legacy) mask |= 1<<i;
    }
    glActiveTexture(GL_TEXTURE0);
    program_["mapMask"] = mask;
    program_["usePbr"] = int(!m.legacy);
    program_["useFresnel"] = int(m.fresnel);
    program_["refineReflection"] = int(m.refine);
    program_["baseTint"] = m.base;
    program_["albedoGain"] = m.albedoGain;
    program_["metallic"] = m.metallic;
    program_["dielectricF0"] = m.f0;
    program_["ambient"] = m.ambient;
    program_["tileUV"] = m.tiling;
    program_["offsetUV"] = m.offset;
    program_["normalStrength"] = m.normalStrength;
    program_["flipGreen"] = int(m.flipGreen);
    program_["heightScale"] = m.pom ? m.heightScale : 0.f;
}

int Renderer::DrawShadowMaps(const Scene& scene)
{
    if (!scene.shadow.enabled || !scene.model) return 0;
    const auto pose = scene.ModelPose();
    const auto corners = scene.light.GetCorners();
    const auto middle = scene.light.Center();
    const float radius = scene.model->Radius()*scene.modelScale;
    if (!std::isfinite((pose.center-middle).Length()+radius)) return 0;
    // The outline is clockwise from the emitting side.
    const auto facing = (corners[1]-middle).Cross(corners[0]-middle);
    const int count = std::clamp(scene.light.shadowPoints,1,AreaLight::MaxShadowPoints);
    const int size = ShadowSettings::MapSize(count);
    std::vector<LightView> views;
    for (const auto& eye : scene.light.SurfacePoints(count))
        views.push_back(ViewFrom(eye,facing,pose.center,radius,size));

    // Moving only the camera leaves every depth map valid.
    static_assert(sizeof(LightView) == 20*sizeof(float));
    const bool current = drawn_.model.lock() == scene.model && drawn_.scale == scene.modelScale &&
        drawn_.pose.translation == pose.translation && drawn_.pose.rotation == pose.rotation &&
        drawn_.views.size() == views.size() &&
        !std::memcmp(drawn_.views.data(),views.data(),views.size()*sizeof(LightView));
    if (!current) {
        drawn_ = {};
        if (!shadowMaps_.Resize(size,count))
            throw std::runtime_error("Cannot allocate the shadow maps.");
        glEnable(GL_DEPTH_TEST);
        depth_.Bind();
        depth_["modelPosition"] = pose.translation;
        depth_["modelRotation"] = pose.rotation;
        depth_["modelScale"] = scene.modelScale;
        for (int i=0; i<count; ++i) {
            shadowMaps_.Begin(i);
            depth_["lightMatrix"] = views[i].matrix;
            scene.model->Draw();
        }
        // The uniform block always has its full size.
        auto block = views;
        block.resize(AreaLight::MaxShadowPoints);
        shadowMaps_.Upload(block.data(),block.size()*sizeof(LightView));
        drawn_ = {scene.model,pose,scene.modelScale,std::move(views)};
    }

    program_.Bind();
    program_["shadowBias"] = scene.shadow.bias;
    program_["pointSpacing"] = std::sqrt(scene.light.Area()/count);
    const auto patch = scene.light.Patch(count);
    program_["patchU"] = patch[0];
    program_["patchV"] = patch[1];
    float reach = 0;
    for (const auto& view : drawn_.views) reach = (std::max)(reach,(view.eye-middle).Length());
    program_["lightSphere"] = cy::Vec4f(middle,reach);
    // Wider than the depth maps, which already leave a margin of two percent.
    program_["modelSphere"] = cy::Vec4f(pose.center,1.05f*radius);
    return count;
}

void Renderer::Render(const Scene& scene, const Camera& camera, int width, int height, Pick* pick)
{
    if (pick) pick->model = false;
    if (width <= 0 || height <= 0) return;
    // The caller may be rendering to the ImGui viewport or the default back buffer.
    GLint draw, read;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    auto restore = [=] {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
    };
    if (!hdr_.Resize(width, height)) {
        restore();
        throw std::runtime_error("Cannot allocate the HDR scene buffer.");
    }
    int shadowPoints;
    try { shadowPoints = DrawShadowMaps(scene); }
    catch (...) { restore(); throw; }
    hdr_.Bind();
    glViewport(0, 0, width, height);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);

    const auto frame = camera.Frame(static_cast<float>(width) / height);
    program_.Bind();
    ltcMatrix_.Bind(0);
    ltcAmplitude_.Bind(1);
    ltcSchlick_.Bind(8);
    if (shadowPoints) shadowMaps_.BindTexture(9,10);
    program_["shadowPoints"] = shadowPoints;
    program_["mvp"] = frame.viewProjection;
    program_["cameraPos"] = frame.position;
    program_["lightIntensity"] = scene.light.Intensity();
    program_["lightColor"] = scene.light.color;
    UpdatePanel(scene.light);

    program_["drawEmitter"] = 0;
    program_["drawModel"] = 0;
    program_["roughness"] = scene.floor.Roughness();
    program_["diffuseColor"] = scene.floor.diffuse;
    program_["specularColor"] = scene.floor.specular;
    BindFloor(scene.floor);
    floor_.Draw();

    if (scene.model) {
        program_["drawModel"] = 1;
        const auto pose=scene.ModelPose();
        program_["modelPosition"] = pose.translation;
        program_["modelRotation"] = pose.rotation;
        program_["modelScale"] = scene.modelScale;
        program_["usePbr"] = 1;
        program_["useFresnel"] = 1;
        program_["refineReflection"] = 1;
        program_["baseTint"] = scene.modelTint;
        program_["roughness"] = scene.modelRoughness;
        scene.model->Draw();
        program_["drawModel"] = 0;
    }

    program_["drawEmitter"] = 1;
    panel_.Draw();

    // Read the depth-winning surface before post processing replaces alpha.
    if (pick && pick->x >= 0 && pick->x < width && pick->y >= 0 && pick->y < height) {
        GLfloat pixel[4]{};
        glReadPixels(pick->x, height - 1 - pick->y, 1, 1, GL_RGBA, GL_FLOAT, pixel);
        pick->model = pixel[3] == 2.f;
    }

    restore();
    glDisable(GL_DEPTH_TEST);
    post_.Bind();
    post_["exposureEV"] = scene.post.exposure;
    post_["tone"] = int(scene.post.tone);
    post_["ditherOutput"] = int(scene.post.dithering);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, hdr_.Color());
    fullScreen_.Draw();
    glBindTexture(GL_TEXTURE_2D, 0);
    glEnable(GL_DEPTH_TEST);
    glUseProgram(0);
}
