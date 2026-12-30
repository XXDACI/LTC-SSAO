#pragma once
#include <GL/glew.h>

// One depth texture array. Each layer is a depth map seen from one light point.
class ShadowMaps {
public:
    ShadowMaps() = default;
    ~ShadowMaps();
    ShadowMaps(const ShadowMaps&) = delete;
    ShadowMaps& operator=(const ShadowMaps&) = delete;

    bool Resize(int size, int layers);
    // Clears the layer and makes it the render target.
    void Begin(int layer) const;
    // Per-layer cameras for uniform block binding 0.
    void Upload(const void* data, GLsizeiptr bytes);
    // The same maps twice: one unit compares depths, the other one reads them.
    void BindTexture(int compareUnit, int depthUnit) const;

private:
    void Release();
    GLuint framebuffer_ = 0;
    GLuint depth_ = 0;
    GLuint views_ = 0;
    GLuint reader_ = 0; // Sampler without comparison.
    int size_ = 0;
    int layers_ = 0;
};
