#undef NDEBUG
#include "art.hpp"
int main() {
    ULONG_PTR token{};
    Gdiplus::GdiplusStartupInput init;
    if (Gdiplus::GdiplusStartup(&token, &init, nullptr))
        return 1;
    int result;
    {
        Gdiplus::Bitmap bmp(768, 768, PixelFormat32bppARGB);
        sp::art::draw(bmp, sp::Config{}, 6);
        CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
        result = bmp.Save(L"docs/wheel.png", &png, nullptr);
        sp::Panel panel;
        panel.toggle();
        sp::art::drawPanel(bmp, {}, panel, false, false);
        result |= bmp.Save(L"docs/menu.png", &png, nullptr);
        panel.tab = 1;
        panel.row = 5;
        sp::art::drawPanel(bmp, {}, panel, false, false);
        result |= bmp.Save(L"docs/keys.png", &png, nullptr);
        sp::Config english;
        english.english = true;
        panel.row = 13;
        sp::art::drawPanel(bmp, english, panel, false, false);
        result |= bmp.Save(L"docs/english.png", &png, nullptr);
        panel.tab = 4;
        panel.row = 0;
        sp::art::drawPanel(bmp, {}, panel, false, false);
        result |= bmp.Save(L"docs/blast.png", &png, nullptr);
    }
    Gdiplus::GdiplusShutdown(token);
    return result;
}
