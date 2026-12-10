#include "PluginFonts.h"

namespace chat {
bool PluginFonts::ValidDimensions(int width, int height, UINT limit)
{
    return width > 0 && height > 0 && static_cast<UINT>(width) <= limit && static_cast<UINT>(height) <= limit
        && static_cast<uint64_t>(width) * height <= 32ull * 1024 * 1024;
}

bool PluginFonts::Build(void* data, DWORD size, std::wstring_view glyphs)
{
    Reset();
    if (!data || !size || size > 1024 * 1024) return false;
    atlas_ = std::make_unique<ImFontAtlas>();
    ImFontGlyphRangesBuilder builder;
    builder.AddRanges(atlas_->GetGlyphRangesDefault());
    for (const auto glyph : glyphs) builder.AddChar(static_cast<ImWchar>(glyph));
    builder.BuildRanges(&ranges_);
    ImFontConfig config;
    config.OversampleH = config.OversampleV = 1;
    config.FontDataOwnedByAtlas = false;
    constexpr float rasterSize = 40.0f;
    constexpr float uiSize = 16.0f;
    font_ = atlas_->AddFontFromMemoryTTF(data, static_cast<int>(size), rasterSize, &config, ranges_.Data);
    if (!font_ || !atlas_->Build() || !ValidDimensions(atlas_->TexWidth, atlas_->TexHeight, D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION)) {
        Reset();
        return false;
    }
    font_->Scale = uiSize / rasterSize;
    return true;
}

bool PluginFonts::EnsureTexture(ID3D11Device* device)
{
    if (!device || !atlas_ || !font_) return false;
    if (device_.Get() == device) return texture_ != nullptr;
    device_ = device;
    texture_.Reset();
    atlas_->SetTexID(nullptr);
    const auto feature = device->GetFeatureLevel();
    const UINT limit = feature >= D3D_FEATURE_LEVEL_11_0 ? 16384u
        : feature >= D3D_FEATURE_LEVEL_10_0 ? 8192u : feature >= D3D_FEATURE_LEVEL_9_3 ? 4096u : 2048u;
    if (!ValidDimensions(atlas_->TexWidth, atlas_->TexHeight, limit)) return false;
    unsigned char* pixels = nullptr;
    int width = 0, height = 0;
    atlas_->GetTexDataAsRGBA32(&pixels, &width, &height);
    if (!pixels || !ValidDimensions(width, height, limit)) return false;
    D3D11_TEXTURE2D_DESC description{};
    description.Width = static_cast<UINT>(width);
    description.Height = static_cast<UINT>(height);
    description.MipLevels = description.ArraySize = description.SampleDesc.Count = 1;
    description.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    description.Usage = D3D11_USAGE_IMMUTABLE;
    description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data{};
    data.pSysMem = pixels;
    data.SysMemPitch = static_cast<UINT>(width) * 4;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    if (FAILED(device->CreateTexture2D(&description, &data, &texture)) || !texture) return false;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
    if (FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, &view)) || !view) return false;
    texture_ = std::move(view);
    atlas_->SetTexID(texture_.Get());
    return true;
}

void PluginFonts::Reset()
{
    if (atlas_) atlas_->SetTexID(nullptr);
    texture_.Reset();
    device_.Reset();
    font_ = nullptr;
    atlas_.reset();
    ranges_.clear();
}
}
