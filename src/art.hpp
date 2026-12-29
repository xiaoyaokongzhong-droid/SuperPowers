#pragma once
#include "panel.hpp"
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <vector>
#include <string>
#pragma comment(lib, "gdiplus.lib")

namespace sp::art {
using namespace Gdiplus;
constexpr int Size = 768;
constexpr float rad = 0.01745329252f;
inline PointF pt(float theta, float r) {
    return {cosf(theta * rad) * r, sinf(theta * rad) * r};
}
inline std::wstring wide(const char* text) {
    wchar_t buf[180]{};
    MultiByteToWideChar(CP_UTF8, 0, text, -1, buf, 180);
    return buf;
}
inline void label(Graphics& g, const char* s, float x, float y, float px, Color c, bool bold = false) {
    Font font(L"Microsoft YaHei UI", px, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
    StringFormat fmt;
    fmt.SetAlignment(StringAlignmentCenter);
    fmt.SetLineAlignment(StringAlignmentCenter);
    SolidBrush brush(c);
    g.DrawString(wide(s).c_str(), -1, &font, PointF(x, y), &fmt, &brush);
}
inline void glyph(Graphics& g, int icon, Color ink) {
    Pen p(ink, 3.6f);
    p.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
    p.SetLineJoin(LineJoinRound);
    auto path = [&](std::initializer_list<PointF> a) { g.DrawLines(&p, a.begin(), int(a.size())); };
    auto circle = [&](float x, float y, float r) { g.DrawEllipse(&p, x - r, y - r, 2 * r, 2 * r); };
    switch (icon) {
    case Gravity:
        g.DrawArc(&p, -24, 7, 48, 13, -35, 250);
        path({{0, 11}, {0, -23}});
        path({{-12, -11}, {0, -23}, {12, -11}});
        path({{-18, 4}, {-18, -6}});
        path({{18, 4}, {18, -6}});
        break;
    case Soul:
        circle(-8, -6, 11);
        circle(9, 5, 11);
        path({{-12, 15}, {0, 22}, {15, 16}});
        break;
    case Blast:
        for (int i = 0; i < 8; i++) {
            auto a = pt(i * 45.f, 10), b = pt(i * 45.f, i % 2 ? 18.f : 24.f);
            g.DrawLine(&p, a, b);
        }
        circle(0, 0, 4);
        break;
    case Barrage:
        path({{-23, -1},
              {-3, -9},
              {1, -23},
              {6, -23},
              {7, -9},
              {24, -1},
              {24, 4},
              {6, 1},
              {4, 15},
              {11, 20},
              {11, 23},
              {-9, 23},
              {-9, 20},
              {-3, 15},
              {-4, 1},
              {-23, 4},
              {-23, -1}});
        break;
    case ThrowCar:
        path({{-23, 9}, {-23, -2}, {-5, -2}, {-5, -20}, {9, -20}, {15, -5}, {23, -1}, {23, 9}, {20, 9}});
        path({{0, -14}, {6, -14}, {10, -5}, {0, -5}, {0, -14}});
        path({{-10, -15}, {-10, -3}});
        path({{-2, 9}, {9, 9}});
        for (float x : {-17.f, -6.f, 15.f})
            circle(x, 10, 4.5f);
        break;
    case Warp:
        for (float x : {-15.f, 15.f})
            g.DrawEllipse(&p, x - 7, -21.f, 14.f, 42.f);
        path({{-14, 0}, {14, 0}});
        path({{6, -8}, {14, 0}, {6, 8}});
        break;
    case Push:
        for (float x : {-23.f, -7.f, 9.f})
            path({{x, -16}, {x + 14, 0}, {x, 16}});
        break;
    case Fall:
        circle(-14, -16, 5);
        path({{-8, -10}, {3, 1}, {20, -2}});
        path({{-18, 5}, {-5, -6}, {6, -17}});
        path({{2, 0}, {14, 12}});
        path({{-21, 21}, {21, 21}});
        break;
    }
}
inline void draw(Bitmap& bmp, const Config& cfg, int active) {
    Graphics g(&bmp);
    g.Clear(Color(0, 0, 0, 0));
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.TranslateTransform(384, 384);
    const Color ice(255, 235, 248, 255), teal(255, 98, 242, 210), ink(255, 7, 28, 36);
    SolidBrush core(Color(236, 10, 19, 32));
    g.FillEllipse(&core, -150, -150, 300, 300);
    Pen edge(Color(170, 154, 204, 222), 1.f);
    g.DrawEllipse(&edge, -151, -151, 302, 302);
    for (int i = 0; i < 8; i++) {
        bool on = i == active;
        float theta = -90.f + i * 45, outer = on ? 351.f : 335.f;
        GraphicsPath wedge;
        wedge.AddArc(-outer, -outer, outer * 2, outer * 2, theta - 22.f, 44.f);
        wedge.AddArc(-162.f, -162.f, 324.f, 324.f, theta + 21.4f, -42.8f);
        wedge.CloseFigure();
        LinearGradientBrush grad(PointF(-330, -330), PointF(330, 330),
                                 on ? Color(255, 181, 255, 211) : Color(228, 29, 49, 65),
                                 on ? Color(255, 63, 224, 218) : Color(228, 12, 18, 32));
        g.FillPath(&grad, &wedge);
        Pen rim(on ? teal : Color(108, 165, 204, 226), on ? 3.f : 1.f);
        g.DrawPath(&rim, &wedge);
        Pen arc(on ? ink : Color(180, 98, 242, 210), 3.f);
        g.DrawArc(&arc, -outer + 10, -outer + 10, 2 * outer - 20, 2 * outer - 20, theta - 3.f, 6.f);
        PointF m = pt(theta, on ? 256.f : 246.f);
        auto state = g.Save();
        g.TranslateTransform(m.X, m.Y - 17);
        glyph(g, cfg.slots[i], on ? ink : ice);
        g.Restore(state);
        label(g, translate(names[cfg.slots[i]], cfg.english), m.X, m.Y + 32, 21, on ? ink : ice, true);
    }
    const int power = active >= 0 ? cfg.slots[active] : cfg.selected;
    label(g, "S U P E R P O W E R S", 0, -83, 14, teal, true);
    label(g, translate(names[power], cfg.english), 0, -27, 36, ice, true);
    label(g, translate(hints[power], cfg.english), 0, 23, 19, Color(255, 177, 206, 219));
    Pen divider(teal, 2.f);
    g.DrawLine(&divider, -16, 59, 16, 59);
    label(g, translate(active < 0 ? "推动摇杆选择" : "松开确认   ·   回中取消", cfg.english), 0, 88,
          cfg.english ? 13.f : 16.f, teal);
}
#include "panel_art.inl"
inline std::vector<uint8_t> rgbaBytes(Bitmap& bmp) {
    int w = int(bmp.GetWidth()), h = int(bmp.GetHeight());
    Rect rect(0, 0, w, h);
    BitmapData data{};
    std::vector<uint8_t> rgba(w * h * 4);
    if (bmp.LockBits(&rect, ImageLockModeRead, PixelFormat32bppARGB, &data) != Ok)
        return {};
    for (int y = 0; y < h; y++) {
        auto src = static_cast<const uint8_t*>(data.Scan0) + y * data.Stride;
        auto dst = rgba.data() + y * w * 4;
        for (int x = 0; x < w * 4; x += 4) {
            dst[x] = src[x + 2];
            dst[x + 1] = src[x + 1];
            dst[x + 2] = src[x];
            dst[x + 3] = src[x + 3];
        }
    }
    bmp.UnlockBits(&data);
    return rgba;
}
inline std::vector<uint8_t> pixels(const Config& cfg, int active, Panel panel = {}, bool field = false,
                                   bool ignite = false) {
    Bitmap bmp(Size, Size, PixelFormat32bppARGB);
    if (panel.open)
        drawPanel(bmp, cfg, panel, field, ignite);
    else
        draw(bmp, cfg, active);
    return rgbaBytes(bmp);
}
constexpr int ToastWidth = 640, ToastHeight = 80;
inline void drawToast(Bitmap& bmp, const std::string& message) {
    {
        Graphics g(&bmp);
        g.Clear(Color(230, 10, 22, 35));
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        SolidBrush accent(Color(255, 105, 244, 210));
        g.FillRectangle(&accent, 0, 0, 6, ToastHeight);
        label(g, message.c_str(), 320, 40, message.size() > 48 ? 23.f : 29.f, Color(255, 175, 255, 235), true);
    }
}
inline void drawStrikeMark(Bitmap& bmp) {
    Graphics g(&bmp);
    g.Clear(Color(0, 0, 0, 0));
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    Pen ring(Color(245, 255, 178, 68), 2.f);
    SolidBrush fill(Color(70, 255, 128, 32));
    g.FillEllipse(&fill, 6, 6, 20, 20);
    g.DrawEllipse(&ring, 6, 6, 20, 20);
    g.DrawLine(&ring, 13, 16, 19, 16);
    g.DrawLine(&ring, 16, 13, 16, 19);
}
inline void drawSight(Bitmap& bmp) {
    Graphics g(&bmp);
    g.Clear(Color(0, 0, 0, 0));
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    Pen border(Color(190, 8, 25, 32), 4.f), ink(Color(255, 127, 255, 219), 2.f);
    for (auto pen : {&border, &ink})
        for (int i = 0; i < 4; i++) {
            auto a = pt(float(i * 90), 4), b = pt(float(i * 90), 11);
            g.DrawLine(pen, 16 + a.X, 16 + a.Y, 16 + b.X, 16 + b.Y);
        }
}
inline std::vector<uint8_t> toastPixels(const std::string& message) {
    Bitmap bmp(ToastWidth, ToastHeight, PixelFormat32bppARGB);
    drawToast(bmp, message);
    return rgbaBytes(bmp);
}
} // namespace sp::art
