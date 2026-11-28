# DS2Fix to-do

The one list of open work. Managed with the `todo` skill (`.claude/skills/todo/SKILL.md`): add, list, move and
finish items here, never in scattered notes. Dates are when the user asked for it.

## In progress
- [ ] **Camera package** (built, waiting for the user's test): Controls -> Camera with FOV, distance, height /
  side offset, stop auto-centering (incl. wall climbing), aim camera on/off + strength, shake strength. Mouse has no
  smoothing/acceleration in the game (nothing to remove). (2026-11-28)
- [ ] **Inventory panel** (built, waiting for the user's test): wheel scrolls the More Info text; special
  ability explanation under the property rows without More Info; "E" in the corner of equipped grid slots. (2026-11-28)
- [ ] **Gear switching in menus crash** (built on fix/gear-menu-crash, waiting for the user's test): the wheel
  switched gear in Vulgrim's shop (not paused) and crashed on the freed HUD gear movie. Gear switching now only in
  real gameplay (gamestate: paused / loading / no HUD / WindowManager menu window / cutscene or NPC dialogue camera);
  the wheel and W / S scroll shop lists instead. Test: shop buy / sell with wheel and W / S, NPC dialogue,
  inventory, gear switching in normal play; check the `GameState:` lines in the log. (2026-11-28)
  Shop scrolling confirmed, no crash; log shows the wheel ignored in the shop and world map. Normal gear switching
  still to confirm.
- [ ] **Book of the Dead cheat**: now grants only missing chapters from quest progress; user to confirm Vulgrim
  accepts chapter 4. Possible one-time cleanup of duplicate chapters (offered, not decided). (2026-11-28)
  Vulgrim showed no turn-in: the cheat now also activates obj5 "return to Vulgrim" (pressing it again repairs the
  save); user to confirm the option appears and the quest completes (log: objectives ... -> 22221).

## Before 1.0
- [ ] Mod Settings opens a native page styled like the game's Options screen (tab icons, checkbox rows, sliders),
  built from settings::Groups() / SectionOf; dump of CharacterMenu_Options exists. (2026-11-28)
- [ ] "Mod Settings" entry in the main title menu (DLC_MainMenu; research in docs/native-mod-menu.md §7). (2026-11-28)
- [ ] Bottom navigation-bar prompts (Space Accept, Esc Back, Enter Toggle Stats, Tab More Info, ...) clickable with
  the mouse in every menu (click = that key; the world map keeps ignoring clicks there). SH_NavigationBar is dumped.
  (2026-11-28)
- [ ] World map: with the quest list open, mouse clicks on the list also drag / move the map behind it. Clicks
  over the quest panel should only go to the panel. (2026-11-28)
- [ ] Controller test (gear buttons, menu scrolling, XInput, Steam Input in background); afterwards remove the
  controller gear-button settings. (2026-11-28)
- [ ] Per-modifier Instant / Wait setting when a modifier is also bound to an action (e.g. Alt = roll plus Alt
  combos). Waiting for the user's go-ahead. Combos stay Shift / Ctrl / Alt only. (2026-11-28)
- [ ] Turned-in awareness for Lost Relics (Ostegoth) and Stonebites (Blackroot) collect buttons. Nice to have.
- [ ] No "untested" rows in the README; clean run from the release zip, ideally on the friend's PC.
- [ ] Squash test/v05 into one commit per feature before merging to main.

## After 1.0
- [ ] Enemy randomizer: regular enemies only, never bosses, no loot randomizing. (2026-11-27)
- [ ] Skin changing (armor appearance / transmog). (2026-11-27)
- [ ] Possessed weapon sacrifice: feeding a weapon that has a special ability (e.g. Midas Touch, Lich Lightning) gives
  a small chance that the possessed weapon gains that ability. Kept small on purpose so weapons don't get
  overpowered. Cap: the game's own limit of 4 special abilities per weapon (confirmed by the user from play).
  Tell the player: when the weapon already has 4, say it can't gain more abilities; when a weapon with a special
  ability is picked as a sacrifice, show a note that there's a small chance the ability carries over (e.g. a
  line in the sacrifice panel or the confirm step). (2026-11-28)
- [ ] Inventory expansion (more slots). (2026-11-27) User noted the grid already pages / scrolls to more items
  (scroll indicator in CharacterMenu_Inventory), so the UI likely needs no change; the work is finding the item cap
  in the game code and raising it, and checking saves still load with the extra items. (2026-11-28)
- [ ] Smooth keyboard movement: WASD snaps Death to 90° turns; ease the direction, turn-speed setting. (2026-11-27)
- [ ] Enemy level scaling: earlier areas scale to the player's level; design open (loot, bosses, XP, setting).
  (2026-11-27)

- [ ] **Renderers, ray tracing and graphics presets** (research first; plan in chat 2026-11-28):
  - Vulkan: ship/support DXVK (D3D9 -> Vulkan) next to dinput8, with a renderer option; check DS2Fix hooks still
    work through it (D3D9 hooks sit above DXVK, so they should). Also look at the exe's unused D3D11 renderer.
  - OpenGL: no real benefit for this game (wined3d is slower); likely dropped unless the user wants it anyway.
  - Ray tracing: true RT needs scene geometry (RTX Remix targets fixed-function D3D9; this game uses shaders, so
    compatibility is doubtful, to be tested). Realistic path: screen-space ray-traced effects in our post-FX chain
    using the depth buffer: RT-style global illumination, reflections (SSR), ambient occlusion, contact shadows.
  - Presets Original / Low / Medium / High / Ultra / Ultra RT setting shadows, draw distance, stable lights, post-FX,
    game graphics options, and the RT effects. Avoid the NVIDIA "RTX" trademark in the name. (2026-11-28)

## Low priority
- [ ] Floating props (vanilla bug): upside-down car hovering above the street in the rainy city area. Needs the prop
  found in level data and lowered; collect more cases first. (2026-11-28)

## Done (recent)
- [x] One-hit kills confirmed in game (bosses toggle still to try). (2026-11-28)
- [x] Equipped "E" marker and More Info wheel scrolling confirmed. (2026-11-28)
- [x] Reset Keys confirmation popup (Space confirms, Esc cancels). (2026-11-28)
- [x] Mouse wheel gear switching always on (setting removed). (2026-11-28)
- [x] Cheats: Enable cheats switch, collect-all buttons (Lost Relics, Stonebites, maze scrolls, gnome statues,
  Book of the Dead), Boatman Coins, Max level, gilt naming. (2026-11-28)
- [x] F2 menu: 5 tabs with sections; colour swatches. (2026-11-28)
