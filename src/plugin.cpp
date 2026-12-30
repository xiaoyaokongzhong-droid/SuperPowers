#include "game.hpp"
#include "jet_audio.hpp"
#include "options.hpp"
#include "hud.hpp"
#include <xinput.h>
#include <memory>

namespace sp {
struct Input {
    Pad pad;
    int slot = -1;
    uint64_t nextSearch = 0;
    float x = 0, y = 0;
    bool lost = false;
    static bool key(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
    static int heldModifiers() {
        return (key(VK_CONTROL) ? Ctrl : 0) | (key(VK_SHIFT) ? Shift : 0) | (key(VK_MENU) ? Alt : 0) |
               (key(VK_LWIN) || key(VK_RWIN) ? 0x800 : 0);
    }
    static int captureChord(int mods) {
        // Ignore side-specific modifier aliases and mouse buttons.
        for (int vk = VK_BACK; vk <= VK_OEM_CLEAR; ++vk)
            if (vk != VK_SHIFT && vk != VK_CONTROL && vk != VK_MENU && vk != VK_RETURN &&
                vk != VK_DELETE && !(vk >= VK_LSHIFT && vk <= VK_RMENU) && key(vk))
                return mods | vk;
        return mods | (key(VK_RETURN) ? 0x800 : 0);
    }
    static bool focused() {
        DWORD pid = 0;
        auto w = GetForegroundWindow();
        GetWindowThreadProcessId(w, &pid);
        return w && pid == GetCurrentProcessId() && !IsIconic(w);
    }
    void poll(uint64_t ms) {
        XINPUT_STATE s{};
        lost = false;
        if (slot >= 0 && XInputGetState(slot, &s) != ERROR_SUCCESS) {
            slot = -1;
            lost = true;
            pad.first = true;
            s = {};
        }
        if (slot < 0 && ms >= nextSearch) {
            nextSearch = ms + 1000;
            for (int i = 0; i < 4; i++)
                if (XInputGetState(i, &s) == ERROR_SUCCESS) {
                    slot = i;
                    pad.first = true;
                    break;
                }
        }
        pad.read(s.Gamepad.wButtons, ms);
        x = s.Gamepad.sThumbRX / 32768.f;
        y = s.Gamepad.sThumbRY / 32768.f;
        if (key(VK_LEFT) || key(VK_RIGHT) || key(VK_UP) || key(VK_DOWN)) {
            x = float(key(VK_RIGHT)) - float(key(VK_LEFT));
            y = float(key(VK_UP)) - float(key(VK_DOWN));
        }
    }
};

struct Plugin : Game {
    JetAudio jetAudio;
    Storage storage;
    void updateJetAudio() {
        if (jetAudio.gain <= 0)
            return;
        if (!jetAudio.attempted && (flyby.phase == Flyby::Loading || bomber.phase == Flyby::Loading))
            trace(jetAudio.start() ? "Airstrike: jet audio ready" : "Airstrike: extra jet audio unavailable");
        if (jetAudio.output) {
            const bool focused = Input::focused();
            jetAudio.mix(0, flyby, me_pos, focused);
            jetAudio.mix(1, bomber, me_pos, focused);
        }
    }
    Menu menu;
    Hud hud;
    Input input;
    Controls wheel;
    Panel panel;
    PanelInput keys;
    bool waitRelease = false, combo = false, suppressChord = false;
    vise_handle_t tickHandle{}, hudHandle{};
    bool slow = false, checked = false, compatible = false, paused = true, hudAvailable = false;
    double nextCheck = 0, nextMenu = 0;
    void setSlow(bool b) {
        if (slow == b)
            return;
        if (inv.invoke_void(MISC::SET_TIME_SCALE, b ? .2f : 1.f))
            slow = b;
    }
    uint16_t consumed = 0;
    int releaseFrames = 0;
    void guardPad(const Pad& pad, bool menuOpen) {
        // Capture only actual chords. Keep their release edges out of both input groups.
        auto dir = pad.now & 15;
        auto shoulder = pad.now & 0x300;
        bool direction = dir && !(dir & (dir - 1));
        if (direction && (shoulder == 0x100 || shoulder == 0x200) && !(pad.now & 0x30) &&
            pad.chord(uint16_t(shoulder | dir)) &&
            !(shoulder == 0x200 && dir == 8 && (!cfg.standard || player_veh.valid()))) {
            consumed |= uint16_t(shoulder | dir);
        }
        if ((pad.now & 0x33f) == 0x24)
            consumed |= 0x24; // WorldSmith View + Left
        if (menuOpen)
            consumed |= pad.now & 0x230f;
        if (consumed & pad.now)
            releaseFrames = 2;
        else
            consumed = 0;
        if (!consumed && !releaseFrames && !menuOpen)
            return;
        if (!consumed && releaseFrames)
            --releaseFrames;
        constexpr const char* blocked[] = {"INPUT_TOGGLE_HOLSTER",
                                           "INPUT_VEH_TOGGLE_HOLSTER",
                                           "INPUT_OPEN_WHEEL_MENU",
                                           "INPUT_WEAPON_WHEEL",
                                           "INPUT_SELECT_ITEM_WHEEL",
                                           "INPUT_QUICK_EQUIP_ITEM",
                                           "INPUT_COVER",
                                           "INPUT_VEH_HANDBRAKE",
                                           "INPUT_PHONE",
                                           "INPUT_HUD_SPECIAL",
                                           "INPUT_CONTEXT",
                                           "INPUT_CONTEXT_Y",
                                           "INPUT_CONTEXT_SECONDARY",
                                           "INPUT_VEH_RADIO_WHEEL",
                                           "INPUT_NEXT_CAMERA",
                                           "INPUT_VEH_NEXT_CAMERA",
                                           "INPUT_VEH_HEADLIGHT",
                                           "INPUT_CELLPHONE_UP",
                                           "INPUT_CELLPHONE_DOWN",
                                           "INPUT_CELLPHONE_LEFT",
                                           "INPUT_CELLPHONE_RIGHT"};
        for (int group : {0, 2})
            for (auto name : blocked)
                inv.call<void>(PAD::DISABLE_CONTROL_ACTION, group, vise::game::joaat32(name), true);
    }
    void suspend() {
        consumed = 0;
        releaseFrames = 0;
        suppressChord = false;
        combo = false;
        panel.open = false;
        panel.recording = false;
        keys.first = true;
        setSlow(false);
        wheel.reset();
        hud.publish({});
        input.pad.first = true;
        if (!paused) {
            cleanup();
            paused = true;
        }
    }
    void record(std::string_view s) {
        trace(s);
        storage.log << GetTickCount64() << " " << s << std::endl;
    }
    bool supported() {
        if (checked)
            return compatible;
        if (now < nextCheck)
            return false;
        nextCheck = now + 2;
        vise_target_image_info_v1 image{};
        image.size = sizeof image;
        if (inv.host().target_image(&image) != VISE_OK)
            return false;
        checked = true;
        compatible = vise::view(image.build) == "1.0.2.1";
        record(compatible ? "Game 1.0.2.1 ready" : "Unsupported game build, gameplay disabled");
        return compatible;
    }
    unsigned logged = 0;
    bool wasPunch = false;
    std::string_view phase{};
    void report(std::string_view name) {
        if (phase != name) {
            phase = name;
            record(name);
        }
    }
    void tick(double dt) {
        auto flags = hud.renderFlags.load(std::memory_order_relaxed);
        if (flags != logged) {
            constexpr const char* stages[] = {"HUD callback ready",
                                              "Panel canvas submitted",
                                              "Wheel canvas submitted",
                                              "Panel fallback",
                                              "Wheel fallback",
                                              "HUD exception",
                                              "Chinese toast canvas submitted",
                                              "Toast fallback",
                                              "D3D11 DirectComposition ready",
                                              "DirectComposition failed, using DX12 HUD",
                                              "DirectComposition panel committed",
                                              "DirectComposition wheel committed",
                                              "DirectComposition window shown",
                                              "DirectComposition toast shown",
                                              "DirectComposition sight shown"};
            for (unsigned i = 0; i < std::size(stages); i++)
                if ((flags & ~logged) & (1u << i))
                    record(stages[i]);
            logged = flags;
        }
        auto ms = GetTickCount64();
        now = ms / 1000.;
        updateSoul(!Input::focused());
        if (!menu.submenu && now >= nextMenu) {
            nextMenu = now + 2;
            if (menu.attach(cfg))
                record("VISE submenu registered");
        }
        if (menu.flush(cfg, storage)) {
            wheel.reset();
            record("Configuration updated");
        }
        if (menu.release.exchange(false))
            cleanup();
        if (!supported() || !Input::focused()) {
            report(compatible ? "Waiting for game focus" : "Waiting for compatible build");
            suspend();
            return;
        }
        if (!pushes.empty())
            updatePushes();
        if (!falls.empty())
            updateFalls();
        const auto ext = menu.submenu ? Menu::resolve() : nullptr;
        bool open = inv.host().is_menu_open() || (ext && ext->is_menu_open && ext->is_menu_open());
        input.poll(ms);
        const Pad& pad = input.pad;
        const int mods = Input::heldModifiers();
        auto bound = [&](int chord) { return chordDown(chord, mods, Input::key(chord & 0xff)); };
        if (soul.phase != Possession::Idle) {
            for (const auto* action : {"INPUT_SELECT_WEAPON", "INPUT_WEAPON_WHEEL", "INPUT_OPEN_WHEEL_MENU",
                                       "INPUT_SELECT_ITEM_WHEEL", "INPUT_QUICK_EQUIP_ITEM", "INPUT_CHARACTER_WHEEL", "INPUT_CONTEXT", "INPUT_CONTEXT_SECONDARY",
                                       "INPUT_CONTEXT_A", "INPUT_CONTEXT_B", "INPUT_CONTEXT_X", "INPUT_CONTEXT_Y",
                                       "INPUT_INTERACTION_MENU", "INPUT_PHONE"}) {
                for (int groupId : {0, 2})
                    inv.invoke_void(PAD::DISABLE_CONTROL_ACTION, groupId, vise::game::joaat32(action), true);
            }
            if (!open) enableSoulMelee();
            if (bound(cfg.ability) || bound(cfg.alternate) ||
                (cfg.standard && pad.chord(Pad::wheelMask)))
                updateSoul(true);
            waitRelease = true;
            wheel.reset();
            setSlow(false);
            updateFlyby();
            std::string soulNotice = now < until ? notice : "";
            if (soul.phase == Possession::Active) {
                const int seconds = std::max(0, static_cast<int>(std::ceil(soul.deadline - now)));
                soulNotice = cfg.english ? "Soul invasion  " + std::to_string(seconds) + " s"
                                         : "灵魂入侵  " + std::to_string(seconds) + " 秒";
            }
            hud.publish({cfg, -1, false, false, soulNotice});
            return;
        }
        if (!input.lost)
            guardPad(pad, panel.open || waitRelease);
        if (!(pad.now & XINPUT_GAMEPAD_DPAD_RIGHT))
            suppressChord = false;
        if (!open && !panel.open && !suppressChord && pad.now == 0x202 && pad.chord(0x202)) {
            inv.host().emit_event("vise.menu.open");
            open = true;
        }
        if (open || input.lost) {
            report(open ? "VISE menu open" : "Controller lost");
            combo = false;
            panel.open = false;
            panel.recording = false;
            keys.first = true;
            // Menus should not erase the persistent field and ignition toggles.
            if (input.lost) {
                suspend();
                return;
            }
            setSlow(false);
            wheel.reset();
            hud.publish({});
            input.pad.first = true;
            stopAirstrike();
            updateFlyby();
            if (!paused) {
                loose(held);
                held = {};
                end_cannon();
                punched.clear();
                punch_hp.clear();
                punch_contacts.clear();
                punch_cars.clear();
            }
            return;
        }
        // VISE 0.9.9 scripts/lib/prompt_helpers.luau uses IS_PLAYER_CONTROL_ON
        // for interaction IDs. A player index is not a prompt handle.

        unsigned nav = 0;
        constexpr int navCodes[] = {VK_HOME, VK_BACK, VK_PRIOR, VK_NEXT, VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT,
                                    VK_RETURN};
        for (int i = 0; i < int(std::size(navCodes)); ++i)
            if (Input::key(navCodes[i]))
                nav |= 1u << i;

        for (int i = 0; i < 4; ++i)
            if (bound(cfg.quick[i]))
                nav |= 512u << i;
        unsigned edge = keys.edges(nav);
        const bool switchDisplay = hudAvailable && !panel.recording && (edge & 1) && mods == Ctrl;
        if (switchDisplay) {
            if (hud.composed)
                hud.composed = false;
            else if (!hud.worker)
                hud.enableComposition();
            else if (WaitForSingleObject(hud.worker, 0) == WAIT_TIMEOUT && !(hud.renderFlags.load() & 512u))
                hud.composed = true;
            record(hud.composed ? "Display test: DirectComposition" : "Display restored: DX12 HUD");
        }
        const bool toggle = (pad.mainMenu() && !suppressChord && pad.now == 0x204) ||
                            ((edge & 1) && (mods == 0 || (switchDisplay && !panel.open)));
        if (hudAvailable && (panel.open || toggle)) {
            combo = false;
            setSlow(false);
            wheel.reset();
            stopAirstrike();
            updateFlyby();
            if (panel.recording) {
                const int chord = panel.padBinding() ? int(Input::key(VK_RETURN)) : Input::captureChord(mods);
                panel.capture(chord, pad, Input::key(VK_ESCAPE) || pad.edge(XINPUT_GAMEPAD_B),
                              Input::key(VK_DELETE), cfg, storage);
            } else if (toggle || pad.edge(XINPUT_GAMEPAD_B) || (edge & 2)) {
                panel.toggle();
                record(panel.open ? "Panel open" : "Panel closed");
                if (panel.open) {
                    loose(held);
                    held = {};
                    end_cannon();
                    punch_hp.clear();
                    punch_contacts.clear();
                    punch_cars.clear();
                } else
                    waitRelease = true;
            } else if (panel.editable() && ((edge & 256) || pad.edge(XINPUT_GAMEPAD_A))) {
                panel.beginRecording();
            } else {
                auto dir = [&](uint16_t a, uint16_t b, unsigned k) {
                    return int(pad.edge(b) || (edge & (k << 1))) - int(pad.edge(a) || (edge & k));
                };
                const bool shoulder = (pad.now & 0x300) != 0;
                panel.navigate(dir(0x100, 0x200, 4), shoulder ? 0 : dir(1, 2, 16), shoulder ? 0 : dir(4, 8, 64),
                               cfg, menu, storage);
            }
            for (auto code : {"INPUT_ATTACK", "INPUT_AIM", "INPUT_MELEE_ATTACK", "INPUT_WEAPON_WHEEL",
                              "INPUT_COVER", "INPUT_VEH_HANDBRAKE", "INPUT_VEH_ATTACK", "INPUT_VEH_AIM",
                              "INPUT_PHONE", "INPUT_CELLPHONE_UP", "INPUT_CELLPHONE_DOWN",
                              "INPUT_CELLPHONE_LEFT", "INPUT_CELLPHONE_RIGHT", "INPUT_VEH_RADIO_WHEEL"})
                inv.call<void>(PAD::DISABLE_CONTROL_ACTION, 0, vise::game::joaat32(code), true);
            update_hold();
            hud.publish({cfg, -1, false, false, "", panel, field, ignite});
            return;
        }
        if (waitRelease) {
            waitRelease = (pad.now & 0x332f) != 0 || nav != 0 || bound(cfg.ability) ||
                          bound(cfg.alternate) || bound(cfg.punch);
            return;
        }
        if (!refresh()) {
            report("Waiting for live player");
            if (!paused) {
                cleanup();
                paused = true;
            }
            wheel.reset();
            hud.publish({});
            setSlow(false);
            return;
        }
        paused = false;
        const bool riding = player_veh.valid();
        report(riding ? "Gameplay ready: vehicle" : "Gameplay ready: on foot");
        auto quick = [&](int i) {
            return pad.chord(uint16_t(0x100 | (1 << cfg.padDir[i]))) || (edge & (512u << i));
        };
        const auto mask = Pad::wheelMask;
        if (combo && !pad.standardChord(mask) && (pad.now & mask) == mask)
            wheel.reset();
        if (!pad.standardChord(mask))
            combo = false;
        else if (cfg.standard && pad.now == mask && pad.chord(mask) && !wheel.pressed) {
            combo = true;
            suppressChord = true;
        }
        if (!(pad.now & mask))
            suppressChord = false;
        if (suppressChord) {
            for (auto code :
                 {"INPUT_NEXT_CAMERA", "INPUT_VEH_NEXT_CAMERA", "INPUT_COVER", "INPUT_VEH_HANDBRAKE",
                  "INPUT_VEH_ATTACK", "INPUT_VEH_AIM", "INPUT_CONTEXT", "INPUT_CONTEXT_SECONDARY"})
                inv.call<void>(PAD::DISABLE_CONTROL_ACTION, 0, vise::game::joaat32(code), true);
        }
        bool key = combo || bound(cfg.ability) || bound(cfg.alternate);
        bool cancel = Input::key(VK_ESCAPE) || (pad.now & XINPUT_GAMEPAD_B);
        const bool wasVisible = wheel.show;
        auto event = wheel.update(key, cancel, ms, cfg[Delay], input.x, input.y);
        if (!wasVisible && wheel.show)
            record("Wheel open");
        if (event == Controls::Selected)
            record(std::string("Wheel selection: ") + ids[cfg.slots[wheel.hover]]);
        if (event == Controls::Cast)
            record(std::string("Ability cast requested: ") + ids[cfg.selected]);
        setSlow(wheel.show && cfg[Slow] && hudAvailable);
        if (wheel.show && hudAvailable) {
            for (auto code : {vise::game::joaat32("INPUT_LOOK_LR"), vise::game::joaat32("INPUT_LOOK_UD"),
                              vise::game::joaat32("INPUT_ATTACK"), vise::game::joaat32("INPUT_AIM")})
                inv.call<void>(PAD::DISABLE_CONTROL_ACTION, 0, code, true);
        }
        if (event == Controls::Selected && hudAvailable) {
            cfg.selected = cfg.slots[wheel.hover];
            storage.put(L"wheel.ini", "Selected", cfg.selected);
            toast(names[cfg.selected]);
        }
        bool free = !wheel.pressed && event == Controls::Idle;
        if (free && quick(2)) {
            field = !field;
            toast(field ? "排斥力场  开" : "排斥力场  关");
        }
        if (free && quick(3)) {
            ignite = !ignite;
            toast(ignite ? "点火之触  开" : "点火之触  关");
        }
        if (free && !riding && quick(0))
            grab();
        if (riding && Input::key(VK_NUMPAD9))
            boost(float(dt));
        const bool wave = free && quick(1);
        const bool modifier = free && !riding && (pad.punch() || bound(cfg.punch) || bound('N'));
        if (modifier && !wasPunch)
            record(cfg[Punch] ? "Punch armed" : "Punch disabled");
        wasPunch = modifier;
        const bool scanCombat = cfg[Punch] && !riding;
        if (scanCombat || wave || (field && now >= nextField) || (ignite && now >= nextFire) ||
            cannon.phase == Cannon::Load) {
            float radius = modifier && cfg[Wave] ? 6.f + cfg[Range] : 6.f;
            if (wave)
                radius = std::max(radius, float(cfg[Radius]));
            if (cannon.phase == Cannon::Load)
                radius = 32;
            collect(radius);
        } else
            near_all.clear();
        if (scanCombat || !punched.empty()) {
            size_t before = punched.size();
            combat(modifier);
            if (punched.size() > before)
                record("Punch contact registered");
        }
        if (riding || !cfg[Punch]) {
            punch_hp.clear();
            punch_contacts.clear();
            punch_cars.clear();
        }
        area(wave);
        if (event == Controls::Cast)
            cast(cfg.selected);
        updateWarp();
        update_hold();
        update_cannon();
        updateFlyby();
        Frame frame{cfg, wheel.hover, wheel.show, wheel.pressed && !wheel.show, now < until ? notice : ""};
        if (hudAvailable && !wheel.show)
            frame.strike = strikeMarks();
        hud.publish(std::move(frame));
    }
};
static std::unique_ptr<Plugin> active;
static void VISE_CALL step(void* obj, double dt) {
    auto& p = *static_cast<Plugin*>(obj);
    try {
        p.tick(dt);
        p.updateJetAudio();
    } catch (...) {
        p.suspend();
        p.jetAudio.close();
        p.record("Tick aborted");
    }
}
static void VISE_CALL draw(void* obj, const vise_draw_api_v1* d) {
    if (d)
        try {
            static_cast<Plugin*>(obj)->hud.render(*d);
        } catch (...) {
            static_cast<Plugin*>(obj)->hud.renderFlags.fetch_or(32);
        }
}
} // namespace sp
VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    using namespace sp;
    vise::Host api(host);
    if (api.check() != VISE_OK)
        return VISE_ERR_ABI_MISMATCH;
    if (!info || !host->register_tick || !host->unregister_tick)
        return VISE_ERR_INVALID_ARG;
    if (active)
        return VISE_ERR_ALREADY_REGISTERED;
    try {
        auto p = std::make_unique<Plugin>();
        HMODULE mod{};
        wchar_t buf[32768]{};
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                reinterpret_cast<LPCWSTR>(&active), &mod) ||
            !GetModuleFileNameW(mod, buf, 32768))
            return VISE_ERR_UNAVAILABLE;
        p->storage.open(fs::path(buf).parent_path() / L"SuperPowers");
        p->storage.load(p->cfg);
        p->jetAudio.gain = std::clamp(int(p->storage.get(L"settings.ini", "JetVolume", 65)), 0, 100) * .01f;
        p->inv.bind(host);
        vise::fill_info(info, "SuperPowers", "0.5.6", "SuperPowers contributors");
        p->hud.start();
        p->hudAvailable = host->unregister_hud && api.register_hud(draw, p.get(), &p->hudHandle) == VISE_OK;
        auto result = api.register_tick(step, p.get(), &p->tickHandle);
        if (result != VISE_OK) {
            if (p->hudAvailable)
                api.unregister_hud(p->hudHandle);
            p->hud.stop();
            return result;
        }
        if (p->hudAvailable && p->storage.get(L"settings.ini", "DirectComposition", 1))
            p->hud.enableComposition();
        p->record(p->hudAvailable ? "SuperPowers 0.5.6 ready" : "HUD unavailable, wheel selection disabled");
        active = std::move(p);
        return VISE_OK;
    } catch (...) {
        return VISE_ERR_INTERNAL;
    }
}
VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host) {
    using namespace sp;
    if (!active)
        return;
    vise::Host api(host);
    api.unregister_tick(active->tickHandle);
    if (active->hudAvailable)
        api.unregister_hud(active->hudHandle);
    active->menu.detach();
    active->setSlow(false);
    active->cleanup();
    active->hud.stop();
    active.reset();
}
