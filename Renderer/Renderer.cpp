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

// The shadow maps end at unit 10. Fragment shaders have at least 16 units.
static constexpr int GBufferUnit = 11, OcclusionUnit = 15;

bool Renderer::Initialize()
{
    if (!program_.BuildFilesEx("Shaders/LTC/area.vert", "Shaders/LTC/area.frag") ||
        !surfaces_.BuildFilesEx("Shaders/LTC/area.vert", "Shaders/LTC/gbuffer.frag") ||
        !lighting_.BuildFilesEx("Shaders/Post/display.vert", "Shaders/LTC/deferred.frag") ||
        !ssao_.BuildFilesEx("Shaders/Post/display.vert", "Shaders/SSAO/ssao.frag") ||
        !blur_.BuildFilesEx("Shaders/Post/display.vert", "Shaders/SSAO/blur.frag"))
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
    for (auto* program : {&program_, &lighting_}) {
        program->Bind();
        (*program)["ltc_mat"] = 0;
        (*program)["ltc_mag"] = 1;
        (*program)["ltc_schlick"] = 8;
        (*program)["shadowMaps"] = 9;
        (*program)["shadowDepth"] = 10;
        (*program)["twoSided"] = 0;
    }
    const char* tables[] = {"gBase","gNormal","gMaterial","gDepth"};
    for (auto* program : {&lighting_, &ssao_, &blur_}) {
        program->Bind();
        for (int i=0; i<4; ++i) (*program)[tables[i]] = GBufferUnit+i;
        if (program != &ssao_) (*program)["occlusion"] = OcclusionUnit;
    }
    const char* samplers[]={"baseTex","normalTex","roughTex","metalTex","aoTex","heightTex"};
    for (auto* program : {&program_, &surfaces_}) {
        program->Bind();
        for (int i=0; i<Material::Count; ++i) (*program)[samplers[i]] = 2+i;
    }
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
    for (auto* program : {&program_, &lighting_}) {
        program->Bind();
        program->SetUniform("lightCorners[0]",corners.data(),int(corners.size()));
        (*program)["lightCount"]=int(corners.size());
        (*program)["starLight"]=int(star);
        (*program)["lightCenter"]=center;
    }
    uploadedLight_=light;
}

void Renderer::BindFloor(cy::GLSLProgram& program, const Material& m)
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
    program["mapMask"] = mask;
    program["usePbr"] = int(!m.legacy);
    program["useFresnel"] = int(m.fresnel);
    program["refineReflection"] = int(m.refine);
    program["baseTint"] = m.base;
    program["albedoGain"] = m.albedoGain;
    program["metallic"] = m.metallic;
    program["dielectricF0"] = m.f0;
    program["tileUV"] = m.tiling;
    program["offsetUV"] = m.offset;
    program["normalStrength"] = m.normalStrength;
    program["flipGreen"] = int(m.flipGreen);
    program["heightScale"] = m.pom ? m.heightScale : 0.f;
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

    return count;
}

void Renderer::BindLight(cy::GLSLProgram& program, const Scene& scene, const CameraFrame& frame, int shadowPoints)
{
    program.Bind();
    ltcMatrix_.Bind(0);
    ltcAmplitude_.Bind(1);
    ltcSchlick_.Bind(8);
    program["cameraPos"] = frame.position;
    program["lightIntensity"] = scene.light.Intensity();
    program["lightColor"] = scene.light.color;
    program["usePbr"] = int(!scene.floor.legacy);
    program["useFresnel"] = int(scene.floor.fresnel);
    program["refineReflection"] = int(scene.floor.refine);
    program["ambient"] = scene.floor.ambient;
    program["diffuseColor"] = scene.floor.diffuse;
    program["specularColor"] = scene.floor.specular;

    program["shadowPoints"] = shadowPoints;
    if (!shadowPoints) return;
    shadowMaps_.BindTexture(9,10);
    program["shadowBias"] = scene.shadow.bias;
    program["pointSpacing"] = std::sqrt(scene.light.Area()/shadowPoints);
    const auto patch = scene.light.Patch(shadowPoints);
    program["patchU"] = patch[0];
    program["patchV"] = patch[1];
    const auto middle = scene.light.Center();
    float reach = 0;
    for (const auto& view : drawn_.views) reach = (std::max)(reach,(view.eye-middle).Length());
    program["lightSphere"] = cy::Vec4f(middle,reach);
    // Wider than the depth maps, which already leave a margin of two percent.
    program["modelSphere"] = cy::Vec4f(drawn_.pose.center,1.05f*scene.model->Radius()*scene.modelScale);
}

void Renderer::BindGBuffer(cy::GLSLProgram& program, const CameraFrame& frame)
{
    program.Bind();
    gbuffer_.BindTextures(GBufferUnit);
    program["view"] = frame.view;
    program["clipPlanes"] = cy::Vec2f(Camera::Near, Camera::Far);
    program["halfView"] = cy::Vec2f(1.f/frame.projection.cell[0], 1.f/frame.projection.cell[5]);
}

void Renderer::DrawSurfaces(cy::GLSLProgram& program, const Scene& scene, const CameraFrame& frame)
{
    program.Bind();
    program["mvp"] = frame.viewProjection;
    program["cameraPos"] = frame.position;
    program["drawModel"] = 0;
    program["roughness"] = scene.floor.Roughness();
    BindFloor(program,scene.floor);
    floor_.Draw();
    if (!scene.model) return;

    program["drawModel"] = 1;
    const auto pose = scene.ModelPose();
    program["modelPosition"] = pose.translation;
    program["modelRotation"] = pose.rotation;
    program["modelScale"] = scene.modelScale;
    program["baseTint"] = scene.modelTint;
    program["roughness"] = scene.modelRoughness;
    scene.model->Draw();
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
    if (!hdr_.Resize(width, height) ||
        (scene.deferred && !gbuffer_.Resize(width, height, hdr_.Color(), hdr_.Depth()))) {
        restore();
        throw std::runtime_error("Cannot allocate the scene buffers.");
    }
    int shadowPoints;
    try { shadowPoints = DrawShadowMaps(scene); }
    catch (...) { restore(); throw; }
    const auto frame = camera.Frame(static_cast<float>(width) / height);
    UpdatePanel(scene.light);
    const bool showOcclusion = scene.deferred && scene.ssao.enabled && scene.showOcclusion;
    glViewport(0, 0, width, height);
    glEnable(GL_DEPTH_TEST);
    if (scene.deferred) {
        // First pass: what is visible. Hidden surfaces never reach the light.
        gbuffer_.BindSurfaces();
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_FRAMEBUFFER_SRGB); // Only the base color has an sRGB format.
        DrawSurfaces(surfaces_, scene, frame);
        glDisable(GL_FRAMEBUFFER_SRGB);

        glDisable(GL_DEPTH_TEST);
        // SSAO, before the emitter joins the depth. It would darken the floor.
        // Skipped when nothing would change: no ambient light, or only the flat floor.
        const bool occlusion = scene.ssao.enabled && scene.model && scene.floor.ambient > 0;
        // Count, blur along x, blur along y. Two textures take turns, the first ends up with the result.
        if (occlusion || showOcclusion) for (int pass : {0, 1, 2}) {
            auto& program = pass ? blur_ : ssao_;
            BindGBuffer(program, frame);
            program["radius"] = scene.ssao.radius*scene.modelScale;
            if (pass) {
                program["vertical"] = int(pass == 2);
                program["strength"] = pass == 2 ? scene.ssao.strength : 1.f;
            }
            gbuffer_.BindOcclusion(pass % 2);
            fullScreen_.Draw();
            glActiveTexture(GL_TEXTURE0+OcclusionUnit); // The next pass reads it, then the light.
            glBindTexture(GL_TEXTURE_2D, gbuffer_.Occlusion(pass % 2));
            glActiveTexture(GL_TEXTURE0);
        }

        // Second pass: one triangle over the screen lights every pixel once.
        gbuffer_.BindLight();
        BindLight(lighting_, scene, frame, shadowPoints);
        BindGBuffer(lighting_, frame);
        lighting_["useOcclusion"] = int(occlusion);
        fullScreen_.Draw();
        glEnable(GL_DEPTH_TEST);
        hdr_.Bind(); // Same color and depth, so the emitter is hidden correctly.
    } else {
        hdr_.Bind();
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        BindLight(program_, scene, frame, shadowPoints);
        program_["drawEmitter"] = 0;
        DrawSurfaces(program_, scene, frame);
    }

    // The light itself needs no lighting.
    program_.Bind();
    program_["mvp"] = frame.viewProjection;
    program_["lightIntensity"] = scene.light.Intensity();
    program_["lightColor"] = scene.light.color;
    program_["drawModel"] = 0;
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
    post_["gray"] = int(showOcclusion);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, showOcclusion ? gbuffer_.Occlusion(0) : hdr_.Color());
    fullScreen_.Draw();
    glBindTexture(GL_TEXTURE_2D, 0);
    glEnable(GL_DEPTH_TEST);
    glUseProgram(0);
}
