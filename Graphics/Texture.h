#pragma once
#include <GL/glew.h>

class Texture {
public:
    Texture() = default;
    ~Texture();
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    enum class LtcTable { Matrix, Amplitude };
    bool LoadLtcDDS(const char* filename, LtcTable kind);
    void UploadFloor(const struct FloorImage* image, bool rgba, bool srgb);
    void Bind(GLuint unit) const;

private:
    GLuint id_ = 0;
};
