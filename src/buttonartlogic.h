#pragma once
// PlayStation button pictures made from the game's own controller pictures (src/fixes/buttonart.cpp). Pure, unit tested
// (tests/test_buttonart.cpp).
//
// The PC files have no PlayStation pictures (ui_buttons_ps3 is named in the scripts, but the package isn't there), so the
// ones of ui_buttons_x360 are painted over: the A / B / X / Y discs become dark ones with the PlayStation shape, and on the
// shoulder keys and pressed sticks only the second letter changes (LB -> L1, LT -> L2, LS -> L3). The rest of the picture
// stays the game's. A picture is only touched when its data is exactly the game's (`hash`), so a texture mod stays as it is.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace buttonartlogic {

struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> px;  // RGBA
    uint8_t* At(int x, int y) { return &px[static_cast<size_t>(y * w + x) * 4]; }
    const uint8_t* At(int x, int y) const { return &px[static_cast<size_t>(y * w + x) * 4]; }
};

enum class Sign { One, Two, Three, Cross, Circle, Square, Triangle };
struct Box {
    double x0, y0, x1, y1;
};
struct Picture {
    const char* name;  // in ui_buttons_x360
    int size;          // square, DXT5
    uint64_t hash;     // of the game's own data
    Sign sign;
    int ex0, ey0, ex1, ey1;  // the old letter (keys and sticks): erased, both ends included
    Box box;                 // where the new sign goes
    double pen;              // its line width
    uint32_t color;
};

constexpr uint32_t kInk = 0x040404;
inline constexpr Picture kPictures[] = {
    {"ui_Button_Face_3", 64, 0x94D5793A0408D7BA, Sign::Cross, 0, 0, 0, 0, {23, 24.3, 41, 42.3}, 4.4, 0x80B2EC},
    {"ui_Button_Face_2", 64, 0x285792889CD93C12, Sign::Circle, 0, 0, 0, 0, {21.5, 22.8, 42.5, 43.8}, 4.4, 0xF0625C},
    {"ui_Button_Face_0", 64, 0x65636470D010B661, Sign::Square, 0, 0, 0, 0, {23, 24.3, 41, 42.3}, 4.4, 0xE88CCD},
    {"ui_Button_Face_1", 64, 0x684A8B554C93784C, Sign::Triangle, 0, 0, 0, 0, {21, 21.5, 43, 44.5}, 4.4, 0x4CD2A0},
    {"ui_Button_L3", 64, 0xCB373C734FDDBBED, Sign::Three, 32, 21, 46, 41, {35, 24.5, 43.5, 38.5}, 4.4, kInk},
    {"ui_Button_R3", 64, 0xF24F2B3F11B2D060, Sign::Three, 32, 21, 48, 42, {34.5, 24.5, 43.5, 38.5}, 4.4, kInk},
    {"ui_Button_L1_64", 128, 0x87B0B01ABE58C42F, Sign::One, 55, 18, 76, 42, {58.5, 22.5, 71, 38}, 4.6, kInk},
    {"ui_Button_Shoulder_L1", 128, 0xCFF8D46B0D14E864, Sign::One, 55, 18, 76, 42, {58.5, 22.5, 71, 38}, 4.6, kInk},
    {"ui_Button_R1_64", 128, 0xA8CD6B1F23E53259, Sign::One, 47, 18, 66, 42, {49, 22.5, 61.5, 38}, 4.6, kInk},
    {"ui_Button_Shoulder_R1", 128, 0xA8CD6B1F23E53259, Sign::One, 47, 18, 66, 42, {49, 22.5, 61.5, 38}, 4.6, kInk},
    {"ui_Button_L2_64", 128, 0x09FA2B6292BBC2DB, Sign::Two, 39, 13, 55, 37, {42, 17.5, 51.5, 34.5}, 3.8, kInk},
    {"ui_Button_Shoulder_L2", 128, 0x77355F4CC0BF1BFB, Sign::Two, 39, 13, 55, 37, {42, 17.5, 51.5, 34.5}, 3.8, kInk},
    {"ui_Button_R2_64", 128, 0x66E9C3273F7DEA63, Sign::Two, 34, 13, 49, 37, {36.5, 17.5, 46, 34.5}, 3.8, kInk},
    {"ui_Button_Shoulder_R2", 128, 0x0CB58C816069E0C9, Sign::Two, 34, 13, 49, 37, {36.5, 17.5, 46, 34.5}, 3.8, kInk},
    {"ui_Button_Shoulder_L1_text", 128, 0x1E3FB1D22C2196DE, Sign::One, 70, 39, 106, 80, {76, 46, 95, 76}, 7.5, kInk},
    {"ui_Button_Shoulder_R1_text", 128, 0xC975D0014AC51424, Sign::One, 57, 39, 93, 80, {62, 46, 81, 76}, 7.5, kInk},
    {"ui_Button_Shoulder_L2_text", 128, 0x053C7F0820D7F988, Sign::Two, 64, 18, 88, 51, {69, 24, 83, 47}, 5.2, kInk},
    {"ui_Button_Shoulder_R2_text", 128, 0x988CC1339C46AD6C, Sign::Two, 63, 18, 86, 51, {67, 24, 81, 47}, 5.2, kInk},
};
inline constexpr int kPictureCount = static_cast<int>(sizeof(kPictures) / sizeof(kPictures[0]));

inline uint64_t Hash(const uint8_t* p, size_t n) {  // FNV-1a
    uint64_t h = 14695981039346656037ull;
    for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 1099511628211ull;
    return h;
}

// ---- DXT5 (BC3): 4 x 4 blocks of 16 bytes, 8 for the alpha, 8 for the colour
inline void Unpack565(uint16_t c, int* o) {
    int r = c >> 11, g = (c >> 5) & 63, b = c & 31;
    o[0] = (r << 3) | (r >> 2), o[1] = (g << 2) | (g >> 4), o[2] = (b << 3) | (b >> 2);
}
inline uint16_t Pack565(const int* c) {
    return static_cast<uint16_t>(((c[0] * 31 + 127) / 255) << 11 | ((c[1] * 63 + 127) / 255) << 5 | ((c[2] * 31 + 127) / 255));
}
inline void Palette(uint16_t c0, uint16_t c1, int (*p)[3]) {
    Unpack565(c0, p[0]), Unpack565(c1, p[1]);
    for (int i = 0; i < 3; ++i) p[2][i] = (2 * p[0][i] + p[1][i]) / 3, p[3][i] = (p[0][i] + 2 * p[1][i]) / 3;
}

inline Image Decode(const uint8_t* d, int w, int h) {
    Image m{w, h, std::vector<uint8_t>(static_cast<size_t>(w) * h * 4)};
    for (int by = 0; by < h; by += 4)
        for (int bx = 0; bx < w; bx += 4, d += 16) {
            int a[8] = {d[0], d[1]};
            for (int i = 2; i < 8; ++i)
                a[i] = d[0] > d[1] ? ((8 - i) * a[0] + (i - 1) * a[1]) / 7 : i < 6 ? ((6 - i) * a[0] + (i - 1) * a[1]) / 5 : i == 6 ? 0 : 255;
            uint64_t ai = 0;
            for (int i = 0; i < 6; ++i) ai |= static_cast<uint64_t>(d[2 + i]) << (8 * i);
            int p[4][3];
            Palette(static_cast<uint16_t>(d[8] | d[9] << 8), static_cast<uint16_t>(d[10] | d[11] << 8), p);
            uint32_t ci = d[12] | d[13] << 8 | d[14] << 16 | static_cast<uint32_t>(d[15]) << 24;
            for (int i = 0; i < 16; ++i) {
                uint8_t* o = m.At(bx + i % 4, by + i / 4);
                for (int k = 0; k < 3; ++k) o[k] = static_cast<uint8_t>(p[(ci >> (2 * i)) & 3][k]);
                o[3] = static_cast<uint8_t>(a[(ai >> (3 * i)) & 7]);
            }
        }
    return m;
}

// The colours of one block (the alpha is never changed). Ends: the two pixels farthest apart.
inline void EncodeColor(const Image& m, int bx, int by, uint8_t* out) {
    const uint8_t* s[16];
    for (int i = 0; i < 16; ++i) s[i] = m.At(bx + i % 4, by + i / 4);
    auto dist = [](const int* a, const uint8_t* b) {
        int r = a[0] - b[0], g = a[1] - b[1], c = a[2] - b[2];
        return r * r + g * g + c * c;
    };
    int e0 = 0, e1 = 0, most = -1;
    for (int i = 0; i < 16; ++i)
        for (int j = i + 1; j < 16; ++j) {
            int a[3] = {s[i][0], s[i][1], s[i][2]};
            if (int d = dist(a, s[j]); d > most) most = d, e0 = i, e1 = j;
        }
    int a[3] = {s[e0][0], s[e0][1], s[e0][2]}, b[3] = {s[e1][0], s[e1][1], s[e1][2]};
    uint16_t c0 = Pack565(a), c1 = Pack565(b);
    if (c0 < c1) std::swap(c0, c1);  // c0 > c1: four colours
    int p[4][3];
    Palette(c0, c1, p);
    uint32_t idx = 0;
    if (c0 != c1)
        for (int i = 0; i < 16; ++i) {
            int best = 0, bd = dist(p[0], s[i]);
            for (int k = 1; k < 4; ++k)
                if (int d = dist(p[k], s[i]); d < bd) bd = d, best = k;
            idx |= static_cast<uint32_t>(best) << (2 * i);
        }
    out[0] = static_cast<uint8_t>(c0), out[1] = static_cast<uint8_t>(c0 >> 8), out[2] = static_cast<uint8_t>(c1), out[3] = static_cast<uint8_t>(c1 >> 8);
    for (int i = 0; i < 4; ++i) out[4 + i] = static_cast<uint8_t>(idx >> (8 * i));
}

// ---- painting
struct Pt {
    double x, y;
};
using Line = std::vector<Pt>;

inline Line Arc(double cx, double cy, double rx, double ry, double a0, double a1, int n = 14) {
    Line l;
    for (int i = 0; i <= n; ++i) {
        double a = (a0 + (a1 - a0) * i / n) * 3.14159265358979 / 180;
        l.push_back({cx + rx * std::cos(a), cy + ry * std::sin(a)});
    }
    return l;
}

inline std::vector<Line> LinesOf(Sign s) {  // in a 0..1 box
    switch (s) {
        case Sign::One: return {{{.18, .24}, {.55, 0}, {.55, 1}}, {{.15, 1}, {.95, 1}}};
        case Sign::Two: {
            Line l = Arc(.5, .28, .46, .28, -165, 35);
            l.push_back({.04, 1}), l.push_back({1, 1});
            return {l};
        }
        case Sign::Three: return {Arc(.46, .25, .42, .25, -160, 90), Arc(.46, .74, .5, .26, -90, 160)};
        case Sign::Cross: return {{{0, 0}, {1, 1}}, {{1, 0}, {0, 1}}};
        case Sign::Circle: return {Arc(.5, .5, .5, .5, 0, 360, 40)};
        case Sign::Square: return {{{0, 0}, {1, 0}, {1, 1}, {0, 1}, {0, 0}}};
        case Sign::Triangle: return {{{.5, 0}, {1, .88}, {0, .88}, {.5, 0}}};
    }
    return {};
}

inline uint8_t Byte(double v) { return static_cast<uint8_t>(std::clamp(v + 0.5, 0.0, 255.0)); }

inline void Stroke(Image& m, Sign s, Box b, double pen, uint32_t color, double alpha = 1) {
    const auto lines = LinesOf(s);
    const double c[3] = {static_cast<double>(color >> 16 & 255), static_cast<double>(color >> 8 & 255), static_cast<double>(color & 255)};
    for (int y = 0; y < m.h; ++y)
        for (int x = 0; x < m.w; ++x) {
            double px = x + .5, py = y + .5, d = 1e9;
            if (px < b.x0 - pen || px > b.x1 + pen || py < b.y0 - pen || py > b.y1 + pen) continue;
            for (auto& l : lines)
                for (size_t i = 1; i < l.size(); ++i) {
                    double ax = b.x0 + l[i - 1].x * (b.x1 - b.x0), ay = b.y0 + l[i - 1].y * (b.y1 - b.y0);
                    double dx = b.x0 + l[i].x * (b.x1 - b.x0) - ax, dy = b.y0 + l[i].y * (b.y1 - b.y0) - ay;
                    double t = std::clamp(((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy + 1e-9), 0.0, 1.0);
                    d = std::min(d, std::hypot(px - ax - t * dx, py - ay - t * dy));
                }
            double k = std::clamp(pen / 2 - d + .5, 0.0, 1.0) * alpha;
            uint8_t* o = m.At(x, y);
            for (int i = 0; i < 3; ++i) o[i] = Byte(o[i] * (1 - k) + c[i] * k);
        }
}

// The old letter's rectangle: each column blended from the pixel above it to the one below.
inline void Erase(Image& m, const Picture& p) {
    for (int x = p.ex0; x <= p.ex1; ++x)
        for (int y = p.ey0; y <= p.ey1; ++y) {
            double t = double(y - p.ey0 + 1) / (p.ey1 - p.ey0 + 2);
            for (int i = 0; i < 3; ++i) m.At(x, y)[i] = Byte(m.At(x, p.ey0 - 1)[i] * (1 - t) + m.At(x, p.ey1 + 1)[i] * t);
        }
}

inline bool IsFace(const Picture& p) { return p.sign >= Sign::Cross; }

inline void Paint(Image& m, const Picture& p) {
    if (!IsFace(p)) {
        Erase(m, p);
        Stroke(m, p.sign, p.box, p.pen, p.color);
        return;
    }
    // A dark bowl inside the rim; the rim keeps the picture's own light and shade, without its colour.
    for (int y = 0; y < m.h; ++y)
        for (int x = 0; x < m.w; ++x) {
            uint8_t* o = m.At(x, y);
            double light = o[0] * .3 + o[1] * .59 + o[2] * .11, bowl = 46 + 34 * std::clamp((y + .5 - 12) / 42, 0.0, 1.0);
            double k = std::clamp((std::hypot(x + .5 - 32, y + .5 - 33.3) - 19.5) / 3.5, 0.0, 1.0), g = bowl * (1 - k) + light * .55 * k;
            o[0] = Byte(g * .93), o[1] = Byte(g), o[2] = Byte(g * 1.08);
        }
    Stroke(m, p.sign, {p.box.x0 + .8, p.box.y0 + 1.2, p.box.x1 + .8, p.box.y1 + 1.2}, p.pen + .8, 0x08080A, .8);  // its shadow
    Stroke(m, p.sign, p.box, p.pen, p.color);
}

// The picture's data repainted: only blocks with a changed pixel are encoded again, every alpha stays.
inline std::vector<uint8_t> Repaint(const std::vector<uint8_t>& data, const Picture& p) {
    std::vector<uint8_t> out = data;
    if (data.size() != static_cast<size_t>(p.size) * p.size) return out;
    const Image old = Decode(data.data(), p.size, p.size);
    Image m = old;
    Paint(m, p);
    size_t at = 0;
    for (int by = 0; by < p.size; by += 4)
        for (int bx = 0; bx < p.size; bx += 4, at += 16) {
            bool changed = false;
            for (int y = by; y < by + 4 && !changed; ++y) changed = !std::equal(m.At(bx, y), m.At(bx, y) + 16, old.At(bx, y));
            if (changed) EncodeColor(m, bx, by, &out[at + 8]);
        }
    return out;
}

// ---- the setting ([Controller] ButtonPrompts)
enum class Choice { Auto, Xbox, PlayStation };
inline Choice ParseChoice(const wchar_t* t) {
    if (!t) return Choice::Auto;
    return _wcsicmp(t, L"PlayStation") == 0 ? Choice::PlayStation : _wcsicmp(t, L"Xbox") == 0 ? Choice::Xbox : Choice::Auto;
}
constexpr bool WantPlayStation(Choice c, bool playStationPad) { return c == Choice::PlayStation || (c == Choice::Auto && playStationPad); }
}  // namespace buttonartlogic
