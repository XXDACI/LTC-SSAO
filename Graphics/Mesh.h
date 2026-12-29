#pragma once
#include <GL/glew.h>
#include <cyVector.h>
#include <span>

class Mesh {
public:
    Mesh() = default;
    ~Mesh();
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    void Upload(std::span<const cy::Vec3f> positions, GLenum usage);
    void Draw() const;

private:
    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    GLsizei count_ = 0;
};
