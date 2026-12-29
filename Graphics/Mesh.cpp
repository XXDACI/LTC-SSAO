#include "Mesh.h"

Mesh::~Mesh()
{
    if (vao_) glDeleteVertexArrays(1, &vao_);
    if (vbo_) glDeleteBuffers(1, &vbo_);
}

void Mesh::Upload(std::span<const cy::Vec3f> positions, GLenum usage)
{
    if (!vao_) {
        glGenVertexArrays(1, &vao_);
        glGenBuffers(1, &vbo_);
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(cy::Vec3f), nullptr);
        glBindVertexArray(0);
    }
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    const auto bytes = static_cast<GLsizeiptr>(positions.size_bytes());
    if (positions.size() == static_cast<size_t>(count_))
        glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, positions.data());
    else
        glBufferData(GL_ARRAY_BUFFER, bytes, positions.data(), usage);
    count_ = static_cast<GLsizei>(positions.size());
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Mesh::Draw() const
{
    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLES, 0, count_);
    glBindVertexArray(0);
}
