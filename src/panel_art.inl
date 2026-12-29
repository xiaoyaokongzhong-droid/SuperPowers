inline void drawPanel(Bitmap& bmp, Config c, Panel panel, bool field, bool ignite) {
    Graphics g(&bmp);
    g.Clear(Color(0, 0, 0, 0));
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    const Color ice(255, 236, 248, 255), mint(255, 105, 244, 210), dark(255, 10, 30, 40),
        grey(255, 174, 200, 218);
    auto box = [&](int x, int y, int w, int h, Color color) {
        SolidBrush b(color);
        g.FillRectangle(&b, x, y, w, h);
    };
    auto text = [&](const std::string& s, float x, float y, float size, Color color, bool strong = false) {
        Font font(L"Microsoft YaHei UI", size, strong ? FontStyleBold : FontStyleRegular, UnitPixel);
        SolidBrush b(color);
        g.DrawString(wide(localized(s, c.english).c_str()).c_str(), -1, &font, PointF(x, y), &b);
    };
    box(10, 8, 748, 752, Color(255, 11, 22, 35));
    box(10, 8, 748, 4, mint);
    text("SUPERPOWERS", 34, 24, 30, ice, true);
    text("0.5.4    /    单机模式", 566, 34, 17, mint);
    constexpr const char* tabs[] = {"功能总览", "快捷键", "轮盘布局", "能力参数", "定点爆破"};
    for (int i = 0; i < 5; ++i) {
        int x = 34 + 141 * i;
        bool on = panel.tab == i;
        box(x, 78, 136, 39, on ? mint : Color(255, 28, 47, 63));
        label(g, translate(tabs[i], c.english), float(x + 68), 97, 19, on ? dark : grey, true);
    }
    const auto button = [&](int i) { return chordName(binding(c, i)); };
    std::string hint;
    constexpr const char* guide[] = {
        "按住强化键出拳或踢车，松开恢复普通近战", "瞄准目标抓取，再按一次向前投掷",
        "从角色位置向四周推开行人和载具",         "开启后持续推开附近目标，再按关闭",
        "开启后接触行人使其起火，再按关闭",       "驾驶时按住加速，松开停止施加推力"};
    for (int i = 0; i < Panel::counts[panel.tab]; i++) {
        bool active = i == panel.row;
        int y = 131 + i * 35;
        std::string name, value, detail;
        if (!panel.tab) {
            if (i < 6) {
                name = i == 0 ? "超级重拳" : i == 5 ? "汽车加速" : actions[i - 1];
                if (i == 0)
                    value = c[Punch] ? "LS / N" : "已关闭";
                if (i == 0 && c[Punch] && c.punch)
                    value += " / " + button(2);
                if (i == 5)
                    value = "Num9";
                else if (i != 0) {
                    value = padNames[c.padDir[i - 1]];
                    if (c.quick[i - 1])
                        value += " / " + chordName(c.quick[i - 1]);
                    if (i == 3 || i == 4)
                        value += (i == 3 ? field : ignite) ? "    开" : "    关";
                }
                detail = guide[i];
            } else {
                int id = i - 6;
                name = names[id];
                value = "未放入轮盘";
                for (int n = 0; n < 8; ++n)
                    if (c.slots[n] == id) {
                        value = std::string("轮盘  ·  ") + directionsZh[n];
                        break;
                    }
                detail = hints[id];
            }
        } else if (panel.tab == 1) {
            if (i >= 12) {
                name = i == 12 ? "语言 / Language" : "普通手柄";
                value = i == 12 ? (c.english ? "English" : "简体中文") : (c.standard ? "开启" : "关闭");
            } else if (i < 4) {
                name = bindLabels[i];
                value = i == 3 ? "Num9" : button(i);
            } else if (i < 8) {
                name = std::string("手柄  ·  ") + actions[i - 4];
                value = padNames[c.padDir[i - 4]];
            } else {
                name = std::string("键盘  ·  ") + actions[i - 8];
                value = chordName(c.quick[i - 8]);
            }
            detail = i == 12   ? "← → 中文 / English"
                     : i == 13 ? "RB + → 短按释放，长按轮盘"
                     : i < 4   ? "背键在手柄软件中映射，可直接按背键录入"
                     : i < 8   ? "录入 LB + 方向键，已占用方向会交换"
                               : "支持 Ctrl / Shift / Alt 与主键组合";
            if (active && panel.recording)
                value = "等待输入…";
        } else if (panel.tab == 2) {
            name = std::string("轮盘  ·  ") + directionsZh[i];
            value = names[c.slots[i]];
            detail = hints[c.slots[i]];
        } else {
            int index = panel.tab == 4 ? BlastStyle + i : i;
            auto& a = c.item[index];
            name = a.label;
            value = a.max == 1 ? (a.value ? "开启" : "关闭") : std::to_string(a.value);
            detail = a.max == 1 ? "按左右键切换开关"
                                : "范围  " + std::to_string(a.min) + " ~ " + std::to_string(a.max) +
                                      "     每次调整  " + std::to_string(a.step);
        }
        if (panel.tab == 4 && i == 0) {
            value = blastNames[c[BlastStyle]];
            detail = "效果 " + std::to_string(c[BlastStyle] + 1) + " / " + std::to_string(blastCount) +
                     "    左右切换，下一次施放生效";
        }
        if (panel.tab == 1 && i == 3)
            detail = "驾驶时按住小键盘 9 加速，松开停止加速";
        if (active)
            hint = detail;
        if (active || !(i % 2))
            box(34, y, 700, 33, active ? Color(255, 36, 83, 88) : Color(255, 19, 35, 51));
        if (active)
            box(34, y, 4, 33, mint);
        text(i < 9 ? "0" + std::to_string(i + 1) : std::to_string(i + 1), 48, float(y + 5), 16, grey);
        text(name, 99, float(y + 3), 19, active ? mint : ice, active);
        if (panel.tab && active && (panel.tab != 1 || i >= 12))
            value = "<   " + value + "   >";
        label(g, localized(value, c.english).c_str(), 582, float(y + 16), 18, active ? mint : grey, active);
    }
    if (panel.tab == 4) {
        box(34, 350, 700, 190, Color(255, 19, 35, 51));
        auto state = g.Save();
        g.TranslateTransform(112, 435);
        g.ScaleTransform(1.6f, 1.6f);
        glyph(g, Blast, mint);
        g.Restore(state);
        text(std::string("定点爆破  /  ") + blastNames[c[BlastStyle]], 185, 375, 25, mint, true);
        text("轮盘选择定点爆破，瞄准 10 米外的落点。", 185, 430, 18, ice);
        text("仅影响单点施放，空袭保持原样。", 185, 468, 18, grey);
    }
    box(34, 633, 700, 1, Color(255, 56, 87, 103));
    if (*panel.feedback)
        hint = panel.feedback;
    text(hint, 38, 643, c.english ? 17.f : 19.f, mint, true);
    std::string wheelKeys = c.standard ? "RB+→" : "";
    for (int i = 0; i < 2; ++i)
        if (binding(c, i))
            wheelKeys += (wheelKeys.empty() ? "" : " / ") + button(i);
    text(panel.recording   ? (panel.padBinding() ? "松开当前按键，再按 LB + 任一方向"
                                                 : "松开当前按键，再按新快捷键。Delete 清除")
         : panel.editable() ? "↑ ↓ 选择行     Enter / A 开始录入"
         : panel.tab == 1 && panel.row == 3 ? "↑ ↓ 选择行"
         : panel.tab        ? "↑ ↓ 选择行     ← → 修改并自动保存"
         : wheelKeys.empty() ? "请在快捷键页绑定轮盘按键"
                             : "空手长按 " + wheelKeys + " 选能力，短按释放。摇杆回中取消。",
         38, 676, 16, ice);
    text(panel.recording ? "Esc / B 取消录入"
                         : "LB / RB 或 PgUp / PgDn 翻页      B / 退格 关闭      Home 或 RB + ← 开关",
         38, 720, 16, grey);
}
