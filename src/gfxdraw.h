#pragma once
// Clips and text fields of our own inside one of the game's menu movies (stonetable.cpp, mazebook.cpp). Game thread, while
// that movie is drawn.

#include <string>

#include "dialogwidelogic.h"
#include "gfx.h"

namespace gfxdraw {
using Value = gfx::Value;
inline constexpr const char* kFmt = "_root.ds2fixTextFmt";

inline bool Num(void* root, const std::string& path, double& out) { return gfx::GetNumber(root, path.c_str(), out); }
inline void Set(void* root, const std::string& path, double v) { gfx::SetNumber(root, path.c_str(), v); }
inline void Show(void* root, const std::string& path, bool v) { gfx::SetBool(root, (path + "._visible").c_str(), v); }
inline Value N(double v) { return Value::Number(v); }
inline Value S(const char* v) { return Value::String(v); }
inline bool IsObject(const Value& v) { return (v.type & 0x8F) >= 8 && (v.type & 0x8F) <= 11; }

// A one-line text field in `parent` with the text format of `model` (a text field of the same movie), our font, size and colour.
inline bool Field(void* root, const std::string& model, const std::string& parent, const std::string& name,
                  double depth, double x, double y, double w, const char* font, double size, double color,
                  const char* align) {
    gfx::Call(root, parent + ".createTextField", {S(name.c_str()), N(depth), N(x), N(y), N(w), N(size * 1.5)});
    const std::string f = parent + "." + name;
    double probe = 0;
    if (!Num(root, f + "._x", probe)) return false;
    Value fmt;
    bool ok = gfx::InvokeResult(root, (model + ".getTextFormat").c_str(), nullptr, 0, fmt) && IsObject(fmt) &&
              gfx::SetValue(root, kFmt, fmt);
    gfx::ReleaseValue(fmt);
    if (!ok) return false;
    const std::string t = kFmt;
    gfx::SetString(root, (t + ".align").c_str(), align);
    gfx::SetString(root, (t + ".font").c_str(), font);
    Set(root, t + ".size", size);
    Set(root, t + ".color", color);
    double embed = 1;
    Num(root, model + ".embedFonts", embed);
    gfx::SetBool(root, (f + ".embedFonts").c_str(), embed != 0);
    for (const char* off : {".selectable", ".multiline", ".wordWrap", ".html"}) gfx::SetBool(root, (f + off).c_str(), false);
    Value fv;
    if (gfx::GetValue(root, kFmt, fv)) gfx::Invoke(root, (f + ".setNewTextFormat").c_str(), &fv, 1);
    gfx::ReleaseValue(fv);
    return true;
}

// The text already in the field at another size.
inline void Resize(void* root, const std::string& f, double size) {
    Value fmt;
    if (gfx::InvokeResult(root, (f + ".getTextFormat").c_str(), nullptr, 0, fmt) && IsObject(fmt) &&
        gfx::SetValue(root, kFmt, fmt)) {
        Set(root, std::string(kFmt) + ".size", size);
        Value fv;
        if (gfx::GetValue(root, kFmt, fv)) gfx::Invoke(root, (f + ".setTextFormat").c_str(), &fv, 1);
        gfx::ReleaseValue(fv);
    }
    gfx::ReleaseValue(fmt);
}

inline double Width(void* root, const std::string& f) {
    double w = 0;
    Num(root, f + ".textWidth", w);
    return w;
}

// The field's text, made smaller until it fits `width` (long names in other languages). Returns its width.
inline double Text(void* root, const std::string& f, const char* text, double size, double width) {
    gfx::SetString(root, (f + ".text").c_str(), text);
    double w = Width(root, f);
    for (double s = size - 1; w > width && s > size * 0.6; s -= 1) {
        Resize(root, f, s);
        w = Width(root, f);
    }
    return w;
}

inline void Clip(void* root, const std::string& parent, const std::string& name, double depth) {
    gfx::Call(root, parent + ".createEmptyMovieClip", {S(name.c_str()), N(depth)});
}

// A filled rectangle; rough: with the uneven ink edge of the game's boxes.
inline void Fill(void* root, const std::string& clip, double w, double h, double color, double alpha, bool rough) {
    constexpr double kStep = 6;
    gfx::Call(root, clip + ".beginFill", {N(color), N(alpha)});
    gfx::Call(root, clip + ".moveTo", {N(0), N(0)});
    if (rough) {
        int n = 0;
        auto edge = [&] { return ::dialogwide::InkEdge(++n) * 1.5; };
        auto to = [&](double x, double y) { gfx::Call(root, clip + ".lineTo", {N(x), N(y)}); };
        for (double x = kStep; x < w; x += kStep) to(x, -edge());
        for (double y = 0; y < h; y += kStep) to(w + edge(), y);
        for (double x = w; x > 0; x -= kStep) to(x, h + edge());
        for (double y = h; y > 0; y -= kStep) to(-edge(), y);
    } else {
        gfx::Call(root, clip + ".lineTo", {N(w), N(0)});
        gfx::Call(root, clip + ".lineTo", {N(w), N(h)});
        gfx::Call(root, clip + ".lineTo", {N(0), N(h)});
    }
    gfx::Call(root, clip + ".lineTo", {N(0), N(0)});
    gfx::Call(root, clip + ".endFill");
}
}  // namespace gfxdraw
