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

    bool initialize(IDXGISwapChain* swap, bool qhd) {
        chain = swap;
        source = qhd ? Target{2560, 1440, DXGI_FORMAT_R8G8B8A8_UNORM}
                     : Target{1920, 1080, DXGI_FORMAT_R8G8B8A8_UNORM};
        ComPtr<ID3D11Texture2D> buffer;
        if (FAILED(chain->GetDevice(IID_PPV_ARGS(&device))) ||
            FAILED(chain->GetBuffer(0, IID_PPV_ARGS(&buffer)))) return false;
        internal = describe(buffer.Get());
        if (!internal.width) return false;
        device->GetImmediateContext(&context);
        D3D11_SAMPLER_DESC desc{};
        desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        desc.AddressU = desc.AddressV = desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        desc.ComparisonFunc = D3D11_COMPARISON_NEVER;
        desc.MaxLOD = D3D11_FLOAT32_MAX;
        desc.MaxAnisotropy = 1;
        if (!context) return false;
        canScale = SUCCEEDED(device->CreateDeferredContext(0, &deferred)) &&
            SUCCEEDED(device->CreateVertexShader(backgroundVS, sizeof backgroundVS, nullptr, &vertex)) &&
            SUCCEEDED(device->CreatePixelShader(backgroundPS, sizeof backgroundPS, nullptr, &pixel)) &&
            SUCCEEDED(device->CreateSamplerState(&desc, &sampler));
        // A single-threaded D3D device may not expose deferred contexts.
        // Keep the selected folder, but let WIC size the image for direct copy.
        if (!canScale) source = internal;
        return source.supported();
    }

    bool upload(const Image& image) {
        if (!canScale && image.target != source) return false;
        auto next = image.upload(device.Get());
        ComPtr<ID3D11ShaderResourceView> srv;
        if (!next || FAILED(device->CreateShaderResourceView(next.Get(), nullptr, &srv))) return false;
        texture = std::move(next);
        resource = std::move(srv);
        content = image.target;
        return true;
    }

    bool update(const Image& frame) {
        if (!texture || frame.target != content || !frame.delayMs ||
            frame.pixels.size() != size_t(content.width) * content.height) return false;
        context->UpdateSubresource(texture.Get(), 0, nullptr, frame.pixels.data(), content.width * 4, 0);
        return true;
    }

    // Use the render target actually bound for the menu. Upscalers can expose a
    // smaller proxy swap chain while rendering the UI at full output resolution.
    Surface destination() {
        Surface s;
        context->OMGetRenderTargets(1, &s.view, nullptr);
        if (s.view) {
            D3D11_RENDER_TARGET_VIEW_DESC desc{};
            s.view->GetDesc(&desc);
            ComPtr<ID3D11Resource> r;
            s.view->GetResource(&r);
            if (desc.ViewDimension == D3D11_RTV_DIMENSION_TEXTURE2D && r && SUCCEEDED(r.As(&s.buffer))) {
                s.size = describe(s.buffer.Get());
                auto matches = [&](Target t) {
                    return s.size.width == t.width && s.size.height == t.height;
                };
                if ((!canScale && s.size == source) || (canScale && (matches(source) || matches(internal)) &&
                    (s.size.supported() || desc.Format == DXGI_FORMAT_R16G16B16A16_FLOAT ||
                     desc.Format == DXGI_FORMAT_R11G11B10_FLOAT ||
                     desc.Format == DXGI_FORMAT_R8G8B8A8_UNORM ||
                     desc.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ||
                     desc.Format == DXGI_FORMAT_B8G8R8A8_UNORM))) {
                    s.bound = true;
                    return s;
                }
            }
        }
        s = {};
        if (FAILED(chain->GetBuffer(0, IID_PPV_ARGS(&s.buffer)))) return {};
        s.size = describe(s.buffer.Get());
        if (!s.size.width) return {};
        internal = s.size;
        if (!canScale && s.size != source) return {};
        if (s.size != content && FAILED(device->CreateRenderTargetView(s.buffer.Get(), nullptr, &s.view)))
            return {};
        return s;
    }

    bool paint(const Surface& s) {
        if (!s.buffer || !texture) return false;
        if (s.size == content) {
            context->CopyResource(s.buffer.Get(), texture.Get());
            return true;
        }
        if (!s.view || !canScale) return false;
        // Record scaling separately, restoring the entire immediate pipeline
        // before Skyrim submits the level meter, loading text and other UI.
        float w = float(s.size.width), h = float(s.size.height);
        float scale = std::min(w / content.width, h / content.height);
        float dw = scale * content.width, dh = scale * content.height;
        if (w - dw < 1.5f && h - dh < 1.5f) { dw = w; dh = h; }
        else {
            const float black[4] = {0, 0, 0, 1};
            deferred->ClearRenderTargetView(s.view.Get(), black);
        }
        D3D11_VIEWPORT vp{(w - dw) / 2, (h - dh) / 2, dw, dh, 0, 1};
        auto commands = quad(s.view.Get(), resource.Get(), vp, nullptr);
        if (!commands) return false;
        context->ExecuteCommandList(commands.Get(), TRUE);
        return true;
    }

    ComPtr<ID3D11CommandList> quad(ID3D11RenderTargetView* target, ID3D11ShaderResourceView* image,
                                  const D3D11_VIEWPORT& vp, ID3D11BlendState* blend) {
        deferred->RSSetViewports(1, &vp);
        deferred->OMSetRenderTargets(1, &target, nullptr);
        deferred->OMSetBlendState(blend, nullptr, 0xffffffff);
        deferred->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        deferred->VSSetShader(vertex.Get(), nullptr, 0);
        deferred->PSSetShader(pixel.Get(), nullptr, 0);
        deferred->PSSetSamplers(0, 1, sampler.GetAddressOf());
        deferred->PSSetShaderResources(0, 1, &image);
        deferred->Draw(3, 0);
        ComPtr<ID3D11CommandList> commands;
        if (FAILED(deferred->FinishCommandList(FALSE, &commands))) return {};
        return commands;
    }
};
}
