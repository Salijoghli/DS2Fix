// Menu narration ([Narration] Enabled / Voice / Rate / Volume, off by default).
//
// Speech: Windows text-to-speech through SAPI 5 (ISpVoice), on a worker thread of its own (COM multithreaded), started
// the first time something is to be said. Say() only hands the newest text to that thread and wakes it, so the game
// thread never waits for COM or the speech engine; the worker speaks it with SPF_ASYNC | SPF_PURGEBEFORESPEAK, which
// cuts off what was being said (a focus change interrupts the last row). Rate (-10..10), volume (0..100) and the voice
// are set on the worker before the next text. Voice: a name from the Voice setting (narrationlogic::ShortVoiceName of
// the voice's description) looked up in Windows' two voice lists, SAPI 5's (Speech\Voices) and the newer voices that
// Settings > Time & language > Speech installs (Speech_OneCore\Voices, read through their own token category);
// "Default" is the voice set in Windows. A voice that is gone (uninstalled) falls back to the default, logged.
//
// What is read:
//   - Mod Settings page (menu/modpage.cpp calls Say): the tab when it changes, the focused row with its value
//     ("Mono audio, on"), a changed value. The Voice / Rate / Volume rows speak a sample even while narration is off.
//   - The game's list dialogs (genericselection: the pause menu and other lists) and the title menu (DLC_MainMenu):
//     polled at every draw of such a movie (fixes::hud draw listener, game thread; menu::native marks the two kinds in
//     _root.ds2fixKind): the selected row's text as the row shows it (the renderer's textField, already translated),
//     read again whenever it changes; a list dialog's title ("Paused") before its first row.
//   - Inventory (fixes/itemhelp.cpp): the name of the item highlighted, when the highlight moves to another item.
// Log: the first kLoggedTexts texts as `Narration: says "..."` (for the in-game checks), then only a count (every
// 5 minutes when it changed, and when narration is turned off).
#include "fixes/narration.h"

#include <windows.h>
#include <sapi.h>

#include <atomic>
#include <format>
#include <iterator>
#include <mutex>
#include <string>
#include <unordered_map>

#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/hud.h"
#include "gfx.h"
#include "log.h"
#include "narrationlogic.h"
#include "timing.h"

namespace fixes::narration {
namespace {
namespace nl = narrationlogic;

std::atomic<bool> g_enabled{false};

// Worker hand-over (g_mutex): the newest text, a stop request, the voice settings and their generation.
std::mutex g_mutex;
std::wstring g_text;
bool g_hasText = false, g_stop = false;
int g_rate = 0, g_volume = 100;
std::wstring g_voice;
unsigned g_settingsGen = 1;
HANDLE g_wake = nullptr;
std::once_flag g_started;
std::atomic<bool> g_failed{false};
constexpr unsigned kLoggedTexts = 30;
std::atomic<unsigned> g_said{0};
unsigned g_saidReported = 0;  // game thread

void ReportCount() {
    unsigned n = g_said.load();
    if (n <= kLoggedTexts || n == g_saidReported) return;
    g_saidReported = n;
    logger::Info("Narration: {} texts spoken so far", n);
}

std::string Utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n : 0, ' ');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring Wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(n > 0 ? n : 0, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

// The voice token whose short name is `name`, from Windows' voice lists; nullptr if none.
ISpObjectToken* FindVoice(const std::wstring& name) {
    for (const wchar_t* key : nl::kVoiceKeys) {
        ISpObjectTokenCategory* cat = nullptr;
        if (FAILED(CoCreateInstance(__uuidof(SpObjectTokenCategory), nullptr, CLSCTX_ALL,
                                    __uuidof(ISpObjectTokenCategory), reinterpret_cast<void**>(&cat))))
            continue;
        std::wstring id = std::wstring(L"HKEY_LOCAL_MACHINE\\") + key;
        IEnumSpObjectTokens* tokens = nullptr;
        ISpObjectToken* found = nullptr;
        if (SUCCEEDED(cat->SetId(id.c_str(), FALSE)) && SUCCEEDED(cat->EnumTokens(nullptr, nullptr, &tokens)) && tokens) {
            ISpObjectToken* t = nullptr;
            while (!found && tokens->Next(1, &t, nullptr) == S_OK) {
                wchar_t* desc = nullptr;
                if (SUCCEEDED(t->GetStringValue(nullptr, &desc)) && desc && _wcsicmp(nl::ShortVoiceName(desc).c_str(), name.c_str()) == 0)
                    found = t;
                else
                    t->Release();
                if (desc) CoTaskMemFree(desc);
            }
            tokens->Release();
        }
        cat->Release();
        if (found) return found;
    }
    return nullptr;
}

void ApplyVoice(ISpVoice* voice, const std::wstring& name) {
    if (name.empty() || _wcsicmp(name.c_str(), L"Default") == 0) {
        voice->SetVoice(nullptr);
        return;
    }
    ISpObjectToken* t = FindVoice(name);
    HRESULT hr = t ? voice->SetVoice(t) : E_FAIL;
    if (t) t->Release();
    if (FAILED(hr)) {
        voice->SetVoice(nullptr);
        logger::Info("Narration: voice '{}' {} ({:#x}), using the Windows default voice", Utf8(name),
                     t ? "could not be used" : "is not installed", static_cast<uint32_t>(hr));
    } else {
        logger::Info("Narration: voice '{}'", Utf8(name));
    }
}

DWORD WINAPI Worker(void*) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ISpVoice* voice = nullptr;
    HRESULT hr = CoCreateInstance(__uuidof(SpVoice), nullptr, CLSCTX_ALL, __uuidof(ISpVoice),
                                  reinterpret_cast<void**>(&voice));
    if (FAILED(hr) || !voice) {
        g_failed = true;
        logger::Info("Narration: Windows text-to-speech could not be started ({:#x}); nothing is read out",
                     static_cast<uint32_t>(hr));
        return 0;
    }
    logger::Write("Narration: Windows text-to-speech started");
    unsigned applied = 0;
    for (;;) {
        WaitForSingleObject(g_wake, INFINITE);
        std::wstring text, name;
        bool has = false, stop = false;
        int rate = 0, volume = 100;
        unsigned gen = 0;
        {
            std::lock_guard lock(g_mutex);
            text.swap(g_text);
            has = g_hasText;
            stop = g_stop;
            g_hasText = g_stop = false;
            rate = g_rate;
            volume = g_volume;
            name = g_voice;
            gen = g_settingsGen;
        }
        if (stop || has) voice->Speak(nullptr, SPF_ASYNC | SPF_PURGEBEFORESPEAK, nullptr);
        if (gen != applied) {
            applied = gen;
            ApplyVoice(voice, name);
            voice->SetRate(rate);
            voice->SetVolume(static_cast<USHORT>(volume));
        }
        if (has && !text.empty()) voice->Speak(text.c_str(), SPF_ASYNC | SPF_PURGEBEFORESPEAK | SPF_IS_NOT_XML, nullptr);
    }
}

void Start() {
    std::call_once(g_started, [] {
        g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        HANDLE t = g_wake ? CreateThread(nullptr, 0, &Worker, nullptr, 0, nullptr) : nullptr;
        if (!t) {
            g_failed = true;
            logger::Write("Narration: worker thread NOT started");
            return;
        }
        SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL);
        CloseHandle(t);
    });
}

void Wake() {
    if (g_wake) SetEvent(g_wake);
}

// ---- the game's list dialogs and the title menu (game thread)
std::atomic<DWORD> g_gameThread{0};
struct Seen {
    std::string text;
    double at = 0;
};
std::unordered_map<void*, Seen> g_seen;  // per movie root: what was read last, when it was last drawn

bool Str(void* root, const std::string& path, std::string& out) { return gfx::GetString(root, path.c_str(), out); }

// The selected row's text of the CLIK list at `list` (the renderer that shows it; its data as words if empty).
bool SelectedRow(void* root, const std::string& list, const char* dataPath, std::string& out) {
    double sel = -1, scroll = 0;
    if (!gfx::GetNumber(root, (list + ".selectedIndex").c_str(), sel) || sel < 0) return false;
    gfx::GetNumber(root, (list + ".scrollPosition").c_str(), scroll);
    std::string t;
    Str(root, std::format("{}.renderers.{}.textField.text", list, static_cast<int>(sel - scroll)), t);
    t = nl::CleanText(t);
    if (t.empty() && dataPath) {
        Str(root, std::format("{}.{}", dataPath, static_cast<int>(sel)), t);
        t = nl::KeyWords(t);
    }
    if (t.empty()) return false;
    out = t;
    return true;
}

void ReadMovie(void* root, int kind, Seen& s, bool first) {
    std::string row;
    if (kind == 1) {
        if (!SelectedRow(root, "_root.m_PageMC.m_List", "_root.g_ButtonDataProvider", row)) return;
    } else {
        bool found = false;
        for (const char* m : {"m_MainMenu", "m_DLCMenu", "m_CampaignMenu"}) {
            std::string base = std::string("_root.m_PageMC.") + m;
            double focused = 0, visible = 1;
            gfx::GetNumber(root, (base + "._visible").c_str(), visible);
            if (!gfx::GetNumber(root, (base + ".m_Menu.m_List.focused").c_str(), focused) || focused == 0 || visible == 0)
                continue;
            found = SelectedRow(root, base + ".m_Menu.m_List", nullptr, row);
            break;
        }
        if (!found) return;
    }
    if (row == s.text) return;
    std::string say = row;
    if (first && kind == 1) {
        std::string title;
        Str(root, "_root.m_PageMC.m_TitleText.text", title);
        title = nl::CleanText(title);
        if (!title.empty()) say = title + ". " + row;
    }
    s.text = row;
    Say(say);
}

void ReadSafe(void* root, int kind, Seen& s, bool first) {
    __try {
        ReadMovie(root, kind, s, first);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void OnDraw(void* root) {
    if (!root || !g_enabled.load(std::memory_order_relaxed) ||
        GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed))
        return;
    double kind = 0;
    if (!gfx::GetNumber(root, "_root.ds2fixKind", kind) || (kind != 1 && kind != 2)) return;
    double now = timing::Seconds();
    auto it = g_seen.find(root);
    bool first = it == g_seen.end() || now - it->second.at > 1.0;  // new, or shown again after a while
    Seen& s = g_seen[root];
    if (first) s.text.clear();
    s.at = now;
    ReadSafe(root, static_cast<int>(kind), s, first);
}

void OnTick() {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    static double lastSweep = 0, lastCount = 0;
    double now = timing::Seconds();
    if (now - lastSweep < 5.0) return;
    lastSweep = now;
    if (now - lastCount >= 300.0) {
        lastCount = now;
        ReportCount();
    }
    for (auto it = g_seen.begin(); it != g_seen.end();)  // roots not drawn lately (closed movies)
        it = now - it->second.at > 5.0 ? g_seen.erase(it) : std::next(it);
}

// ---- inventory (game thread)
struct ItemName {
    const void* item = nullptr;
    std::string name;
};
ItemName g_items[48];
int g_itemNext = 0;
const void* g_lastItem = nullptr;
double g_lastItemAt = 0;
}  // namespace

void Install() {
    if (!kAvailable) {
        logger::Info("Narration: not installed: being designed, disabled for now ([Narration] in DS2Fix.ini is ignored)");
        return;
    }
    Reload();
    framelimiter::AddTickListener(&OnTick);
    hud::AddDrawListener(&OnDraw);
    logger::Info("Narration: {}", g_enabled ? "on" : "off");
}

void Reload() {
    if (!kAvailable) return;
    bool was = g_enabled.load();
    bool on = config::GetBool(L"Narration", L"Enabled", false);
    std::wstring voice = config::GetString(L"Narration", L"Voice");
    int rate = config::GetInt(L"Narration", L"Rate", 0);
    int volume = config::GetInt(L"Narration", L"Volume", 100);
    {
        std::lock_guard lock(g_mutex);
        g_rate = rate < -10 ? -10 : rate > 10 ? 10 : rate;
        g_volume = volume < 0 ? 0 : volume > 100 ? 100 : volume;
        g_voice = voice.empty() ? L"Default" : voice;
        ++g_settingsGen;
        if (was && !on) {
            g_stop = true;
            g_hasText = false;
        }
    }
    g_enabled = on;
    if (on != was) logger::Info("Narration: {}", on ? "on" : "off");
    if (was && !on) ReportCount();
    Wake();
}

bool Enabled() { return g_enabled.load(std::memory_order_relaxed); }

void Say(const std::string& text, bool always) {
    if (!kAvailable) return;
    if (!always && !g_enabled.load(std::memory_order_relaxed)) return;
    if (g_failed.load(std::memory_order_relaxed)) return;
    std::string clean = nl::CleanText(text);
    if (clean.empty()) return;
    unsigned k = g_said.fetch_add(1) + 1;
    if (k <= kLoggedTexts) logger::Info("Narration: says \"{}\"{}", clean, always && !g_enabled ? " (sample)" : "");
    if (k == kLoggedTexts + 1) logger::Info("Narration: {} texts logged; further ones are only counted", kLoggedTexts);
    Start();
    {
        std::lock_guard lock(g_mutex);
        g_text = Wide(clean);
        g_hasText = true;
    }
    Wake();
}

void NoteItemName(const void* item, const char* name) {
    if (!item || !name || !*name || !g_enabled.load(std::memory_order_relaxed)) return;
    for (auto& e : g_items)
        if (e.item == item) {
            e.name = name;
            return;
        }
    g_items[g_itemNext] = ItemName{item, name};
    g_itemNext = (g_itemNext + 1) % static_cast<int>(std::size(g_items));
}

void ItemHighlighted(const void* item) {
    if (!g_enabled.load(std::memory_order_relaxed) || !item) return;
    double now = timing::Seconds();
    bool same = item == g_lastItem && now - g_lastItemAt < 3.0;  // the panel refreshed (or reopened soon after)
    g_lastItemAt = now;
    if (same) return;
    g_lastItem = item;
    for (auto& e : g_items)
        if (e.item == item) {
            Say(e.name);
            return;
        }
}
}  // namespace fixes::narration
