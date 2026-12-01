# Accessibility: what the game has, what DS2Fix adds, what could come next

Research only (2026-12-01): nothing here is built. Each idea says where it would hook, how big the work is (S = a day
or less, M = a few days, L = a week or more / uncertain), the risk, and who it helps. Recommended order at the end.

References: [Xbox Accessibility Guidelines (XAG)](https://learn.microsoft.com/gaming/accessibility/guidelines),
[Game Accessibility Guidelines](https://gameaccessibilityguidelines.com). No Can I Play That or AbleGamers review of
Darksiders II was found (Can I Play That reviewed *Darksiders Genesis* only). A
[CogConnected PS5 review](https://cogconnected.com/?p=356600) calls the Deathinitive Edition's accessibility and
graphics options "bare-bones".

## 1. What is there today

### The game's own Options screen

The rows come from the script option nodes in `scripts.obsp` (`optionnode_*`, see
[native-mod-menu.md](native-mod-menu.md) 9.1):

| Area | Options |
|---|---|
| Game | Difficulty (Easy, Medium, Hard, Deathinitive; a change asks for confirmation), invert X / Y, aim sensitivity, rumble, camera auto-centre, auto-collect (loot picked up without a button press), damage numbers ("damage indicators"), hints, tutorials, ticker / player tracker (online), gamepad layout |
| Interface | Subtitles (on / off only), minimap rotation, tutorials |
| Audio | Music, effects and voice volume, dynamic range |
| Video | Gamma, resolution, V-sync, shadows, SSAO, anti-aliasing |
| Key bindings | Every keyboard / mouse action can be remapped (contexts: gameplay, menus, horse, constructs, swimming, aiming). The controller only has the fixed layouts of "Gamepad layout". |

Built-in toggle actions already exist next to the held ones (exe strings): **`GAMEPLAY_FOCUS_TOGGLE`** (lock-on as a
toggle, bindable), **`GAMEPLAY_WALK_TOGGLE`**, `GAMEPLAY_DRAGGABLE_TOGGLE`. Dust the crow shows the way when called
(likely the `GAMEPLAY_WATCHER` action; not checked in game), which helps players who get lost. Item stat comparisons use green / red **plus** up / down arrows
(`SubHeader.indicatorType` shows `m_PositiveIndicator` / `m_NegativeIndicator`, as2 `SH_CLIK_Library`), so they don't
rely on colour alone. Death has no sprint, and Reaper form is a press, not a hold (it lasts until its meter runs out).

What it lacks: subtitle size / background / speaker options, any colour-blind help, text size, toggle aim, controller
remapping, mash alternatives, mono audio, flash reduction, damage scaling between the four difficulties, menu
narration.

### What DS2Fix already adds that helps (see [features.md](features.md))

| Feature | Helps |
|---|---|
| HUD layout: presets Original / Compact / Centered / **Large**, per-part position and size, health bars on the right | low vision, TV distance, ultrawide |
| HUD always on screen (health / wrath / XP bars, potions, gilt) | memory / attention: no need to wait for a fade-in |
| Hide HUD or parts of it (prompts, combo counter, pop-ups, reticle) | visual clutter, cognitive load |
| Camera shake 0-100 %, jump camera steady, aim no longer zooms, FOV, distance, height, side offset, auto-centre also on walls | motion sickness, vestibular issues |
| Depth of field, bloom, colour grading, god rays, heat haze, film grain on / off; stable lighting (no light jumps on camera turns) | glare, blur, flicker-like light changes, light sensitivity |
| Skip in-game scenes and the story recap; skip logo videos | fatigue, time |
| Hold to drop (guns), key combos (Shift / Ctrl / Alt + key), key swap on conflict, bindings saved at once | one-handed and limited-reach keyboard play, fewer mistakes |
| Smooth keyboard movement, mouse wheel / buttons for gear, free mouse radial menu, menu scrolling, clickable button prompts | mouse-centred and one-handed play |
| Pickup guns: no recoil, steady aim, aim circle size | motor control, tremor |
| Restart from checkpoint, enemy level scaling (opt-in), cheats (god mode, infinite potions, one-hit kills, ...) | difficulty, stuck situations |
| Stereo on headphones (centre channel no longer lost), more sound voices | hearing: dialogue that went missing on 5.1 / 7.1 devices |
| Special-ability explanations in the item panel | cognitive: plain text for what an item does |

## 2. Features compared with the guidelines

### Subtitles: size, background, speaker names
- **Game:** on / off only. The movie is `ui_Subtitles` (as2 `subtitles/scripts/frame_1/DoAction.as`): the game
  calls `displayText(txt, showBG)` with HTML text; `setText` writes it into `mainTxt` and 16 copies `txt1..txt16`
  (an outline effect); a background clip `bg` fades in / out (`turnon` / `turnoff`). The same movie runs over the
  Bink cutscenes (seen in known bug #64: "green screen with only the subtitles").
- **Feasible:** yes. `gfx.h` already hooks the game's AS Invoke, so DS2Fix sees every `displayText` call and can, in
  the same frame: scale `subtitleText` (`_xscale` / `_yscale`, anchored at the bottom centre; the stage is 1280x150),
  force `showBG` true and raise the `bg` clip's alpha (background opacity), or resize the movie's viewport as
  `hud.cpp` does for HUD parts. Speaker names: not in the text the movie gets; the line's speaker would have to come
  from the voice event (the Wwise `PostEvent` wrapper `audio.cpp` already hooks, or the VO track of the scene). Size
  and background **S-M**; speaker names **L** (unknown data path).
- **Risk:** low for size / background (one movie, own clips); line wrapping at large sizes must be checked
  (fixed-width fields). **Benefit:** high (XAG 104: the most used accessibility setting).

### Colour-blind help and colour cues
- **Game:** item names are coloured by rarity (the C++ item data's `color`, set in as2
  `CharacterMenu_Inventory/scripts/frame_2/DoAction.as` around line 216); "level required" turns pure red
  (`0xFF0000`, line 198); stat changes green / red but with arrows (fine). HUD bars (health, wrath, Reaper, XP) are
  bitmaps in `HudHealth` and are told apart by position as well as colour. Loot on the ground glows in rarity colours.
- **Feasible:**
  - **Rarity as a word** in the item panel ("Legendary", "Possessed", ...): `itemhelp.cpp` already fills the panel from
    the game's item object `{ name, description, image, rarity, ... }` and adds coloured text there. **S**, low risk,
    medium benefit; fixes the main colour-only cue in menus.
  - **Level requirement**: add a short "(too high)" or icon next to the red number from the same inventory hook. **S**.
  - **Full-screen colour filter** (protanopia / deuteranopia / tritanopia correction or simulation): one more pixel
    shader in `postfx.cpp`, before the HUD like sharpen and film grain, so the HUD keeps its colours. **S-M**, low
    risk. Benefit is debated (filters change the whole picture; per-cue fixes are better), so optional.
  - **HUD bar tint**: a colour transform on the health / wrath bar clips (as `hud.cpp` already moves and scales them).
    **S-M**, but little benefit (bars differ by place already).
  - **Loot glow colours**: particle / material data, no hook known. **L**, skip.

### Larger menu text / high contrast
- **Game:** the menus are Scaleform movies laid out for 1280x720 and scaled to the screen, so text keeps its relative
  size at every resolution; there is no text size option. The CogConnected review and the Genesis review both
  mention thin, hard-to-read text.
- **Feasible:** scaling whole menus is **L** and risky (hand-placed rows, clipped fields, mouse hit areas; the same
  problems as the Mod Settings page, see native-mod-menu.md). Smaller targets are realistic: subtitles (above), the
  item help text (`itemhelp.cpp` sets its own text format, so its size is a number), the quest text and pop-ups in
  `hudcanvas` (clips that `hud.cpp` can scale like other HUD parts) **S-M**. High contrast: a darker backdrop behind
  the subtitles and the HUD parts (a filled clip under each part, same draw listener) **M**, low risk.

### Hold vs toggle
- **Game:** lock-on has its own toggle action, walking has a toggle, no sprint, Reaper form is a press. Held: aiming
  (`GAMEPLAY_AIMMODE`: Redemption, Deathgrip, pickup guns), charged attacks (holding the secondary / power attack,
  Salvation's charged shot), the horse dash (held for a long dash), the Soul Splitter / gun hold
  states.
- **Feasible:** an **aim toggle** in DS2Fix's input layer: keyboard / mouse in the raw-input filter chain
  (`src/input.cpp`, the same place key combos inject keys), controller in the `XInputGetState` hook (`input.cpp`
  ~line 331, which already rewrites the pad state): a press latches the aim key down until the next press, released
  on death, menus, cutscenes (gamestate::InGameplay). **S-M**, medium risk (stuck aim states; test with each gun and
  on the horse, see the open horse aiming bug in TODO.md). Charge-attack toggle: same mechanism, less benefit, **M**.
- **Benefit:** high for limited strength or tremor (XAG 107).

### Button mashing, QTEs, held prompts
- **Game:** real button mashing exists. Interactive descriptions in `scripts.obsp` have `ButtonMash`,
  `ButtonMashButton`, `InitialMashValue`, `MashIncrement`, `MashSuccessValue`, `MashDecayArray`, `OnMashSuccess` /
  `OnMashFailure` (exe has the same names). Used by: enemy grabs "Ensnare Player Win" (Moss Warden, mud golem, Moss
  Noss / Corrupt growth), lurchers, the Dead Lord champion's "Leg Cut Off" finisher, the Mad Smith and Belial DLC
  fights. No timed QTE prompts were found beyond these.
- **Feasible:** find the native handler that reads these fields (from the strings' xrefs) and either set the mash
  value to the success value at start (auto-win) or count a held button as steady presses. **M** (research first),
  low-medium risk (a fight's script may expect some time to pass: keep a short minimum). **Benefit:** high for motor
  impairments; mashing is a common hard block (XAG 107, GAG "avoid repeated inputs").

### Flashes and flicker
- **Game:** no option. Sources: wrath and Reaper form effects, lightning, explosions, white fades, hit flashes,
  bloom; the camera-turn light jumps (already fixed by Stable lighting) and the god-ray jump (fixed, #75).
- **Feasible:** a "reduce flashes" pass in `postfx.cpp`: keep last frame's average brightness (a small down-sampled
  copy, like the AO pass uses render targets) and limit how fast it may rise per frame, before the HUD. **M**, medium
  risk (also dims legit brightness changes; tune). Bloom 0 already helps. Bink cutscene videos are not covered.
  **Benefit:** medium-high for photosensitivity; the game has no epilepsy-friendly option.

### Motion blur, camera bob, motion sickness
- **Game:** motion blur is set up but never rendered by the D3D9 renderer (`postfx.cpp` comment), so nothing to turn
  off. Camera shake (also has a screen blur: `camera.cpp` "its screen blur still plays") and jump camera are covered
  by DS2Fix; FOV and distance too.
- **Feasible:** also remove the blur that comes with a shake when shake is 0 %. **S** (the shake path is hooked).
  A centre-dot option (a small dot in the middle of the screen, known to help motion sickness): a clip in `hudcanvas`
  or a DS2Fix draw, **S**. **Benefit:** medium.

### One-handed play and remapping
- **Game:** full keyboard / mouse remapping; controller only preset layouts.
- **DS2Fix already:** key combos, gear on the mouse wheel and buttons, hold to drop, clickable prompts.
- **Feasible:** controller remapping in the `XInputGetState` hook (a table "physical button -> game button", triggers
  included) with a rows-per-button UI in the F2 / Mod Settings Controls tab. **M**, medium risk (the menus read the
  same pad: remap only in gameplay, or keep the menus' A / B). Steam Input already does this outside the game, which
  lowers the benefit; note it in the README instead as a quick win. Mouse-button combos (e.g. side buttons) already
  bind through the game. **Benefit:** medium.

### Easier play: damage scaling, game speed, aim assist
- **Game:** four difficulties, Easy the lowest; nothing finer.
- **DS2Fix already:** cheats (god mode, one-hit kills, infinite potions / wrath), enemy level scaling.
- **Feasible:**
  - **Damage taken / dealt sliders** (e.g. 25-200 %) as an assist, not under the cheat master switch: the same hooks
    the cheats use (`cheats.cpp`: Player::applyDamage for damage taken; Creature applyDamage with a Player attacker
    for damage dealt, through the boss script's `onQueryDamage` so phases stay intact). **S**, low risk, high benefit:
    the step between "Easy" and "god mode" is missing.
  - **Game speed** (e.g. 70-100 % in combat) for slower reactions: through the game's own time scale (`gametiming.cpp`
    knows the frame timing; scenes already have a `SlowTimeTrack`). **M**, medium risk (physics, climbing at odd
    rates: see the open climbing bugs).
  - **Aim assist / snap to target** for Redemption and pickup guns: find the creature under or near the aim circle
    and turn the aim to it. **L**, medium-high risk. The fixed small aim circle already helps.

### Audio cues shown on screen
- **Game:** no visual sound indicators; dialogue has subtitles; no captions for sounds.
- **Feasible:** `audio.cpp` hooks the game's `PostEvent` wrapper and gets every Wwise event **by name**. A list of
  important events (enemy attack wind-ups, off-screen arrows, a gun charging, puzzle chimes, "secret nearby") can show
  a small icon or caption with a direction (the event's game object position against the camera). **M** for a fixed
  list of named captions, **L** with directions. Low risk (display only). **Benefit:** high for deaf / hard-of-hearing
  players (XAG 103).
- **Mono audio** (for one-sided hearing): `audio.cpp` already forces Wwise to stereo for headphones; a "mono" choice
  sums both channels (Wwise speaker config or a mix-down on the output). **S-M**, low risk, medium benefit.

### Screen reader / menu narration
- **Game:** none.
- **Feasible:** for menus, yes. DS2Fix sees the data the game sends into the menus (gfx Invoke hook:
  `CallbackMoveList`, `CallbackUpdateOptions` for dialogue choices in `NPCDialog`, inventory item data, the options
  focus items) and the movies' focus changes; it can speak the focused row with Windows SAPI (built in) or pass it to
  NVDA / JAWS through the Tolk library. First scope: title / pause menu, Options, Mod Settings, dialogue choices, the
  item panel. **M** for that scope, **L** for all menus (each menu has its own data and focus clips). Risk low (read
  only), but test time is high. Gameplay itself (3D combat, platforming) stays out of reach for blind players, so the
  benefit is mostly for low-vision and reading-difficulty players. Subtitles don't need narration (dialogue is voiced).

## 3. Summary table

| Feature | Game has | DS2Fix has | Hook / evidence | Effort | Risk | Benefit |
|---|---|---|---|---|---|---|
| Damage taken / dealt sliders | 4 difficulties | cheats only | `cheats.cpp` applyDamage hooks | S | low | high |
| Rarity as a word, level-required marker | colour only | – | `itemhelp.cpp` item object, inventory movie | S | low | medium |
| Subtitle size + background | on / off | – | `subtitles` movie `displayText`, gfx Invoke hook | S-M | low | high |
| No shake blur at 0 %, centre dot | – | shake slider | `camera.cpp`, `hudcanvas` | S | low | medium |
| Mono audio | – | stereo fix | `audio.cpp` output setup | S-M | low | medium |
| Aim toggle | lock-on / walk toggles | – | `input.cpp` raw input + XInput hooks | S-M | medium | high |
| Mash alternative | mash in grabs, finishers | – | `ButtonMash` / `MashIncrement` handler (to find) | M | low-med | high |
| Sound captions / indicators | – | – | `audio.cpp` PostEvent by name | M-L | low | high |
| Flash reduction | – | bloom, stable lighting | `postfx.cpp` pass before HUD | M | medium | med-high |
| Colour filter | – | colour grading off | `postfx.cpp` shader | S-M | low | low-med |
| Controller remap | layouts only | – | XInput hook | M | medium | medium |
| Menu narration | – | – | gfx Invoke / ExternalInterface, SAPI / Tolk | M-L | low | medium |
| Bigger text in HUD pop-ups / item help | – | HUD Large preset | `hud.cpp`, `itemhelp.cpp` | S-M | low | medium |
| Game speed | – | – | `gametiming.cpp` / time scale | M | medium | medium |
| Speaker names | – | – | VO event to speaker (unknown) | L | medium | medium |
| Whole-menu text scaling | – | – | per-menu layouts | L | high | medium |
| Aim assist | – | small fixed aim circle | creature query + aim | L | med-high | low-med |

## 4. Recommended order

1. **Damage taken / dealt sliders** (S): biggest gap, existing hooks, an "Assist" section in the General tab.
2. **Subtitle size and background** (S-M): the most used accessibility setting; one movie.
3. **Rarity word and level-required marker** in the item panel (S): removes the colour-only cues in menus.
4. **Shake blur off at 0 %, centre dot, mono audio** (S each): small, safe, bundle into one test session.
5. **Aim toggle** (S-M): needs a careful gun / horse / menu test pass.
6. **Mash alternative** (M): research the handler first; test with a Moss Warden grab and a lurcher.
7. **Sound captions** for a short list of named events (M), directions later.
8. **Flash reduction** pass (M).
9. Later / only if asked: controller remap (mention Steam Input in the README meanwhile), menu narration, game speed,
   speaker names, colour filter, aim assist, whole-menu scaling.

Per the project rules these are new requests: they go to TODO.md, not started before the open items are done.
