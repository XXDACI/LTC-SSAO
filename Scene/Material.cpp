#define NOMINMAX
#include "Material.h"
#include <Windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace fs = std::filesystem;
namespace {
using Microsoft::WRL::ComPtr;
struct Apartment {
    HRESULT result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ~Apartment() { if (SUCCEEDED(result)) CoUninitialize(); }
};

std::shared_ptr<const FloorImage> Decode(const fs::path& path, bool color)
{
    Apartment apartment;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> convert;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,
                WICDecodeMetadataCacheOnDemand,&decoder)) || FAILED(decoder->GetFrame(0,&frame)))
        throw std::runtime_error("Cannot read image. Choose a valid PNG, JPEG, BMP or TIFF.");

    auto image = std::make_shared<FloorImage>();
    auto& w = image->width;
    auto& h = image->height;
    if (FAILED(frame->GetSize(&w,&h)) || !w || !h || w>8192 || h>8192 ||
        w*h > 4096u*4096u)
        throw std::runtime_error("Image exceeds 16 megapixels or 8192 pixels on one axis.");
    // Scalar maps use red (not luminance), including multi-channel files.
    const UINT stride = w*4;
    std::vector<BYTE> rgba(stride*h);
    if (FAILED(factory->CreateFormatConverter(&convert)) ||
        FAILED(convert->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,
               WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)) ||
        FAILED(convert->CopyPixels(nullptr,stride,UINT(rgba.size()),rgba.data())))
        throw std::runtime_error("Image decoding failed.");

    if (color) {
        image->pixels = std::move(rgba);
    } else {
        image->pixels.resize(w*h);
        for (size_t i=0; i<image->pixels.size(); ++i) image->pixels[i]=rgba[4*i];
    }
    return image;
}
}

void Material::SetRoughness(float value)
{
    roughness_ = std::clamp(value, MinRoughness, 1.0f);
}

const std::vector<Material::Preset>& Material::Presets()
{
    static const std::vector<Preset> items = {
        {"plain","Plain",0xffffff,0,.25f},
        {"stone","Paving stone",0xffffff,0,.36f,"pavement_03",.048f},
        {"wood","Wood deck",0xffffff,0,.58f,"wood_floor_deck",.045f,4.f,.035f},
        {"tile","Floor tiles",0xffffff,0,.38f,"floor_tiles_06",.042f},
        {"concrete","Concrete",0xffffff,0,.64f,"concrete_floor_02",.03f},
        {"plastic","White plastic",0xe4e4e4,0,.25f},
        {"black","Black plastic",0x242428,0,.24f},
        {"rubber","Rubber",0x303034,0,.81f},
        {"ceramic","Ceramic",0xeae4d9,0,.15f},
        {"gold","Gold",0xffdc90,1,.2f},
        {"copper","Copper",0xfac7b0,1,.3f},
        {"aluminum","Aluminum",0xf5f6f6,1,.25f},
        {"iron","Iron",0xc5c6c8,1,.32f},
        {"polished","Polished metal",0xe5e7eb,1,.08f},
        {"brushed","Rough metal",0xe5e7eb,1,.65f},
        {"legacy","Legacy (LTC4)",0xffffff,0,.25f}
    };
    return items;
}

int Material::FindSlot(std::string_view key)
{
    for (int i=0; i<Count; ++i) if (Keys[i]==key) return i;
    throw std::invalid_argument("Expected base, normal, roughness, metallic, ao or height.");
}

namespace {
const Material::Preset& FindPreset(std::string_view key)
{
    const auto& list = Material::Presets();
    auto it = std::find_if(list.begin(),list.end(),[&](const auto& p){ return p.key==key; });
    if (it==list.end()) throw std::invalid_argument("Unknown material preset. See material.list.");
    return *it;
}

Material DefaultParameters(const Material::Preset& p)
{
    Material next;
    next.preset = p.key;
    next.legacy = next.preset=="legacy";
    next.base = {((p.rgb>>16)&255)/255.f, ((p.rgb>>8)&255)/255.f, (p.rgb&255)/255.f};
    next.metallic = p.metallic;
    next.albedoGain = p.albedoGain;
    next.f0 = p.f0;
    next.SetRoughness(p.roughness);
    next.heightScale = p.relief;
    next.pom = p.folder != nullptr;
    return next;
}
} // namespace

void Material::ResetParameters()
{
    // Keep existing images and paths, including custom imports and missing maps.
    Material next = preset=="custom" ? Material{} : DefaultParameters(FindPreset(preset));
    next.preset = preset;
    next.legacy = legacy;
    next.maps = std::move(maps);
    for (auto& map : next.maps) map.enabled = true;
    *this = std::move(next);
}

void Material::Select(std::string_view key)
{
    const auto& p = FindPreset(key);
    Material next = DefaultParameters(p);
    if (p.folder) {
        constexpr const char* suffix[] = {"diff","nor_gl","rough",nullptr,"ao","disp"};
        for (int i=0; i<Count; ++i) {
            if (!suffix[i]) continue;
            const auto path = fs::path("Assets/Floors") /
                (std::string(p.folder)+"_"+suffix[i]+"_1k.jpg");
            next.maps[i] = {path,Decode(path,i==Base || i==Normal)};
        }
    }
    *this = std::move(next);
}

void Material::Import(int slot, const fs::path& path)
{
    auto full = fs::absolute(path).lexically_normal();
    auto decoded = Decode(full,slot==Base || slot==Normal);
    maps.at(slot) = {full,std::move(decoded)};
    legacy = false;
    preset = "custom";
}

void Material::Clear(int slot)
{
    maps.at(slot) = {};
    preset = "custom";
}
