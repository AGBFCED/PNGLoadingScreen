#pragma once
#include "Images.h"
#include "../build/BackgroundVS.h"
#include "../build/BackgroundPS.h"
#include <algorithm>

namespace png {
struct Surface {
    ComPtr<ID3D11Texture2D> buffer;
    ComPtr<ID3D11RenderTargetView> view;
    Target size{};
    bool bound = false;
};

inline Target describe(ID3D11Texture2D* buffer) {
    D3D11_TEXTURE2D_DESC d{};
    buffer->GetDesc(&d);
    if (d.SampleDesc.Count != 1 || d.MipLevels != 1 || d.ArraySize != 1) return {};
    return {d.Width, d.Height, d.Format};
}

// The swap chain may expose a low-resolution proxy, while the UI uses the
// full game window. A legacy INI override only affects that upscaler case.
inline Target outputSize(Target internal, bool upscaler, Output mode, Target window) {
    if (!upscaler) return internal;
    if (mode == Output::qhd) window = {2560,1440,DXGI_FORMAT_R8G8B8A8_UNORM};
    if (mode == Output::fhd) window = {1920,1080,DXGI_FORMAT_R8G8B8A8_UNORM};
    if (window.supported() && internal.format == window.format &&
        window.width > internal.width && window.height > internal.height) return window;
    return internal;
}

inline Target windowSize(IDXGISwapChain* swap) {
    DXGI_SWAP_CHAIN_DESC d{};
    RECT area{};
    if (swap && SUCCEEDED(swap->GetDesc(&d)) && d.OutputWindow &&
        GetClientRect(d.OutputWindow,&area) && area.right > 0 && area.bottom > 0)
        return {UINT(area.right),UINT(area.bottom),DXGI_FORMAT_R8G8B8A8_UNORM};
    return {};
}

struct Background {
    IDXGISwapChain* chain{};
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context, deferred;
    ComPtr<ID3D11VertexShader> vertex;
    ComPtr<ID3D11PixelShader> pixel;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> resource;
    Target source{}, internal{}, content{};
    bool canScale = false;
    bool uiCopy = false;
    // Limit outstanding copies on the shared upscaler output. Keep queries
    // across menu closes: an old frame may still be on the GPU. Only the
    // display callback uses these counters; the menu event thread never waits.
    static constexpr unsigned queueLimit = 4;
    ComPtr<ID3D11Query> completion[queueLimit];
    unsigned submitted = 0, cursor = 0;

    HRESULT frameStatus() {
        auto status = device->GetDeviceRemovedReason();
        if (FAILED(status) || submitted < queueLimit) return status;
        // A single non-flushing poll. On S_FALSE leave the game to present
        // and retry next frame without adding another upload or copy.
        return context->GetData(completion[cursor].Get(), nullptr, 0, D3D11_ASYNC_GETDATA_DONOTFLUSH);
    }
    void markSubmitted() {
        if (!completion[cursor]) return;
        context->End(completion[cursor].Get());
        cursor = (cursor + 1) % queueLimit;
        if (submitted < queueLimit) ++submitted;
    }
    struct Observation {
        UINT width{}, height{}, format{}, bind{}, misc{}, targets{};
        bool depth{}, fullscreen{};
        bool operator==(const Observation&) const = default;
    } observed{};

    bool initialize(IDXGISwapChain* swap, Output mode, bool upscaler = false) {
        chain = swap;
        ComPtr<ID3D11Texture2D> buffer;
        if (FAILED(chain->GetDevice(IID_PPV_ARGS(&device))) ||
            FAILED(chain->GetBuffer(0, IID_PPV_ARGS(&buffer)))) return false;
        internal = describe(buffer.Get());
        if (!internal.width) return false;
        source = outputSize(internal,upscaler,mode,upscaler && mode == Output::automatic ? windowSize(swap) : Target{});
        device->GetImmediateContext(&context);
        if (!context) return false;
        // Work around SkyrimUpscaler's low-resolution proxy. Let WIC compose
        // at the selected output size. No game shaders or command lists here.
        uiCopy = source != internal;
        if (uiCopy) {
            D3D11_QUERY_DESC q{D3D11_QUERY_EVENT,0};
            for (auto& event : completion)
                if (FAILED(device->CreateQuery(&q,&event))) return false;
            return true;
        }
        D3D11_SAMPLER_DESC desc{};
        desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        desc.AddressU = desc.AddressV = desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        desc.ComparisonFunc = D3D11_COMPARISON_NEVER;
        desc.MaxLOD = D3D11_FLOAT32_MAX;
        desc.MaxAnisotropy = 1;
        canScale = SUCCEEDED(device->CreateDeferredContext(0, &deferred)) &&
            SUCCEEDED(device->CreateVertexShader(backgroundVS, sizeof backgroundVS, nullptr, &vertex)) &&
            SUCCEEDED(device->CreatePixelShader(backgroundPS, sizeof backgroundPS, nullptr, &pixel)) &&
            SUCCEEDED(device->CreateSamplerState(&desc, &sampler));
        // A single-threaded D3D device may not expose deferred contexts.
        return canScale || source.supported();
    }

    bool upload(const Image& image) {
        if (!canScale && image.target != source) return false;
        auto next = image.upload(device.Get());
        ComPtr<ID3D11ShaderResourceView> srv;
        if (!next || (!uiCopy && FAILED(device->CreateShaderResourceView(next.Get(), nullptr, &srv)))) return false;
        texture = std::move(next);
        resource = std::move(srv);
        content = image.target;
        return true;
    }

    bool update(const Image& frame) {
        if (!texture || frame.target != content || !frame.delayMs) return false;
        if (frame.patch == Placement{}) {
            if (frame.pixels.size() != size_t(content.width) * content.height) return false;
            context->UpdateSubresource(texture.Get(), 0, nullptr, frame.pixels.data(), content.width * 4, 0);
            return true;
        }
        const auto [x,y,w,h] = frame.patch;
        if (canScale || !w || !h || x >= content.width || y >= content.height ||
            w > content.width-x || h > content.height-y || frame.pixels.size() != size_t(w)*h) return false;
        D3D11_BOX region{x,y,0,x+w,y+h,1};
        context->UpdateSubresource(texture.Get(), 0, &region, frame.pixels.data(), w*4, 0);
        return true;
    }

    // Never fall back to the proxy buffer in this mode. Re-evaluate the
    // active attachments each frame instead of retaining a game's resource.
    Surface uiDestination() {
        observed = {};
        Surface s;
        ID3D11RenderTargetView* rt[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
        ComPtr<ID3D11DepthStencilView> depth;
        context->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,rt,&depth);
        s.view.Attach(rt[0]);
        observed.depth = depth != nullptr;
        observed.targets = s.view ? 1 : 0;
        for (UINT i=1; i<D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i) {
            if (rt[i]) { ++observed.targets; rt[i]->Release(); }
        }
        if (!s.view || observed.targets != 1) return {};
        ComPtr<ID3D11Resource> resourceRef;
        s.view->GetResource(&resourceRef);
        if (!resourceRef || FAILED(resourceRef.As(&s.buffer))) return {};
        D3D11_RENDER_TARGET_VIEW_DESC view{};
        s.view->GetDesc(&view);
        D3D11_TEXTURE2D_DESC d{};
        s.buffer->GetDesc(&d);
        observed.width = d.Width;
        observed.height = d.Height;
        observed.format = d.Format;
        observed.bind = d.BindFlags;
        observed.misc = d.MiscFlags;
        D3D11_VIEWPORT vp[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
        UINT count = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
        context->RSGetViewports(&count,vp);
        observed.fullscreen = count == 1 && vp[0].TopLeftX == 0 && vp[0].TopLeftY == 0 &&
            vp[0].Width == float(source.width) && vp[0].Height == float(source.height);
        if (view.ViewDimension != D3D11_RTV_DIMENSION_TEXTURE2D || view.Format != source.format ||
            describe(s.buffer.Get()) != source || d.Usage != D3D11_USAGE_DEFAULT ||
            d.CPUAccessFlags || d.SampleDesc.Quality) return {};
        constexpr UINT color = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        // Shared output as reported by DXGISwapChainDX11Wrapper, or a dedicated
        // UI pass with a single full-size viewport and no depth attachment.
        const bool sharedOutput = d.BindFlags == color && d.MiscFlags == D3D11_RESOURCE_MISC_SHARED;
        const bool uiPass = !depth && observed.fullscreen && !d.MiscFlags &&
            (d.BindFlags == color || d.BindFlags == D3D11_BIND_RENDER_TARGET);
        if (!sharedOutput && !uiPass) return {};
        s.size = source;
        s.bound = true;
        return s;
    }

    Surface destination() {
        if (uiCopy) return uiDestination();
        Surface s;
        if (FAILED(chain->GetBuffer(0, IID_PPV_ARGS(&s.buffer)))) return {};
        s.size = describe(s.buffer.Get());
        if (!s.size.width) return {};
        internal = s.size;
        if (!canScale && s.size != source) return {};
        if (s.size != content && FAILED(device->CreateRenderTargetView(s.buffer.Get(), nullptr, &s.view)))
            return {};
        return s;
    }

    bool paint(const Surface& s, GifLayout layout = {}) {
        if (!s.buffer || !texture) return false;
        if (uiCopy) {
            if (!s.bound || s.size != source || content != source) return false;
            context->CopyResource(s.buffer.Get(), texture.Get());
            return true;
        }
        // In direct-copy mode the WIC decoder has already positioned the frame.
        if (!canScale) layout = {};
        const auto [x, y, w, h] = layout.place(s.size, content.width, content.height);
        const bool full = w == s.size.width && h == s.size.height;
        if (full && s.size == content) {
            context->CopyResource(s.buffer.Get(), texture.Get());
            return true;
        }
        if (!canScale || !w || !h) return false;
        auto view = s.view;
        if (!view && FAILED(device->CreateRenderTargetView(s.buffer.Get(), nullptr, &view))) return false;
        if (!full) {
            const float black[4] = {0, 0, 0, 1};
            deferred->ClearRenderTargetView(view.Get(), black);
        }
        D3D11_VIEWPORT vp{float(x), float(y), float(w), float(h), 0, 1};
        deferred->RSSetViewports(1, &vp);
        deferred->OMSetRenderTargets(1, view.GetAddressOf(), nullptr);
        deferred->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        deferred->VSSetShader(vertex.Get(), nullptr, 0);
        deferred->PSSetShader(pixel.Get(), nullptr, 0);
        deferred->PSSetSamplers(0, 1, sampler.GetAddressOf());
        deferred->PSSetShaderResources(0, 1, resource.GetAddressOf());
        deferred->Draw(3, 0);
        ComPtr<ID3D11CommandList> commands;
        if (FAILED(deferred->FinishCommandList(FALSE, &commands))) return false;
        context->ExecuteCommandList(commands.Get(), TRUE);
        return true;
    }
};
}
