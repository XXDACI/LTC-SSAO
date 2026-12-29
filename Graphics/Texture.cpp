#include "Texture.h"
#include "Scene/Material.h"
#include <cstdint>
#include <cmath>
#include <fstream>
#include <iostream>
#include <vector>

Texture::~Texture()
{
    if (id_) glDeleteTextures(1, &id_);
}

void Texture::Bind(GLuint unit) const
{
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, id_);
}

#pragma pack(push, 1)
struct DDS_PIXELFORMAT
{
    uint32_t dwSize;
    uint32_t dwFlags;
    uint32_t dwFourCC;
    uint32_t dwRGBBitCount;
    uint32_t dwRBitMask;
    uint32_t dwGBitMask;
    uint32_t dwBBitMask;
    uint32_t dwABitMask;
};

struct DDS_HEADER
{
    uint32_t        dwSize;
    uint32_t        dwFlags;
    uint32_t        dwHeight;
    uint32_t        dwWidth;
    uint32_t        dwPitchOrLinearSize;
    uint32_t        dwDepth;
    uint32_t        dwMipMapCount;
    uint32_t        dwReserved1[11];
    DDS_PIXELFORMAT ddspf;
    uint32_t        dwCaps;
    uint32_t        dwCaps2;
    uint32_t        dwCaps3;
    uint32_t        dwCaps4;
    uint32_t        dwReserved2;
};

struct DDS_HEADER_DXT10
{
    uint32_t dxgiFormat;
    uint32_t resourceDimension;
    uint32_t miscFlag;
    uint32_t arraySize;
    uint32_t miscFlags2;
};
#pragma pack(pop)

bool Texture::LoadLtcDDS(const char* filename, LtcTable kind)
{
    std::ifstream file(filename, std::ios::binary);
    if (!file)
    {
        std::cout << "Failed to open DDS: " << filename << std::endl;
        return false;
    }

    uint32_t magic = 0;
    file.read(reinterpret_cast<char*>(&magic), sizeof(uint32_t));
    if (magic != 0x20534444)
    {
        std::cout << "Not a DDS file: " << filename << std::endl;
        return false;
    }

    DDS_HEADER hdr{};
    file.read(reinterpret_cast<char*>(&hdr), sizeof(DDS_HEADER));

    DDS_HEADER_DXT10 dx10{};
    file.read(reinterpret_cast<char*>(&dx10), sizeof(DDS_HEADER_DXT10));

    const uint32_t width = hdr.dwWidth;
    const uint32_t height = hdr.dwHeight;

    // This loader accepts one 2D float LUT with the DX10 extension.
    if (!file || hdr.dwSize != sizeof(DDS_HEADER) || hdr.ddspf.dwFourCC != 0x30315844 ||
        dx10.resourceDimension != 3 || dx10.arraySize != 1 || !width || !height) {
        std::cerr << "Invalid 2D DDS: " << filename << std::endl;
        return false;
    }

    // These two tables have fixed roles. A swapped, resized or padded DDS
    // could still upload successfully while producing incorrect lighting.
    const bool matrix = kind == LtcTable::Matrix;
    const GLenum internalFormat = matrix ? GL_RGBA32F : GL_RG32F;
    const GLenum uploadFormat = matrix ? GL_RGBA : GL_RG;
    const size_t channels = matrix ? 4 : 2;
    if (width != 64 || height != 64 || dx10.dxgiFormat != (matrix ? 2u : 16u) ||
        hdr.dwMipMapCount > 1 || dx10.miscFlag != 0 || hdr.ddspf.dwSize != sizeof(DDS_PIXELFORMAT) ||
        ((hdr.dwFlags & 8u) && hdr.dwPitchOrLinearSize != width*channels*sizeof(float))) {
        std::cerr << "Unexpected LTC table layout: " << filename << std::endl;
        return false;
    }

    std::vector<float> data(width*height*channels);
    file.read(reinterpret_cast<char*>(data.data()), data.size()*sizeof(float));
    if (!file || file.peek() != std::char_traits<char>::eof()) {
        std::cerr << "Unexpected LTC length: " << filename << std::endl;
        return false;
    }
    for (float value : data) {
        if (!std::isfinite(value)) {
            std::cerr << "Non-finite LTC table value: " << filename << std::endl;
            return false;
        }
    }

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        internalFormat,
        static_cast<GLsizei>(width),
        static_cast<GLsizei>(height),
        0,
        uploadFormat,
        GL_FLOAT,
        data.data()
    );

    glBindTexture(GL_TEXTURE_2D, 0);

    if (!tex || glGetError() != GL_NO_ERROR) {
        if (tex) glDeleteTextures(1, &tex);
        std::cerr << "DDS upload failed: " << filename << std::endl;
        return false;
    }

    std::cout << "Loaded DDS: " << filename
        << " (" << width << "x" << height
        << ", dxgi=" << dx10.dxgiFormat << ")" << std::endl;

    if (id_) glDeleteTextures(1, &id_);
    id_ = tex;
    return true;
}

void Texture::UploadFloor(const FloorImage* image, bool rgba, bool srgb)
{
    if (id_) glDeleteTextures(1,&id_);
    id_ = 0;
    if (!image) return;
    glGenTextures(1,&id_);
    glBindTexture(GL_TEXTURE_2D,id_);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    if (GLEW_EXT_texture_filter_anisotropic) {
        GLfloat maxFilter;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT,&maxFilter);
        glTexParameterf(GL_TEXTURE_2D,GL_TEXTURE_MAX_ANISOTROPY_EXT,(std::min)(maxFilter,4.0f));
    }
    GLint previous;
    glGetIntegerv(GL_UNPACK_ALIGNMENT,&previous);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    glTexImage2D(GL_TEXTURE_2D,0,srgb ? GL_SRGB8_ALPHA8 : (rgba ? GL_RGBA8 : GL_R8),
                 image->width,image->height,0,rgba ? GL_RGBA : GL_RED,GL_UNSIGNED_BYTE,
                 image->pixels.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT,previous);
    glGenerateMipmap(GL_TEXTURE_2D);
}
