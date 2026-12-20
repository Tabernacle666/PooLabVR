#pragma once
#include "Interface.h"
#include <cstring>
#include <cstdio>

namespace OASIS::Maree {
struct Console {
    static constexpr int width = Hud::width, height = Hud::height, rows = 19;
    enum Ink : uint32_t {
        Dark = 0xc8061721,
        Line = 0xef29515a,
        Cyan = 0xff40f8ed,
        Gold = 0xffffba47,
        Red = 0xffff6241,
        Lit = 0xfff2edda,
        Hover = 0xf4137172,
        Shade = 0xe4132e38
    };
    struct Row {
        V v;
        float f;
    };
    std::array<Row, rows> data{};
    std::array<uint32_t, width * height> pixels{};
    static constexpr const char* glyph[] = {
        "0E11131119110E", "040C040404040E", "0E11010204081F", "1E01010601110E", "02060A121F0202", "1F10101E01011E",
        "0E10101E11110E", "1F010204080808", "0E11110E11110E", "0E11110F01010E", "0E11111F111111", "1E11111E11111E",
        "0F10101010100F", "1E11111111111E", "1F10101E10101F", "1F10101E101010", "0F10101711110F", "1111111F111111",
        "0E04040404040E", "0702020212120C", "11121418141211", "1010101010101F", "111B1515111111", "11191513111111",
        "0E11111111110E", "1E11111E101010", "0E11111115120D", "1E11111E141211", "0F10100E01011E", "1F040404040404",
        "1111111111110E", "11111111110A04", "1111111515150A", "11110A040A1111", "11110A04040404", "1F01020408101F",
        "01010204081010", "0000001F000000", "0004041F040400", "00000000000606", "00040000000400", "11010204081011",
        "040A1100000000", "00100804081000", "00010204020100"};
    void rect(int x, int y, int w, int h, uint32_t color) {
        int a = std::clamp(x, 0, width), b = std::clamp(x + w, 0, width);
        if (a >= b) return;
        for (int j = std::max(0, y); j < std::min(height, y + h); j++)
            std::fill(pixels.begin() + j * width + a, pixels.begin() + j * width + b, color);
    }
    void text(int x, int y, const std::string& str, uint32_t col = Lit, int scale = 2) {
        static const std::string keys = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ/-+.:%^><";
        auto nib = [](char c) { return c <= '9' ? c - '0' : c - 'A' + 10; };
        for (char c : str) {
            auto index = keys.find(c);
            if (index != std::string::npos) {
                const auto* s = glyph[index];
                for (int i = 0; i < 7; i++) {
                    int bits = nib(s[2 * i]) * 16 + nib(s[2 * i + 1]);
                    for (int j = 0; j < 5; j++)
                        if (bits & (16 >> j)) rect(x + j * scale, y + i * scale, scale, scale, col);
                }
            }
            x += scale * 6;
        }
    }
    void line(int x, int y, int x2, int y2, int size, uint32_t ink) {
        int n = std::max({1, std::abs(x2 - x), std::abs(y2 - y)});
        for (int i = 0; i <= n; i++)
            rect(x + (x2 - x) * i / n - size / 2, y + (y2 - y) * i / n - size / 2, size, size, ink);
    }
    void fill(Box box, uint32_t ink) { rect(box.x, box.y, box.w, box.h, ink); }
    void center(int x, int y, const std::string& label, uint32_t ink = Lit, int scale = 2) {
        text(x - int(label.size()) * 3 * scale, y - 3 * scale, label, ink, scale);
    }
    void key(Box box, const std::string& label, bool hot, bool active = false, uint32_t ink = Lit) {
        auto [x, y, w, h] = box;
        rect(x, y, w, h, active ? Gold : hot ? Cyan : Line);
        rect(x + 1, y + 1, w - 2, h - 2, hot ? Hover : Shade);
        int scale = int(label.size()) * 12 > w - 2 ? 1 : 2;
        if (active || hot) rect(x + 1, y + h - 4, w - 2, 3, active ? Gold : Cyan);
        center(box.cx(), box.cy(), label, active ? Gold : ink, scale);
    }
};
static_assert(sizeof(Console) == 16 * Console::rows + Console::width * Console::height * 4);
inline std::string num(double value) {
    return std::to_string(int(std::round(value)));
}
}
