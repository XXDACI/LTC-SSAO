#pragma once
#include <GL/glew.h>

// What the camera sees, stored per pixel: base color and metallic, world normal,
// roughness with AO, F0 and the surface id. gbuffer.glsl packs and unpacks them.
// The depth and the HDR color belong to the target passed to Resize.
// SSAO adds two more, how open each pixel is to ambient light, raw and blurred.
class GBuffer {
public:
    GBuffer() = default;
    ~GBuffer();
    GBuffer(const GBuffer&) = delete;
    GBuffer& operator=(const GBuffer&) = delete;

    // Binds textures to unit 0. Call it before the lookup tables go there.
    bool Resize(int width, int height, GLuint hdrColor, GLuint depth);
    void BindSurfaces() const { glBindFramebuffer(GL_FRAMEBUFFER, surfaces_); }
    // No depth attached, because the light pass reads that texture.
    void BindLight() const { glBindFramebuffer(GL_FRAMEBUFFER, light_); }
    void BindOcclusion(bool blurred) const { glBindFramebuffer(GL_FRAMEBUFFER, occlusion_[blurred]); }
    GLuint Occlusion(bool blurred) const { return textures_[Count+blurred]; }
    // Base, normal, material and depth on four consecutive units.
    void BindTextures(int firstUnit) const;

private:
    void Release();
    static constexpr int Count = 3, All = Count+2;
    GLuint surfaces_ = 0, light_ = 0, occlusion_[2]{};
    GLuint textures_[All]{}; // The last two are the occlusion.
    GLuint hdrColor_ = 0, depth_ = 0;
    int width_ = 0, height_ = 0;
};
