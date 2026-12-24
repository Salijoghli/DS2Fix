// Junk: the player marks items in the inventory and sells them there, without a merchant.
//
// - The item menu (Accept on an item: Equip, Drop, ...) has "Mark as junk", or "Not junk" for a marked one. Not for the
//   equipped piece, nor for what the game doesn't offer to drop, nor for potions and the like. Marked tiles say "Junk" in
//   their lower left corner.
// - While something is marked, in whatever category, the bar at the bottom has "Sell junk (N)" (K, right stick click, or a
//   click on it; navbar::SetExtra). The game's own Yes / No box asks (native::AskInInventory); on Yes each item is taken out
//   with the game's own Container::removeItem and the gilt goes to the player as from a merchant, but only a share ([Shop]
//   JunkPercent, 40) of what a merchant pays (20 % of the item's value, item vtable +0x470).
// - The same prompt is in the bar at a merchant's, who pays his full price for it (his "Sell?" box asks).
// - A marked item that is equipped by then is skipped and keeps its mark.
// - The marks are kept in DS2Fix_junk.txt next to the game (junklogic.h, Key: class, name, level, value). Nothing is ever
//   marked or sold by itself.
#include "fixes/junk.h"

#include <windows.h>
#include <xinput.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "config.h"
#include "fixes/appearancemenu.h"
#include "fixes/cheats.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/itemhelp.h"
#include "fixes/navbar.h"
#include "fixes/rename.h"
#include "fixes/shop.h"
#include "gfx.h"
#include "gfxdraw.h"
#include "input.h"
#include "junklogic.h"
#include "log.h"
#include "memory.h"
#include "menu/native.h"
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
constexpr const char* kFont = "$MenuFontMedium";
constexpr double kTagSize = 13, kTagColor = 0xFFE070;
constexpr int kTiles = 42;
constexpr int kValueSlot = 0x470;      // item vtable: float value()
constexpr int kEquippedByte = 0x330;   // EquippableItem: Equipped
using RemoveItem_t = void(__fastcall*)(void* container, void** item);  // the handle's reference is consumed
RemoveItem_t g_remove = nullptr;

std::atomic<bool> g_on{true}, g_front{false}, g_press{false};  // g_press: the Sell junk key
std::atomic<int> g_percent{jl::kDefaultPercent};
std::wstring g_file;
// Game thread.
std::atomic<DWORD> g_gameThread{0};
jl::Marks g_marks;
void* g_window = nullptr;
void* g_shopRoot = nullptr;  // the merchant movie while his window is up and he buys things
bool g_shop = false;          // g_window is a merchant's
bool g_failed = false, g_sell = false, g_retag = false;
void* g_popupItem = nullptr;  // the item the item menu was opened for; only compared and used while that menu is up
bool g_asking = false;  // Draw makes the movie call the game: the question is put inside that call (OnExternal)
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

// What a marked item brings here: all of what a merchant pays at a merchant's, a share of it out of the inventory.
int PriceOf(void* item) { return jl::JunkPrice(ValueOf(item), g_shop ? 100 : g_percent.load()); }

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
            lot.gilt += PriceOf(h.item);
        }
    return lot;
}

void Sound(void* root, const char* name) {
    gfx::Call(root, "_root.PlaySound", {Value::Bool(true), S(name), S("")});
}
std::string Tile(int k) { return kInv + ".m_InventoryListRenderer" + std::to_string(k + 1); }

void* TileItem(void* root, int k) {  // the item a tile shows (null: none)
    std::string container;
    double index = -1;
    const std::string d = Tile(k) + ".data";
    if (!gfx::GetString(root, (d + ".container").c_str(), container) || !Num(root, d + ".containerIndex", index)) return nullptr;
    return rename::FindItem(container.c_str(), static_cast<int>(index));
}

void Sell(void* root) {
    const Lot lot = Marked();
    int sold = 0, gilt = 0;
    for (const rename::Held& h : lot.items) {  // each one's price and key before it is gone
        const std::string key = KeyOf(h.item), name = rename::Translate(rename::DisplayName(h.item));
        const int price = PriceOf(h.item);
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
    Sound(root, sold ? "UI_merchant_transaction" : "UI_error");
    logger::Info("Junk: {} sold for {} gilt ({} % of a merchant's price)", jl::Items(sold), gilt, g_shop ? 100 : g_percent.load());
    if (g_shop) {  // his categories, list and the gilt counter again
        std::string mode;
        gfx::GetString(root, "_root.g_Mode", mode);
        const Value m = S(mode.c_str());
        gfx::ForwardInvoke(root, "_root.setMode", &m, 1);
        gfx::ForwardInvoke(root, "_root.GetMerchantInfo", nullptr, 0);
        return;
    }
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

// "Sell junk (N)" in the bar at the bottom while something is marked.
void Button() {
    const size_t n = g_window && (!g_shop || g_shopRoot) && !appearancemenu::CatalogOn() && !rename::Editing() ? Marked().items.size() : 0;
    navbar::SetExtra(n ? std::format("Sell junk ({})", n) : std::string(), "K", 'K');
}

// The merchant's movie (merchantmenu): it knows whether he is a merchant or a trainer, who buys nothing.
bool IsShopRoot(void* root) {
    if (root == g_shopRoot) return true;
    std::string type;
    if (!gfx::GetString(root, "_root.g_MerchantType", type) || type != "merchant") return false;
    g_shopRoot = root;
    return true;
}

void Draw(void* root) {
    if (g_shop ? !IsShopRoot(root) : root != itemhelp::InventoryRoot()) return;
    const bool sell = g_sell && !gamestate::OverlayWindowNow();  // Yes: once the box is gone
    if (sell) {
        g_sell = false;
        Sell(root);
    }
    if (g_press.exchange(false) && !gamestate::OverlayWindowNow() && !Marked().items.empty()) {
        double popup = 0, feed = 0;
        if (!g_shop) {
            Num(root, kInv + ".m_SelectionPopup._visible", popup);
            Num(root, "_root.g_FeedMode", feed);
        }
        if (popup == 0 && feed == 0 && !appearancemenu::CatalogOn() && !rename::Editing()) {
            // ForwardInvoke: the game sets up the box inside this call, and its texts must reach the Invoke filters.
            const Value a[3] = {Value::Bool(true), S("UI_info_window_opens"), S("")};
            g_asking = true;
            gfx::ForwardInvoke(root, "_root.PlaySound", a, 3);
            g_asking = false;
        }
    }
    if (sell || g_retag || ++g_frame % 8 == 0) {
        g_retag = false;
        if (!g_shop) Tags(root);
        Button();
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
    const bool shop = shop::IsMerchantWindow(name);
    void* window = shop || (name && _stricmp(name, kWindow) == 0) ? active : nullptr;
    g_front.store(window && !g_failed && !gamestate::OverlayWindowNow(), std::memory_order_relaxed);
    if (window != g_window) {
        g_window = window;
        g_failed = false;
        g_sell = false;
        g_press = false;
        g_popupItem = nullptr;
        g_shop = shop;
        g_shopRoot = nullptr;
        if (!window) navbar::SetExtra({}, "", 0);
    }
}

bool Listening() { return g_front.load(std::memory_order_relaxed) && input::IsGameActive() && !input::TextEntry(); }

void OnKey(RAWKEYBOARD& k) {  // window thread
    static bool down = false;
    if (k.VKey != 'K') return;
    const bool press = !(k.Flags & RI_KEY_BREAK), fresh = press && !down;
    down = press;
    if (fresh && Listening() && !input::KeyDown(VK_MENU) && !input::KeyDown(VK_CONTROL)) g_press.store(true);
}

void OnPad(DWORD user, WORD& buttons) {
    static WORD last[XUSER_MAX_COUNT] = {};
    if (user >= XUSER_MAX_COUNT) return;
    const WORD fresh = buttons & ~last[user];
    last[user] = buttons;
    if ((fresh & XINPUT_GAMEPAD_RIGHT_THUMB) && Listening()) g_press.store(true);
}

void AskSell() {
    const Lot lot = Marked();
    if (lot.items.empty()) return;
    std::vector<std::string> names;
    for (const rename::Held& h : lot.items) names.push_back(rename::Translate(rename::DisplayName(h.item)));
    const std::string text = jl::Question(names, lot.gilt);  // the box shows it as plain text
    if (!(g_shop ? ::menu::native::AskInShop : ::menu::native::AskInInventory)("Sell junk", text, [] { g_sell = true; }))
        logger::Write("Junk: the question before selling could not be asked; nothing sold");
}

bool OnExternal(void* root, const char*, Value*, unsigned) {
    if (g_asking && root == (g_shop ? g_shopRoot : itemhelp::InventoryRoot())) {
        g_asking = false;
        AskSell();
    }
    return false;
}
}  // namespace

void Reload() {
    const int percent = config::GetInt(L"Shop", L"JunkPercent", jl::kDefaultPercent);
    g_on = percent > 0;
    g_percent = jl::ClampPercent(percent);
}

std::vector<PopupRow> PopupRows(void* item, bool canDrop) {
    std::vector<PopupRow> rows;
    g_popupItem = nullptr;
    if (!g_on || !item || !g_window) return rows;
    if (canDrop && rename::IsEquippable(item) && !Equipped(item)) {
        g_popupItem = item;
        rows.push_back({g_marks.Has(KeyOf(item)) ? "Not junk" : "Mark as junk", "ds2fix_junk"});
    }
    return rows;
}

bool OnPopupRow(const char* id) {
    if (std::string_view(id) != "ds2fix_junk") return false;
    if (void* item = std::exchange(g_popupItem, nullptr); item && item == itemhelp::HighlightedItem()) {
        const bool now = g_marks.Toggle(KeyOf(item));
        Save();
        g_retag = true;
        Sound(itemhelp::InventoryRoot(), now ? "UI_info_window_opens" : "UI_info_window_closes");
        logger::Info("Junk: {} {} ({} gilt)", rename::Translate(rename::DisplayName(item)), now ? "marked" : "not junk any more",
                     jl::JunkPrice(ValueOf(item), g_percent));
    }
    return true;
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
    gfx::AddExternalFilter(&OnExternal);
    input::AddKeyFilter(&OnKey);
    input::AddPadFilter(&OnPad);
    logger::Info("Junk: {}, {} marked, {} % of a merchant's price", g_on.load() ? "installed" : "installed, off", g_marks.Size(), g_percent.load());
}
}  // namespace fixes::junk
