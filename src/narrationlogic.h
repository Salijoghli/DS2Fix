#pragma once
// Pure logic of the menu narration (src/fixes/narration.cpp), unit-tested: menu text as it is spoken, voice names as
// the Voice setting lists them, and the Windows voices installed.
#include <windows.h>

#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace narrationlogic {
// Menu text as it is read out: HTML tags dropped (the game's texts carry <font> and <br> tags), the common entities
// decoded, whitespace (also line breaks) run together, trimmed.
inline std::string CleanText(std::string_view in) {
    std::string out;
    out.reserve(in.size());
    bool space = false;
    auto put = [&](char c) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            space = !out.empty();
            return;
        }
        if (space) out += ' ';
        space = false;
        out += c;
    };
    for (size_t i = 0; i < in.size(); ++i) {
        char c = in[i];
        if (c == '<') {
            size_t end = in.find('>', i);
            if (end == std::string_view::npos) break;
            std::string_view tag = in.substr(i + 1, end - i - 1);
            if (tag == "br" || tag == "br/" || tag == "br /" || tag == "BR" || tag.substr(0, 2) == "/p" ||
                tag.substr(0, 2) == "/P")
                put(' ');
            i = end;
            continue;
        }
        if (c == '&') {
            static const struct {
                const char* name;
                char c;
            } kEntities[] = {{"amp;", '&'}, {"lt;", '<'}, {"gt;", '>'}, {"quot;", '"'}, {"apos;", '\''}, {"nbsp;", ' '},
                             {"#39;", '\''}};
            bool done = false;
            for (auto& e : kEntities) {
                std::string_view n(e.name);
                if (in.substr(i + 1, n.size()) == n) {
                    put(e.c);
                    i += n.size();
                    done = true;
                    break;
                }
            }
            if (done) continue;
        }
        put(c);
    }
    return out;
}

// A localization key the game didn't translate ("$UI.MainMenu.ExitToDesktop") as words ("Exit To Desktop"): its last
// part, split at capitals and underscores. Text that isn't a key comes back cleaned.
inline std::string KeyWords(std::string_view text) {
    if (text.empty() || text[0] != '$') return CleanText(text);
    size_t dot = text.rfind('.');
    std::string_view last = dot == std::string_view::npos ? text.substr(1) : text.substr(dot + 1);
    std::string out;
    for (size_t i = 0; i < last.size(); ++i) {
        char c = last[i];
        if (c == '_') c = ' ';
        else if (i > 0 && std::isupper(static_cast<unsigned char>(c)) &&
                 !std::isupper(static_cast<unsigned char>(last[i - 1])) && last[i - 1] != '_')
            out += ' ';
        out += c;
    }
    return CleanText(out);
}

// A Mod Settings row as it is read out: "Mono audio, on", "Caption size, 150%", "Export problem report, button".
inline std::string RowSpeech(std::string_view label, std::string_view value, bool button) {
    std::string out = CleanText(label);
    if (button) return out + ", button";
    std::string v = CleanText(value);
    if (!v.empty()) out += ", " + v;
    return out;
}

// The Voice setting's name for a Windows voice: "Microsoft Zira Desktop - English (United States)" -> "Zira Desktop".
// At most kVoiceNameChars (the Mod Settings slider row's room after "Voice: ").
inline constexpr size_t kVoiceNameChars = 18;
inline std::wstring ShortVoiceName(std::wstring_view desc) {
    std::wstring s(desc);
    if (size_t dash = s.find(L" - "); dash != std::wstring::npos) s.resize(dash);
    if (s.rfind(L"Microsoft ", 0) == 0) s.erase(0, 10);
    while (!s.empty() && s.back() == L' ') s.pop_back();
    while (!s.empty() && s.front() == L' ') s.erase(s.begin());
    if (s.size() > kVoiceNameChars) s.resize(kVoiceNameChars);
    while (!s.empty() && s.back() == L' ') s.pop_back();
    return s;
}

// Where Windows keeps the voices: the SAPI 5 voices, then the newer ones (Settings > Time & language > Speech; SAPI
// reads them through their own token category).
inline constexpr const wchar_t* kVoiceKeys[] = {L"SOFTWARE\\Microsoft\\Speech\\Voices",
                                                 L"SOFTWARE\\Microsoft\\Speech_OneCore\\Voices"};

// The installed voices' short names (ShortVoiceName), each once, in kVoiceKeys order; at most 24.
inline std::vector<std::wstring> InstalledVoices() {
    std::vector<std::wstring> out;
    for (const wchar_t* base : kVoiceKeys) {
        HKEY key = nullptr;
        std::wstring path = std::wstring(base) + L"\\Tokens";
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS) continue;
        wchar_t sub[256];
        for (DWORD i = 0; out.size() < 24; ++i) {
            DWORD len = 256;
            if (RegEnumKeyExW(key, i, sub, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
            wchar_t desc[256] = {};
            DWORD bytes = sizeof desc - sizeof(wchar_t);
            if (RegGetValueW(key, sub, nullptr, RRF_RT_REG_SZ, nullptr, desc, &bytes) != ERROR_SUCCESS) continue;
            std::wstring name = ShortVoiceName(desc);
            bool seen = name.empty();
            for (auto& n : out) seen |= _wcsicmp(n.c_str(), name.c_str()) == 0;
            if (!seen) out.push_back(name);
        }
        RegCloseKey(key);
    }
    return out;
}
}  // namespace narrationlogic
