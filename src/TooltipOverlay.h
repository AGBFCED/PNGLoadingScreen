#pragma once
#include "Background.h"
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <cmath>

namespace png {
// Cache only the caption. The game owns the output surface and may change it
// between frames, including when an upscaler switches to the UI resolution.
class TooltipOverlay {
    ComPtr<ID3D11BlendState> blend;
    ComPtr<ID3D11ShaderResourceView> texture;
    Target output{};
    const char* line{}; // stable, owned by the immutable Tooltips table
    D3D11_VIEWPORT area{};

    static Image rasterize(Target size, const char* utf8) {
        struct Apartment {
            HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            ~Apartment() { if (SUCCEEDED(result)) CoUninitialize(); }
        } apartment;
        if (FAILED(apartment.result) && apartment.result != RPC_E_CHANGED_MODE) return {};
        int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, nullptr, 0);
        if (count < 2) return {};
        std::wstring text(count, L'\0');
        if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, text.data(), count)) return {};
        text.resize(count - 1);
        // Bound layout work even for an XML file with one extremely long tip.
        if (text.size() > 512) {
            text.resize(511);
            if (IS_HIGH_SURROGATE(text.back())) text.pop_back();
            text += L'\u2026';
        }

        ComPtr<IDWriteFactory> write;
        ComPtr<ID2D1Factory> draw;
        ComPtr<IWICImagingFactory> wic;
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                    reinterpret_cast<IUnknown**>(write.GetAddressOf()))) ||
            FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, draw.GetAddressOf())) ||
            FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                    IID_PPV_ARGS(&wic)))) return {};

        const float unit = std::min(float(size.height), size.width * 9.f / 16.f) / 1440.f;
        const float font = std::max(14.f, std::round(32.f * unit));
        const float width = std::floor(size.width * .48f);
        const float pad = std::ceil(font * 2.f);
        ComPtr<IDWriteTextFormat> format;
        ComPtr<IDWriteInlineObject> ellipsis;
        DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        if (FAILED(write->CreateTextFormat(L"Malgun Gothic", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                       DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, font, L"ko-KR", &format)) ||
            FAILED(format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER)) ||
            FAILED(write->CreateEllipsisTrimmingSign(format.Get(), &ellipsis)) ||
            FAILED(format->SetTrimming(&trim, ellipsis.Get()))) return {};
        const float spacing = std::ceil(font * 1.5f);
        if (FAILED(format->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, spacing, font * 1.1f))) return {};
        ComPtr<IDWriteTextLayout> layout;
        DWRITE_TEXT_METRICS metrics{};
        if (FAILED(write->CreateTextLayout(text.data(), UINT32(text.size()), format.Get(), width,
                                          spacing * 3, &layout)) ||
            FAILED(layout->GetMetrics(&metrics))) return {};
        const float height = std::clamp(metrics.height, spacing, spacing * 3);
        const UINT w = UINT(width + 2 * pad), h = UINT(height + font);
        if (w > size.width || h > size.height / 5) return {};
        auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
        ComPtr<IWICBitmap> bitmap;
        ComPtr<ID2D1RenderTarget> target;
        if (FAILED(wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap)) ||
            FAILED(draw->CreateWicBitmapRenderTarget(bitmap.Get(), props, &target))) return {};
        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        ComPtr<ID2D1SolidColorBrush> ink;
        ComPtr<ID2D1GradientStopCollection> stops;
        ComPtr<ID2D1LinearGradientBrush> strip;
        const D2D1_GRADIENT_STOP shades[]{
            {0, D2D1::ColorF(0x090b0e, 0.f)}, {.06f, D2D1::ColorF(0x090b0e, .77f)},
            {.94f, D2D1::ColorF(0x090b0e, .77f)}, {1, D2D1::ColorF(0x090b0e, 0.f)}
        };
        if (FAILED(target->CreateSolidColorBrush(D2D1::ColorF(0x000000, .95f), &ink)) ||
            FAILED(target->CreateGradientStopCollection(shades, 4, &stops)) ||
            FAILED(target->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(
                D2D1::Point2F(), D2D1::Point2F(float(w), 0)), stops.Get(), &strip))) return {};
        target->BeginDraw();
        target->Clear(D2D1::ColorF(0, 0.f));
        target->FillRectangle(D2D1::RectF(0, 0, float(w), float(h)), strip.Get());
        target->DrawTextLayout(D2D1::Point2F(pad + 1, font / 2 + 2), layout.Get(), ink.Get());
        ink->SetColor(D2D1::ColorF(0xfbf9f1));
        target->DrawTextLayout(D2D1::Point2F(pad, font / 2), layout.Get(), ink.Get());
        if (FAILED(target->EndDraw())) return {};
        Image result;
        result.target = {w, h, DXGI_FORMAT_B8G8R8A8_UNORM};
        result.pixels.resize(size_t(w) * h);
        if (FAILED(bitmap->CopyPixels(nullptr, w * 4, w * h * 4,
                                      reinterpret_cast<BYTE*>(result.pixels.data())))) return {};
        // Do not blank the game's field if only the dark backing was produced.
        if (std::none_of(result.pixels.begin(), result.pixels.end(),
                         [](uint32_t px) { return (px & 0xff) > 100; })) return {};
        return result;
    }

public:
    ComPtr<ID3D11CommandList> record(Background& bg, const Surface& surface, const char* tip) noexcept {
        try {
            if (!bg.canScale || !surface.buffer || !tip) return {};
            auto view = surface.view;
            if (!view && FAILED(bg.device->CreateRenderTargetView(surface.buffer.Get(), nullptr, &view))) return {};
            if (!blend) {
                D3D11_BLEND_DESC desc{};
                auto& rt = desc.RenderTarget[0];
                rt.BlendEnable = TRUE;
                rt.SrcBlend = rt.SrcBlendAlpha = D3D11_BLEND_ONE;
                rt.DestBlend = rt.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
                rt.BlendOp = rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;
                rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
                if (FAILED(bg.device->CreateBlendState(&desc, &blend))) return {};
            }
            if (tip != line || output != surface.size) {
                auto image = rasterize(surface.size, tip);
                auto uploaded = image.upload(bg.device.Get());
                ComPtr<ID3D11ShaderResourceView> resource;
                if (!uploaded || FAILED(bg.device->CreateShaderResourceView(uploaded.Get(), nullptr, &resource)))
                    return {};
                texture = std::move(resource);
                output = surface.size;
                line = tip;
                auto w = float(image.target.width), h = float(image.target.height);
                area = {std::round((output.width - w) / 2), std::round(output.height * .89f - h / 2),
                        w, h, 0, 1};
            }
            return bg.quad(view.Get(), texture.Get(), area, blend.Get());
        } catch (...) { return {}; }
    }
};
}
