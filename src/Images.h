#pragma once
#include <Windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <filesystem>
#include <vector>
#include <memory>

namespace png {
namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;

enum class Rendering { minimize, full, random };

struct Options {
    bool enabled = true;
    Rendering rendering = Rendering::minimize;
    int customScreenChance = 50;
    bool qhd = true;
    fs::path folder = LR"(SKSE\Plugins\PNGLoadingScreen\Images)";
    fs::path tooltipFile;
    fs::path iniFile;
    fs::path directory() const { return folder / (qhd ? L"QHD" : L"FHD"); }
};
Options readOptions(const fs::path& data);
Options parseIni(const std::string& text);
std::vector<fs::path> findImages(const fs::path& folder);

struct Target {
    UINT width, height;
    DXGI_FORMAT format;
    bool operator==(const Target&) const = default;
    bool supported() const;
};
struct Placement {
    UINT x, y, width, height;
    bool operator==(const Placement&) const = default;
};
struct GifLayout {
    bool fit = true;
    // Row-major order from top-left (0) through bottom-right (8).
    unsigned position = 4;
    UINT left = 0, top = 0, right = 0, bottom = 0;
    UINT percent = 100;
    Placement place(Target output, UINT width, UINT height) const;
    bool operator==(const GifLayout&) const = default;
};
struct Image {
    fs::path file;
    Target target{};
    std::vector<std::uint32_t> pixels;
    UINT delayMs = 0;
    ComPtr<ID3D11Texture2D> upload(ID3D11Device* device) const;
};
Image decode(const fs::path& file, Target target, bool nativeGif = false, GifLayout layout = {});

// Decoder and all its COM objects stay on the same thread.
class GifReader {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    GifReader(const fs::path& file, Target target, bool nativeGif, GifLayout layout = {});
    ~GifReader();
    Image next();
};
}
