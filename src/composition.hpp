#pragma once
#include "art.hpp"
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dcomp.h>
#include <wrl/client.h>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dcomp.lib")

namespace sp {
using Microsoft::WRL::ComPtr;
// Independent of the game's DX12 Present. All HWND and graphics work stays on one thread.
struct Composition {
    HWND window{};
    ComPtr<ID3D11Device> gpu;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDCompositionDevice> device;
    ComPtr<IDCompositionTarget> target;
    ComPtr<IDCompositionVisual> visual;
    ComPtr<IDCompositionSurface> surface;
    ComPtr<ID3D11Texture2D> texture;
    UINT side, height;
    explicit Composition(UINT w = art::Size, UINT h = art::Size) : side(w), height(h) {}
    bool shown = false;
    int lastX = 0, lastY = 0, lastWidth = 0;
    void hide() {
        if (window)
            ShowWindow(window, SW_HIDE);
        shown = false;
    }
    bool place(int x, int y, int width) {
        if (shown && x == lastX && y == lastY && width == lastWidth)
            return true;
        if (!layout(width, 255) ||
            !SetWindowPos(window, HWND_TOP, x, y, width, int(height * width / side),
                          SWP_NOACTIVATE | SWP_SHOWWINDOW) ||
            !IsWindowVisible(window))
            return false;
        lastX = x;
        lastY = y;
        lastWidth = width;
        shown = true;
        return true;
    }
    ~Composition() {
        if (window)
            DestroyWindow(window);
    }
    bool init(HWND owner = nullptr, Composition* shared = nullptr) {
        window = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT |
                                     WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                 L"STATIC", L"SuperPowers Overlay", WS_POPUP, 0, 0, side, height, owner,
                                 nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!window || !SetLayeredWindowAttributes(window, 0, 255, LWA_ALPHA))
            return false;
        if (shared) {
            gpu = shared->gpu;
            context = shared->context;
            device = shared->device;
        } else {
            ComPtr<IDXGIDevice> dx;
            if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                         D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &gpu,
                                         nullptr, &context)) ||
                FAILED(gpu.As(&dx)) || FAILED(DCompositionCreateDevice(dx.Get(), IID_PPV_ARGS(&device))))
                return false;
        }
        if (FAILED(device->CreateTargetForHwnd(window, TRUE, &target)) ||
            FAILED(device->CreateVisual(&visual)) || FAILED(target->SetRoot(visual.Get())))
            return false;
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = side;
        desc.Height = height;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET;
        return SUCCEEDED(gpu->CreateTexture2D(&desc, nullptr, &texture)) &&
               SUCCEEDED(
                   device->CreateSurface(side, height, desc.Format, DXGI_ALPHA_MODE_PREMULTIPLIED, &surface)) &&
               SUCCEEDED(visual->SetContent(surface.Get()));
    }
    bool upload(const Config& cfg, int hover, Panel panel, bool field, bool ignite) {
        Gdiplus::Bitmap bmp(side, side, PixelFormat32bppPARGB);
        if (panel.open)
            art::drawPanel(bmp, cfg, panel, field, ignite);
        else
            art::draw(bmp, cfg, hover);
        return submit(bmp);
    }
    bool submit(Gdiplus::Bitmap& bmp) {
        Gdiplus::BitmapData bits{};
        Gdiplus::Rect rect(0, 0, side, height);
        if (bmp.LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &bits) != Gdiplus::Ok)
            return false;
        if (bits.Stride > 0)
            context->UpdateSubresource(texture.Get(), 0, nullptr, bits.Scan0, UINT(bits.Stride), 0);
        bool ok = bits.Stride > 0;
        bmp.UnlockBits(&bits);
        if (!ok)
            return false;
        POINT at{};
        ComPtr<IDXGISurface2> tile;
        if (FAILED(surface->BeginDraw(nullptr, IID_PPV_ARGS(&tile), &at)))
            return false;
        UINT index{};
        ComPtr<ID3D11Texture2D> dst;
        ok = SUCCEEDED(tile->GetResource(IID_PPV_ARGS(&dst), &index));
        if (ok) {
            D3D11_BOX box{0, 0, 0, side, height, 1};
            context->CopySubresourceRegion(dst.Get(), index, UINT(at.x), UINT(at.y), 0, texture.Get(), 0, &box);
        }
        return SUCCEEDED(surface->EndDraw()) && ok && SUCCEEDED(device->Commit());
    }
    bool layout(int size, BYTE opacity) {
        float scale = float(size) / side;
        D2D_MATRIX_3X2_F matrix{scale, 0, 0, scale, 0, 0};
        return SUCCEEDED(visual->SetTransform(matrix)) && SUCCEEDED(device->Commit()) &&
               SetLayeredWindowAttributes(window, 0, opacity, LWA_ALPHA);
    }
};
} // namespace sp
