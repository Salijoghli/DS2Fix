// Junk: the player marks items in the inventory and sells them there, without a merchant.
//
// - J (left stick click) marks the highlighted item, or takes the mark off. Not for the equipped piece, nor for what the game
//   doesn't let him drop (the entry's own canDrop), nor for potions and the like. Marked tiles say "Junk" in their lower
//   left corner.
// - K (right stick click) shows how many are marked and what they bring; a second press within 4 s sells them: each is
//   taken out with the game's own Container::removeItem and the gilt goes to the player as from a merchant, but only a share
//   ([Shop] JunkPercent, 40) of what a merchant pays (20 % of the item's value, item vtable +0x470).
// - A marked item that is equipped by then is skipped and keeps its mark.
// - The marks are kept in DS2Fix_junk.txt next to the game (junklogic.h, Key: class, name, level, value). Nothing is ever
//   marked or sold by itself.
// - The line under the button bar names both keys for the device used last.
#include "fixes/junk.h"

#include <windows.h>
#include <xinput.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <format>
#include <string>
#include <vector>

#include "config.h"
#include "fixes/appearancemenu.h"
#include "fixes/cheats.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/itemhelp.h"
#include "fixes/rename.h"
#include "gfx.h"
#include "gfxdraw.h"
#include "input.h"
#include "junklogic.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "scriptvm.h"
#include "timing.h"

namespace fixes::junk {
namespace {
namespace jl = ::junk;
using namespace gfxdraw;

constexpr const char* kWindow = "ui_inventory/charactermenu_inventory";
const std::string kPage = "_root.m_PageMC";
const std::string kSel = kPage + ".m_ItemSelection";
const std::string kInv = kSel + ".m_Inventory";
const std::string kModel = kSel + ".m_ItemHeader.textField";
const std::string kLine = kPage + ".ds2fixJunk";
constexpr const char* kFont = "$MenuFontMedium";
constexpr double kLineX = 100, kLineY = 664, kLineW = 900, kLineSize = 18;  // page coordinates (1280 x 720)
constexpr double kTagSize = 13, kTagColor = 0xFFE070, kGrey = 0xB0B0B0, kWhite = 0xFFFFFF;
constexpr int kTiles = 42;
constexpr int kValueSlot = 0x470;      // item vtable: float value()
constexpr int kEquippedByte = 0x330;   // EquippableItem: Equipped
using RemoveItem_t = void(__fastcall*)(void* container, void** item);  // the handle's reference is consumed
RemoveItem_t g_remove = nullptr;

std::atomic<bool> g_on{true}, g_front{false}, g_mark{false}, g_sell{false};
std::atomic<int> g_percent{jl::kDefaultPercent};
std::wstring g_file;
// Game thread.
std::atomic<DWORD> g_gameThread{0};
jl::Marks g_marks;
void* g_window = nullptr;
bool g_failed = false, g_built = false, g_wasPad = false;
double g_askUntil = 0, g_noteUntil = 0;
std::string g_note, g_shown;
int g_frame = 0;

void Load() {
    if (FILE* f = _wfopen(g_file.c_str(), L"rb")) {
        std::string text(1 << 17, '\0');
        text.resize(std::fread(text.data(), 1, text.size(), f));
        std::fclose(f);
        g_marks.Load(text);
    }
}
void Save() {
    if (FILE* f = _wfopen(g_file.c_str(), L"wb")) {
        const std::string text = g_marks.Text();
        std::fwrite(text.data(), 1, text.size(), f);
        std::fclose(f);
    } else {
        logger::Write("Junk: DS2Fix_junk.txt could not be written; the marks last until the game closes");
    }
}

double ValueOf(void* item) {
    __try {
        return (*reinterpret_cast<float(__fastcall***)(void*)>(item))[kValueSlot / 8](item);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
bool Equipped(void* item) {  // unreadable counts as equipped: never sold
    __try {
        return static_cast<const uint8_t*>(item)[kEquippedByte] != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return true;
    }
}
bool Take(void* container, void* item) {
    __try {
        _InterlockedIncrement(reinterpret_cast<volatile long*>(static_cast<char*>(item) + 8));
        void* handle = item;
        g_remove(container, &handle);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::string KeyOf(void* item) {
    return jl::Key(itemhelp::ItemClassName(item), rename::DisplayName(item), scriptvm::MemberText(item, "Level"), ValueOf(item),
                   itemhelp::ScalesWithLevel(item));
}

struct Lot {
    std::vector<rename::Held> items;
    int gilt = 0;
};
Lot Marked() {
    Lot lot;
    if (!g_marks.Size()) return lot;
    for (const rename::Held& h : rename::HeldItems())
        if (rename::IsEquippable(h.item) && !Equipped(h.item) && g_marks.Has(KeyOf(h.item))) {
            lot.items.push_back(h);
            lot.gilt += jl::JunkPrice(ValueOf(h.item), g_percent);
        }
    return lot;
}

void Sound(void* root, const char* name) {
    gfx::Call(root, "_root.PlaySound", {Value::Bool(true), S(name), S("")});
}
void Note(std::string text) {
    g_note = std::move(text);
    g_noteUntil = timing::Seconds() + 3;
}

std::string Tile(int k) { return kInv + ".m_InventoryListRenderer" + std::to_string(k + 1); }

// The item a tile shows (null: none), and whether the game lets the player drop it.
void* TileItem(void* root, int k, bool* canDrop = nullptr) {
    std::string container;
    double index = -1, drop = 0;
    const std::string d = Tile(k) + ".data";
    if (!gfx::GetString(root, (d + ".container").c_str(), container) || !Num(root, d + ".containerIndex", index)) return nullptr;
    if (canDrop) *canDrop = Num(root, d + ".canDrop", drop) && drop != 0;
    return rename::FindItem(container.c_str(), static_cast<int>(index));
}

void ToggleMark(void* root) {
    double sel = -1;
    if (!Num(root, kInv + ".m_InventoryList.selectedIndex", sel) || sel < 0) return;
    for (int k = 0; k < kTiles; ++k) {
        double index = -1;
        if (!Num(root, Tile(k) + ".index", index) || index != sel) continue;
        bool canDrop = false;
        void* item = TileItem(root, k, &canDrop);
        if (!item) {
            std::string c;
            double at = -1;
            gfx::GetString(root, (Tile(k) + ".data.container").c_str(), c);
            Num(root, Tile(k) + ".data.containerIndex", at);
            logger::Info("Junk: no item behind tile {} (container '{}', index {})", k + 1, c, at);
            return;
        }
        const std::string name = rename::Translate(rename::DisplayName(item));
        if (!rename::IsEquippable(item) || Equipped(item) || !canDrop) {
            Sound(root, "UI_error");
            Note(rename::IsEquippable(item) && Equipped(item) ? name + " is equipped" : name + " can't be sold");
            return;
        }
        const bool now = g_marks.Toggle(KeyOf(item));
        Save();
        Sound(root, now ? "UI_info_window_opens" : "UI_info_window_closes");
        logger::Info("Junk: {} {} ({} gilt)", name, now ? "marked" : "not junk any more", jl::JunkPrice(ValueOf(item), g_percent));
        return;
    }
}

void Sell(void* root) {
    const double now = timing::Seconds();
    Lot lot = Marked();
    if (lot.items.empty()) {
        Sound(root, "UI_error");
        Note("No junk marked");
        return;
    }
    if (now > g_askUntil) {
        g_askUntil = now + jl::kConfirmSeconds;
        Sound(root, "UI_info_window_opens");
        return;
    }
    g_askUntil = 0;
    int sold = 0, gilt = 0;
    for (const rename::Held& h : lot.items) {  // each one's price and key before it is gone
        const std::string key = KeyOf(h.item), name = rename::Translate(rename::DisplayName(h.item));
        const int price = jl::JunkPrice(ValueOf(h.item), g_percent);
        if (price <= 0 || !cheats::dev::PayGilt(price)) {  // the gilt first: never an item without it
            logger::Info("Junk: {} ({} gilt) could not be paid for; kept, stopped", name, price);
            break;
        }
        if (!Take(h.containerObject, h.item)) {
            logger::Info("Junk: {} was paid but could not be taken out of the inventory; stopped", name);
            break;
        }
        ++sold;
        gilt += price;
        g_marks.Remove(key);
        logger::Info("Junk: sold {} for {} gilt", name, price);
    }
    Save();
    Sound(root, "UI_merchant_transaction");
    Note(sold ? std::format("Sold {} for {} gilt", jl::Items(sold), jl::Thousands(gilt)) : std::string("Nothing was sold"));
    logger::Info("Junk: {} sold for {} gilt ({} % of a merchant's price)", jl::Items(sold), gilt, g_percent.load());
    gfx::ForwardInvoke(root, "_root.refreshItemInventory", nullptr, 0);
    gfx::ForwardInvoke(root, "_root.refreshInformation", nullptr, 0);
}

void Tags(void* root) {
    for (int k = 0; k < kTiles; ++k) {
        double probe = 0;
        const std::string t = Tile(k);
        if (!Num(root, t + "._x", probe)) break;
        void* item = g_marks.Size() ? TileItem(root, k) : nullptr;
        const bool junk = item && rename::IsEquippable(item) && g_marks.Has(KeyOf(item));
        const std::string f = t + ".ds2fixJunk";
        const bool there = Num(root, f + "._x", probe);
        if (!there) {
            if (!junk || !Field(root, kModel, t, "ds2fixJunk", 16210, 5, 43, 34, kFont, kTagSize, kTagColor, "left")) continue;
            gfx::SetBool(root, (f + ".background").c_str(), true);  // the item's picture is behind it
            Set(root, f + ".backgroundColor", 0x000000);
            gfx::SetString(root, (f + ".text").c_str(), "Junk");
        }
        Show(root, f, junk);
    }
}

void Line(void* root) {
    const double now = timing::Seconds();
    const bool pad = input::PadUsedLast();
    const char* mark = pad ? "LS" : "J";
    const char* sell = pad ? "RS" : "K";
    std::string text;
    double color = kGrey;
    Lot lot = Marked();
    if (now < g_askUntil && !lot.items.empty()) {
        text = std::format("Sell {} for {} gilt?  {} again: yes", jl::Items(static_cast<int>(lot.items.size())), jl::Thousands(lot.gilt), sell);
        color = kWhite;
    } else if (now < g_noteUntil) {
        text = g_note;
        color = kWhite;
    } else {
        text = std::format("{}  Junk", mark);
        if (!lot.items.empty())
            text += std::format("        {}  Sell junk: {}, {} gilt", sell, jl::Items(static_cast<int>(lot.items.size())), jl::Thousands(lot.gilt));
    }
    if (text == g_shown) return;
    g_shown = text;
    Set(root, kLine + ".textColor", color);
    Text(root, kLine, text.c_str(), kLineSize, kLineW - 10);
}

void Draw(void* root) {
    if (root != itemhelp::InventoryRoot()) return;
    double v = 0;
    double shown = 0;
    Num(root, kSel + "._visible", shown);
    if (!Num(root, kLine + "._x", v)) {
        if (!shown || !Field(root, kModel, kPage, "ds2fixJunk", 16310, kLineX, kLineY, kLineW, kFont, kLineSize, kGrey, "left")) return;
        g_shown.clear();
        g_built = true;
    }
    double popup = 0, feed = 0;
    Num(root, kInv + ".m_SelectionPopup._visible", popup);
    Num(root, "_root.g_FeedMode", feed);
    const bool usable = shown != 0 && popup == 0 && feed == 0 && !appearancemenu::CatalogOn() && !rename::Editing();
    const bool mark = g_mark.exchange(false), sell = g_sell.exchange(false);
    Show(root, kLine, usable);
    if (usable && mark) {
        g_askUntil = 0;
        ToggleMark(root);
    }
    if (usable && sell) Sell(root);
    if (mark || sell || ++g_frame % 8 == 0) {
        Tags(root);
        if (usable) Line(root);
    }
}

bool SafeDraw(void* root) {
    __try {
        Draw(root);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void OnDraw(void* root) {
    if (!g_window || g_failed || GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed)) return;
    if (!SafeDraw(root)) {
        g_failed = true;
        logger::Write("Junk: exception in the inventory page; off until it is opened again");
    }
}

void Tick() {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    void* active = g_on ? gamestate::ActiveWindowNow() : nullptr;
    const char* name = active ? gamestate::WindowName(active) : nullptr;
    void* window = name && _stricmp(name, kWindow) == 0 ? active : nullptr;
    if (window != g_window) {
        g_window = window;
        g_failed = false;
        g_askUntil = g_noteUntil = 0;
        g_mark = g_sell = false;
        g_shown.clear();
    }
    g_front.store(window && !g_failed && !gamestate::OverlayWindowNow(), std::memory_order_relaxed);
}

bool Listening() { return g_front.load(std::memory_order_relaxed) && input::IsGameActive() && !input::TextEntry(); }

void OnKey(RAWKEYBOARD& k) {  // window thread
    static bool down[2] = {};
    if (k.VKey != 'J' && k.VKey != 'K') return;
    const int i = k.VKey == 'K';
    const bool press = !(k.Flags & RI_KEY_BREAK), fresh = press && !down[i];
    down[i] = press;
    if (fresh && Listening() && !input::KeyDown(VK_MENU) && !input::KeyDown(VK_CONTROL)) (i ? g_sell : g_mark).store(true);
}

void OnPad(DWORD user, WORD& buttons) {
    static WORD last[XUSER_MAX_COUNT] = {};
    if (user >= XUSER_MAX_COUNT) return;
    const WORD fresh = buttons & ~last[user];
    last[user] = buttons;
    if (!Listening()) return;
    if (fresh & XINPUT_GAMEPAD_LEFT_THUMB) g_mark.store(true);
    if (fresh & XINPUT_GAMEPAD_RIGHT_THUMB) g_sell.store(true);
}
}  // namespace

void Reload() {
    const int percent = config::GetInt(L"Shop", L"JunkPercent", jl::kDefaultPercent);
    g_on = percent > 0;
    g_percent = jl::ClampPercent(percent);
}

void Install(const std::wstring& gameDir) {
    Reload();
    g_file = gameDir + L"DS2Fix_junk.txt";
    if (uintptr_t site = memory::Resolve(patches::kContainerRemove)) {
        uintptr_t insn = site + 0xA7;
        if (*reinterpret_cast<const uint8_t*>(insn) == 0xE8) g_remove = reinterpret_cast<RemoveItem_t>(memory::RelTarget(insn, 1, 5));
    }
    if (!gfx::Install() || !g_remove || !scriptvm::Init() || !rename::Ready()) {
        logger::Write("Junk: not installed (inventory functions not found)");
        return;
    }
    Load();
    framelimiter::AddTickListener(&Tick);
    hud::AddDrawListener(&OnDraw);
    input::AddKeyFilter(&OnKey);
    input::AddPadFilter(&OnPad);
    logger::Info("Junk: {}, {} marked, {} % of a merchant's price", g_on.load() ? "installed" : "installed, off", g_marks.Size(), g_percent.load());
}
}  // namespace fixes::junk
