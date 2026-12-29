#pragma once
#include "controls.hpp"
#include "lang.hpp"
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <atomic>
#include <memory>
#include <vise.hpp>
#include <menu_abi.hpp>

namespace sp {
namespace fs = std::filesystem;
constexpr const char* directions[] = {"Up",   "UpRight",  "Right", "DownRight",
                                      "Down", "DownLeft", "Left",  "UpLeft"};
constexpr const char* directionsZh[] = {"上", "右上", "右", "右下", "下", "左下", "左", "左上"};
constexpr int codes[] = {VK_F15, VK_F16, VK_F17, VK_F18, 'U', 'O', 'P', 'M', VK_F13, VK_F14};
constexpr const char* bindIds[] = {"Ability", "Alternate", "Punch"};
constexpr const char* chordIds[] = {"AbilityChord", "AlternateChord", "PunchChord",
                                    "GrabChord", "WaveChord", "FieldChord", "IgniteChord"};
constexpr const char* bindLabels[] = {"能力键 · M2 映射", "能力键 · 备用", "强化拳 · 背键", "驾驶加速 · 固定"};
inline int& binding(Config& c, int i) {
    if (i >= 3)
        return c.quick[i - 3];
    switch (i) {
    case 0:
        return c.ability;
    case 1:
        return c.alternate;
    default:
        return c.punch;
    }
}
inline int binding(const Config& c, int i) {
    if (i >= 3)
        return c.quick[i - 3];
    return i == 0 ? c.ability : i == 1 ? c.alternate : c.punch;
}
constexpr int Ctrl = 0x100, Shift = 0x200, Alt = 0x400, modifiers = Ctrl | Shift | Alt;
inline bool validChord(int chord) {
    if (chord <= 0 || chord > (modifiers | 0xff))
        return false;
    const int key = chord & 0xff;
    if ((chord & Alt) && key == VK_F4)
        return false;
    const bool letter = key >= 'A' && key <= 'Z' && (key != 'N' || (chord & modifiers));
    return letter || (key >= '0' && key <= '9') || (key >= VK_F1 && key <= VK_F24) ||
           (key >= VK_NUMPAD0 && key < VK_NUMPAD9) || key == VK_SPACE ||
           (key >= VK_OEM_1 && key <= VK_OEM_3) || (key >= VK_OEM_4 && key <= VK_OEM_8) ||
           key == VK_OEM_102 || ((chord & modifiers) && key >= VK_LEFT && key <= VK_DOWN);
}
inline bool chordDown(int chord, int heldModifiers, bool keyDown) {
    return chord && (chord & modifiers) == heldModifiers && keyDown;
}
inline std::string chordName(int chord) {
    if (!validChord(chord))
        return "未绑定";
    std::string name;
    if (chord & Ctrl)
        name += "Ctrl+";
    if (chord & Shift)
        name += "Shift+";
    if (chord & Alt)
        name += "Alt+";
    const int key = chord & 0xff;
    if (key >= VK_F1 && key <= VK_F24)
        return name + "F" + std::to_string(key - VK_F1 + 1);
    if (key >= VK_NUMPAD0 && key < VK_NUMPAD9)
        return name + "Num" + std::to_string(key - VK_NUMPAD0);
    if (key == VK_SPACE)
        return name + "Space";
    if (key >= VK_LEFT && key <= VK_DOWN)
        return name + std::array{"←", "↑", "→", "↓"}[key - VK_LEFT];
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9'))
        return name + char(key);
    wchar_t label[32]{};
    if (GetKeyNameTextW(LONG(MapVirtualKeyW(key, MAPVK_VK_TO_VSC) << 16), label, 32)) {
        char utf8[128]{};
        if (WideCharToMultiByte(CP_UTF8, 0, label, -1, utf8, 128, nullptr, nullptr))
            return name + utf8;
    }
    return name + "VK " + std::to_string(key);
}
constexpr const char* actions[] = {"念力抓取", "横向冲击波", "排斥力场", "点火之触"};
constexpr const char* padNames[] = {"LB + ↑", "LB + ↓", "LB + ←", "LB + →"};
constexpr const char* padIds[] = {"GrabPad", "WavePad", "FieldPad", "IgnitePad"};
constexpr const char* quickIds[] = {"GrabKey", "WaveKey", "FieldKey", "IgniteKey"};
constexpr int quickVK[] = {0,          VK_F19,     VK_F20,     VK_F21,     VK_F22,
                           VK_F23,     VK_F24,     VK_NUMPAD1, VK_NUMPAD2, VK_NUMPAD3,
                           VK_NUMPAD4, VK_NUMPAD5, VK_NUMPAD6, VK_NUMPAD7, VK_NUMPAD8};
struct Storage {
    fs::path root;
    std::ofstream log;
    void open(fs::path dir) {
        root = std::move(dir);
        std::error_code ec;
        fs::create_directories(root, ec);
        auto file = root / "SuperPowers.log";
        const bool trim = fs::exists(file, ec) && fs::file_size(file, ec) > 1024 * 1024;
        log.open(file, trim ? std::ios::trunc : std::ios::app);
    }
    int get(const wchar_t* file, const char* name, int fallback) {
        std::string s = name;
        std::wstring key(s.begin(), s.end());
        return int(GetPrivateProfileIntW(L"SuperPowers", key.c_str(), fallback, (root / file).c_str()));
    }
    bool put(const wchar_t* file, const char* name, int value) {
        std::string s = name;
        std::wstring key(s.begin(), s.end());
        bool ok = !!WritePrivateProfileStringW(L"SuperPowers", key.c_str(), std::to_wstring(value).c_str(),
                                               (root / file).c_str());
        if (!ok)
            log << "Write failed: " << name << std::endl;
        return ok;
    }
    bool savePad(const Config& c) {
        int packed = 0;
        for (int i = 0; i < 4; ++i)
            packed |= c.padDir[i] << (2 * i);
        return put(L"keybinds.ini", "PadDirections", packed);
    }
    bool saveChord(int i, int value) {
        return put(L"keybinds.ini", chordIds[i], value);
    }
    void load(Config& c) {
        c.english =
            get(L"settings.ini", "English", PRIMARYLANGID(GetUserDefaultUILanguage()) != LANG_CHINESE) != 0;
        c.standard = get(L"settings.ini", "StandardPad", !fs::exists(root / L"keybinds.ini")) != 0;
        bool seedPad = !fs::exists(root / L"keybinds.ini");
        if (seedPad)
            savePad(c);
        const int packed = get(L"keybinds.ini", "PadDirections", -1);
        bool invalid = false;
        for (int i = 0; i < 4; ++i) {
            c.padDir[i] = packed >= 0 && packed <= 255 ? (packed >> (2 * i)) & 3
                                                       : get(L"keybinds.ini", padIds[i], i);
            if (c.padDir[i] < 0 || c.padDir[i] > 3)
                invalid = true;
            for (int j = 0; j < i; ++j) {
                if (c.padDir[i] == c.padDir[j])
                    invalid = true;
            }
        }
        if (invalid)
            c.padDir = {0, 1, 2, 3};
        // A drag-and-drop release ships no user settings. Only seed absent files.
        if (!fs::exists(root / L"settings.ini"))
            for (int i = 0; i < Total; ++i)
                put(L"settings.ini", c.item[i].key, c[i]);
        if (seedPad)
            put(L"settings.ini", "StandardPad", c.standard);
        if (!fs::exists(root / L"wheel.ini")) {
            for (int i = 0; i < 8; ++i)
                put(L"wheel.ini", directions[i], c.slots[i]);
            put(L"wheel.ini", "Selected", c.selected);
        }
        for (int i = 0; i < Total; i++)
            c.set(i, get(L"settings.ini", c.item[i].key, c[i]));
        for (int i = 0; i < 8; i++)
            c.slots[i] = std::clamp(get(L"wheel.ini", directions[i], i), 0, 7);
        c.selected = std::clamp(get(L"wheel.ini", "Selected", Push), 0, 7);
        const Config defaults;
        for (int i = 0; i < int(std::size(chordIds)); ++i) {
            const auto* legacy = i < 3 ? codes : quickVK;
            const int count = i < 3 ? int(std::size(codes)) : int(std::size(quickVK));
            const int idx = get(L"keybinds.ini", i < 3 ? bindIds[i] : quickIds[i - 3], -1);
            const int fallback = idx >= 0 && idx < count ? legacy[idx] : binding(defaults, i);
            const int stored = get(L"keybinds.ini", chordIds[i], fallback);
            binding(c, i) = stored == 0 || validChord(stored) ? stored : fallback;
        }
        for (int i = 0; i < int(std::size(chordIds)); ++i)
            for (int j = 0; j < i; ++j)
                if (binding(c, i) == binding(c, j))
                    binding(c, i) = 0;
    }
};

// Optional interface. Callbacks publish values only; the tick thread owns config & files.
struct Menu {
    using Ext = vise_menu_ext_v1;
    static constexpr char page[] = "superpowers";
    static constexpr int rows = Total + 8;
    struct Row {
        std::atomic<int> pending{-1};
        uint64_t handle = 0;
    };
    Row row[rows];
    uint64_t submenu = 0;
    std::atomic<bool> reset = false, release = false;
    static const Ext* resolve() {
        auto mod = GetModuleHandleW(L"vise-menu.asi");
        if (!mod)
            return nullptr;
        auto fn = std::bit_cast<vise_menu_get_ext_v1_fn>(GetProcAddress(mod, "vise_menu_get_ext_v1"));
        if (!fn)
            return nullptr;
        auto ext = fn();
        return vise_menu_ext_compatible(ext) && vise_menu_ext_has_value_items(ext) ? ext : nullptr;
    }
    static void VISE_CALL change(void* data, int32_t value) { static_cast<Row*>(data)->pending.store(value); }
    static void VISE_CALL flag(void* data) { static_cast<std::atomic<bool>*>(data)->store(true); }
    std::array<const char*, 8> powerLabels{};
    std::array<const char*, blastCount> effects{};
    bool attach(Config& c, const Ext* ext = resolve()) {
        if (!ext || !ext->register_int || !ext->register_list || !ext->register_header ||
            !ext->register_action || !ext->register_toggle)
            return false;
        if (submenu)
            return true;
        auto tr = [&](const char* name) { return translate(name, c.english); };
        for (int i = 0; i < 8; i++)
            powerLabels[i] = tr(names[i]);
        for (int i = 0; i < blastCount; i++)
            effects[i] = tr(blastNames[i]);
        if (ext->register_submenu(page, tr("SuperPowers · 超能力"),
                                  tr("RB + ← 或 Home 打开功能总览和快捷键设置"), &submenu) != VISE_OK)
            return false;
        uint64_t unused{};
        auto header = [&](const char* name) { ext->register_header(page, name, &unused); };
        header(tr("力量与载具"));
        for (int i = 0; i < Total; i++) {
            if (i == BlastStyle)
                header(tr("定点爆破"));
            if (i == Delay)
                header(tr("轮盘"));
            auto& x = c.item[i];
            auto& r = row[i];
            if (i == BlastStyle)
                ext->register_list(page, tr(x.label), tr("只调整定点爆破，空袭保持原样"), effects.data(),
                                   blastCount, x.value, change, &r, &r.handle);
            else if (x.max == 1)
                ext->register_toggle(page, tr(x.label), tr("调整后自动保存"), x.value, change, &r, &r.handle);
            else
                ext->register_int(page, tr(x.label), tr("调整后自动保存"), x.value, x.min, x.max, x.step,
                                  change, &r, &r.handle);
        }
        header(tr("八向能力"));
        for (int i = 0; i < 8; i++) {
            auto& r = row[Total + i];
            ext->register_list(page, tr(directionsZh[i]), tr("选择此方向的能力"), powerLabels.data(), 8,
                               c.slots[i], change, &r, &r.handle);
        }
        header(tr("按键映射"));
        ext->register_header(page, tr("在 SuperPowers 主菜单录入快捷键"), &unused);
        ext->register_action(page, tr("解除所有临时效果"), tr("返回本体、恢复重力并关闭力场和点火"), flag,
                             &release, &unused);
        ext->register_action(page, tr("恢复默认设置"), tr("重置能力参数、按键和轮盘布局"), flag, &reset,
                             &unused);
        return true;
    }
    void detach() {
        if (auto ext = resolve(); ext && submenu && ext->unregister_submenu)
            ext->unregister_submenu(submenu);
        submenu = 0;
    }
    bool flush(Config& c, Storage& db) {
        bool all = reset.exchange(false), dirty = all;
        if (all) {
            auto previous = c;
            c = Config{};
            c.english = previous.english;
            c.standard = previous.standard;
            db.savePad(c);
            for (int i = 0; i < int(std::size(chordIds)); ++i)
                db.saveChord(i, binding(c, i));
            release = true;
            db.put(L"wheel.ini", "Selected", c.selected);
        }
        for (int i = 0; i < rows; i++) {
            int value = row[i].pending.exchange(-1);
            if (value < 0 && !all)
                continue;
            dirty = true;
            if (i < Total) {
                if (!all)
                    c.set(i, value);
                db.put(L"settings.ini", c.item[i].key, c[i]);
            } else {
                int n = i - Total;
                if (!all)
                    c.slots[n] = std::clamp(value, 0, 7);
                db.put(L"wheel.ini", directions[n], c.slots[n]);
            }
        }
        if (dirty)
            if (auto ext = resolve(); ext && ext->set_toggle_state && ext->set_int && ext->set_list_index) {
                for (int i = 0; i < rows; i++) {
                    auto h = row[i].handle;
                    if (!h)
                        continue;
                    if (i >= Total)
                        ext->set_list_index(h, c.slots[i - Total]);
                    else if (i == BlastStyle)
                        ext->set_list_index(h, c[i]);
                    else if (c.item[i].max == 1)
                        ext->set_toggle_state(h, c[i]);
                    else
                        ext->set_int(h, c[i]);
                }
            }
        return dirty;
    }
};
} // namespace sp
