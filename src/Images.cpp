#include "Images.h"
#include <wincodec.h>
#include <algorithm>
#include <charconv>
#include <fstream>
#include <string>
#include <stdexcept>
#include <sstream>

namespace png {
namespace {
std::string trim(const std::string& s) {
    auto start = s.find_first_not_of(" \t\r\n");
    return start == s.npos ? "" : s.substr(start, s.find_last_not_of(" \t\r\n") - start + 1);
}

bool toggle(const std::string& value) {
    if (value == "1" || !_stricmp(value.c_str(), "on") || !_stricmp(value.c_str(), "true")) return true;
    if (value == "0" || !_stricmp(value.c_str(), "off") || !_stricmp(value.c_str(), "false")) return false;
    throw std::runtime_error("Invalid ON/OFF value");
}

struct Apartment {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ~Apartment() { if (SUCCEEDED(hr)) CoUninitialize(); }
};
}

Options readOptions(const fs::path& data) {
    auto ini = data / LR"(SKSE\Plugins\PNGLoadingScreen.ini)";
    std::ifstream input(ini, std::ios::binary);
    if (!input && fs::exists(ini)) throw std::runtime_error("Cannot read INI");
    std::string text{std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>()};
    auto out = parseIni(text);
    out.iniFile = ini;
    out.tooltipFile = data / LR"(SKSE\Plugins\PNGLoadingScreen\Tooltips.xml)";
    out.folder = (data / out.folder).lexically_normal();
    return out;
}

Options parseIni(const std::string& text) {
    Options out;
    std::istringstream input(text);
    std::string line;
    bool general = false;
    while (std::getline(input, line)) {
        if (line.starts_with("\xef\xbb\xbf")) line.erase(0, 3);
        if (line.find('\0') != line.npos) throw std::runtime_error("Save INI as UTF-8");
        line = trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') {
            general = !_stricmp(line.c_str(), "[General]");
            continue;
        }
        auto i = line.find('=');
        if (!general || i == line.npos) continue;
        auto key = trim(line.substr(0, i));
        auto value = trim(line.substr(i + 1));
        if (!_stricmp(key.c_str(), "Enabled")) out.enabled = toggle(value);
        // v0.6 TooltipRenderer is obsolete. All configurations use the active menu.
        if (!_stricmp(key.c_str(), "MinimizeRendering")) {
            if (!_stricmp(value.c_str(), "random")) out.rendering = Rendering::random;
            else out.rendering = toggle(value) ? Rendering::minimize : Rendering::full;
        }
        if (!_stricmp(key.c_str(), "CustomScreenChance")) {
            int chance = 0;
            const auto end = value.data() + value.size();
            auto token = std::from_chars(value.data(), end, chance);
            if (token.ec != std::errc{} || token.ptr != end || chance < 0 || chance > 100)
                throw std::runtime_error("CustomScreenChance must be an integer from 0 to 100");
            out.customScreenChance = chance;
        }
        if (!_stricmp(key.c_str(), "Resolution")) {
            if (!_stricmp(value.c_str(), "AUTO")) out.output = Output::automatic;
            else if (!_stricmp(value.c_str(), "QHD")) out.output = Output::qhd;
            else if (!_stricmp(value.c_str(), "FHD")) out.output = Output::fhd;
            else throw std::runtime_error("Resolution must be AUTO, QHD or FHD");
        }
        if (!_stricmp(key.c_str(), "ImageDirectory")) {
            if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
                value = value.substr(1, value.size() - 2);
            if (value.empty()) throw std::runtime_error("ImageDirectory is empty");
            out.folder = fs::path(std::u8string(value.begin(), value.end()));
        }
    }
    return out;
}

static void scanFolder(const fs::path& folder, std::vector<fs::path>& slots) {
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        const auto name = it->path().filename().wstring();
        if (name.size() != 7 && name.size() != 8) continue;
        auto extension = name.c_str() + name.size() - 4;
        bool gif = !_wcsicmp(extension, L".gif");
        if (!gif && _wcsicmp(extension, L".png")) continue;
        const int n = slotNumber(std::wstring_view(name).substr(0, name.size()-4));
        if (!n) continue;
        const auto& existing = slots[n-1];
        if (!existing.empty() && (gif || existing.parent_path() != it->path().parent_path())) continue;
        std::error_code err;
        if (fs::is_regular_file(it->symlink_status(err))) slots[n - 1] = it->path();
    }
}

std::vector<fs::path> findImages(const fs::path& folder, Output preferred) {
    std::vector<fs::path> slots(maxSlot);
    // Keep one slot per ID. Never move MO2-managed files. Old directories only fill gaps.
    scanFolder(folder, slots);
    scanFolder(folder / (preferred == Output::fhd ? L"FHD" : L"QHD"), slots);
    scanFolder(folder / (preferred == Output::fhd ? L"QHD" : L"FHD"), slots);
    std::vector<fs::path> files;
    for (auto& path : slots) if (!path.empty()) files.push_back(std::move(path));
    return files;
}

bool Target::supported() const {
    if (!width || !height || width > 16384 || height > 16384 ||
        uint64_t(width) * height > 33554432) return false;
    switch (format) {
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
    case DXGI_FORMAT_R10G10B10A2_UNORM: return true;
    default: return false;
    }
}

Placement GifLayout::place(Target out, UINT w, UINT h) const {
    if (!out.width || !out.height || !w || !h) return {};
    const bool inset = !fit && uint64_t(left) + right < out.width && uint64_t(top) + bottom < out.height;
    const UINT aw = inset ? out.width - left - right : out.width;
    const UINT ah = inset ? out.height - top - bottom : out.height;
    double scale = std::min(double(aw) / w, double(ah) / h);
    if (!fit) scale = std::min(percent / 100.0, scale);
    const UINT dw = std::max(1u, UINT(w * scale + .5));
    const UINT dh = std::max(1u, UINT(h * scale + .5));
    const unsigned anchor = fit || position > 8 ? 4 : position;
    return {(inset ? left : 0) + (aw - dw) * (anchor % 3) / 2,
            (inset ? top : 0) + (ah - dh) * (anchor / 3) / 2, dw, dh};
}

static Image resize(IWICImagingFactory* wic, IWICBitmapSource* frame, const fs::path& file, Target target,
                    GifLayout layout = {}, bool regionOnly = false) {
    UINT w = 0, h = 0;
    if (FAILED(frame->GetSize(&w, &h)) || !w || !h || w > 16384 || h > 16384 ||
        uint64_t(w) * h > 33554432) return {};
    ComPtr<IWICFormatConverter> converter;
    ComPtr<IWICBitmapScaler> scaler;
    auto [width, height, format] = target;
    const auto rect = layout.place(target, w, h);
    auto [x, y, dw, dh] = rect;
    if (regionOnly) {
        width = dw;
        height = dh;
        x = y = 0;
    }
    if (FAILED(wic->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(frame, GUID_WICPixelFormat32bppPBGRA,
                WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) ||
        FAILED(wic->CreateBitmapScaler(&scaler)) ||
        FAILED(scaler->Initialize(converter.Get(), dw, dh, WICBitmapInterpolationModeFant))) return {};
    Image image{file, target, {}};
    if (regionOnly) image.patch = rect;
    image.pixels.resize(size_t(width) * height);
    const UINT offset = y * width + x;
    // A right-aligned subrectangle may not have a whole stride after its last row.
    if (x && y + dh == height) {
        std::vector<uint32_t> rows(size_t(dw) * dh);
        if (FAILED(scaler->CopyPixels(nullptr, dw * 4, dw * dh * 4, reinterpret_cast<BYTE*>(rows.data())))) return {};
        for (UINT row = 0; row < dh; ++row)
            std::copy_n(rows.data() + row * dw, dw, image.pixels.data() + offset + row * width);
    } else if (FAILED(scaler->CopyPixels(nullptr, width * 4, (UINT(image.pixels.size()) - offset) * 4,
                                         reinterpret_cast<BYTE*>(image.pixels.data() + offset)))) return {};
    for (auto& pixel : image.pixels) {
        const UINT r = (pixel >> 16) & 255, g = (pixel >> 8) & 255, b = pixel & 255;
        if (format == DXGI_FORMAT_R10G10B10A2_UNORM) {
            auto expand = [](UINT c) { return (c << 2) | (c >> 6); };
            pixel = 0xc0000000u | expand(r) | (expand(g) << 10) | (expand(b) << 20);
        } else if (format == DXGI_FORMAT_R8G8B8A8_UNORM || format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB) {
            pixel = 0xff000000u | r | (g << 8) | (b << 16);
        } else pixel |= 0xff000000u;
    }
    return image;
}

Image decode(const fs::path& file, Target target, bool nativeGif, GifLayout layout) {
    if (!_wcsicmp(file.extension().c_str(), L".gif"))
        return GifReader(file, target, nativeGif, layout).next();
    if (!target.supported() || _wcsicmp(file.extension().c_str(), L".png")) return {};
    Apartment com;
    if (FAILED(com.hr) && com.hr != RPC_E_CHANGED_MODE) return {};
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    GUID container{};
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&wic))) ||
        FAILED(wic->CreateDecoderFromFilename(file.c_str(), nullptr, GENERIC_READ,
                                               WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetContainerFormat(&container)) || container != GUID_ContainerFormatPng ||
        FAILED(decoder->GetFrame(0, &frame))) return {};
    if (nativeGif && !layout.fit) {
        if (FAILED(frame->GetSize(&target.width, &target.height)) || !target.supported()) return {};
        return resize(wic.Get(), frame.Get(), file, target);
    }
    return resize(wic.Get(), frame.Get(), file, target, layout);
}

static UINT metadata(IWICMetadataQueryReader* reader, const wchar_t* key, UINT fallback = 0) {
    PROPVARIANT value{};
    if (reader && SUCCEEDED(reader->GetMetadataByName(key, &value))) {
        if (value.vt == VT_UI1) fallback = value.bVal;
        if (value.vt == VT_UI2) fallback = value.uiVal;
    }
    PropVariantClear(&value);
    return fallback;
}

struct GifReader::Impl {
    Apartment com;
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmapDecoder> decoder;
    fs::path file;
    Target target{};
    UINT index = 0, count = 0, width = 0, height = 0;
    std::vector<uint32_t> canvas, part, backup;
    bool native = false;
    GifLayout layout;

    bool init(const fs::path& path, Target output, bool nativeGif) {
        if (!output.supported() || (FAILED(com.hr) && com.hr != RPC_E_CHANGED_MODE)) return false;
        GUID container{};
        ComPtr<IWICMetadataQueryReader> info;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
            FAILED(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                  WICDecodeMetadataCacheOnDemand, &decoder)) ||
            FAILED(decoder->GetContainerFormat(&container)) || container != GUID_ContainerFormatGif ||
            FAILED(decoder->GetFrameCount(&count)) || !count ||
            FAILED(decoder->GetMetadataQueryReader(&info))) return false;
        width = metadata(info.Get(), L"/logscrdesc/Width");
        height = metadata(info.Get(), L"/logscrdesc/Height");
        if (!width || !height || width > 8192 || height > 8192 || uint64_t(width) * height > 8388608)
            return false;
        file = path;
        native = nativeGif;
        target = native ? Target{width, height, DXGI_FORMAT_R8G8B8A8_UNORM} : output;
        canvas.resize(size_t(width) * height);
        return true;
    }

    Image next(bool regionOnly) {
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICMetadataQueryReader> info;
        ComPtr<IWICFormatConverter> rgba;
        UINT w = 0, h = 0;
        if (FAILED(decoder->GetFrame(index, &frame)) ||
            FAILED(frame->GetMetadataQueryReader(&info)) ||
            FAILED(frame->GetSize(&w, &h)) || !w || !h || w > width || h > height) return {};
        const UINT x = metadata(info.Get(), L"/imgdesc/Left");
        const UINT y = metadata(info.Get(), L"/imgdesc/Top");
        const UINT disposal = metadata(info.Get(), L"/grctlext/Disposal");
        const UINT ticks = metadata(info.Get(), L"/grctlext/Delay");
        if (x > width - w || y > height - h) return {};
        part.resize(size_t(w) * h);
        if (FAILED(wic->CreateFormatConverter(&rgba)) ||
            FAILED(rgba->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
                nullptr, 0, WICBitmapPaletteTypeCustom)) ||
            FAILED(rgba->CopyPixels(nullptr, w * 4, w * h * 4, reinterpret_cast<BYTE*>(part.data())))) return {};

        if (!index) std::fill(canvas.begin(), canvas.end(), 0xff000000u);
        if (disposal == 3) backup = canvas;
        for (UINT row = 0; row < h; ++row) {
            auto dst = canvas.data() + (y + row) * width + x;
            auto src = part.data() + row * w;
            for (UINT col = 0; col < w; ++col)
                if (src[col] >> 24) dst[col] = src[col];
        }

        Image result;
        if (native) result = Image{file, target, canvas};
        else {
            ComPtr<IWICBitmap> bitmap;
            if (FAILED(wic->CreateBitmapFromMemory(width, height, GUID_WICPixelFormat32bppRGBA,
                    width * 4, width * height * 4, reinterpret_cast<BYTE*>(canvas.data()), &bitmap))) return {};
            result = resize(wic.Get(), bitmap.Get(), file, target, layout, regionOnly);
        }
        // Delays are in hundredths of a second. Keep zero-delay GIFs from busy-looping.
        if (count > 1) result.delayMs = ticks ? std::max(20u, ticks * 10u) : 100u;
        if (disposal == 2) {
            for (UINT row = 0; row < h; ++row)
                std::fill_n(canvas.data() + (y + row) * width + x, w, 0xff000000u);
        } else if (disposal == 3) canvas.swap(backup);
        index = (index + 1) % count;
        return result;
    }
};

GifReader::GifReader(const fs::path& file, Target target, bool nativeGif, GifLayout layout) : impl(std::make_unique<Impl>()) {
    impl->layout = layout;
    if (!impl->init(file, target, nativeGif)) impl.reset();
}
GifReader::~GifReader() = default;
Image GifReader::next(bool regionOnly) { return impl ? impl->next(regionOnly) : Image{}; }

ComPtr<ID3D11Texture2D> Image::upload(ID3D11Device* device) const {
    ComPtr<ID3D11Texture2D> texture;
    if (!device || patch != Placement{} || !target.supported() ||
        pixels.size() != size_t(target.width) * target.height) return {};
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = target.width;
    desc.Height = target.height;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = target.format;
    desc.Usage = delayMs ? D3D11_USAGE_DEFAULT : D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data{pixels.data(), target.width * 4, 0};
    if (FAILED(device->CreateTexture2D(&desc, &data, &texture))) return {};
    return texture;
}
}
