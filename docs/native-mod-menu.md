# Native "Mod Settings" menu: research and plan

Goal: the Esc pause menu (Resume / Save / Options / Key Bindings / Quit Game) gets a **Mod Settings** entry. It opens
a screen built from the game's own Scaleform UI that lists DS2Fix's settings from the registry (`src/settings.h`) and
applies changes the way the F2 menu does. The F2 ImGui menu stays as the fallback.

Status: the entry is in the pause menu (`src/menu/native.cpp`, confirmed in game: row, highlight, sounds, the other
rows, frame). Choosing it now opens the **Mod Settings page**: the game's own Options screen taken over and filled with
DS2Fix's settings (`src/menu/modpage.cpp`, section 10; not yet checked in game, `tools/modmenutest.ps1`). The title
menu has the same entry (section 7, implemented). The F2 menu stays; it also opens when the pause menu has no Options
row (test modes).

Confidence tags: **[C]** confirmed (decompiled AS, disassembly or script bytecode strings), **[L]** likely,
**[U]** unverified.

Sources: decompiled movies in `D:\dev\re\as\038_genericselection` and `041_CharacterMenu_MoveList`, the game's script
bytecode `media\scripts.obsp` (string dumps around the class definitions; offsets below), and `Darksiders2.exe`
(VAs; ImageBase 0x140000000).

---

## 1. The pause menu

**Movie: `ui_core/genericselection`** (SWF `038_genericselection`, export prefix `ui_GenericSelection`). It is a
generic list dialog, and the pause menu is just one of its users. **[C]**

- The pause menu is the script class **`PauseMenu`**, window `ui_core/pausemenu` (scripts.obsp around 0x9F567A). Its
  `realSetupPauseMenu` does `WindowManager.setOverlayWindow("ui_core/genericselection")` and then sets fields on the
  overlay. **[C]**
  - `TitleText = "$UI.Paused"`.
  - `ButtonText[idx] =` `$UI.PauseMenu.Resume`, `$UI.PauseMenu.Save` (only if `getShowSaveOption`, not in dialogue or
    a cinematic), `$UI.PauseMenu.Options`, `$UI.CombatMove.Header.Remappable` (Key Bindings; PC button platform
    only), `$UI.PauseMenu.Quit`. Each button's index is stored in `ResumeButton`, `SaveButton`, `OptionsButton`,
    `KeyBindingsButton` and `QuitButton`.
  - `DefaultButton`, then `overlay.initFlash()`.
- **The item list comes from script, not from the SWF.** The `GenericSelection` script class (scripts.obsp around
  0x9D3165, a `UIFlashControl` with `FlashFile` `genericselection`) runs `initFlash`, which invokes into the movie through
  `invoke1P0R` / `invoke2P0R`. **[C]**
  `Callback_SetTitleText(text)`, `Callback_SetButtonCount(n)`, `Callback_SetButtonText(i, text)` for each button,
  `Callback_SetDefaultButton(i)`, `Callback_ShowDialog()`. The strings are the raw `$` keys. The movie puts them into
  CLIK `ListItemRenderer` labels, and GFx's translator localizes them. **[L]** (raw keys passed: [C]; translation at
  text assignment: [L])
- **Movie → game.** `OnListClick` calls `ExternalInterface.call("A","parent","returnSelection", selectedIndex)`, on
  highlight `"onSelectionChanged"`, and on Back (CANCEL keyUp) `"returnCancel"`. **[C]**
  `GenericSelection.returnSelection` plays a sound and calls `WindowManager.dialogResult(index)`. That reaches
  `PauseMenu.setDialogResults(result)` (C++ binding name at 0x1414202B0), which compares the result with the stored
  button indices. **[C]**
- **Native dispatcher.** Every `ExternalInterface.call` goes to the game's `GFx::ExternalInterface::Callback` at
  **0x140A12FE8** (vtable 0x14140A850, slot 1). Its arguments are `(this, MovieImpl* movie, const char* method,
  const Value* args, unsigned n)`. **[C]**
  - It handles the methods `REGISTER`, `EVENT`, `A`, `B`, ….
  - `A` → 0x140A137A0. That function resolves `args[0]` (`"parent"`, `"this"` or a global script object such as
    `Sound` or `Platform`) with 0x140A1339C, looks up the script function named by `args[1]` (0x1400FC418), and
    calls it with the remaining args (0x140A1486C).
  - The movie's `AS2::MovieRoot` (the `root` that `gfx::Invoke` takes) is at `movie+0x18`.
  - DS2Fix hooks this function as `gfx::InstallExternal` / `gfx::AddExternalFilter` (patch `gfx.ExternalCall`).
- **Layout.** In `m_PageMC`, five row clips `m_Renderer1..5` (x 472 px, y 256 / 293.25 / 330.5 / 367.75 / 405, row
  text field 41 px tall) feed the `ScrollingList` `m_List` through `inspectableRendererInstanceName = "m_Renderer"`. A
  list with more items than rows scrolls. There is no scroll bar and no description field. The only other text is
  `m_TitleText` (htmlText, at y 177). **[C]** (SWF tags of `D:\dev\re\swf\038_genericselection`)
  - Depth 1: a full-screen dim shape.
  - Depth 3: the **frame**, an unnamed clip of sprite 16 holding one shape: a single 658 x 386 px rectangle filled
    with a clipped bitmap from `ui_img_PopUp_texturesheet` (external image). No 9-slice pieces. Its registration point
    is its **bottom-left corner** (shape bounds x 0..658, y -386..0).
  - `m_PageMC` frames 1-11 are an intro of the frame: zoom from scale 1.18 at (235.8, 531.95) down to scale 1.0 at
    (299, 501) **and a fade from alpha 0** (frame 1 places it with colour multiplier alpha 0/256, frames 2-9 raise it
    174, 211, …, 255, frame 10 clears it). The dim at depth 1 fades from alpha 10/256 to 102/256. Frame 11 runs
    `OnPageLoop` and stops; frames 18-22 zoom / fade it back out. So the frame finally covers
    x 299..957, y 115..501. The old note "reaches down to about y 532" was the first intro frame.
  - With five rows the last row (y 405) ends at about 442, 59 px above the frame's bottom edge. A sixth row at
    y 442.25 ends at about 480, on the frame's bottom border: the user's "Quit Game sits on the border".

## 2. The Options screen

- Pause → Options does the following. **[C]**
  - `WindowManager.clearOverlayWindow()`
  - `pushWindow("ui_core/transitionscreen")`
  - `pushWindow("ui_inventory/charactermenu_optionsfrompausemenu")`
  - `setUITransition("Inventory")`
- That window (class `CharacterMenu_OptionsFromPauseMenu` → `charactermenu_optionsbase` → `charactermenu_base`) has
  these children. **[C]**
  - A `UIFlashControl` named `optionsFlash` with `FlashFile` **`ui_inventory/CharacterMenu_Options`**.
  - `SH_NavigationBar` and `SH_CategoryHeader`.
  - The C++ `OptionsMenu` control (`mOptionsMenu`). It is a `DSFlashFocusManager` with the script methods
    `updateOptions`, `refreshOptions`, `setOption`, `commitOptions`, `resetOption` and `hasDifficultyChanged`
    (strings around 0x141427D38).
- **Correction (2026-11-29, from the decompiled movie, section 10):** the Options movie lays out and runs its rows in
  its own ActionScript and only talks to the window through ExternalInterface (`updateOptions`, `setOption`,
  `onExit`, ...). The C++ focus items below exist in the exe but the movie doesn't depend on them. The points below
  are the original reading of the script data.
- Rows are script **OptionNodes** (`ui_inventory/optionnode_*`: `game_rumble`, `audio_musicvolume`,
  `video_gamma`, …). Each node has `getValue`, `setValue`, `getDefaultValue` and **`getFocusManagerID`** (for
  example `"game_gamepadlayout"`), and reads and writes `Game.getOptions().<Field>`. **[C]**
  - The C++ focus items are `OptionsFocusItem`, `OptionsSliderFocusItem`, `OptionsToggleFocusItem` and
    `OptionsButtonFocusItem`. They use the clip members `sliderInternal`, `sliderToggle`, `button` and
    `txtDescription`, and the IDs `PanelID` / `OptionsID` (around 0x14142F0C8).
  - So each row is bound **by name/ID to a clip that is laid out in the CharacterMenu_Options SWF**. It is not a
    data provider. **[L]** (the SWF has not been dumped)
- Value changes: the focus items call `OptionsMenu.setOption(optionName, value)` and the node's `setValue`.
  `commitOptions` runs on exit and writes the options file. **[C for names, L for flow]**
- Back from Options runs `onExit` → `commitOptions` (plus an autosave if the difficulty changed) → `goback`. That
  calls `swapWindow("ui_core/transitionscreenOut")` and `setUITransition("ui_hud/hud")`, so it **returns to gameplay,
  not to the pause menu**. **[L]**
- The `Page_Options` / `ControllerSettingsMC` in `041_CharacterMenu_MoveList` is a leftover page of the move-list
  movie, not the real Options screen. **[L]**

**Conclusion.** You can't simply hand the Options page a new data provider. It is a fixed SWF layout driven by C++
focus items and script OptionNodes. Reusing it would mean creating clips at runtime in a movie we haven't seen and
bypassing `OptionsMenu`.

## 3. Approach

### (a) Entry in the pause menu (prototype, committed)

`src/menu/native.cpp`:

1. An Invoke filter records the `Callback_*` calls the game sends to any genericselection movie: title, count, texts
   and default.
2. At `Callback_ShowDialog`, if one of the texts is `$UI.PauseMenu.Quit`, it re-sends the list with "Mod Settings"
   **inserted before Quit**: `SetButtonCount(n+1)`, all texts, and the remapped default. Then it lets `ShowDialog`
   through.
3. Later `SetButtonText` / `SetDefaultButton` calls to that movie are remapped (index ≥ ours → +1).
4. An ExternalInterface filter on that movie handles `returnSelection` / `onSelectionChanged` / `returnCancel`:
   - Our index, chosen: the selection is dropped, the row is selected again (see below) and the F2 menu opens on top
     of the pause menu (`menu::Open()`, picked up at the next Present). A highlight is reported as Quit, so the
     cursor sound plays.
   - Higher indices are decremented in place.
   - `returnCancel` is dropped while the F2 menu is open or input is still held blocked after it closed.
   - The game never sees the extra row.
   - Why the row looked stuck in the first in-game test: the CLIK row goes to its "release" state when clicked
     (`Button.handleRelease` sets `release` before dispatching `click`) and the movie relies on the dialog closing
     after a choice. With the choice swallowed nothing changed it back. DS2Fix now calls
     `Callback_SetDefaultButton(-1)` and then `Callback_SetDefaultButton(ours)`; the change events from that are
     dropped so the game doesn't play cursor sounds.
   - The F2 menu now also closes with Esc and with B on a controller. After an Esc / B close the game's input stays
     blocked until the key / button is up, and the Esc release is hidden from the game, so the pause menu doesn't take
     it as Back (the movie acts on CANCEL **keyUp**, the pause script on Start button-up).
5. Rows: if the list has fewer row clips than items, DS2Fix duplicates the last clip one row lower
   (`m_Renderer5.duplicateMovieClip("m_Renderer6", …)`, sets `_y`), registers it with
   `m_List.setUpRenderer(clip)` and `m_List.renderers.push(clip)`, and redraws (`invalidate` / `validateNow`). If
   that fails, the list scrolls instead. The log says which.
6. Frame: with more than five rows the frame clip is made **taller only**: x scale 1 (vanilla width and x), the top
   edge stays at y 115 and the bottom edge moves down. The gap from the end of the last row to the frame's visible
   bottom edge equals the gap above the first row: the title text field ends at y 225 and Resume starts at 256, so
   31 px, plus about 11 px for the art's bottom border inside the bitmap (estimated from the screenshot of the
   previous version). For six rows: last row ends at 479.5, frame y 115..521.5, y scale 1.053, x 299..957 (vanilla
   115..501). History: the first version scaled evenly (1.117, wider frame) with the vanilla 58.75 px margin plus
   8 px, which left a band of about 1.5 rows under Quit Game ("too much padding"). The clip is found with
   `m_PageMC.getInstanceAtDepth(-16381)` (timeline depth 3), checked by its aspect
   ratio, kept in `m_PageMC.ds2fixFrame` and addressed by its instance name. Setting `_xscale` / `_yscale` / `_x` /
   `_y` from script detaches it from the timeline in GFx (as in Flash): no more timeline moves, **colour included**.
   ShowDialog arrives on frame 1, where the frame is at alpha 0, so the first version (scale values were right: the
   log said 431 px tall) left an invisible frame: user report "the frame is completely gone". DS2Fix now also sets
   `_alpha = 100` and `_visible = true`, so the frame shows at its final size and opacity at once, without the short
   fade / zoom, while the dim still fades in. The log line includes the alpha read back.
   Alternatives looked at: scaling `m_PageMC` (which holds the frame) and counter-scaling the rows and title would
   keep the timeline animation, but the CLIK rows reset `_width = __width` in `Button.draw()` and their text
   `Constraints` follow the clip scale, so the rows would drift. Waiting for the intro to end needs a per-frame call
   into the movie, but nothing tells DS2Fix when the dialog movie is destroyed (pad Start resumes through script),
   so a tick could touch a freed movie. Only the even scale keeps the art undistorted: the frame
   is one bitmap rectangle, so its bottom piece can't be moved on its own; a y scale around 1.05 doesn't visibly
   stretch the border. (A split with two masked copies would work only if the art's middle band is plain, which
   can't be checked without the texture.) If the gap still looks off, `kBottomBorder` in `native.cpp` is the one
   number to tune. Log line: `Native menu: pause menu frame x …, y … (W x H px, scale x 1.000 y S), last row ends at
   E, gap to the frame edge G (title gap 31 + border 11), alpha A, visible V, R rows`.

Detection uses the Quit key. That list is the only genericselection list with it (the Save/Load chooser uses
`$UI.LoadSave.*`). If the game ever passed already-translated text, nothing would be added, so it fails safe.

7. Fallback (2026-12-02, user: "Mod Settings and Photo mode are randomly gone"): if a genericselection list has rows
   but no `ShowDialog` reached the filter by its 10th draw, `SelectionDraw` reads the game's texts back from the
   movie (`g_ButtonDataProvider.join`, else `g_ButtonDataProvider.<i>`) and its default from `m_List.selectedIndex`;
   for the pause list it adds the rows there as at ShowDialog (without Restart: the game's Quit confirmation may not be
   retitled then) and calls `Callback_ShowDialog` again. Log: `pause list
   shown without the game's ShowDialog reaching DS2Fix` and `list rows drawn at a draw without ShowDialog, pause rows
   added there`. The cause that day: ItemHelp's clip walk faulted inside one of DS2Fix's own `Invoke` calls in the
   merchant's sell list (exe+0xC5A17E, inside Invoke 0x140B9F088), its draw guard took the fault, and the
   "own call" flag that hides DS2Fix's calls from the filters stayed set, so for the rest of the session no
   Invoke filter saw the game's calls. `gfx::CallInvoke` now restores that flag in a `__finally`. The pause probe
   (`src/pausetest.h`) checks both: openings 6 (a simulated, caught fault) and 7 (filters off, fallback rows).

### (b) The settings screen: reuse the same dialog in place (recommended)

When Mod Settings is chosen, DS2Fix repopulates **the same genericselection movie** instead of opening a new window.
The script still thinks the pause dialog is up, so the game's menu stack doesn't change.

- **Level 1, groups:** title "Mod Settings", one row per `settings::Groups()` (World Map, Field of View, Controls, HUD,
  HUD Layout, Display, Startup, Stability, Menu).
- **Level 2, a group's settings:** one row per setting, `"<label>: <value>"`. The value comes from the `format`, the
  choice text, the key name, or On/Off. Restart-only settings get a trailing `*` and a note in the title. The list
  scrolls past 7 rows, so HUD Layout (18) scrolls. menuscroll already turns the wheel and right stick into Up/Down.
- **Editing:**
  - Accept or click: Bool toggles, Choice steps forward, Key shows "Press a key… (Esc cancels)" in the title and
    captures the next key through `input::AddKeyFilter`. Float/Int step up by one step and wrap.
  - Left/Right (arrow keys, A/D, D-pad, left stick X; read by DS2Fix on the game tick while the page is shown) step
    the highlighted row down or up. The highlighted row is read from `_root.m_PageMC.m_List.selectedIndex`.
  - Float/Int step: derived from `format` (`%.0f` → 1, `%.2f` → 0.05), or a new optional `step` field in `Setting`.
  - Hold to repeat.
- After each change the row text is re-sent with `Callback_SetButtonText(i, text)`. The list keeps its selection.
- **Help text:** the movie has no description field. The title (htmlText) can show the highlighted setting's help
  under the heading in a smaller `<font size>` **[U, layout to check]**. Otherwise leave it out and keep F2 for
  details.

Why not the Options page: see section 2. Why not a new SWF: the game loads movies from `media.upak` through its own
loader. Whether a loose file can be loaded is unknown **[U]**, and it would be a big extra piece.

### (c) Applying changes and going back

- Move the F2 menu's value code (`LoadValues` / `Commit` / `ResetToDefault` in `src/menu/menu.cpp`) into the
  registry, for example `settings::Read(const Setting&) -> Value` and `settings::Write(const Setting&, const Value&)`
  (ini write + `apply()`). The native page and F2 then share it, and F2 reloads values when it opens.
- Back:
  - DS2Fix drops `returnCancel` from our pages: level 2 goes to level 1, and level 1 goes back to the pause list. It
    re-sends the recorded game texts plus our entry and selects Mod Settings.
  - On the pause list, `returnCancel` passes through as usual (resume).
- State is cleared on every `Callback_SetButtonCount` from the game and **whenever the game is not paused**
  (`framelimiter::Paused()`). The pause menu can close without telling us (controller Start → `PauseMenu.onButtonUp`
  → `resumeGame`), and the tick code must never Invoke into a movie that is gone.

## 4. Risks

- **Index remapping**
  - Danger: a wrong mapping would trigger the wrong pause action, such as Quit instead of Save.
  - Mitigation: the mapping is only active for the exact movie root where the entry was inserted, and it resets when
    the game rebuilds the list (after Save, `realSetupPauseMenu` runs again on a timer).
  - Test: each button once.
- **Controller navigation**
  - Same CLIK list, so Up/Down/Accept/Back work natively.
  - A duplicated row clip might not take mouse hover or click if CLIK's init differs for duplicated clips **[U]**.
  - Left/Right are not seen by the movie (genericselection ignores them), so DS2Fix must read them itself.
- **Esc / Start**
  - The script resumes the game on pad Start. If Esc also maps to Start for the window, Esc on our pages closes the
    whole pause menu instead of going back **[U]**.
  - Acceptable, but test it. Back (B / Backspace?) is the movie's CANCEL.
- **Localization**
  - Game rows are `$Loc.Keys` (translated by GFx).
  - Our plain text has no `$`, so it is shown as is. Every language gets English labels.
  - Keep labels ASCII: the dialog's font (gfxfontlib import) may not have every glyph **[L]**.
  - Never start a label with `$`.
- **Text width**
  - The row text field is about 340 px wide (`DefineEditText` 6789 twips).
  - Long "label: value" strings may be cut off. Check, and shorten labels or add a short-label field.
- **Save/Quit flow**
  - The game's own flow is untouched as long as remapping is right.
  - Mod Settings never calls game script functions.
- **Other genericselection users** (Save/Load chooser, …): untouched (no Quit key).
- **ExternalInterface hook:** every movie call passes through one more function, which costs nothing measurable.

## 5. Implementation plan

1. **Done (prototype):**
   - `gfx` additions: `InstallExternal`, `AddExternalFilter`, `SetNumber`, `GetString`/`SetString` (same as the
     keybinds branch), `GetValue`/`ReleaseValue`, `Value::Num`.
   - Patch spec `gfx.ExternalCall`.
   - `menu::native` adds the entry, remaps indices and logs the selection.
2. User test of step 1 (see below). Check the log lines `Native menu: dialog '…': [...]`, `added 1 pause menu
   row(s), list has 6 rows`, `added 'Mod Settings' …`, `'Mod Settings' selected`.
3. Registry value API: `settings::Read/Write/Format(value text)/Step`, and switch F2 to it. Unit tests for the
   formatting and stepping.
4. Page state machine in `menu::native`: `Pause → Groups → Group(i)`, `Show(page)` (title, count, texts, default
   row), and `returnSelection` / `returnCancel` handling per page. Clear state when not paused.
5. Left/Right and key capture: a tick listener (`framelimiter::AddTickListener`) plus `input::AddKeyFilter` /
   XInput state, only while our page is shown and the game is paused.
6. Polish:
   - Restart note in the title.
   - Help text in the title if it fits.
   - Sounds through the movie's own `_root.PlaySound(true, "UI_item_cursor_move")`.
   - Selecting Mod Settings plays the select sound (the movie already does).
7. Optional, later: a real checkbox/slider look. Dump `ui_inventory/CharacterMenu_Options`, see whether its row
   clips are exported symbols that can be attached into a movie and driven directly, and decide.

## 6. Open questions

- Does GFx translate `$` keys at label assignment, or does the script binding translate before invoking? The
  prototype's log shows the raw strings it receives, which settles it.
- Does `duplicateMovieClip` produce a working CLIK row (hover, click, focus highlight)?
- Does Esc go to the movie as CANCEL only, or also close the pause menu through the script?
- Is the genericselection movie instance reused between pause openings? It doesn't matter for correctness: the row
  check counts existing `m_RendererN`.
- Movie still to dump (only for step 7): **`ui_inventory/CharacterMenu_Options`**. Use the research build
  (`research::swfdump` on branch `research/map`), create `DS2Fix_dumpswf` in the game folder, then open Esc →
  Options in game. The dump goes to the usual SWF dump folder.

## 7. Title menu entry (implemented, see `src/menu/native.cpp`; the plan below differs in two points)

As built: the row's item is an empty movie clip made with `_root.createEmptyMovieClip` (an object with `label` and
`action` members is all the list and the click handler need; no `Object()` call), inserted with
`g_MainMenuDataProvider.pop` / `push` before Exit to Desktop. Choosing it doesn't open the F2 menu: DS2Fix keeps
`handleMenuAction "ds2fix_settings"` from the game and calls `handleMenuAction "options"` itself (`gfx::CallGame`), so
the game opens its Options screen, which becomes the Mod Settings page (section 10).

Goal: a **Mod Settings** row in the title menu (Continue / Options / Credits / Additional Campaigns / Exit to
Desktop).

- **Movie:** `ui_dlc/DLC_MainMenu` (dump `D:\dev\re\swf\022_DLC_MainMenu`, AS in
  `D:\dev\re\as\022_DLC_MainMenu`). It is the `FlashMenu` child of window `ui_dlc/dlc_mainmenu` (scripts.obsp
  around 0xDDD72D). There is an older `ui_shell/mainmenu` window with `ui_shell/MainMenu` (around 0xA3576F) with
  the same script methods; the Deathinitive Edition shows the DLC one ("Additional Campaigns"), but which one runs
  should be confirmed from the log (see below). **[C]** for both windows, **[L]** for which one is used.
  `001_startmenu` is only the "Press Start" screen.
- **How the rows are built: in ActionScript, not by the game.** `OnPageStart` (root frame 2) pushes
  `{label, action}` objects into `g_MainMenuDataProvider`: `$UI.MainMenu.ContinueGame` / `ContinueGamePlus`
  (`continuegame` / `continuegameplus`, picked by `A parent getGameClassification`), `$UI.MainMenu.Options`
  (`options`), `$UI.MainMenu.Credits` (`credits`), `$UI.MainMenu.DLC` (`campaignmenu`, only when one of the three
  campaigns is unlocked, `A Game isDLCUnlocked`), `$UI.MainMenu.ExitToDesktop` (`exitdesktop`, `A Platform isPC`).
  It assigns it to `m_PageMC.m_MainMenu.m_Menu.m_List.dataProvider` and hides unused row clips. **[C]**
  So unlike the pause menu there is no `Callback_SetButton*` traffic from the game to rewrite.
- **Click → game:** `OnMenuListItemClick` reads `selectedItem.action` and calls
  `ExternalInterface.call("A","parent","handleMenuAction", action)` (except `campaignmenu`, which switches to the
  sub-list in the movie). The window script's `handleMenuAction` maps the strings to `continueGame`,
  `displayOptions`, `displayCredits`, `showExitConfirm`, …. Esc (keyUp, `DSConst.KEYBOARD_ESCAPE`) on the main list
  calls `onReturnToStart`. **[C]**
- **Layout:** `m_PageMC.m_MainMenu` (sprite 22, at (318, 509), slides in on its `show` label) → `m_Menu`
  (sprite 21) with **five** row clips `m_Item1..5` (x -201, y -109 / -67 / -25 / 17 / 59, 42 px apart) and the
  `ScrollingList` `m_List`. Five rows are exactly what a PC player with campaigns unlocked already has, so a sixth
  row needs a duplicated row clip (the same `duplicateMovieClip` + `setUpRenderer` + `renderers.push` trick as the
  pause menu, here at y 101) or the list scrolls. There is no frame behind this list, so no frame to resize; check
  that y 101 + 509 = 610 doesn't collide with the ticker (`m_TickerMC` at y 627.5) or the navigation bar movie.
  **[C]** positions, **[U]** visual fit.
- **Hook point (plan):**
  1. ExternalInterface filter: the first `A parent getDLCStatus` call comes from `OnPageLoop`, after `OnPageStart`
     has filled the list, on the movie's own root. Use that (or `A Platform isPC`, the last call in `OnPageStart`,
     but then the data provider isn't assigned yet) to recognise the movie: check that
     `_root.m_PageMC.m_MainMenu.m_Menu.m_List` exists.
  2. Insert the row: the list items are objects and the click handler reads `.action`, so a plain string row would
     show but do nothing. Build an object without a CreateObject binding: `gfx::InvokeResult(root, "Object", …)`
     (AS2 `Object()` called as a function returns a new object) **[U]**, store it with `gfx::SetValue` at
     `_root.ds2fixItem`, set `.label = "Mod Settings"` and `.action = "ds2fix_settings"` with `SetString`, then
     `_root.g_MainMenuDataProvider.splice(idx, 0, _root.ds2fixItem)` (passing the value back as an argument) and
     re-assign `m_List.dataProvider` / `invalidateData`. Put it before Exit to Desktop. Make the row clip visible.
  3. Same filter: `A parent handleMenuAction "ds2fix_settings"` → drop it, open the F2 menu (`menu::Open()`), and
     re-select the row as in the pause menu. All other actions pass unchanged; the indices don't matter here because
     the game gets action strings, not indices (simpler than the pause menu).
  4. Esc in the F2 menu is already hidden from the game, so it won't trigger `onReturnToStart`.
- **Risks:** `Object` as a callable path through `Invoke` is untested; fallback is a small CreateObject binding
  (GFx `Movie::CreateObject`, needs the vtable slot). The data provider is rebuilt each time the menu page starts,
  so insertion has to run every time (the `getDLCStatus` call does). The window is also reached from "Quit to main
  menu" (fresh movie, same path).

## 8. What to test

1. In game, press Esc. The list reads Resume / Save / Options / Key Bindings / **Mod Settings** / Quit Game. All six
   rows are inside the **visible** black frame, which has the vanilla width and is only a little taller; the empty
   space under Quit Game looks about the same as the space between the "Paused" title and Resume, and the border
   doesn't look stretched. It no longer fades / zooms in when the menu opens (it just
   appears; the dark backdrop still fades).
2. Move over every row with the keyboard (W/S, arrows), the mouse (hover and wheel) and a controller. Each row
   highlights and plays the cursor sound.
3. Choose Mod Settings with Enter, with a mouse click and with A. The DS2Fix settings window opens over the pause
   menu. Change something, then close it with **Esc**: you are back in the pause menu with Mod Settings highlighted
   normally (not stuck), and the pause menu stays open. Repeat closing with F2, with the window's X, and with B on a
   controller. Then press Esc once more in the pause menu: it resumes the game as usual.
4. Choose each game entry once: Resume, Save (the menu comes back with the entry and the large frame), Options and
   Back, Key Bindings and Back, Quit Game → Cancel. Do Quit → Confirm last.
5. Pause during an NPC conversation (fewer entries, five rows): the frame is the vanilla size.
6. Press F2 during gameplay and close it with Esc: the pause menu must not open.
7. Send `DS2Fix.log`: lines starting with `Native menu:` (including `pause menu frame …`) and `Menu:`.

## 9. Research: a native page like the game's Options screen

Wanted: Mod Settings opens a page that looks like Options: header "Options", sub-header ("Game Options"), a row of
tab icons (controller / crosshair / sound / monitor), rows with a checkbox on the right (Invert Y Axis, Vibration),
sliders (Aim Sensitivity), a choice slider (Difficulty "Normal"), bottom navigation "Space Toggle / Esc Back".
DS2Fix tabs would be `settings::Groups()` (Graphics, Controls, Interface, General, Cheats) and the headings inside a
tab `settings::SectionOf(group)`.

### 9.1 The Options screen as the game builds it

- **Window / movie.** Pause → Options pushes window `ui_inventory/charactermenu_optionsfrompausemenu`; from the
  character menu tabs it is `ui_inventory/CharacterMenu_Options` (`SelectCategory "options"` → `swapWindow`). Both
  derive from **`ui_inventory/charactermenu_optionsbase`** (scripts.obsp around 0x5143D4 and 0x51A5C6). Children:
  `UIFlashControl` `Menu_BG`; **`UIFlashControl` `optionsFlash` with `FlashFile ui_inventory/CharacterMenu_Options`**;
  `ui_core/SH_NavigationBar` (`NavigationBar`); and **`optionsmenubase`**, an instance of the C++ control
  **`OptionsMenu`** (`mOptionsMenu`). **[C]**
- **Rows come from script nodes, bound to the movie by ID.** `ui_inventory/optionsmenubase` has an `OptionNodes`
  list: `optionnode_game_rumble, _inverty, _invertx, _damageindicators, _cameraautocenter, _aimsensitivity,
  _autocollect, _playertracker, _ticker, _tutorials, _hints, _difficulty, optionnode_ui_subtitles, _maprotate,
  _tutorials, optionnode_audio_musicvolume, _sfxvolume, _voicevolume, _dynamicrange, optionnode_video_vsync, _gamma,
  _resolution, _shadowmap, _ssao, _aa`. Each node (`ui_inventory/optionnode_base`) has a `Name` (`"invertX"`,
  `"aimSensitivity"`, `"rumble"`, …), a label and `getValue` / `setValue` / `getDefaultValue`, which read and write
  `Game.getOptions().<Field>` (`InvertX`, `AimSpeedX`/`Y`, `Rumble`, `Gamma` through `getSliderValueRamped`, …).
  **[C]**
- **The movie side.** `OptionsMenu` is a `DSFlashFocusManager`. The exe registers a native AS function
  **`addFocusItem`** next to the AS class name **`com.darksiders.focusmgmt.FocusItem`** (strings at 0x141674CE8):
  clips of that class in the movie register themselves with the C++ focus manager. Options clips carry the members
  **`PanelID`** (which tab page) and **`OptionsID`** (which node), and the C++ side makes an
  **`OptionsToggleFocusItem`** (child clip `sliderToggle`), **`OptionsSliderFocusItem`** (`sliderInternal`) or
  **`OptionsButtonFocusItem`** (`button`), plus `txtDescription` for the help line (strings at 0x14142E2C8).
  **[C]** for the names, **[L]** for the wiring.
  So **the rows, checkboxes, sliders and tab pages are laid out in the SWF**, one clip per game option, and the C++
  focus manager finds them by ID. There is no data provider and no "add row" call.
- **Values back to the game.** Focus items change the value in C++ and call the node's `setValue`; the window script
  gets `updateOptions(optionName, value)` / `setOption`, plays `UI_options_value_confirm` / `UI_options_value_remove`,
  and `commitOptions` writes the options on exit (`commitOptionsOnDeInit`). The window script also invokes into the
  movie: `forceUpdate`, `revertDifficultySlider`, `setDifficultyConfirmationVisible(bool)`. Navigation bar buttons
  are set with `SetNavigationButton(name, label)` (`$UI.Nav.Accept`, `$UI.Nav.Back`, `$UI.Nav.ScrollDescription`).
  **[C]** names, **[L]** order.
- **Tabs / header.** The category header (`SH_CategoryHeader`, dumped as `044_SH_CategoryHeader`) and the tab icons
  are separate movies / clips; tab switching is a `DSCategoryFocusManager` (`catbuttons`, `tablockClips`, `pages`).
  **[L]**

**Dump needed:** `ui_inventory/CharacterMenu_Options` (not in `D:\dev\re\swf`). Use the research build
(`research::swfdump`, branch `research/map`): create `DS2Fix_dumpswf` in the game folder, open Esc → Options in game,
take the dump from the SWF dump folder, decompile it like the others. Without it, the clip names, row layout, how many
rows a page holds, whether rows are exported symbols (attachable) and the tab-icon frames are unknown.

### 9.2 Reusing it for DS2Fix

The Options movie is the wrong shape for a generated list: every row is a hand-placed clip bound to one of the
game's option nodes. Three ways, best first:

1. **Reuse the Key Bindings movie instead (recommended to try first).** `ui_inventory/CharacterMenu_MoveList` (already
   dumped: `041_CharacterMenu_MoveList`) is what Esc → Key Bindings shows. It has the same look family (header,
   category text, row list, scroll bar, navigation bar) and is **data-provider driven over ExternalInterface**:
   - `OnPageStart` asks `A parent getMoveListCategories ("this", "CallbackMoveListCategories")`; the game answers
     by invoking `CallbackMoveListCategories(dataProvider)`. The page has five header tab clips `m_Header1..5`
     (x 134 … 362, y 200) with left / right sub-category arrows (`m_SubCatLeftClip` / `m_SubCatRightClip`) and
     `m_CategoryText`. Five tabs = DS2Fix's five groups.
   - Choosing a tab asks `A parent getMoveList ("this", "CallbackMoveList", index)` → `CallbackMoveList(dp)` fills
     the `ScrollingList` `m_List` (six visible rows `m_Item1..6`, 53 px apart, with `m_Scrollbar`). Each row
     (`MoveListItemRenderer`) has a name field (`m_MoveNameText`, 388 px) and a value field (`m_MoveText`, 626 px).
   - Accept on a row asks `requestKeyRemapping ("this", "CallbackKeyRemapResponse", index)`; Esc / Back calls
     `A parent onExit`.
   Plan: open it (as the pause menu's Key Bindings does: `clearOverlayWindow`, `pushWindow` of the key-binding
   window) with a DS2Fix flag set, then in the ExternalInterface filter answer those calls ourselves for that
   movie: drop the game's call and `Invoke` the named callback with our data. Categories = `Groups()`; rows =
   settings of the tab with `SectionOf` headings as non-selectable label rows; value text = "On"/"Off", the choice,
   the number with `format`, the key name. Accept toggles / steps (Left/Right read by DS2Fix like in plan (b)),
   then re-send that row. Needs: creating AS objects / arrays for the data providers (`Object()` / `Array()` called
   through `gfx::InvokeResult`, members set with `SetValue` / `SetString`, **[U]**, else a CreateObject binding),
   and making sure the real key-binding script never runs on our page (the C++ / script side of the window would
   still be alive: check what `onExit` and the window's own `onInit` do, and avoid `resetKeyBindings`). The icons
   in `m_Header1..5` are the key-binding category icons; replacing them needs the clip's frames (check the dump).
   No checkbox / slider look: values are text. **[L]**
2. **Options movie with DS2Fix-driven focus items.** After the dump: if the row clips (toggle row, slider row) are
   exported symbols, `attachMovie` them into a page clip at runtime, give them `PanelID` / `OptionsID` values that
   no game node uses, and drive them from DS2Fix instead of `OptionsMenu`: the C++ focus manager would ignore or
   mis-handle unknown IDs **[U]**, so DS2Fix would have to answer the focus items itself (hook
   `OptionsMenu.setOption` / `updateOptions` for our IDs). This gives the real checkbox and slider look, but needs
   RE of `DSFlashFocusManager` / `addFocusItem` and the dump. High effort, highest fidelity.
3. **Plan (b) above**: reuse the genericselection dialog in place (list of groups, then "label: value" rows). Lowest
   effort, plainest look.

Mapping (any option): tab = `TabOf(group)` in `Groups()` order; inside a tab, a heading row whenever
`SectionOf(group)` changes (the F2 menu does the same); Bool → checkbox / "On"/"Off"; Choice → choice slider /
value text, Left/Right step; Float/Int → slider / number with `format`, step from the format or a new `step` field;
Key → "press a key" capture like the F2 menu; Action → button row; restart-only settings marked "(restart)". Values go
through the same read / write code as the F2 menu (move `LoadValues` / `Commit` into the registry first, plan (c)).
Navigation bar: "Enter Toggle / Esc Back" through the page's own nav bar (`SetNavigationButton`).

## 10. The Mod Settings page (implemented, `src/menu/modpage.cpp`)

Dumps: `D:\dev\re\swf2\CharacterMenu_Options.swf` (AS: `D:\dev\re\as2\CharacterMenu_Options`) and
`SH_CLIK_Library.swf` (AS: `D:\dev\re\as2\SH_CLIK_Library`). Tag layout from `ffdec-cli -swf2xml`.

### 10.1 The Options movie **[C]**

- `m_PageMC` (sprite 82 `Page_Options`, at 0, 0 on a 1280 x 720 stage): `OnPageStart` on frame 1, `OnPageLoop` on 7.
  Children: the header clip (depth 5, sprite 54: `mc_menuHeader1BG` + the text "$UI.Character.Header.Options"), panes
  `m_OptionPane1..4` (Game sprite 69 at (320, 419), UI 67, Audio 66, Video 65), tab icons `m_OptionPaneSelector1..4`
  (`Button_Game`, `Button_UI`, `Button_Audio`, `Button_Video`, exported, at x 161 / 216 / 271 / 326, y 189),
  `m_LeftCategoryButton` / `m_RightCategoryButton` (112 / 390, hidden on PC), `m_LegalText`.
- Rows are imported from `SH_CLIK_Library`: **`ClickableSubHeader`** (class `com.darksiders.components.ClickableSubHeader`
  extends `gfx.controls.Button`: `text`, `enableToggle`, `toggled`, dispatches `toggle` on click; row art 314 x 48,
  label field 17..265 px, checkbox `m_Toggle` at x 271), **`SliderSubHeader`** (extends Button: `text`, `sliderMin`,
  `sliderMax`, `sliderValue`, `sliderInterval`, `CustomSliderText(row)` for the value text, else "v / max";
  dispatches `change`; label above a `gfx.controls.Slider` `m_Slider`), and **`Header`** (`gfx.controls.Label`, the
  pane title, 24 px). In the Game pane: title at y -259, toggles 39 px apart from -160, sliders about 62-64 px.
- `OnPageStart`: fills `g_OptionLookup` from the Game / UI / Audio rows, calls `A parent querySupportPCOptions` (the
  game answers `CallbackSupportPCOptions(bool)`), then (PC) the Video rows and `queryGraphicsSettings`, `updateOptions`
  (`CallbackUpdateOptions(obj)` sets every row by its option name), listeners (`onToggleOptionChange` /
  `onSliderOptionChange` → `A parent setOption (optionName, value)`), counts `m_OptionPaneSelector<n>` into
  `g_LastCategory` with click listeners, `changeCategory(1)` (shows `m_OptionPane<n>`, `displayFocus` on its icon,
  focuses `defaultSelections["m_OptionPane" + n]`), and adds `focusIn` → `onFocusIn` to everything in `g_OptionLookup`
  (`onFocusIn` → `updateNavItem` → `A parent updateNavigationButton accept/cancel/context1`).
- `handleInput`: Esc keyUp / CANCEL / START → `A parent onExit`; L2 / R2 → previous / next tab; the rest goes to the
  focused row (left / right to sliders), then CLIK's `FocusHandler` moves the focus with `Selection.findFocus`.
- From the pause menu the window is `charactermenu_optionsfrompausemenu`, from the title menu
  `charactermenu_optionsonly`; both use the same movie and the same calls.

### 10.2 The takeover

- Request: the pause menu's Mod Settings row reaches the game as its Options row; the title menu row as
  `handleMenuAction "options"`. `modpage::Request` arms the page for 20 s.
- At `querySupportPCOptions` (mid `OnPageStart`, every name lookup of the game rows already done) DS2Fix:
  copies the Game pane once per tab (`duplicateMovieClip`, depth 300+), renames the game's panes `ds2fixGamePane<n>`
  (hidden) and the copies `m_OptionPane<n>`; hides the copy's own rows; duplicates its `m_Rumble` (checkbox) and
  `m_AimSensitivity` (slider) rows and its Header (section headings) inside the copy; sets the rows up (text, toggle /
  slider values, `optionName` `ds2fix_<index>`, `g_OptionLookup` and `g_ToggleOptions` entries, the movie's own
  listeners, `defaultSelections`); renames / copies the tab icons; sets the header text to "Mod Settings"; and drops
  the query, so the movie takes its console branch (no PC video rows, whose default selection `m_Vsync` the copies
  don't have). The rest of `OnPageStart` wires the tabs and focus listeners for us.
- Slider value text: the row's `_label` holds DS2Fix's text and `CustomSliderText` is set to the row's inherited
  `Button.__get__label` (returns `this._label`), so every redraw of the row shows it. Sliders run over whole steps
  (`settings::StepIndex`, `m_Slider.snapping = true`).
- Long labels: the rows' CLIK `Constraints` would reset the text field at each redraw, so `disableConstraints` is set
  and `constraints` nulled; the label is then scaled down (to 60 % at most) to fit 250 px (checkbox rows) / 400 px
  (sliders).
- Scrolling: rows outside the pane area (y -195..214 in the pane) are hidden, except the next focusable row above and
  below, kept visible at alpha 0 for `Selection.findFocus`; at every `updateNavigationButton accept` (each focus
  change) the focused row is scrolled into the area. A change on a row that was such a stand-in within 0.6 s of
  getting the focus (a mouse click on the empty space below the list) is undone.
- `setOption ds2fix_<i>`: kept from the game, `settings::Write` (ini + apply), log line
  `Mod Settings: '<label>' = <value> (DS2Fix.ini [section] key = <ini text>)`. Key rows capture the next key on the
  frame tick (input blocked, Esc / pad B cancel, blocked until the key is released). Action rows run their action.
  Disabled settings (`Setting::enabled`) get `disabled = true` and are refreshed after every change.
- `onExit` passes to the game (it commits its own, unchanged, options and goes back). In game (session 4) Back from
  the page opened from the pause menu returns to the **pause menu**, not to gameplay (section 2's [L] guess was
  wrong); from the title menu to the title menu.

### 10.4 After the first in-game run (session 4)

- Rows: the label text field is a different instance in each button state (`RemoveObject` / `PlaceObject` of depth 7
  / 14 per state, fixed widths 248 px / 275 px), so labels can't be widened or scaled (the shrink-to-fit only hit the
  "up" instance: mixed font sizes). The page uses `settings::PageText` (a `shortLabel` where `label` is too long,
  " *" for restart settings with the legend in the tab title), checked by a unit test against 22 / 24 characters.
- Slider values: `sliderTextField` has text colour alpha 0 in the library (invisible by design; the game shows its
  difficulty / resolution values in separate fields), so the value goes into the label: "Draw distance: 1.00".
- The pane title kept "Game Options" with the `text` property alone; it is now also written to `_text` and the field.
- The list starts at y -160 in the pane (the game's first row), below the tab icons; it ends at +190.
- Sections are listed in the order they first appear in the tab (Graphics had Detail twice).
- `config::Set*` keep the ini's "Key = value ; comment" formatting (WritePrivateProfileString wrote "Key =value").

### 10.5 After session 5

- `Format` printed "%d" formats (Inventory slots) from a double: 0. Integer conversions are now printed rounded
  ("%d" -> "%.0f"); a unit test checks every number setting shows its default.
- The pane copy's Header is re-created with the copy and its `on(construct)` (`textID = $UI.Options.Game.Header`)
  runs after DS2Fix set the text, so it kept "Game Options". The tab title is now a `duplicateMovieClip` copy of it
  (copies don't re-run `on(construct)`, which is why the section headings always worked); the original is hidden.
- Row spacing from the rows' visible boxes (checkbox -1..30, slider -5..40, heading 0..30 relative to the clip, from
  the screenshots) with one gap (10 px) between boxes; equal clip steps left a checkbox row 4 px above a slider row.
- **Esc didn't pause after a round trip** (pause menu, page, Back to the pause menu, Esc to gameplay, Esc: nothing).
  The game's own Back from `charactermenu_optionsfrompausemenu` is `swapWindow("ui_core/transitionscreenOut")` +
  `setUITransition("ui_hud/hud")` (scripts.obsp ~0x52D3xx), while the pause menu window that pushed the Options
  window is still on the stack: the log shows the frame limiter going "paused -> gameplay" at the moment the pause
  menu comes back, the pause menu then as the *overlay* window, and "gameplay -> paused" again. DS2Fix holds nothing
  after `onExit` (cleared there; "Mod Settings: page closed (...)" and "3 s after closing" log lines show input
  block, F2 menu, page movie, pending request). Whether the game itself does the same after its own Options is
  checked by `modmenutest.ps1 -Attach -Vanilla` (same round trip through the game's Options, flag "raw"); the pause
  section now also presses Esc once more in gameplay and fails if the pause menu doesn't open.

### 10.3 Open points **[U]**

- Whether `duplicateMovieClip` copies run their CLIK `onLoad` (checkbox click handler, slider setup): checked 0.5 s
  after the build, `onLoad` called for any that didn't (log `Mod Settings: N of M rows initialised by the player`).
- Whether `__get__label` is reachable as a member of the row (log line if not: the slider then shows "step / max").
- The movie has only four tab icons; a fifth tab (Cheats) gets a copy of the controller icon.
- No help text (the movie has no description field); the F2 menu keeps the help tooltips.
- `ActiveWindowName` must contain "option" while the page is up for the key capture and the test steps (log line
  `page built ... window '<name>'`).

### 10.6 After session 6

- The Esc question is settled: Esc pauses again after both the page's and the game's own Options round trip.
- The pane's own Header also gets `visible = true` from its deferred `on(construct)`, so `_visible = false` alone
  didn't last and the tab title copy was drawn over "Game Options". It is now also set to alpha 0 and moved to
  x -5000 (which `on(construct)` doesn't touch), re-applied every frame for 3 s after the build and at every focus
  change.
- "* after a restart" moved out of the title: tabs with restart-only settings end their list 24 px higher and show
  it under the list in the pane's `m_DifficultyText` field (18 px, grey, right-aligned), renamed `ds2fixLegend` first
  because the rest of `OnPageStart` moves and fills `m_OptionPane1.m_DifficultyText` by name.
- Session 7: the section headings were copies of that hidden Header, and `duplicateMovieClip` copies position and
  alpha, so they were off screen. They are now copies of the tab title copy, with x and alpha set explicitly.

### 10.7 User feedback (2026-11-29)

- Every setting is on the page (they were, but below the visible area with no hint): log line
  `Mod Settings: N of M settings on the page`. The list scrolls with the focus; the mouse wheel moves the focus
  (menuscroll's Up / Down presses), so it scrolls too; a scroll indicator (dim track, light thumb, drawn with the
  drawing API into `ds2fixScroll` in the pane, x 140) shows where the shown part is.
- Title menu: with six rows the last one sat on the bottom bar (y 610). The menus (`m_MainMenu`, `m_DLCMenu`,
  `m_CampaignMenu`, rows from y 400, 42 px apart) and the logo (unnamed clip at timeline depth 26, y 256..384) move up
  together by 48 px.
- Pause menu: Restart from checkpoint is the second row (after Resume), Mod Settings stays before Quit. The movie /
  game index mapping is a per-row table (`g_rows`).
- Restart confirmation (the game's Quit popup, genericpopup): the frame is the same bitmap at depth 2 (bottom-left
  299, 501), the question `m_MessageText` a 484 x 123 px field at y 249, Yes / No at y 387 / 423. For our popup only
  (`FitPopup`) the rows move up to 26 px under the question's measured `textHeight` and the frame ends the pause
  menu's gap below No, as two pieces (seam y 280); a later game dialog in the same movie gets the layout back
  (`RestorePopup`). Log: `Native menu: confirmation fitted: ...`; restarttest.ps1 checks it and screenshots it.
- Every genericpopup dialog is now fitted the same way (user: the game's own Quit confirmation had the same gap): the
  movie has no other layout elements (title, question, two rows, frame, backdrop), and its selection mode tells the
  rows: 0 / 1 two rows, 2 one row (Accept), anything else none (left at the movie's layout, put back if fitted
  before). A new question text for a fitted popup is fitted again. Test mode "quit" (restarttest.ps1): Quit Game
  highlighted, No preselected, Esc backs out; screenshot quit_confirmation.png.

### 10.8 The whole screen (2026-12-01, not yet seen in game)

- User: only ~4 rows in a narrow left column with a scroll bar, the right half empty; the HUD layout preset row "was
  missing" (it was on the page, scrolled out of sight, like 10.7). Geometry (swf2xml of CharacterMenu_Options and
  SH_NavigationBar): stage 1280 x 720; tab icons y 189..253; the button bar's backing starts at y 610; the title
  backing (sprite 50) ends at x 571; slider rows are 361 px wide, checkbox rows 314. So the list height was already
  nearly all there is (y 259..609); the room is to the right.
- Rows flow into columns 385 px apart, up to 3 (as many as `Stage.visibleRect` has room for), fewest per tab: whole
  sections move on (split between rows only if that makes the tab fit), a heading never ends a column. A tab that
  still doesn't fit scrolls all columns together at the lowest height that fits it into the columns. The legend
  "* after a restart" moved above the list at the right (every tab gets the full height).
- Help box: a `createTextField` in the pane (depth 97) right of the tab icons (stage x 600.., y 134..232) in the
  legend's TextFormat (embedded game font), 16 px, 13 px when the text doesn't fit; shows the focused setting's label
  and help.
- Keys: `Selection.findFocus` is geometric and could jump between columns, and sliders eat Left / Right. DS2Fix
  takes arrow key presses (raw keyboard filter) and D-pad presses (pad filter, own repeat) that have a target and
  moves the focus itself on the next tick (`focused = 1`): Up / Down in reading order (across column ends), Left /
  Right to the nearest row of the column beside (not on sliders). The wheel (menuscroll's arrow presses) follows.
  The left stick still goes through `findFocus` (stand-ins per column).
- Probe: `ModMenuTest: tab ...` adds columns / scrolls / help box / `layout ok` (rows where the layout put them,
  inside the area and the visible stage), `N of N settings have a row`, the HUD preset row's place, and the READY
  line lists the key targets; modmenutest.ps1 checks them and presses Down / Up and Right / Left.

### 10.9 v0.6.0 layout broken at 2560 x 1440 (2026-12-02)

- User screenshot (Graphics tab): the headings "Preset" / "Detail" in a column of their own left of their rows,
  "Effects" drawn over "Stop light popping", the third column cut at the right edge, the help box at the bottom right,
  cut off. The log's visible stage was the whole 1280 x 720, so the cause was not the screen shape.
- Cause: 10.8 read the rows' x (`_x` of each new row copy) and the pane's position (`_x` / `_y` of the pane copy) right
  after `duplicateMovieClip`, inside OnPageStart. Those reads gave 0 (the copies are drawn where the SWF has them:
  the Game pane at 320, 419, its rows at x -203, its Header at -212.5; the timeline-placed Header read fine). So every
  row went to pane x 0 + column * 385, 203 px right of its heading (which overlapped the previous column's rows), the
  third column ended at stage x 1429, and the help box, placed relative to the pane, went 320 / 419 px right and down.
- Fix: the positions are the SWF's constants (`src/modpagelogic.h`), nothing is read back during the build (the read
  is logged for the record: "pane copy reads ..."). The layout maths moved to `modpagelogic.h`, unit tested
  (`tests/test_modpage.cpp`) for every tab of the registry at 16:9, 16:10, 21:9 and 4:3, the movie shown whole
  (Stage.visibleRect larger than the stage) or cropped (smaller): columns fit the visible width (up to 3, 367..385 px
  apart, moved in from a cropped left edge), headings sit 9.5 px left of and right above the first row of their
  section, a heading is shown only together with that row when the tab scrolls, a section without a shown row loses
  its heading, a tab tries normal spacing, then compact spacing (5 / 12 / 4 px), then sections split, before it
  scrolls; the last focusable row of a column scrolls to the column's end. The help box is y 110..230 (clear of the
  header text) and as wide as the visible stage allows; its font steps 16 / 14 / 12 / 11 px until the text fits.
- Probe (pause test flag "modsettings", modmenutest.ps1): per tab, every shown row's and heading's stage position from
  `getBounds` (in the clip's own space and in `_root`'s), the help box / legend from their fields, checked with
  `modpagelogic::Check` (on screen, inside the list area, no overlaps, headings right above their rows) plus each
  row's art (`getBounds`) on screen and every help text in the help box; `ModMenuTest: SHOT tab<k>`, and for a tab
  that scrolls the same scrolled to its end (`SHOT tab<k>_end`).

### 10.10 Alignment, help font, fewer rows (2026-12-02, user review of 485fe59)

- Help box drew a box per letter on some tabs: its TextFormat came from the pane's m_DifficultyText, set only on tabs
  with restart settings; an empty field's format names a font the movie doesn't have. Now the field's own format with
  `font = "$MenuFontLarge"` (the only font CharacterMenu_Options' fields use, from gfxfontlib), colour 0xCCCCCC (the
  movie's grey), embedFonts; glyph check "MMMMMMMM" vs "iiiiiiii" at the build (no help box if it fails) and in the
  probe. The "* after a restart" legend is gone (the help box says it per setting).
- Alignment: bodies measured on in-game shots (1280 x 720 and 2560 x 1440): checkbox row x 2..302, y 0..28; slider
  row x 1..314, y -7..41 (pointed ends -22..339 at mid-height); heading glyphs start 2.5 right of the clip. Checkbox
  rows get `_xscale` 313 / 300 (CLIK Button: `Constraints(this, true)` counter-scales the label field; nothing resets
  a Button's scale), every clip is placed so its body starts at the column's edge, headings too; gaps 10 / 20 / 6
  between visible boxes for every kind (compact 6 / 12 / 4). Unit tests check equal edges per column; the probe
  reads each clip's stage origin and scale from getBounds and checks the same.
- The unchecked checkbox: m_Toggle (sprite 276) has frames up / over / down / disabled; every frame shows the same
  box (shape 273, the 32 x 32 external image SH_CLIK_Library_I110.dds), "down" adds the tick (sprite 271). The game's
  own Options shows unchecked rows the same way (session 2026-11-30 run6 s_options.png), so it is left as is.
- Off the page (Setting::page = false, still in the F2 menu and the ini): [Menu] Key, the six [Appearance] slot
  lists. Removed (fixed): [Gun] AimCircleScale (45%), [Photo] SteamScreenshots (always on).
- Waypoint colour swatch: Setting::swatch gives 0xRRGGBB per choice; a clip of the row (depth 1000) draws a 20 x 18
  square with a grey frame at x 285..305 of the label line, redrawn when the value changes.
- Probe: also every visible child of the pane at its timeline depths and dynamic depths 0..rows+108 that isn't the
  tab's own clip is reported as stray.

### 10.11 Grid and tooltips (2026-12-03, user review: Cheats / Controls screenshots, "remove these texts")

- Columns didn't share Y lines (slider rows 48 tall, checkbox rows 28, different gaps), a section continued in the next
  column had no heading there, slider ends stuck out of the column, short tabs used two columns of three. Now a grid:
  one slot of 43.75 px (8 slots = the 350 px list area) for every row and heading, boxes centred in their slot; slider
  rows scaled 313 / 361 both ways so their pointed ends fill the column exactly (checkbox rows stretched 313 / 300 as
  before); a section that goes on in the next column gets "<section> (cont.)" in that column's first slot (clips
  ds2fixCont<c>, copies of the tab title); a tab is laid out as short as it can be in the columns that fit (whole
  sections per column when that fits 8 slots, else split), so short tabs spread over all columns. Scrolling moves
  whole slots.
- The help box is gone (no field made). A tooltip clip on m_PageMC (depth 5000: backing + createTextField in
  $MenuFontLarge, glyph-checked) shows `settings::Tip` (the setting's `tip`, else its help's first sentence, at most
  100 characters, plus "Applies after a restart." for * settings) while the mouse (`_root._xmouse` / `_ymouse` against
  the layout's row boxes) rests 0.5 s on a row; placed right of the row, else left, else below / above, inside the
  screen (modpagelogic::TipPlace, unit tested). Any key or pad button hides it until the mouse moves.
- Probe: grid check (box centres a whole number of slots apart), continued headings read back too, tooltips of three
  rows per tab (on screen, not over the row, glyph check); the tab line says "tooltips yes / no".

### 10.12 Rows, titles, tooltips, icons, wheel (2026-12-03, user review: screenshots 141-149)

- Checkbox rows were stretched over the slider rows' pointed ends (313 / 300), so they started further left and ended
  further right than the slider rows' bodies. Now the column is the rows' bodies: checkbox rows at the game's size
  (300 wide; narrowing them would shrink their label field: CLIK's scaled Constraints set its width to
  `width - left - right` of the scaled row, and the checkbox sits at x 271), slider rows narrowed to 300 / 313 and
  flattened to 0.88 so they fit a 43.75 slot (SliderSubHeader has no Constraints: its label is drawn ~9% wider than
  tall). The pointed ends reach ~21 px past the column on both sides (the scroll indicator moved right of them; the
  minimum column pitch is their extent + 12). modpagelogic::Check compares the bodies (BodyOf), BoxOf stays the
  drawn extent for the on-screen / overlap checks.
- No "<section> (cont.)" clips: a section that goes on in the next column goes on in its first slot. The layout's
  "whole sections" try counts every column break inside a section (Flow::splits).
- Cheats' toggles joined Enable cheats under no title ("Cheats/Toggles" -> "Cheats"), the graphics preset row has none
  either ("Graphics/Preset" -> "Graphics"). The Appearance section moved after the HUD sections so the Interface tab
  (now with the Hide / Always show rows) fits 3 x 8 slots without scrolling outside Custom.
- Tooltip right on the row's body, its top on the row's top and 12 px in from its left edge, moved up / in only to
  stay on screen (user review 2026-12-03: "right on them"). A tab icon's goes right above the icon, 3 px gap; below
  it only when there is no room above.
- Tab title: the ds2fixTitle copy is still made (the headings are copies of it) and hidden with the old Header
  afterwards. The icons' tooltips name the tabs (IconRect: the middle 55 px of each 64 px icon).
- Tab icons: the Options movie has only Button_Game / UI / Audio / Video (Button = Button_Game's controller). Cheats
  gets CategoryIconMC (normal) / CategoryIconMC2 (lit) from SH_CLIK_Library (the character menu header's icons, frames
  character, inventory, quest, skills, movelist, stats; atlas SH_CLIK_Library_IB6.dds), attached on m_PageMC at the
  icon's place, over a duplicate of the controller button at _alpha 0 (click, selection, sound). The lit one shows
  while the tab is selected or hovered. If attachMovie can't find the symbol (it is exported by the imported library,
  not imported by name into the Options movie) or it draws nothing, the copy stays visible and the log says "NOT
  distinct".
- Mouse wheel: on Cheats (9 of 8 slots) the wheel's Up / Down presses only moved the focus, and the rows moved once
  the focus left the area. The page now reads input::WheelTotal itself on a tab that scrolls (a slot per notch, the
  focus stays) and menuscroll sends no presses then (modpage::OwnsWheel); a left press on the scroll indicator drags
  it (ScrollAtPointer, whole slots). The test tour checks both paths ("wheel and scroll indicator ok").
- F2 menu: no settings tabs (Appearance lists and the menu key row gone); [Menu] Key and the [Appearance] lines stay
  in DS2Fix.ini.

### 10.13 One grid across the columns (2026-12-05, user review: Graphics and Controls screenshots 157, 158)

- Columns that started with a heading had their rows a slot lower than columns that went on with a section (rows at
  the top), and Controls' third column began with a lone "No cutscene black bars". Now every column's slot 0 is its
  title slot: a heading, or empty above the rows of a section going on (and above a tab's untitled first rows), so all
  columns' rows start in slot 1. modpagelogic::FlowItems lays out whole sections: a heading moves to the next column
  rather than keep a single row of a longer section, and a split leaves at least 2 rows on each side (Chunks);
  Arrange prefers layouts without a lone row (Fit::orphans) and only accepts one where nothing else fits.
- Tab strip: sprite 50 (m_PageMC depth 1, at y 131.1) holds two copies of one ragged box (sprite 49, a 512 x 128
  bitmap with its dark part in rows ~36..87): depth 3 scaled 1.156 x 0.749 (the wider upper band, behind the pane
  title, art y 158..196) and depth 1 unscaled (the icon box, art y 194..245). The upper one is hidden and the strip,
  the icons and the pad's arrow buttons move up 36 px (icon box art 158..209), so the list starts at 215.25 and holds
  9 slots (Measure(vis, raised); 8 at the game's 259 if the clips aren't found, logged "tab strip NOT raised").
- Sections: Interface = World map, HUD layout, HUD (whole-HUD switch, key, always-show rows, boss name), HUD parts
  (the 7 Hide rows); Appearance moved to General (last section); Cheats = untitled toggles (9 rows: 7 + 2 under an
  empty title slot), Give, Collect, Multipliers. At 16:9 every tab fits without scrolling and only Cheats splits a
  section (unit test). The layout preview (tools/modpreview) draws every tab for every screen of the unit tests.
