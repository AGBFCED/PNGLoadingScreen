#pragma once
#include <Windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <filesystem>
#include <vector>
#include <memory>
#include <string>
#include <string_view>

namespace png {
namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;

enum class Rendering { minimize, full, random };

inline constexpr int maxSlot = 1000;
inline constexpr int minGifSpeed = 10, maxGifSpeed = 400;
// Keep existing three-digit IDs. Only the last slot needs a fourth digit.
constexpr int slotNumber(std::wstring_view s) noexcept {
    if (s.size() != 3 && s.size() != 4) return 0;
    if (s.size() == 4 && s.front() == L'0') return 0;
    int n = 0;
    for (auto c : s) {
        if (c < L'0' || c > L'9') return 0;
        n = n * 10 + (c - L'0');
    }
    return n <= maxSlot ? n : 0;
}
inline std::string slotName(int n) {
    auto digits = std::to_string(n);
    if (digits.size() < 3) digits.insert(0, 3 - digits.size(), '0');
    return digits;
}

enum class Output { automatic, qhd, fhd };

struct Options {
    bool enabled = true;
    Rendering rendering = Rendering::minimize;
    int customScreenChance = 50;
    Output output = Output::automatic;
    fs::path folder = LR"(SKSE\Plugins\PNGLoadingScreen\Images)";
    fs::path tooltipFile;
    fs::path iniFile;
};
Options readOptions(const fs::path& data);
Options parseIni(const std::string& text);
std::vector<fs::path> findImages(const fs::path& folder, Output preferred = Output::automatic);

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
    // Empty for a complete canvas. WIC can return just the animated region
    // after the initial upload has established the black margins.
    Placement patch{};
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
    Image next(bool regionOnly = false);
};
}
