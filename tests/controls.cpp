#undef NDEBUG
#include "controls.hpp"
#include <cassert>
using namespace sp;
int main() {
    Controls w;
    auto key = [&](bool k, uint64_t t, float x = 0, float y = 0, bool cancel = false) {
        return w.update(k, cancel, t, 300, x, y);
    };
    assert(key(true, 0) == w.Idle && key(false, 10) == w.Idle);
    assert(key(true, 30) == w.Idle && key(false, 329) == w.Cast);
    key(true, 350);
    assert(key(false, 370) == w.Idle);
    for (int i = 0; i < 8; ++i) {
        float a = i * .78539816f;
        auto t = 1000 + i * 500;
        key(1, t);
        key(1, t + 300, sin(a), cos(a));
        assert(w.hover == i && w.show);
        assert(key(false, t + 301) == w.Selected && !w.show);
    }
    key(1, 6000);
    key(1, 6320, .25f, 0);
    assert(key(false, 6400) == w.Cancel);
    key(1, 7000);
    key(1, 7010, 0, 0, true);
    assert(key(0, 7100) == w.Idle);
    Pad p;
    uint64_t ms = 0;
    auto sample = [&](uint16_t mask, uint64_t elapsed = 16) {
        ms += elapsed;
        p.read(mask, ms);
    };
    sample(0);
    sample(0x40);
    assert(p.punch());
    sample(0x240);
    sample(0x244);
    assert(!p.punch() && p.mainMenu());
    sample(0x204);
    assert(!p.mainMenu());
    for (const auto shoulder : std::array<uint16_t, 2>{0x100, 0x200}) {
        for (const auto direction : std::array<uint16_t, 4>{1, 2, 4, 8}) {
            const auto combination = uint16_t(shoulder | direction);
            sample(0);
            sample(combination);
            assert(p.chord(combination));
            for (const auto held : {shoulder, direction}) {
                sample(0);
                sample(held);
                sample(combination, 1000);
                assert(p.chord(combination));
                sample(combination);
                assert(!p.chord(combination));
                sample(0);
                sample(held);
                sample(combination, 1001);
                assert(!p.chord(combination));
                sample(held);
                sample(combination);
                assert(!p.chord(combination)); // Repressing only the second key cannot refresh the first.
                const uint16_t other = uint16_t(combination ^ held);
                sample(other);
                sample(combination);
                assert(p.chord(combination));
            }
            p.first = true;
            sample(shoulder);
            sample(combination);
            assert(!p.chord(combination)); // Buttons already held on refocus have no observed press.
        }
    }
    Config c;
    assert(c[Punch] && c[Wave] && c[Range] == 6 && c[Roll] == 450);
    c.set(Speed, 999);
    assert(c[Speed] == 100);
}
