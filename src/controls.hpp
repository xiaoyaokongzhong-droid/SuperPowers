#pragma once
#include <cmath>
#include <algorithm>
#include <array>
#include <string_view>
#include <cstdint>
namespace sp {
constexpr size_t airstrikePoints = 5;
struct StrikeMark { float x{}, y{}; bool visible = false; };
using StrikeMarks = std::array<StrikeMark, airstrikePoints>;
enum Power { Gravity, Soul, Blast, Barrage, ThrowCar, Warp, Push, Fall, Count };
constexpr const char* ids[] = {"Gravity", "Soul", "Blast", "Barrage", "ThrowCar", "Warp", "Push", "Fall"};
constexpr const char* names[] = {"反重力",   "灵魂入侵",     "定点爆破", "空袭",
                                 "大运来啦", "瞬间移动", "念力冲击", "绊倒"};
constexpr const char* hints[] = {"使目标升空",   "附身行人 20 秒，再按返回", "在落点引爆",
                                 "覆盖目标周围", "发射重型牵引车头",     "前往平坦落点",
                                 "向前击飞目标", "扫腿使行人原地失衡"};
inline int sector(float x, float y) {
    if (!std::isfinite(x) || !std::isfinite(y) || std::hypot(x, y) < .45f)
        return -1;
    return (int(std::lround(std::atan2(x, y) * 1.27323954f)) + 8) % 8;
}
struct Controls {
    bool ready = false, pressed = false, show = false;
    uint64_t begin = 0, cool = 0;
    int hover = -1;
    enum Event { Idle, Cast, Selected, Cancel };
    void reset() {
        ready = pressed = show = false;
        hover = -1;
    }
    Event update(bool down, bool cancel, uint64_t now, int delay, float x, float y) {
        if (cancel) {
            reset();
            return Cancel;
        }
        if (!ready) {
            ready = !down;
            return Idle;
        }
        if (down && !pressed) {
            pressed = true;
            begin = now;
            hover = -1;
        }
        if (!pressed)
            return Idle;
        bool hold = now - begin >= uint64_t(delay);
        if (down) {
            show = hold;
            hover = hold ? sector(x, y) : -1;
            return Idle;
        }
        pressed = false;
        show = false;
        if (hold)
            return hover >= 0 ? Selected : Cancel;
        if (now < cool)
            return Idle;
        cool = now + 350;
        return Cast;
    }
};
struct Pad {
    uint16_t now{}, previous{};
    bool first = true;
    static constexpr std::array<uint16_t, 6> chordButtons{0x100, 0x200, 1, 2, 4, 8};
    static constexpr uint64_t chordWindowMs = 1000;
    std::array<uint64_t, chordButtons.size()> pressedAt{};
    uint16_t recentButtons{};
    void read(uint16_t mask, uint64_t ms) {
        previous = first ? mask : now;
        now = mask;
        if (first)
            recentButtons = 0;
        first = false;
        const auto pressed = uint16_t(now & ~previous);
        recentButtons = uint16_t((recentButtons | pressed) & now);
        for (size_t i = 0; i < chordButtons.size(); ++i) {
            const uint16_t button = chordButtons[i];
            if (pressed & button)
                pressedAt[i] = ms;
            if ((recentButtons & button) && ms - pressedAt[i] > chordWindowMs)
                recentButtons &= uint16_t(~button);
        }
    }
    bool edge(uint16_t key) const { return (now & key) == key && (previous & key) != key; }
    bool chord(uint16_t key) const {
        return (now & 0x30f) == key && edge(key) && (recentButtons & key) == key;
    }
    static constexpr uint16_t wheelMask = 0x208;
    bool standardChord(uint16_t mask) const { return (now & 0x33f) == mask; }
    bool punch() const { return (now & 0x40) && !(now & 0x30f); }
    bool mainMenu() const { return chord(0x204); }
};
struct Setting {
    const char* key;
    const char* label;
    int value, min, max, step;
};
// VISE Menu 0.9.9 explosion_catalog.hpp, game build 1.0.2.1.
// Preserve these indices when adding effects to existing profiles.
constexpr int blastTags[] = {2, 0, 38, 40, 5, 39, 7, 26, 21, 33, 13, 10};
constexpr const char* blastNames[] = {"燃烧瓶", "手榴弹", "火箭弹", "坦克炮弹", "汽车",   "油罐车",
                                      "加油机", "炸药堆", "烟花",   "雷击",     "烟雾弹", "消防栓水柱"};
constexpr int blastCount = int(std::size(blastTags));
static_assert(std::size(blastNames) == blastCount);
enum Option {
    Punch,
    Speed,
    Lift,
    Wave,
    Range,
    Damage,
    Roll,
    Force,
    Radius,
    Boost,
    Delay,
    Scale,
    Opacity,
    Slow,
    BlastStyle,
    BlastScale,
    BlastShake,
    BlastSound,
    BlastHeight,
    Total
};
struct Config {
    bool english = false, standard = true;
    std::array<Setting, Total> item{{{"Punch", "超级重拳", 1, 0, 1, 1},
                                     {"Speed", "重拳速度 · m/s", 30, 10, 100, 5},
                                     {"Lift", "向上抬升 · %", 40, 0, 150, 5},
                                     {"Wave", "重拳冲击波", 1, 0, 1, 1},
                                     {"Range", "波及半径 · m", 6, 1, 16, 1},
                                     {"Damage", "车损倍率 · %", 70, 0, 200, 10},
                                     {"Roll", "空车目标位移 · cm", 450, 100, 700, 50},
                                     {"Force", "独立冲击波力度", 40, 5, 150, 5},
                                     {"Radius", "独立冲击波半径 · m", 15, 3, 60, 1},
                                     {"Boost", "加速上限 · m/s", 75, 10, 150, 5},
                                     {"HoldMs", "长按毫秒", 300, 150, 900, 50},
                                     {"Scale", "轮盘大小 · %", 100, 65, 135, 5},
                                     {"Opacity", "轮盘不透明度 · %", 90, 50, 100, 5},
                                     {"Slow", "轮盘慢动作", 0, 0, 1, 1},
                                     {"BlastStyle", "爆炸类型", 0, 0, blastCount - 1, 1},
                                     {"BlastScale", "爆炸强度 · %", 100, 10, 300, 10},
                                     {"BlastShake", "镜头震动 · %", 45, 0, 100, 5},
                                     {"BlastSound", "爆炸音效", 1, 0, 1, 1},
                                     {"BlastHeight", "起爆高度 · cm", 20, 0, 500, 10}}};
    int operator[](int i) const { return item.at(i).value; }
    void set(int i, int v) {
        auto& p = item.at(i);
        p.value = std::clamp(v, p.min, p.max);
    }
    std::array<int, 8> slots{0, 1, 2, 3, 4, 5, 6, 7};
    std::array<int, 4> padDir{0, 1, 2, 3};
    std::array<int, 4> quick{};
    int selected = Push;
    int ability = 0x7e, alternate = 'U', punch = 0x7d;
};
} // namespace sp
