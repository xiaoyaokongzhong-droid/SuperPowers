#pragma once
#include "composition.hpp"
#include <vise.hpp>
#include <mutex>
#include <atomic>

namespace sp {
struct Frame {
    Config config;
    int focus = -1;
    bool wheel = false, sight = false;
    std::string message;
    Panel panel{};
    bool field = false, ignite = false;
    StrikeMarks strike{};
};
struct Hud {
    std::mutex lock;
    std::atomic<unsigned> renderFlags{0};
    Frame pending;
    ULONG_PTR gdip = 0;
    uint32_t canvas = 0, toastCanvas = 0;
    std::string toastCached;
    std::array<int, 8> last{};
    int cached = -3;
    unsigned panelRev = 0;
    uint32_t panelCanvas = 0;
    bool panelReady = false;
    uint64_t shown = 0;
    float alpha = 0;
    HANDLE worker{}, quit{};
    std::atomic<bool> composed{false};
    void enableComposition() {
        if (!gdip || worker || quit)
            return;
        quit = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        composed = true;
        if (quit)
            worker = CreateThread(nullptr, 0, run, this, 0, nullptr);
        if (!worker) {
            composed = false;
            renderFlags.fetch_or(512);
        }
    }
    static DWORD WINAPI run(void* arg) {
        auto& hud = *static_cast<Hud*>(arg);
        SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        const auto hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        try {
            hud.loop();
        } catch (...) {
        }
        hud.composed = false;
        if (WaitForSingleObject(hud.quit, 0) != WAIT_OBJECT_0)
            hud.renderFlags.fetch_or(512);
        if (SUCCEEDED(hr))
            CoUninitialize();
        return 0;
    }
    void loop() {
        Composition layer, toast(art::ToastWidth, art::ToastHeight), sight(32, 32);
        std::array<std::unique_ptr<Composition>, airstrikePoints> markers;
        auto hideMarkers = [&] {
            for (auto& m : markers)
                if (m)
                    m->hide();
        };
        std::string lastToast;
        bool lastEnglish = false;
        Composition* shared = nullptr;
        auto initLayer = [&](Composition& item, HWND game) {
            if (!item.init(game, shared))
                return false;
            if (!shared) {
                shared = &item;
                renderFlags.fetch_or(256);
            }
            return true;
        };
        bool visible = false;
        int lastSize = 0, x = 0, y = 0, hover = -2;
        unsigned revision = 0;
        bool menu = false;
        while (WaitForSingleObject(quit, visible ? 8 : 16) == WAIT_TIMEOUT) {
            MSG msg{};
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            Frame f;
            {
                std::scoped_lock l(lock);
                f = pending;
            }
            HWND game = GetForegroundWindow();
            DWORD pid{};
            RECT rect{};
            POINT origin{};
            bool strikeVisible = std::any_of(f.strike.begin(), f.strike.end(), [](auto p) { return p.visible; });
            if (!composed || (!f.panel.open && !f.wheel && !f.sight && f.message.empty() && !strikeVisible) || !game ||
                !GetWindowThreadProcessId(game, &pid) || pid != GetCurrentProcessId() || IsIconic(game) ||
                !GetClientRect(game, &rect) || !ClientToScreen(game, &origin) || rect.bottom < 100 ||
                rect.right < 100) {
                layer.hide();
                visible = false;
                toast.hide();
                sight.hide();
                hideMarkers();
                continue;
            }
            const bool aux = !f.panel.open && !f.wheel;
            if (aux && visible) {
                ShowWindow(layer.window, SW_HIDE);
                visible = false;
            }
            const int cx = origin.x + rect.right / 2, cy = origin.y + rect.bottom / 2;
            for (size_t i = 0; i < markers.size(); ++i) {
                auto& marker = markers[i];
                const auto mark = f.strike[i];
                if (!aux || !mark.visible) {
                    if (marker)
                        marker->hide();
                    continue;
                }
                if (!marker) {
                    marker = std::make_unique<Composition>(32, 32);
                    if (!initLayer(*marker, game))
                        return;
                    Gdiplus::Bitmap bmp(32, 32, PixelFormat32bppPARGB);
                    art::drawStrikeMark(bmp);
                    if (!marker->submit(bmp))
                        return;
                }
                if (GetForegroundWindow() == game && composed &&
                    !marker->place(origin.x + int(mark.x * float(rect.right)) - 16,
                                  origin.y + int(mark.y * float(rect.bottom)) - 16, 32))
                    return;
            }
            if (aux && f.sight) {
                if (!sight.window) {
                    if (!initLayer(sight, game))
                        return;
                    Gdiplus::Bitmap bmp(32, 32, PixelFormat32bppPARGB);
                    art::drawSight(bmp);
                    if (!sight.submit(bmp))
                        return;
                }
                if (GetForegroundWindow() == game && composed) {
                    if (!sight.place(cx - 16, cy - 16, 32))
                        return;
                    renderFlags.fetch_or(16384);
                }
            } else
                sight.hide();
            if (aux && !f.message.empty()) {
                if (!toast.window && !initLayer(toast, game))
                    return;
                if (lastToast != f.message || lastEnglish != f.config.english) {
                    Gdiplus::Bitmap bmp(art::ToastWidth, art::ToastHeight, PixelFormat32bppPARGB);
                    art::drawToast(bmp, localized(f.message, f.config.english));
                    if (!toast.submit(bmp))
                        return;
                    lastToast = f.message;
                    lastEnglish = f.config.english;
                }
                int w = std::min(int(rect.right * .85), std::clamp(int(rect.bottom * .425), 310, 640));
                if (GetForegroundWindow() == game && composed) {
                    if (!toast.place(cx - w / 2, origin.y + int(rect.bottom * .855) - w / 16, w))
                        return;
                    renderFlags.fetch_or(8192);
                }
            } else
                toast.hide();
            if (aux)
                continue;
            if (!layer.window) {
                if (!initLayer(layer, game))
                    return;
            }
            const bool panel = f.panel.open;
            int size =
                int(float(std::min(rect.right, rect.bottom)) * (panel ? .93f : .675f * f.config[Scale] * .01f));
            int left = origin.x + (rect.right - size) / 2, top = origin.y + (rect.bottom - size) / 2;
            if (!visible || menu != panel || revision != f.panel.revision || hover != f.focus) {
                if (!layer.upload(f.config, f.focus, f.panel, f.field, f.ignite))
                    return;
                revision = f.panel.revision;
                hover = f.focus;
                renderFlags.fetch_or(panel ? 1024u : 2048u);
            }
            if ((!visible || size != lastSize || menu != panel) &&
                !layer.layout(size, panel ? BYTE(255) : BYTE(f.config[Opacity] * 255 / 100)))
                return;
            {
                std::scoped_lock guard(lock);
                if (!composed || GetForegroundWindow() != game || pending.panel.open != panel ||
                    (!panel && !pending.wheel)) {
                    if (visible)
                        ShowWindow(layer.window, SW_HIDE);
                    visible = false;
                    continue;
                }
            }
            if (!visible || size != lastSize || left != x || top != y) {
                if (!SetWindowPos(layer.window, HWND_TOP, left, top, size, size,
                                  SWP_NOACTIVATE | SWP_SHOWWINDOW))
                    return;
                if (!IsWindowVisible(layer.window))
                    return;
                renderFlags.fetch_or(4096);
                x = left;
                y = top;
                lastSize = size;
            }
            menu = panel;
            visible = true;
        }
    }
    void start() {
        Gdiplus::GdiplusStartupInput init;
        if (Gdiplus::GdiplusStartup(&gdip, &init, nullptr) != Gdiplus::Ok)
            gdip = 0;
    }
    void stop() {
        if (worker) {
            SetEvent(quit);
            WaitForSingleObject(worker, INFINITE);
            CloseHandle(worker);
            worker = nullptr;
        }
        if (quit) {
            CloseHandle(quit);
            quit = nullptr;
        }
        if (gdip)
            Gdiplus::GdiplusShutdown(gdip);
        gdip = 0;
    }
    void publish(Frame f) {
        std::scoped_lock l(lock);
        pending = std::move(f);
    }
    void render(const vise_draw_api_v1& d) {
        renderFlags.fetch_or(1, std::memory_order_relaxed);
        Frame f;
        {
            std::scoped_lock l(lock);
            f = pending;
        }
        if (composed) {
            alpha = 0;
            return;
        }
        auto t = GetTickCount64();
        float step = std::min(1.f, float(t - shown) / 110.f);
        shown = t;
        alpha = std::clamp(alpha + (f.wheel ? step : -step), 0.f, 1.f);
        float cx = d.viewport_width / 2, cy = d.viewport_height / 2;
        if (cx < 20 || cy < 20 || !d.draw_line || !d.draw_text)
            return;
        if (!f.panel.open && !f.wheel) {
            for (auto mark : f.strike)
                if (mark.visible) {
                    float x = mark.x * d.viewport_width, y = mark.y * d.viewport_height;
                    d.draw_line(d.ctx, x - 7, y, x + 7, y, 1.f, .7f, .27f, .95f, 2.f);
                    d.draw_line(d.ctx, x, y - 7, x, y + 7, 1.f, .7f, .27f, .95f, 2.f);
                }
        }
        if (f.panel.open) {
            alpha = 0;
            bool drawn = false;
            if (gdip && d.size >= offsetof(vise_draw_api_v1, destroy_canvas) + sizeof(d.destroy_canvas) &&
                d.create_canvas && d.update_canvas && d.draw_canvas) {
                if (!panelCanvas)
                    panelCanvas = d.create_canvas(d.ctx, art::Size, art::Size);
                if (panelCanvas) {
                    if (!panelReady || panelRev != f.panel.revision) {
                        auto bytes = art::pixels(f.config, -1, f.panel, f.field, f.ignite);

                        if (!bytes.empty() &&
                            d.update_canvas(d.ctx, panelCanvas, bytes.data(), bytes.size(), art::Size * 4)) {
                            panelReady = true;
                            panelRev = f.panel.revision;
                        }
                    }
                    float side = std::min(cx, cy) * 1.86f;
                    if (panelReady)
                        drawn = d.draw_canvas(d.ctx, panelCanvas, cx - side / 2, cy - side / 2, side, side, 1,
                                              1, 1, 1) != 0;
                }
            }
            if (!drawn && panelReady) {
                panelReady = false; // re-upload on the next frame
            }
            renderFlags.fetch_or(drawn ? 2u : 8u, std::memory_order_relaxed);
            if (!drawn)
                d.draw_text(d.ctx, cx, cy, vise::view("HUD unavailable - Home to close"), 1.2f, 1, 1, 1, 1,
                            VISE_TEXT_ALIGN_CENTER);
            return;
        }

        if (alpha > 0) {
            float size = std::min(cx, cy) * 1.35f * (.94f + .06f * alpha) * f.config[Scale] * .01f;
            bool drawn = false;
            if (gdip && d.size >= offsetof(vise_draw_api_v1, destroy_canvas) + sizeof(d.destroy_canvas) &&
                d.create_canvas && d.update_canvas && d.draw_canvas) {
                if (!canvas)
                    canvas = d.create_canvas(d.ctx, art::Size, art::Size);
                if (canvas) {
                    int key = (f.focus >= 0 ? f.focus : 8 + f.config.selected) + (f.config.english ? 16 : 0);
                    if (f.wheel && (key != cached || last != f.config.slots)) {
                        auto bytes = art::pixels(f.config, f.focus);
                        if (!bytes.empty() &&
                            d.update_canvas(d.ctx, canvas, bytes.data(), bytes.size(), art::Size * 4)) {
                            cached = key;
                            last = f.config.slots;
                        }
                    }
                    if (cached != -3)
                        drawn = d.draw_canvas(d.ctx, canvas, cx - size / 2, cy - size / 2, size, size, 1, 1, 1,
                                              alpha * f.config[Opacity] * .01f) != 0;
                }
            }
            if (f.wheel)
                renderFlags.fetch_or(drawn ? 4u : 16u, std::memory_order_relaxed);
            if (!drawn && f.wheel) {
                for (int i = 0; i < 8; i++) {
                    auto p = art::pt(-90.f + i * 45.f, size * .31f);
                    d.draw_text(d.ctx, cx + p.X, cy + p.Y, vise::view(ids[f.config.slots[i]]), 1.2f,
                                f.focus == i ? .1f : 1.f, 1, .85f, 1, VISE_TEXT_ALIGN_CENTER);
                }
            }
        } else if (f.sight) {
            for (int i = 0; i < 4; i++) {
                auto a = art::pt(float(i * 90), 4), b = art::pt(float(i * 90), 11);
                d.draw_line(d.ctx, cx + a.X, cy + a.Y, cx + b.X, cy + b.Y, .5f, 1, .86f, 1, 2);
            }
        }
        if (!f.wheel && !f.message.empty()) {
            bool drawn = false;
            if (gdip && d.size >= offsetof(vise_draw_api_v1, destroy_canvas) + sizeof(d.destroy_canvas) &&
                d.create_canvas && d.update_canvas && d.draw_canvas) {
                if (!toastCanvas)
                    toastCanvas = d.create_canvas(d.ctx, art::ToastWidth, art::ToastHeight);
                if (toastCanvas && toastCached != f.message) {
                    auto bytes = art::toastPixels(localized(f.message, f.config.english));
                    if (!bytes.empty() &&
                        d.update_canvas(d.ctx, toastCanvas, bytes.data(), bytes.size(), art::ToastWidth * 4))
                        toastCached = f.message;
                }
                if (toastCanvas && toastCached == f.message) {
                    float w = std::min(cx * 1.7f, std::clamp(cy * .85f, 310.f, 640.f));
                    drawn =
                        d.draw_canvas(d.ctx, toastCanvas, cx - w / 2, cy * 1.71f, w, w / 8, 1, 1, 1, 1) != 0;
                }
            }
            renderFlags.fetch_or(drawn ? 64u : 128u, std::memory_order_relaxed);
            if (!drawn) {
                const char* fallback = "SuperPowers - see vise.log";
                for (int i = 0; i < Count; i++)
                    if (f.message == names[i])
                        fallback = ids[i];
                d.draw_text(d.ctx, cx, cy * 1.71f, vise::view(fallback), 1.15f, .6f, 1, .91f, 1,
                            VISE_TEXT_ALIGN_CENTER);
            }
        }
    }
};
} // namespace sp
