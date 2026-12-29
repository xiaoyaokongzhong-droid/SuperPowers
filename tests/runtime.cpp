#undef NDEBUG
#include "game.hpp"
#include "options.hpp"
#include "hud.hpp"
#include <xinput.h>
#include <cassert>
#include <cstdio>
static bool gameForeground = true;
static bool keysDown[256]{};
static XINPUT_STATE controller{};
static ULONGLONG clockMs = 10000;
static SHORT readKey(int vk) {
    return keysDown[vk] ? SHORT(-32768) : 0;
}
static DWORD readPad(DWORD, XINPUT_STATE* s) {
    *s = controller;
    return ERROR_SUCCESS;
}
#define GetAsyncKeyState readKey
#define GetForegroundWindow() (gameForeground ? HWND(1) : nullptr)
#define GetWindowThreadProcessId(w, p) (*(p) = GetCurrentProcessId())
#define IsIconic(w) false
#define GetTickCount64() clockMs
#define XInputGetState readPad
#include "../src/plugin.cpp"
using namespace sp;
static int guarded[2]{};
static int badQueries = 0, launch = 0;
static uint64_t list[7] = {0, 0, 1, 0, 0, 3, 0};
static int hp = 100;
static vise_status_t dispatch(void*, uint64_t id, vise_native_ctx_v1* c) {
    c->return_count = 1;
    c->returns[0] = 0;
    if (id == PAD::DISABLE_CONTROL_ACTION && c->args[1] == vise::game::joaat32("INPUT_TOGGLE_HOLSTER"))
        ++guarded[c->args[0] == 2];
    if (id == PLAYER::IS_PLAYER_CONTROL_ON)
        ++badQueries;
    if (id == PLAYER::PLAYER_PED_ID) {
        c->return_count = 2;
        c->returns[0] = 1;
        c->returns[1] = 0;
    }
    if (id == ENTITY::DOES_ENTITY_EXIST || id == ENTITY::IS_ENTITY_A_PED || id == PED::IS_PED_IN_MELEE_COMBAT)
        c->returns[0] = 1;
    if (id == ENTITY::GET_ENTITY_COORDS) {
        c->return_count = 2;
        c->returns[0] = c->args[0] == 3 ? std::bit_cast<uint32_t>(1.f) : 0;
        c->returns[1] = 0;
    }
    if (id == PED::GET_PED_NEARBY_PEDS)
        *reinterpret_cast<uint64_t*>(c->args[2]) = uint64_t(list);
    if (id == ENTITY::GET_ENTITY_HEALTH)
        c->returns[0] = hp;
    if (id == ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY)
        c->returns[0] = hp < 100;
    if (id == ENTITY::SET_ENTITY_VELOCITY && c->args[0] == 3)
        ++launch;
    return VISE_OK;
}
int main() {
    vise_host_api_v1 api{};
    api.size = sizeof api;
    api.abi_major = VISE_ABI_MAJOR;
    api.abi_minor = VISE_ABI_MINOR;
    api.query_capability = [](void*, vise_str_view_t, int32_t* out) {
        *out = 1;
        return VISE_OK;
    };
    api.invoke_native = dispatch;
    Plugin p;
    p.jetAudio.synthesize();
    double energy = 0;
    for (float sample : p.jetAudio.samples) {
        assert(std::isfinite(sample) && std::abs(sample) <= 1.f);
        energy += sample * sample;
    }
    assert(energy / p.jetAudio.samples.size() > .01);
    assert(p.jetAudio.samples.front() == 0 && p.jetAudio.samples.back() == 0);
    p.checked = p.compatible = p.hudAvailable = true;
    p.inv.bind(&api);
    p.storage.open(fs::current_path() / L"runtime-fixture");
    auto tick = [&]() {
        clockMs += 32;
        p.tick(.032);
    };
    Pad probe;
    uint64_t probeMs = 0;
    probe.read(0, probeMs);
    probe.read(0x100, ++probeMs);
    p.guardPad(probe, false);
    assert(!guarded[0] && !guarded[1]);
    for (auto mask : {0x104, 0x100, 0, 0}) {
        probe.read(uint16_t(mask), ++probeMs);
        p.guardPad(probe, false);
    }
    assert(guarded[0] == 4 && guarded[1] == 4);
    p.guardPad(probe, false);
    assert(guarded[0] == 4);
    for (auto mask : {4, 0x204, 0}) {
        if (mask == 0x204)
            probeMs += 1001;
        probe.read(uint16_t(mask), ++probeMs);
        p.guardPad(probe, false);
        assert(guarded[0] == 4 && guarded[1] == 4);
    }
    for (auto mask : {0x204, 0x200, 0x208, 0x24}) {
        probe.read(uint16_t(mask), ++probeMs);
        p.guardPad(probe, false);
    }
    assert(guarded[0] == 8 && guarded[1] == 8);
    p.consumed = 0;
    p.releaseFrames = 0;
    p.hud.start();
    vise_draw_api_v1 d{};
    d.size = sizeof d;
    d.viewport_width = 1920;
    d.viewport_height = 1080;
    d.draw_line = [](void*, float, float, float, float, float, float, float, float, float) {};
    d.draw_text = [](void*, float, float, vise_str_view_t, float, float, float, float, float, int32_t) {};
    d.create_canvas = [](void*, uint32_t, uint32_t) { return uint32_t(1); };
    d.update_canvas = [](void*, uint32_t, const uint8_t* rgba, size_t bytes, uint32_t stride) {
        return int32_t(
            rgba && ((bytes == 768 * 768 * 4 && stride == 3072) || (bytes == 640 * 80 * 4 && stride == 2560)));
    };
    d.draw_canvas = [](void*, uint32_t, float, float, float, float, float, float, float, float) {
        return int32_t(1);
    };
    tick();
    keysDown[VK_HOME] = true;
    tick();
    if (!p.hud.pending.panel.open) {
        printf("FAIL Home suppressed, interaction checks=%d\n", badQueries);
        return 1;
    }
    p.hud.render(d);
    assert(p.hud.renderFlags.load() & 2);
    assert(p.hud.panelReady);
    for (int i = 0; i < 120; ++i) {
        tick();
        p.hud.render(d);
        assert(p.hud.panelReady && p.panel.open);
    }
    gameForeground = false;
    tick();
    assert(!p.panel.open && !p.hud.pending.panel.open);
    gameForeground = true;
    tick();
    assert(!p.panel.open); // Home stayed down across the focus change.
    keysDown[VK_HOME] = false;
    tick();
    keysDown[VK_HOME] = true;
    tick();
    assert(p.panel.open);
    auto upload = d.update_canvas;
    d.update_canvas = [](void*, uint32_t, const uint8_t*, size_t, uint32_t) { return int32_t(0); };
    p.panel.revision++;
    tick();
    p.hud.render(d);
    assert(p.hud.panelReady && p.hud.panelRev != p.panel.revision);
    d.update_canvas = upload;
    p.hud.render(d);
    assert(p.hud.panelRev == p.panel.revision);
    keysDown[VK_HOME] = false;
    tick();
    controller.Gamepad.wButtons = 0x200;
    tick();
    controller.Gamepad.wButtons = 0x204;
    tick();
    assert(!p.panel.open);
    controller.Gamepad.wButtons = 0;
    tick();
    tick();
    controller.Gamepad.wButtons = 4;
    tick();
    clockMs += 1001;
    controller.Gamepad.wButtons = 0x204;
    tick();
    assert(!p.panel.open && !p.consumed);
    controller.Gamepad.wButtons = 0x200;
    tick();
    controller.Gamepad.wButtons = 0x204;
    tick();
    assert(p.hud.pending.panel.open);
    controller.Gamepad.wButtons = 0;
    tick();
    keysDown[VK_BACK] = true;
    tick();
    keysDown[VK_BACK] = false;
    tick();
    tick();
    p.cfg.standard = false;
    controller.Gamepad.wButtons = 0x208;
    tick();
    assert(!p.wheel.pressed);
    controller.Gamepad.wButtons = 0;
    tick();
    p.cfg.standard = true;
    for (auto key : {0x20, 0, 8, 0, 0x28, 0, 0x220, 0}) {
        controller.Gamepad.wButtons = WORD(key);
        tick();
        assert(!p.wheel.pressed);
    }
    controller.Gamepad.wButtons = 8;
    tick();
    controller.Gamepad.wButtons = 0x208;
    tick();
    assert(p.wheel.pressed);
    clockMs += 320;
    tick();
    assert(p.wheel.show && !p.panel.open);
    controller.Gamepad.wButtons = 0x200;
    tick();
    assert(!p.wheel.pressed);
    controller.Gamepad.wButtons = 0x204;
    tick();
    assert(p.panel.open);
    controller.Gamepad.wButtons = 0;
    tick();
    keysDown[VK_CONTROL] = keysDown[VK_HOME] = true;
    p.hud.composed = true;
    tick();
    assert(p.panel.open && !p.hud.composed);
    keysDown[VK_CONTROL] = keysDown[VK_HOME] = false;
    tick();
    keysDown[VK_BACK] = true;
    tick();
    keysDown[VK_BACK] = false;
    tick();
    tick();
    controller.Gamepad.wButtons = 0x208;
    tick();
    assert(p.wheel.pressed);
    clockMs += 330;
    tick();
    controller.Gamepad.wButtons = 0;
    tick();
    tick();
    keysDown['U'] = true;
    tick();
    clockMs += 320;
    controller.Gamepad.sThumbRX = 30000;
    tick();
    assert(p.hud.pending.wheel && p.wheel.hover == 2);
    p.hud.shown = 0;
    p.hud.render(d);
    assert(p.hud.renderFlags.load() & 4);
    p.hud.publish({{}, -1, false, false, "绊倒 · 已失衡"});
    p.hud.render(d);
    assert(p.hud.renderFlags.load() & 64);
    // Equal-length Chinese labels must not collapse into identical missing-glyph boxes.
    auto zh = art::toastPixels("瞬间瘫倒");
    auto other = art::toastPixels("横向冲击");
    assert(zh.size() == 640 * 80 * 4);
    if (GetFileAttributesW(L"C:\\Windows\\Fonts\\msyh.ttc") != INVALID_FILE_ATTRIBUTES)
        assert(zh != other);
    {
        auto pixels = art::toastPixels("绊倒 · 已失衡");
        for (size_t i = 0; i < pixels.size(); i += 4)
            std::swap(pixels[i], pixels[i + 2]);
        Gdiplus::Bitmap bmp(640, 80, 2560, PixelFormat32bppARGB, pixels.data());
        CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
        assert(bmp.Save(L"runtime-fixture/toast.png", &png, nullptr) == Gdiplus::Ok);
    }
    if (GetEnvironmentVariableW(L"SP_TEST_COMPOSITION", nullptr, 0)) {
        Composition layer;
        assert(layer.init());
        Panel panel;
        panel.toggle();
        assert(layer.upload(p.cfg, -1, panel, false, false));
        assert(layer.layout(960, 255));
        panel.toggle();
        for (int i = 0; i < 8; ++i)
            assert(layer.upload(p.cfg, i, panel, false, false));
        assert(layer.layout(640, 220));
        assert(!IsWindowVisible(layer.window));
        Composition toast(640, 80), sight(32, 32);
        Gdiplus::Bitmap msg(640, 80, PixelFormat32bppPARGB), aim(32, 32, PixelFormat32bppPARGB);
        art::drawToast(msg, "念力冲击");
        art::drawSight(aim);
        assert(toast.init(nullptr, &layer) && toast.submit(msg) && toast.layout(480, 255));
        assert(sight.init(nullptr, &layer) && sight.submit(aim) && sight.layout(32, 255));
        puts("DirectComposition toast and sight passed");
        puts("Hidden D3D11 DirectComposition panel and wheel passed");
    }
    p.hud.stop();
    keysDown['U'] = false;
    tick();
    assert(p.cfg.selected == Blast && !p.wheel.show);
    keysDown['N'] = true;
    tick();
    hp = 85;
    tick();
    assert(launch == 1 && badQueries == 0);
    puts("PASS Home, RB+Left menu, RB+Right wheel, U + right stick, enhanced contact with no interaction "
         "prompts");
}
