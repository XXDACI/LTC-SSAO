#pragma once
#include <GL/glew.h>

// The scene is rendered into this texture before Dear ImGui composites the editor.
class ViewportTarget {
public:
    enum class Format { Display, Hdr };
    explicit ViewportTarget(Format format = Format::Display) : format_(format) {}
    ~ViewportTarget();
    ViewportTarget(const ViewportTarget&) = delete;
    ViewportTarget& operator=(const ViewportTarget&) = delete;

    bool Resize(int width, int height);
    void Bind() const { glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_); }
    GLuint Color() const { return color_; }
    GLuint Depth() const { return depth_; } // A texture, so later passes can read it.

private:
    void Release();
    const Format format_;
    GLuint framebuffer_ = 0;
    GLuint color_ = 0;
    GLuint depth_ = 0;
    int width_ = 0;
    int height_ = 0;
};
