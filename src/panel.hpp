#pragma once
#include "options.hpp"
namespace sp {
struct Panel {
    bool open = false;
    int tab = 0, row = 0;
    unsigned revision = 0;
    bool recording = false, armed = false;
    const char* feedback = "";
    static constexpr int counts[] = {14, 14, 8, BlastStyle, Total - BlastStyle};
    static int wrap(int i, int delta, int n) { return (i + delta + n) % n; }
    void toggle() {
        open = !open;
        tab = row = 0;
        recording = armed = false;
        feedback = "";
        ++revision;
    }
    bool editable() const { return tab == 1 && row < 12 && row != 3; }
    bool padBinding() const { return row >= 4 && row < 8; }
    void beginRecording() {
        if (!open || !editable())
            return;
        recording = true;
        armed = false;
        feedback = "";
        ++revision;
    }
    void finish(const char* result) {
        recording = armed = false;
        feedback = result;
        ++revision;
    }
    void capture(int chord, const Pad& pad, bool cancel, bool clear, Config& c, Storage& db) {
        if (!recording)
            return;
        if (cancel) {
            finish("已取消录入");
            return;
        }
        if (!armed) {
            armed = !chord && !pad.now && !clear;
            return;
        }
        if (padBinding()) {
            const auto direction = uint16_t(pad.now & 15);
            if ((pad.now & 0xfff0) != 0x100 || !direction || (direction & (direction - 1)) ||
                !pad.chord(uint16_t(0x100 | direction)))
                return;
            Config updated = c;
            auto& map = updated.padDir;
            auto match = std::find(map.begin(), map.end(), std::countr_zero(direction));
            std::swap(map[row - 4], *match);
            const bool saved = db.savePad(updated);
            if (saved)
                c.padDir = map;
            finish(saved ? "快捷键已保存" : "无法保存快捷键");
        } else if (clear || (chord & 0xff)) {
            const int index = row < 3 ? row : row - 5;
            if (!clear && !validChord(chord)) {
                finish("该按键不可绑定");
                return;
            }
            const int value = clear ? 0 : chord;
            for (int i = 0; value && i < int(std::size(chordIds)); ++i)
                if (i != index && binding(c, i) == value) {
                    finish("该快捷键已被占用");
                    return;
                }
            const bool saved = db.saveChord(index, value);
            if (saved)
                binding(c, index) = value;
            finish(saved ? "快捷键已保存" : "无法保存快捷键");
        }
    }
    void navigate(int page, int step, int delta, Config& c, Menu& m, Storage& db) {
        if (!open || recording || (!page && !step && !delta))
            return;
        feedback = "";
        ++revision;
        if (page) {
            tab = wrap(tab, page, int(std::size(counts)));
            row = 0;
            return;
        }
        if (step) {
            row = wrap(row, step, counts[tab]);
            return;
        }
        if (!tab || (tab == 1 && row == 3))
            return;
        if (tab == 1 && row >= 12) {
            bool& option = row == 12 ? c.english : c.standard;
            option = !option;
            db.put(L"settings.ini", row == 12 ? "English" : "StandardPad", option);
            return;
        }
        if (tab == 1)
            return;
        if (tab == 2) {
            int value = wrap(c.slots[row], delta, 8);
            for (int i = 0; i < 8; ++i)
                if (c.slots[i] == value) {
                    m.row[Total + i].pending = c.slots[row];
                    break;
                }
            m.row[Total + row].pending = value;
        }
        if (tab >= 3) {
            int i = tab == 4 ? BlastStyle + row : row;
            const auto& x = c.item[i];
            m.row[i].pending = i == BlastStyle ? wrap(x.value, delta, blastCount)
                               : x.max == 1    ? 1 - x.value
                                               : std::clamp(x.value + delta * x.step, x.min, x.max);
        }
        m.flush(c, db);
    }
};
struct PanelInput {
    unsigned prev = 0;
    bool first = true;
    unsigned edges(unsigned now) {
        unsigned result = first ? 0 : now & ~prev;
        first = false;
        prev = now;
        return result;
    }
};
} // namespace sp
