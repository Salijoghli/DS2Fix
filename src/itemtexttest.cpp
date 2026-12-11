// Item panel and skill description text probe (see itemtexttest.h).
//
// The inventory movie (CharacterMenu_Inventory, dumped: docs/development.md, The inventory movie): the panel is
// _root.m_PageMC.m_ItemSelection with m_ItemHeader (name), m_LevelRequirement, m_ItemStat1..8 (SubHeader rows:
// m_TextField label, m_SubTextField value), m_MoreInfoMC.m_DescriptionText (ScrollingTextBox, m_Text) and DS2Fix's
// ds2Ability field (fixes/itemhelp.cpp). The Skills movie (CharacterMenu_Skills, dumped): nodes _root.m_PageMC.L<row><col>
// / R<row><col> (focusing one calls the game for its details), _root.m_PageMC.m_Info.m_SkillNameText and the
// description ScrollingTextBox _root.m_PageMC.m_Info.m_DescriptionText.

#include "itemtexttest.h"

#include <windows.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>
#include <vector>

#include "fixes/appearancemenu.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/itemhelp.h"
#include "fixes/keybinds.h"
#include "fixes/menuscroll.h"
#include "gfx.h"
#include "input.h"
#include "itemhelplogic.h"
#include "log.h"
#include "navprompts.h"
#include "textscroll.h"
#include "timing.h"

namespace itemtexttest {
namespace {
namespace ihl = itemhelplogic;
using fixes::appearancemenu::ClickMenuTab;

constexpr const char* kSel = "_root.m_PageMC.m_ItemSelection";
constexpr const char* kGrid = "_root.m_PageMC.m_ItemSelection.m_Inventory.m_InventoryList";
constexpr const char* kMoreInfo = "_root.m_PageMC.m_ItemSelection.m_MoreInfoMC";
constexpr const char* kDescText = "_root.m_PageMC.m_ItemSelection.m_MoreInfoMC.m_DescriptionText.m_Text";
constexpr const char* kHelp = "_root.m_PageMC.m_ItemSelection.ds2Ability";
constexpr const char* kHelpBg = "_root.m_PageMC.m_ItemSelection.ds2AbilityBg";
constexpr const char* kFmtTmp = "_root.ds2TextProbeFmt";
constexpr double kPanelBottom = itemhelplogic::kInventoryTextBottom;  // inner area's bottom (inside the frame)
constexpr const char* kBags[] = {"PrimaryWeapon", "SecondaryWeapon", "Shoulder", "BodyArmor",
                                 "Gauntlet",      "Boot",            "Talisman"};
constexpr const char* kSkillBox = "_root.m_PageMC.m_Info.m_DescriptionText";
constexpr const char* kSkillName = "_root.m_PageMC.m_Info.m_SkillNameText";

enum class Phase { WaitGameplay, WaitMenu, Reopen, InvTab, InvSettle, Tab, Item, MoreInfo, SkillsTab, Skills, Close, Watch, Done };
Phase g_phase = Phase::WaitGameplay;
timing::Sustain g_steady;
double g_t = 0, g_delay = 0, g_hold = 1.5;
int g_shots = 2;
double g_watch = 0;  // "screens=<s>": seconds to watch other item screens (shops, tome) after the menu parts
std::string g_lastWindow, g_screens;
int g_screenCount = 0;
bool g_skillsOn = true, g_manualOpen = false;
std::string g_onlyTabs;  // "tabs=<a,b>": only these gear categories (e.g. SecondaryWeapon); empty = all
// Keys to try for the character menu, in order: the key bound to GameplayCommandId 0x10 and to 0x11 in the game's
// input map (controls.dcon; one of them opens the tabbed Character / Chronicle menu, the other can share its key with
// the pause menu: in run27 0x11 was I + Esc and I opened the pause menu, 0x10 was O + F1), then O (the default).
std::vector<int> g_cands;
size_t g_cand = 0;

char g_tabs[16][32];
int g_nTabs = 0;
std::vector<int> g_tabOrder;  // indexes into g_tabs, gear categories in kBags order
size_t g_tabPos = 0;
int g_item = 0, g_items = 0, g_tabShots = 0, g_helpShots = 0;
bool g_moreInfoDone = false;
int g_sub = 0;
int g_panels = 0, g_helpPanels = 0, g_fails = 0;
std::string g_failText;

// Skills part (draw listener, on the Skills movie)
void* g_skillsRoot = nullptr;
std::vector<std::string> g_nodes;
size_t g_node = 0;
int g_skillStep = 0, g_skillsChecked = 0;
double g_skillT = 0;
std::string g_scrollNode, g_scrollResult = "not run";
bool g_skillsDone = false;

void Fail(const std::string& what) {
    ++g_fails;
    logger::Info("ItemTextTest: FAIL: {}", what);
    if (g_failText.size() < 600) g_failText += (g_failText.empty() ? "" : "; ") + what;
}

void Go(Phase p) {
    g_phase = p;
    g_t = timing::Seconds();
}

void SendVk(int vk, bool up) {
    INPUT in{};
    UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(scan & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    input::Send(in);
}

// A key press held over several frames (the game reads the keyboard once per frame: a down and up sent within one
// tick never reached it, run26). TickHold releases it after kHoldFrames frames and kHoldSeconds.
constexpr int kHoldFrames = 4;
constexpr double kHoldSeconds = 0.15;
int g_holdVk = 0, g_holdFramesDone = 0;
double g_holdUpAt = 0;
int g_opens = 0;

void StartHold(int vk) {
    if (g_holdVk) return;
    SendVk(vk, false);
    g_holdVk = vk;
    g_holdFramesDone = 0;
    g_holdUpAt = timing::Seconds() + kHoldSeconds;
}

void TickHold(double now) {
    if (!g_holdVk) return;
    if (++g_holdFramesDone < kHoldFrames || now < g_holdUpAt) return;
    SendVk(g_holdVk, true);
    g_holdVk = 0;
}

// The character menu itself (ui_inventory/charactermenu, whichever page it opened on), not any menu (the pause menu).
bool CharacterMenuInFront() {
    const char* w = fixes::gamestate::ActiveWindowName();
    return w && _strnicmp(w, "ui_inventory/charactermenu", 26) == 0;
}

bool PauseMenuInFront() {
    const char* w = fixes::gamestate::ActiveWindowName();
    return w && _stricmp(w, "ui_core/pausemenu") == 0;
}

void OpenMenu() {
    ++g_opens;
    logger::Info("ItemTextTest: opening the Character Menu (key {:#x}, try {})", g_cands[g_cand], g_opens);
    StartHold(g_cands[g_cand]);
}

void AddCand(int vk, const char* from) {
    bool ok = vk > 0 && vk <= 0xFE && !navprompts::IsMouseVk(vk) && vk != VK_ESCAPE;
    for (int c : g_cands) ok &= c != vk;
    logger::Info("ItemTextTest: menu key candidate {:#x} ({}){}", vk, from, ok ? "" : ": skipped");
    if (ok) g_cands.push_back(vk);
}

// The current key didn't open the character menu: the next one, after closing whatever menu it opened.
void NextCand(const char* why) {
    logger::Info("ItemTextTest: key {:#x} {}", g_cands[g_cand], why);
    ++g_cand;
    if (fixes::gamestate::InMenu()) {
        StartHold(VK_ESCAPE);
        return Go(Phase::Reopen);
    }
    if (g_cand < g_cands.size()) {
        OpenMenu();
        return Go(Phase::WaitMenu);
    }
    return Go(Phase::Reopen);  // reports the failure
}

double Num(void* root, const std::string& p, double def = -1) {
    double v = def;
    if (!gfx::GetNumber(root, p.c_str(), v)) return def;
    return v;
}
std::string Str(void* root, const std::string& p) {
    std::string s;
    gfx::GetString(root, p.c_str(), s);
    return s;
}
bool Visible(void* root, const std::string& p) { return Num(root, p + "._visible", 0) != 0; }

// A text field's format at character `i` (font, colour) through getTextFormat(i, i + 1).
bool FormatAt(void* root, const std::string& field, int i, std::string& font, double& color, double& size) {
    gfx::Value args[2] = {gfx::Value::Number(i), gfx::Value::Number(i + 1)};
    gfx::Value fmt;
    if (!gfx::InvokeResult(root, (field + ".getTextFormat").c_str(), args, 2, fmt)) return false;
    bool ok = (fmt.type & 0x8F) >= 8 && gfx::SetValue(root, kFmtTmp, fmt);
    gfx::ReleaseValue(fmt);
    if (!ok) return false;
    font = Str(root, std::string(kFmtTmp) + ".font");
    color = Num(root, std::string(kFmtTmp) + ".color");
    size = Num(root, std::string(kFmtTmp) + ".size");
    return true;
}

// Text of a field: empty / glyph / markup issues; and wider than the field when it does not size itself.
void CheckField(void* root, const std::string& what, const std::string& field, bool mayBeEmpty, bool width) {
    std::string text = Str(root, field + ".text");
    std::string issue = ihl::TextIssue(text, mayBeEmpty);
    if (!issue.empty()) Fail(what + ": " + issue + " (\"" + text.substr(0, 60) + "\")");
    if (!width) return;
    double tw = Num(root, field + ".textWidth"), w = Num(root, field + "._width"), xs = Num(root, field + "._xscale", 100);
    std::string autoSize = Str(root, field + ".autoSize");
    double inner = xs > 1 ? w * 100 / xs : w;
    if (tw > 0 && inner > 0 && (autoSize.empty() || autoSize == "none") && tw > inner + 0.5)  // only real clipping: wider than the field
        Fail(std::format("{}: text {:.0f} px wide in a {:.0f} px field (clipped: \"{}\")", what, tw, inner,
                         text.substr(0, 40)));
}

void Shot(const std::string& name) {
    logger::Info("ItemTextTest: SHOT {}", name);
}

std::string Tag(const std::string& s) {
    std::string out;
    for (char c : s) out += std::isalnum(static_cast<unsigned char>(c)) ? static_cast<char>(std::tolower(c)) : '_';
    return out.substr(0, 32);
}

// The highlighted item's panel. Returns whether DS2Fix's help field shows.
bool CheckPanel(void* root, const std::string& where) {
    ++g_panels;
    std::string name = Str(root, std::string(kSel) + ".m_ItemHeader.text");
    std::string w = where + " '" + name + "'";
    if (std::string issue = ihl::TextIssue(name); !issue.empty()) Fail(w + " name: " + issue);
    // The name (with DS2Fix's rarity / level tags it can be longer than the game's): clipped = FAIL.
    CheckField(root, w + " name", std::string(kSel) + ".m_ItemHeader.textField", false, true);
    CheckField(root, w + " level", std::string(kSel) + ".m_LevelRequirement", true, false);
    std::vector<ihl::Box> rows;
    std::string labelFont;
    int shown = 0;
    std::string rowLog;
    for (int i = 1; i <= 8; ++i) {
        std::string r = std::string(kSel) + ".m_ItemStat" + std::to_string(i);
        ihl::Box b{Num(root, r + "._x", 0), Num(root, r + "._y", 0), Num(root, r + "._width", 0),
                   Num(root, r + "._height", 0), Visible(root, r)};
        rows.push_back(b);
        if (!b.visible) continue;
        ++shown;
        CheckField(root, w + std::format(" row {} label", i), r + ".m_TextField", false, false);
        CheckField(root, w + std::format(" row {} value", i), r + ".m_SubTextField", true, true);
        rowLog += std::format("{}[{}: {}]", rowLog.empty() ? "" : " ", Str(root, r + ".m_TextField.text"),
                              Str(root, r + ".m_SubTextField.text"));
        if (labelFont.empty()) {
            double c, s;
            FormatAt(root, r + ".m_TextField", 0, labelFont, c, s);
        }
    }
    if (shown == 0) Fail(w + ": no property row shown");
    CheckField(root, w + " description", kDescText, true, false);
    std::string desc = Str(root, std::string(kDescText) + ".text");
    bool help = Visible(root, kHelp) && Visible(root, kSel);
    logger::Info("ItemTextTest: {}: {}; name {:.0f} wide in {:.0f}; rows {} {}; description {} chars; DS2Fix help {}", w,
                 Str(root, std::string(kSel) + ".m_LevelRequirement.text"),
                 Num(root, std::string(kSel) + ".m_ItemHeader.textField.textWidth", 0),
                 Num(root, std::string(kSel) + ".m_ItemHeader.textField._width", 0), shown, rowLog, desc.size(),
                 help ? "shown" : "not shown");
    if (!help) return false;
    ++g_helpPanels;
    std::string text = Str(root, std::string(kHelp) + ".text");
    CheckField(root, w + " DS2Fix help", kHelp, false, false);
    double html = Num(root, std::string(kHelp) + ".html", 0), embed = Num(root, std::string(kHelp) + ".embedFonts", 0);
    if (html != 0) Fail(w + ": DS2Fix help field is an html field (its default font is not the panel's)");
    if (embed == 0) Fail(w + ": DS2Fix help field does not use the embedded fonts");
    int len = static_cast<int>(text.size());
    for (int at : {0, len / 2, len - 1}) {
        if (at < 0 || at >= len) continue;
        std::string font;
        double color = -1, size = 0;
        if (!FormatAt(root, kHelp, at, font, color, size)) {
            Fail(w + ": DS2Fix help format unreadable");
            break;
        }
        if (!labelFont.empty() && font != labelFont)
            Fail(std::format("{}: DS2Fix help char {} in font '{}', rows use '{}'", w, at, font, labelFont));
        if (color <= 0x101010) Fail(std::format("{}: DS2Fix help char {} is black ({:#08x})", w, at, static_cast<unsigned>(color)));
        if (size < 8) Fail(std::format("{}: DS2Fix help char {} at size {:.0f}", w, at, size));
    }
    double maxscroll = Num(root, std::string(kHelp) + ".maxscroll", 1);
    if (maxscroll > 1) Fail(std::format("{}: DS2Fix help has {:.0f} hidden lines", w, maxscroll - 1));
    ihl::Box hb{Num(root, std::string(kHelp) + "._x", 0), Num(root, std::string(kHelp) + "._y", 0),
                Num(root, std::string(kHelp) + "._width", 0), Num(root, std::string(kHelp) + "._height", 0), true};
    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].visible && ihl::Overlap(hb, rows[i])) Fail(std::format("{}: DS2Fix help covers row {}", w, i + 1));
    if (hb.y + hb.h > kPanelBottom + 1 && !Visible(root, kHelpBg))
        Fail(std::format("{}: DS2Fix help runs into the panel's frame ({:.0f} > {:.0f}) without the backing", w, hb.y + hb.h,
                         kPanelBottom));
    double textRight = hb.x + std::max(0.0, std::min(hb.w, Num(root, std::string(kHelp) + ".textWidth", 0) + 4));
    if (textRight > ihl::kInventoryTextRight + 1)
        Fail(std::format("{}: DS2Fix help reaches x {:.0f}, into the panel's frame (text ends at {:.0f})", w, textRight,
                         ihl::kInventoryTextRight));
    return true;
}

// ---- Inventory part (tick; the inventory movie is read as invtest does) ------------------------------------------
void StartTab(void* root) {
    while (g_tabPos < g_tabOrder.size()) {
        const char* type = g_tabs[g_tabOrder[g_tabPos]];
        if (fixes::appearancemenu::ShowCategory(type)) {
            g_item = 0;
            g_items = -1;
            g_tabShots = g_helpShots = 0;
            logger::Info("ItemTextTest: category '{}'", type);
            return Go(Phase::Tab);
        }
        Fail(std::string("category '") + type + "' could not be shown");
        ++g_tabPos;
    }
    (void)root;
    Go(g_skillsOn ? Phase::SkillsTab : Phase::Close);
}

void RunInventory(void* root, double now) {
    double t = now - g_t;
    switch (g_phase) {
        case Phase::InvSettle: {
            if (!fixes::appearancemenu::PageSettled()) {
                if (t > 20) {
                    Fail("the inventory page did not settle");
                    Go(Phase::Close);
                }
                return;
            }
            g_nTabs = fixes::appearancemenu::ReadCategories(g_tabs, 16);
            g_tabOrder.clear();
            for (const char* b : kBags) {
                if (!g_onlyTabs.empty()) {  // case-insensitive match of a whole comma-separated name
                    std::string want = "," + g_onlyTabs + ",", name = std::string(",") + b + ",";
                    for (auto* str : {&want, &name})
                        for (char& c : *str) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                    if (want.find(name) == std::string::npos) continue;
                }
                for (int k = 0; k < g_nTabs; ++k)
                    if (_stricmp(g_tabs[k], b) == 0) g_tabOrder.push_back(k);
            }
            logger::Info("ItemTextTest: inventory open, {} tabs, {} gear categories", g_nTabs, g_tabOrder.size());
            if (g_tabOrder.empty()) {
                Fail("no gear category tab in the inventory");
                return Go(g_skillsOn ? Phase::SkillsTab : Phase::Close);
            }
            g_tabPos = 0;
            return StartTab(root);
        }
        case Phase::Tab: {
            if (t < 0.8) return;
            int idx[64];
            g_items = fixes::appearancemenu::GridContainerIndices(idx, 64);
            logger::Info("ItemTextTest: category '{}': {} items", g_tabs[g_tabOrder[g_tabPos]], g_items);
            if (g_items <= 0) {
                ++g_tabPos;
                return StartTab(root);
            }
            g_item = 0;
            gfx::SetNumber(root, (std::string(kGrid) + ".selectedIndex").c_str(), 0);
            return Go(Phase::Item);
        }
        case Phase::Item: {
            if (t < 0.5) return;
            static bool shotPending = false;
            if (shotPending) {  // hold the shot
                if (t < 0.5 + g_hold) return;
                shotPending = false;
            } else {
                std::string where = std::format("{} #{}", g_tabs[g_tabOrder[g_tabPos]], g_item + 1);
                bool help = CheckPanel(root, where);
                std::string name = Str(root, std::string(kSel) + ".m_ItemHeader.text");
                bool shot = g_tabShots < g_shots || (help && g_helpShots < 4);
                if (help && !g_moreInfoDone) {
                    g_moreInfoDone = true;
                    Shot("inv_" + Tag(g_tabs[g_tabOrder[g_tabPos]]) + "_" + Tag(name));
                    g_sub = 0;
                    return Go(Phase::MoreInfo);
                }
                if (shot) {
                    ++g_tabShots;
                    g_helpShots += help;
                    Shot("inv_" + Tag(g_tabs[g_tabOrder[g_tabPos]]) + "_" + Tag(name));
                    shotPending = true;
                    return;
                }
            }
            if (++g_item >= g_items) {
                ++g_tabPos;
                return StartTab(root);
            }
            gfx::SetNumber(root, (std::string(kGrid) + ".selectedIndex").c_str(), g_item);
            return Go(Phase::Item);
        }
        case Phase::MoreInfo: {
            if (g_sub == 0) {  // the panel shot held: open More Info
                if (t < g_hold) return;
                gfx::SetBool(root, (std::string(kMoreInfo) + "._visible").c_str(), true);
                g_sub = 1;
                g_t = now;
                return;
            }
            if (g_sub == 1) {
                if (t < 0.4) return;
                std::string desc = Str(root, std::string(kDescText) + ".text");
                CheckField(root, "More Info description", kDescText, false, false);
                if (Visible(root, kHelp)) Fail("DS2Fix help still shown over More Info");
                std::string help = Str(root, std::string(kHelp) + ".text");
                std::string start = help.substr(0, std::min<size_t>(12, help.size()));
                if (!start.empty() && desc.find(start) == std::string::npos)
                    Fail("More Info description lacks the help text (\"" + start + "\")");
                logger::Info("ItemTextTest: More Info: {} chars, text {:.0f} px in a {:.0f} px box", desc.size(),
                             Num(root, std::string(kDescText) + "._height"),
                             Num(root, std::string(kMoreInfo) + ".m_DescriptionText.m_BaseHeight"));
                Shot("inv_moreinfo");
                g_sub = 2;
                g_t = now;
                return;
            }
            if (t < g_hold) return;
            gfx::SetBool(root, (std::string(kMoreInfo) + "._visible").c_str(), false);
            ++g_tabShots;
            if (++g_item >= g_items) {
                ++g_tabPos;
                return StartTab(root);
            }
            gfx::SetNumber(root, (std::string(kGrid) + ".selectedIndex").c_str(), g_item);
            return Go(Phase::Item);
        }
        default:
            return;
    }
}

// ---- Skills part (draw listener, on the Skills movie) -------------------------------------------------------------
void SkillsDraw(void* root) {
    double now = timing::Seconds();
    if (g_skillStep == 0) {  // list the shown nodes
        for (char side : {'L', 'R'})
            for (int r = 1; r <= 7; ++r)
                for (int c = 1; c <= 4; ++c) {
                    std::string n = std::format("_root.m_PageMC.{}{}{}", side, r, c);
                    if (Visible(root, n)) g_nodes.push_back(n);
                }
        logger::Info("ItemTextTest: skills page: {} nodes shown", g_nodes.size());
        if (g_nodes.empty()) {
            Fail("no skill node shown");
            g_skillsDone = true;
            return;
        }
        g_node = 0;
        gfx::SetBool(root, (g_nodes[0] + ".focused").c_str(), true);
        g_skillStep = 1;
        g_skillT = now;
        return;
    }
    double t = now - g_skillT;
    std::string box = kSkillBox;
    double th = Num(root, box + ".m_Text._height", 0), base = Num(root, box + ".m_BaseHeight", 0),
           y = Num(root, box + ".m_Text._y", 0);
    switch (g_skillStep) {
        case 1: {  // a node focused: check its texts
            if (t < 0.35) return;
            ++g_skillsChecked;
            std::string name = Str(root, std::string(kSkillName) + ".text");
            CheckField(root, "skill " + g_nodes[g_node] + " name", kSkillName, false, false);
            CheckField(root, "skill '" + name + "' description", box + ".m_Text", false, false);
            if (g_scrollNode.empty() && textscroll::Range(th, base) > 4) {
                g_scrollNode = name;
                logger::Info("ItemTextTest: skill '{}': text {:.0f} px in a {:.0f} px box: scrolling it", name, th, base);
                Shot("skill_" + Tag(name) + "_top");
                g_skillStep = 2;
                g_skillT = now;
                return;
            }
            break;
        }
        case 2:  // the top shot held: scroll to the end the Page Down way
            if (t < g_hold) return;
            fixes::menuscroll::TestScrollDescription(-1000);
            g_skillStep = 3;
            g_skillT = now;
            return;
        case 3: {
            if (t < 0.4) return;
            bool end = textscroll::EndVisible(y, th, base) && std::fabs(y + (th - base)) < 1.5;
            double pos = Num(root, box + ".m_Scrollbar.position", -1);
            logger::Info("ItemTextTest: skill '{}' scrolled: text y {:.1f} (end {:.1f}), scroll bar {:.1f} of {:.1f}",
                         g_scrollNode, y, -(th - base), pos, th);
            if (!end) Fail("skill description: the last line is not visible after scrolling to the end");
            else if (pos >= 0 && std::fabs(pos - th) > 2) Fail("skill description: scroll bar not at the end");
            g_scrollResult = end ? "end reached" : "end NOT reached";
            Shot("skill_" + Tag(g_scrollNode) + "_end");
            g_skillStep = 4;
            g_skillT = now;
            return;
        }
        case 4:  // drag path: top
            if (t < g_hold) return;
            fixes::menuscroll::TestDragDescription(0);
            g_skillStep = 5;
            g_skillT = now;
            return;
        case 5:
            if (t < 0.3) return;
            if (std::fabs(y) > 0.5) Fail(std::format("skill description: drag to the top left the text at y {:.1f}", y));
            fixes::menuscroll::TestDragDescription(1);
            g_skillStep = 6;
            g_skillT = now;
            return;
        case 6:
            if (t < 0.3) return;
            if (!textscroll::EndVisible(y, th, base)) Fail("skill description: drag to the end did not show the last line");
            else g_scrollResult += ", drag ok";
            fixes::menuscroll::TestDragDescription(0);
            break;
        default:
            return;
    }
    if (++g_node >= g_nodes.size() || g_node >= 40) {
        g_skillsDone = true;
        return;
    }
    gfx::SetBool(root, (g_nodes[g_node] + ".focused").c_str(), true);
    g_skillStep = 1;
    g_skillT = now;
}

bool SafeSkillsDraw(void* root) {
    __try {
        SkillsDraw(root);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void OnDraw(void* root) {
    if (g_phase != Phase::Skills || g_skillsDone) return;
    if (!g_skillsRoot) {
        std::string url = textscroll::UrlKey(Str(root, "_root._url"));  // escaped: "charactermenu%5fskills"
        if (url.find("charactermenu_skills") == std::string::npos || Num(root, std::string(kSkillBox) + ".m_BaseHeight") <= 0)
            return;
        g_skillsRoot = root;
        g_skillT = timing::Seconds();
        return;
    }
    if (root != g_skillsRoot || timing::Seconds() - g_t < 1.5) return;
    if (!SafeSkillsDraw(root)) {
        g_skillsDone = true;
        Fail("exception on the skills page");
    }
}

// Item screens other than the character menu (their panel code had the faulting clip walk).
bool OtherItemScreen(const std::string& w) {
    static const char* const kScreens[] = {"ui_merchant/", "ui_vulgrim_menu/", "ui_tome/", "ui_chronicle/",
                                           "ui_core/inventoryoverlaymenu", "ui_core/genericitempopup"};
    for (const char* k : kScreens)
        if (_strnicmp(w.c_str(), k, std::strlen(k)) == 0) return true;
    return false;
}

void Finish() {
    // Any exception caught in DS2Fix's panel code fails the run (it faulted in the game's Invoke in shops / the tome).
    if (int n = fixes::itemhelp::PanelFaults(true))
        Fail(std::format("exception in the item panel code of another screen ({}x)", n));
    if (int n = fixes::itemhelp::PanelFaults(false)) Fail(std::format("exception in the inventory panel code ({}x)", n));
    if (g_watch > 0)
        logger::Info("ItemTextTest: other item screens seen: {}", g_screenCount ? g_screens : std::string("none"));
    std::string verdict = g_panels == 0 ? "SKIP" : g_fails ? "FAIL" : "PASS";
    logger::Info("ItemTextTest: RESULT {} - {} item panels ({} with DS2Fix help), {} skills, skill scroll ({}: {}){}{}",
                 verdict, g_panels, g_helpPanels, g_skillsChecked, g_scrollNode.empty() ? "no long description" : g_scrollNode,
                 g_scrollResult, g_fails ? "; failures: " : "", g_failText);
    Go(Phase::Done);
}

void OnTick() {
    double now = timing::Seconds();
    TickHold(now);  // also after Done: the closing Esc is released
    if (g_phase == Phase::Done) return;
    double t = now - g_t;
    switch (g_phase) {
        case Phase::WaitGameplay:
            if (!g_steady.Update(fixes::gamestate::InGameplay() && input::IsGameActive(), now, 30, 2.0 + g_delay)) return;
            g_cands.clear();
            g_cand = 0;
            AddCand(fixes::keybinds::BoundKey(navprompts::kCmdChronicleMenu), "input map, command 0x10");
            AddCand(fixes::keybinds::BoundKey(navprompts::kCmdCharacterMenu), "input map, command 0x11");
            AddCand('O', "default");
            OpenMenu();
            return Go(Phase::WaitMenu);
        case Phase::WaitMenu:
            if (CharacterMenuInFront()) {
                if (t > 1.0) Go(Phase::InvTab);
                return;
            }
            if (g_holdVk || t < 1.0) return;
            if (PauseMenuInFront() && t > 1.5) return NextCand("opened the pause menu");
            if (t > 8) return NextCand((std::string("did not open it (window ") + fixes::gamestate::ActiveWindowName() + ")").c_str());
            return;
        case Phase::Reopen:  // back in gameplay after closing a menu, then the next key
            if (g_holdVk || t < 1.0) return;
            if (g_cand >= g_cands.size()) {  // every key tried: wait for the menu to be opened by hand
                if (!g_manualOpen) {
                    g_manualOpen = true;
                    g_t = now;
                    logger::Info("ItemTextTest: no key opened the Character Menu: open it by hand (3 min)");
                    return;
                }
                if (CharacterMenuInFront()) return Go(Phase::InvTab);
                if (t > 180) {
                    Fail("the Character Menu did not open with any key or by hand");
                    return Finish();
                }
                return;
            }
            if (fixes::gamestate::InGameplay() && t > 1.5) {
                OpenMenu();
                return Go(Phase::WaitMenu);
            }
            if (t > 10) {
                Fail("the game did not return to gameplay after closing a menu");
                return Finish();
            }
            return;
        case Phase::InvTab: {
            static const char* const kInv[] = {"inventory"};
            char tabs[256];
            int index = -1;
            if (fixes::itemhelp::InventoryRoot()) return Go(Phase::InvSettle);
            int r = ClickMenuTab(kInv, 1, tabs, sizeof tabs, &index);
            if (r == 1 || r == 2) {
                logger::Info("ItemTextTest: inventory tab {} (tabs: {})", r == 1 ? "clicked" : "selected", tabs);
                return Go(Phase::InvSettle);
            }
            if (r < 0 || t > 15) {
                Fail(std::string("no Inventory tab (tabs: ") + tabs + ")");
                return Go(g_skillsOn ? Phase::SkillsTab : Phase::Close);
            }
            return;
        }
        case Phase::InvSettle:
        case Phase::Tab:
        case Phase::Item:
        case Phase::MoreInfo: {
            void* root = fixes::itemhelp::InventoryRoot();
            if (!root) {
                if (g_phase == Phase::InvSettle && t < 20) return;
                Fail("the inventory closed during the check");
                return Go(g_skillsOn ? Phase::SkillsTab : Phase::Close);
            }
            return RunInventory(root, now);
        }
        case Phase::SkillsTab: {
            static const char* const kSkills[] = {"skills"};
            char tabs[256];
            int index = -1;
            int r = ClickMenuTab(kSkills, 1, tabs, sizeof tabs, &index);
            if (r == 1 || r == 2) {
                logger::Info("ItemTextTest: skills tab {}", r == 1 ? "clicked" : "selected");
                g_skillsRoot = nullptr;
                return Go(Phase::Skills);
            }
            if (r < 0 || t > 15) {
                Fail(std::string("no Skills tab (tabs: ") + tabs + ")");
                return Go(Phase::Close);
            }
            return;
        }
        case Phase::Skills:
            if (g_skillsDone) return Go(Phase::Close);
            if (t > 120) {
                Fail(g_skillsRoot ? "the skills check did not finish" : "the skills page was not found");
                return Go(Phase::Close);
            }
            return;
        case Phase::Close:
            if (fixes::gamestate::InMenu()) StartHold(VK_ESCAPE);
            if (g_watch > 0) {
                logger::Info("ItemTextTest: watching other item screens for {:.0f} s: open a shop (switch Buy / Sell, "
                             "highlight items) and the tome",
                             g_watch);
                return Go(Phase::Watch);
            }
            return Finish();
        case Phase::Watch: {
            std::string w = fixes::gamestate::ActiveWindowName();
            if (w != g_lastWindow) {
                g_lastWindow = w;
                if (OtherItemScreen(w)) {
                    ++g_screenCount;
                    if (g_screens.find(w) == std::string::npos) g_screens += (g_screens.empty() ? "" : ", ") + w;
                    logger::Info("ItemTextTest: item screen {}", w);
                    Shot("screen_" + Tag(w));
                }
            }
            if (fixes::itemhelp::PanelFaults(true) || fixes::itemhelp::PanelFaults(false) || t > g_watch) return Finish();
            return;
        }
        default:
            return;
    }
}

void ParseOptions(const char* buf) {
    auto num = [&](const char* key, double def, double lo, double hi) {
        const char* k = std::strstr(buf, key);
        if (!k) return def;
        double v = std::atof(k + std::strlen(key));
        return v < lo ? lo : v > hi ? hi : v;
    };
    g_delay = num("delay=", 0, 0, 600);
    g_hold = num("hold=", 1.5, 0.2, 10);
    g_shots = static_cast<int>(num("shots=", 2, 0, 42));
    g_skillsOn = num("skills=", 1, 0, 1) != 0;
    g_watch = num("screens=", 0, 0, 3600);
    if (const char* k = std::strstr(buf, "tabs=")) {
        k += 5;
        while (*k && *k != '\n' && *k != '\r' && *k != ' ' && *k != ';') g_onlyTabs += *k++;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_itemtexttest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    ParseOptions(buf);
    fixes::framelimiter::AddTickListener(&OnTick);
    fixes::hud::AddDrawListener(&OnDraw);
    logger::Info("ItemTextTest: probe on (delay {:.0f} s, {} shots per tab, hold {:.1f} s, skills {}, tabs {})", g_delay,
                 g_shots, g_hold, g_skillsOn ? "on" : "off", g_onlyTabs.empty() ? "all" : g_onlyTabs);
}
}  // namespace itemtexttest
