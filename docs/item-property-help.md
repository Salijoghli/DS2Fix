# Item special ability explanations

Also here: dropping the comparison rows for properties only the equipped item has (section 6), turning DS2Fix's
menu scrolling off in the inventory grid (section 7), and, from the dumped inventory movie (section 8), the
explanation in the panel itself, wheel scrolling of More Info and an equipped marker in the grid.

Goal: when an item is highlighted in the inventory (and the other item screens), explain what its named
**Special Ability** does (Bheithir's Fire, Midas Touch, Execution, ...). Only special abilities: regular stats
(Life Steal, Critical Damage, ...) are not explained, and items without a special ability stay vanilla.

Status: implemented statically (`src/fixes/itemhelp.cpp`), **untested in game**. The explanation is appended to
the item's description text (section 5). The inventory movie could not be extracted statically (section 1), so
where and when the panel shows the description is inferred. See "To verify".

History: v1 appended explanation rows to the property list (item details builder 0x1402BE52C). In game the rows
landed in the second column of a two-column cell grid, were clipped at the cell width (narrower than the 36
characters assumed) and split over several cells. Dropped.

Confidence tags: **[C]** confirmed from code/data, **[L]** likely, **[U]** unverified/inferred.

## 1. Where the property rows come from

### Movie
- The inventory page is the movie **`ui_inventory/CharacterMenu_Inventory`** (script class `CharacterMenu_Inventory`,
  `scripts.obsp` around 0x51EF64; opened by `CharacterMenu.SelectCategory("inventory")` via
  `WindowManager.swapWindow`) **[C]**. It is **not dumped** (`D:\dev\re\swf` has MoveList/Skills/... but not this
  one; there is no `040_CharacterMenu_Character` either, 040 is MenuTransition). **Dump it** with the research
  build (branch `research/map`, `DS2Fix_dumpswf` in the game folder): open the inventory, highlight an item with a
  special ability, then dump. Also worth dumping: `ui_inventory/CharacterMenu_Character` (character page).
- The inventory script sets navigation buttons `context2 = $UI.Character.Inventory.Nav.MoreInfo`,
  `dpad13 = $UI.Nav.ScrollDescription` and `context1 = $UI.ToggleStats` **[C]**: the panel has a "More Info" view
  with a scrollable description.
- **Static extraction from `media.upak` failed** (2026-11-28). `media.upak` is an `OBPK` package file: plain
  string tables (hash8 + u32 length + chars, the same layout as `scripts.obsp`) followed by data in zlib streams
  at 0x800-aligned offsets + 4 (DDS textures, `BOD` object blocks, ...). A full pass over the file (every zlib
  stream decompressed, searched for `FWS`/`GFX`/`CWS`/`CFX` headers and for the strings `getItemDetails` /
  `CharacterMenu_Inventory`) found **no movie**; the raw `CWS`/`CFX` hits in the file are false positives. The only
  `CharacterMenu_Inventory` strings are references in a string table at 0x33D092C0. So the movies are stored in a
  form not found here (other compression, or encrypted) **[U]**; the loader (`gfc::FlashFileCache`, OBPK handler
  table at 0x141673A48) was not reversed. FFDec 26.5.0 is in `D:\dev\tools\ffdec` for when a dump exists.
  A memory dump with the research build is still the way to get the movie.

### Native side
- `getItemDetails` is a callback the movie calls; the CharacterMenu registers it at 0x1401984D1, handler
  **0x1401A3CF8** **[C]**. The handler looks up the item (0x1401A4998), calls the **item details builder
  0x1402BE52C** and then calls `MovieRoot::Invoke(path, nullptr, &rows, 1)` (MovieRoot vtable slot 0x160, the same
  function DS2Fix's `gfx` hook sees) with the callback path the movie passed in **[C]**.
- The same builder is used by the getItemDetails handlers of ChronicleMenu (0x14022D660), MerchantMenu
  (0x1402504C8), TomeMenu (0x14027B0D4) and two others (0x14019B8E8, 0x140298F64; QuickMenu registers one too)
  **[C]**. One hook covers all item panels.
- **Builder 0x1402BE52C** `(owner, item, GFx::Value* out, movie, bool, bool)`, `movie+0x18` = MovieRoot **[C]**:
  1. `root->CreateArray(out)` (vtable 0x110).
  2. For each item modifier `i < min(item+0x340, 10)` (modifier object from 0x14024AC14): creates an object
     (`root->CreateObject`, vtable 0x108) with
     - `name` = the modifier's `ModifierLabel` (string at modifier+0x330), a **localization key** such as
       `$Item.Attributes.CriticalDamage` (labels are passed as keys; the Stat builder below does the same with
       `$UI.Character.PlayerStats.Level`) **[C]**;
     - `attributeID` (int, from 0x1402BC560; -1 when unknown), `value` (string from 0x1402BC560, e.g. `64-84`
       via `%i-%i`, `+150%`), `possessable` (bool, only for possessed weapons), `diff` (int, vs the compared item);
     - pushes it (`ObjectInterface::PushBack`, vtable 0x78).
  3. A second loop adds rows for properties of the compared item.
  For the Special Ability row the `value` is the modifier's `DisplayedValueOverride` (key
  `$Item.Attributes.Legendary.<Name>`) or its translation **[L]** (not traced; the code handles both).
- **Item list entry builder 0x1402BD550** `(item, GFx::Value* outObject, movie)` **[C]** (17 call sites: the
  character/inventory, chronicle, merchant, tome and quick menus). `root->CreateObject(out)` then members `name`
  (item vtable 0x4F0), `description` (item vtable 0x4B0), `isNew`, `image`, `rarity`, `levelRequirement`, `color`,
  `container`, `containerIndex`, `canFeed`, `equipped`, `isEquipment`, `canEquip`, `canDrop`, `possessed*`,
  `consumable`, `quantity`, `transactionQuantity`. Both strings go through 0x1400C1BFC (name string handle -> C
  string) and are set as plain type-6 strings.
- Item modifiers, as the value helpers 0x1402BC560 / 0x1402BCFF0 read them **[C]**: `item+0x338` = modifier
  pointer array, `item+0x340` = count; modifier `+0x330` = `ModifierLabel` handle, `+0x350` / `+0x358` =
  attribute modifier array / count. For the row value the game uses the first attribute modifier: when its
  `+0x38` handle (`DisplayedValueOverride`) is set, the value is that string, else a number. So the Special
  Ability row value is the key `$Item.Attributes.Legendary.<Name>` (the movie translates it).
- **Localization lookup 0x1400BAB90** `(const char* key, Entry** out) -> bool` **[C]**: strips a leading `$`,
  looks the key up in the language table (0x141EEC708, tries the platform-specific variants first); `Entry+8` is
  the translated C string. The script function `Game.getLocalizedString` (binding 0x140146528) is a wrapper.
- 0x1402BF9A8 builds the player stat block `Stat0..Stat9` + `Label`/`Diff` (Level, Experience, weapon DPS) **[C]**.
- GFx 4 `ObjectInterface` slots used: release 0x10, GetMember 0x20, SetMember 0x28, GetArraySize 0x50,
  GetElement 0x60, PushBack 0x78. 0x10/0x20/0x28/0x78 are confirmed by the game's own calls (GetMember on clip
  names like `txtValue`, PushBack in the builder); 0x50/0x60 follow the GFx 4.1 header layout that those match
  (InvokeClosure at 0x38 shifts everything after Invoke by 8) **[L]**.

## 2. Does the game have its own descriptions?

- **Per property: no.** There are no `$Item.Attributes.*.Desc` / tooltip keys in the exe or in `scripts.obsp`
  (all 83 `$Item.Attributes.*` keys are labels only) **[C]**. No codex/tip entries for stats were found.
- **Per item: yes, for legendary/unique items.** `$Item.Weapons.Legendary.<Class>.<Item>.Description` and
  `.PickupDetails` (e.g. `...Scythe.BheithirsTalons.Description`), `$Items.Talismans.<Name>.Description`. These go
  into the item's `description` (builder 0x1402BD550) and are probably what "More Info" shows **[L]**. The
  translated text is in `media.upak` (compressed), so its wording (lore vs mechanics) is not known **[U]**.
- So DS2Fix writes its own English explanations, kept in tables in `itemhelp.cpp`.

## 3. Special abilities in the game data

`$Item.Attributes.Legendary.*`, 25: Absolution, Arcing, BheithirsFire, BlackenedHeart, Blademaster, Bloodlust,
DarkTalons, Defile, Demonfire, Demonheart, Execution, Fate, GazeOfSaron, Gnomad, Grim, Hoardseeker, LichLightning,
Lifebane, MidasTouch, MightOfSaron, Mortis, SearingVenom, Shielding, Skeletal, StaticShock.

## 4. Special abilities: what the data says

Source: `media\scripts.obsp` decoded with `tools/obspdump.py` (item packages `weapons/...`, `items/talisman_*`,
enhancements `items/enhancement_*`), plus the strings of each item's script bytecode (method and member names).
Every special ability row is an `ItemModifier { ModifierLabel = $Item.Attributes.SpecialAbility,
AttributeModifier { Attribute, Value/ValueTable, DisplayedValueOverride = $Item.Attributes.Legendary.<Name> },
WeaponCombatEffectModifiers [...] }`.

| Ability | Item | Data / script | Conf. |
|---|---|---|---|
| BheithirsFire | Bheithir's Talons (scythe) | +FireDamage (weapon Damage table); every hit applies fire damage (HitInfo 1108); `Chance = 10` and `ApplyOnCritOnly` both apply `enhancement_elemental_fire_bheithirtalons` (burn: Duration 5, tick 0.5 s, Damage 20 + 2/level) | C |
| Demonfire | Demonflame Renders (scythe) | +FireDamage; crit applies `enhancement_elemental_demonfire` (burn 5 s) whose script plays `DemonfireAOECEffect` (radius 900, Damage 100) with a fire burst | C (burst trigger timing U) |
| Lifebane | Lifebane (scythe) | +IceDamage; every hit applies `enhancement_elemental_lifebane`: slow +0.1 per hit up to 0.7, `mFreezeEffect` (4 s), `mHealthMaxRestore 0.2` (meaning U) | L |
| Absolution | Absolution (axe) | +IceDamage; `Chance = 20` → `enhancement_elemental_absolution_frost` (4 s, slow to 0.65 time scale, extra ice damage, `sBlastEffect` radius 300) | C |
| DarkTalons | Dark Talons (claws) | Its Ice Damage modifier has `Chance = 15` FreezeCEffect; script: hit on a target in state `Frozen` plays `mSmashCEffect` | C |
| Arcing | Demon Storm (scythe, 10%), Spear of Storms (polearm, 20%) | +LightningDamage; `Chance` → AOE radius 400, MaxTargets 2, beam + lightning damage; crit → `enhancement_elemental_storming` (4 s) | C |
| StaticShock | Static Blades (scythe) | +LightningDamage; crit → `enhancement_elemental_static_shock` (3 s, tick 0.4, 40% impact, 10% `staticShockTransfer` to 1 enemy within 900) | C |
| LichLightning | Lich Spines (tonfa) | +LightningDamage; crit → extra damage (1-3), `enhancement_elemental_shock` + `enhancement_lich_spines_buff` on you (Arcane, 5 s, max 3) | C |
| Shielding | Sunder (polearm) | crit → `enhancement_sunder_buff` on you: Defense + Resistance (armor table) for 7 s | C |
| Defile | Barbed Defilers (scythe) | crit with `Chance = 50` → `enhancement_elemental_defile` (10 s, enemy `DamageMod` reduced by `DefileDmgReduction`) | C |
| Skeletal | Skeletal Axe of Rending | script: on hit, if `IsCritical` → `addHealth(Damage...)` | L |
| SearingVenom | Achidna's Fangs (claws) | FireDamage 30; script: crit on a monster → `addHealth(Damage...)` | L |
| Bloodlust | Savagery (gauntlets) | `Attribute = HealthDamageRange, Value = 150`; no script effect | U (read as a damage-range widening) |
| Execution | Executioner's Hooks (claws) | script: hit with `IsMaxDamage` on a monster → adds `enhancement_executioner_buff` (CriticalChance 100) until the next crit, `bonusCooldown` timer | L |
| Fate | Guillotine (scythe) | equips `enhancement_guillotine_buff` (CriticalChance from `GuillotineCriticalChance`), `updateMods` with `getCurrentComboCount` on each hit | L |
| MightOfSaron | Fists of Saron (gauntlets) | each hit on a monster adds `enhancement_might_of_saron_buff` (CriticalChance +3, 5 s, container MightOfSaron); crit clears the container | L |
| GazeOfSaron | Fists of Saron | crit with stacks → `GazeCEffect` (ApplyDamage, fire HitInfo 1100) scaled from `BuffStack` / target `HitPoints` | U |
| Gnomad | Gnomad (scythe) | script rolls on hit and plays one of `sProcEffects`: fire, frost, shock (each with damage) or DamageMod 200 ("Item - Gnomad - Knockback Blast"); chance not decoded | L |
| MidasTouch | Goldbringer (scythe), Belial's polearm | script: hit on a Monster → `goldRoll`, spawns `item_coin_lurcher` based on damage / max health, laugh sound | L |
| BlackenedHeart | Black Demise (scythe) | onEquip/onUnequip set `MainPlayer.DisableWrathRegen`; item also has HealthSteal + HealingBonus | C |
| Mortis | Mortis (buckler) | script fires `death/mortis_projectile` (homing) on a roll when hitting, and while in `Melee - SP - Buckler - Guard` | L |
| Grim | Grim talisman | onEquip sets `MainPlayer.AltFormEnergyOnHitOverride` (value not decoded) | U |
| Demonheart | Demonheart talisman | onEquip sets `MainPlayer.CommonWeaponsGenerateAsPossessed` | L |
| Hoardseeker | Hoardseeker talisman | on kill: drops loot from `sLootTableMap[enemy class]` (Loot_Hoardseeker_Fodder/Soldier/Elite/Brute) | C |
| Blademaster | Blademaster talisman | onEquip adds `Item_Trainer_*_Temporary` move items (Quickfall, scythe and heavy moves, ...) | C |

## 5. Design

- **Hook** the item list entry builder (inline, `patches::kItemListEntry`, RVA 0x2BD550). After the game fills
  the object, find the item's special ability: the modifier labelled `$Item.Attributes.SpecialAbility`, key from
  its first attribute modifier's `DisplayedValueOverride` (plain memory reads + the game's own handle-to-string
  function 0x1400C1BFC, resolved from the builder's call at +0x8D). No special ability, or no explanation for it:
  the entry is not touched.
- **Append one paragraph to `description`**: `<game description>` + blank line + `<ability name>: <explanation>`.
  The ability name is the game's translation of the key (0x1400BAB90, `patches::kLocalize`), the explanation is
  English (table in `itemhelp.cpp`). If the game's description is a `$` key, it is translated first (the movie
  could not translate key + our text); if that lookup fails, or `description` is neither a string nor undefined,
  the entry is left alone. An empty description becomes just the explanation.
- No manual line wrapping: the description box is the panel's multi-line text (scrollable, "Scroll description"
  control), so it wraps at its real width in every language and resolution, and long text scrolls instead of
  being cut.
- Why not the other options:
  - Extra property rows (v1): fixed-width cells in a two-column grid; clipped and split (see History).
  - A new text field in the panel movie: needs the movie's clip names, fonts and layout; the movie could not be
    extracted (section 1), so position and size would be guesswork.
  - Richer Special Ability row value: the value cell is narrower than the label cell; any sentence is clipped.
- Unmatched ability keys are logged (`ItemHelp: no explanation for special ability "..."`, max 20).
- Crash guard: the post-processing runs under SEH; on an exception the entry stays as the game built it (logged
  once).

Several special abilities: an item has one "Special Ability" modifier per ability (Fists of Elhazar: GazeOfSaron
shown as "Elhazar's Glare" and MightOfSaron as "Elhazar's Might"; a possessed weapon one per carried-over ability),
and the panel shows one row each. Every one is explained, one paragraph each with its gold name, in the item's
order, repeats once (`SpecialAbilityKeys`, `itemhelplogic::UniqueAbilityKeys`). v0.6 explained only the first. All
25 `$Item.Attributes.Legendary.*` keys in scripts.obsp have an explanation (unit test).

## 6. Comparison rows

- The details builder's second loop (0x1402BEDCB) runs when the highlighted item is compared with another item
  (`r15` = compared item, not the highlighted one): for each of its modifiers whose `attributeID` is not in the
  first loop's ID list (`rbp+0x1A0`), it adds a row with the compared item's label, value 0 and a negative `diff`
  ("Health Per Kill 0", red arrow) **[C]**.
- DS2Fix hooks the builder again (`patches::kItemDetails`) and drops only the second loop's rows: `name` is not
  one of the highlighted item's own modifier labels (first 10 modifiers, `item+0x338[i]+0x330`), **and** `value` is
  zero ("0", "0%", ...), **and** `diff < 0`. (v1 dropped every row whose label was not a modifier label; that also
  removed the base rows such as "Damage (Fast)" / "Defense", which the builder makes from the item itself, not from
  a modifier. They have a real value, so they stay now, with their arrows.) The kept rows are copied into a new
  array (`root->CreateArray`, vtable 0x110, then GetElement / PushBack) and the new array replaces the old one only
  when complete; rows without a readable name are kept. Dropped labels are logged (first 10 panels). SEH guard.

## 7. Active menu window (menu scrolling off in the inventory)

- Script `WindowManager.pushWindow` / `swapWindow` / `popWindow` (bindings 0x140232D74 / 0x140232F08 /
  0x140232DF8) all end in **set-active-window 0x140233930** `(wm, WindowRef)`; push and swap first get the window
  with **get-window-by-name 0x140232F70** `(wm, WindowRef* out, const NameHandle* name)` **[C]**.
- DS2Fix hooks both (`kWindowByName`, `kWindowActivate`): it remembers the window objects returned for
  `ui_inventory/charactermenu_inventory` and which window was activated last. `itemhelp::InventoryOpen()` is true
  while an inventory window is in front; `menuscroll` then sends no arrow presses (mouse wheel, W / S, right
  stick), so the wheel no longer moves the item grid under "More Info". Pointers are only compared.
- The description's own scroll: on PC the movie hides the `dpad13` "Scroll description" prompt
  (`SH_NavigationBar.SetNavigationButton` returns early for `dpad13` when `getButtonPlatform` is PC), and the
  button maps to the input action `UI_UPDOWN_SECONDARY` (icon table in `scripts.obsp` at 0x9DB7B5), which seems to
  have no keyboard key **[L]**. Scrolling it with the wheel needs the description text field's path in the movie
  (set its `scroll` property), so it waits for the dump (section 8).

## 8. The inventory movie (dumped 2026-11-28)

Dump: `D:\dev\re\swf2\CharacterMenu_Inventory.swf` (+ `SH_CLIK_Library.swf`, which holds the shared components),
decompiled to `D:\dev\re\as2\CharacterMenu_Inventory`. Movie layout **[C]**:

- Root timeline frame 2 script; everything under `_root.m_PageMC`. The item panel is
  `m_PageMC.m_ItemSelection` (sprite 134): `m_ItemHeader` (-37.7, 405.4), `m_ItemStat1..4` at x -34.7 and
  `m_ItemStat5..8` at x 201.3, y 439.4 / 461.4 / 483.4 / 505.4 (two columns of four, class `SubHeader`: `text` =
  label, `subText` = value, `indicatorType` = diff), `m_LevelRequirement`, `m_MoreInfoMC` (-48, 438),
  `m_Inventory` (the grid, class `Inventory`), `m_PosssessedLevelUp`.
- `CallbackItemDetails(rows)` fills `m_ItemStat1..8` from the rows array (so at most 8 rows show; rows 9-10 of the
  builder are never visible) and hides the unused ones.
- `OnInventoryItemChange` (grid `itemChanged`): sets the header from `name`, `m_MoreInfoMC.m_DescriptionText.text`
  from `description`, then calls `getItemDetails` (-> details builder -> `CallbackItemDetails`).
- More Info: CONTEXT2 key-up toggles `m_MoreInfoMC._visible`. `m_DescriptionText` is a `ScrollingTextBox`
  (`m_Text` htmlText/autoSize/wordWrap, `m_BaseHeight`, `m_Scrollbar`); it scrolls on DPAD_DOWN / DPAD_UP input
  only (gamepad), by moving `m_Text._y` within `[-(m_Text._height - m_BaseHeight), 0]` and setting
  `m_Scrollbar.position`. The navigation bar hides the `dpad13` prompt on PC.
- Grid slots: `m_Inventory.m_InventoryListRenderer<i>.m_Slot`, class `InventorySlot` (SH_CLIK_Library sprite 253):
  `m_Frame` / `m_HL` / `m_Equipped` all `gotoAndStop(rarity + 2)` (the orange border of the equipped item is the
  `m_Equipped` clip in the rarity colour, shown when `equipped` and `displayStates`), `m_New`, `m_CanEquip`, and
  `m_TextField` at (11, 39): right-aligned `$MenuFontSmall` 18 px white, shows `data.text` (or `data.quantity`).

What DS2Fix does with it (all on the game thread, from the draw listener `hud::AddDrawListener`, only while the
inventory window is in front and only for the movie that has `_root.m_PageMC.m_ItemSelection.m_MoreInfoMC`, found by
probing drawn movies; the found root is forgotten on every window switch, and drawing proves it is alive):

1. **Wheel scrolls More Info**: while `m_MoreInfoMC._visible`, each wheel notch moves `m_Text._y` by a quarter of
   `m_BaseHeight` (min 12 px) within the box's range and updates `m_Scrollbar.position` exactly as the component
   does. menuscroll stays off in the inventory.
2. **Ability text in the panel**: a text field `m_ItemSelection.ds2Ability` (createTextField in the rows' own
   clip, at `getNextHighestDepth()`): multi-line, word wrap, `autoSize = "left"`, not selectable, with the property
   row label's own TextFormat and font embedding (`m_ItemStat1.m_TextField.getTextFormat()`, kept as
   `m_ItemSelection.ds2AbilityFmt`; the More Info description's format is the fallback). Placement, from the
   measured row clips and the panel background (unnamed clip; from the SWF: x -69..452, bottom 566 in
   `m_ItemSelection` coordinates):
   - first choice, fewer than 8 rows shown: the free part of the right column (from row 5's top when no right row
     is shown, else under the lowest shown right row), up to x 411;
   - else (or when the text doesn't fit there even at 75 %): under all shown rows, across both columns, up to x 411;
   - both down to y 542 (`itemhelplogic::InventoryAreas`, `kInventoryTextRight` / `kInventoryTextBottom`): the
     background shape reaches 452 / 566, but its frame covers the outer ~29 / ~20 units (screenshots: Guillotine's
     text on the right frame, Possessed Double Scythes' second line under five rows cut by the bottom frame).
   If the text is taller than that, the font size steps down to 75 %; if it fits in no area, the last one is used
   and a backing clip (`ds2AbilityBg`, the panel's black at 90 %) covers from y 542 (the frame's lower strip too)
   down under the text, so nothing is cut. The sacrifice panel's note goes beside the candidate's name on the header
   line first when it doesn't fit under six rows, and only then does the same (`ds2SacrificeBg`, from its
   background's bottom 652 - 24).
   Re-laid out when the item or the number of shown rows changes. Visible when the item has a special ability, a
   row is shown, the panel is visible and More Info is closed.
   v1 bug (field never visible): the "level-up popup shown" check used `m_PosssessedLevelUp._visible`, but that
   clip is an animation parked on an empty frame 1 and is always `_visible`; the check is gone.
   Logged: rows, background, parent path / depth / format, area and final field bounds per layout, and the
   field's `_visible` / `_alpha` on show / hide.
3. **Equipped marker**: in the item list entry hook (inventory only), an entry with `equipped = true` and no
   `quantity` / `text` gets `text = "E"`, which the slot shows in its corner text field (where stack counts go).
   The movie's own border is unchanged.

## 9. To verify (in game)

1. Panel text: position under the rows, font matches the description, nothing cut, hidden for items without a
   special ability and while More Info is open; follows mouse and keyboard / controller highlight changes. Log:
   `ItemHelp: panel row i at ...`, `ability text area ...`, `panel text field created (font ...)`,
   `panel text N px high at size S ...` (`DOES NOT FIT` if even 60 % was too big).
2. More Info: the wheel scrolls the description and the scroll bar follows. Log: `More Info wheel: ...`.
3. Grid: equipped items show "E" in the bottom-right corner. The overview page's category slots may show it too
   (they show the equipped items).
4. Comparison rows (confirmed working) and the More Info paragraph (confirmed) unchanged.

## 10. What the user should check in game

- Inventory, highlight a weapon with a special ability: the explanation shows under the property rows (no More
  Info needed), complete, in the panel's font; moving to an item without one hides it; it follows mouse hover and
  arrow keys / controller.
- Press More Info: the explanation under the rows hides, the description shows; scroll it with the mouse wheel.
- Grid: the equipped weapon / armour piece has a small "E" in its bottom-right corner.
- Send `DS2Fix.log` (the `ItemHelp:` lines) so the placement can be tuned.

## 11. Items that scale with Death's level

Some items keep following Death's level; nothing in the game's text says so. DS2Fix adds
"Scales with Death's level." to their help
text (the panel text under the rows and the More Info description, the same path as the special ability
explanation; one line each when an item has both).

### Mechanism **[C]**
- An item's level is the object level `[item+0xA4]` (getLevel = vtable slot 0x250, the base 0x140131890 in every item
  vtable; setLevel slot 0x248). The panel's "Level" is `ItemDesc.LevelRequirementOffset (desc+0x270) + getLevel`,
  at least 1 (0x1405C3810). Nothing native re-levels an item afterwards. The ways an item gets its level:
  - **Rolled when it drops / is bought** (all generated loot): the item generator (0x14059A87C) calls setLevel with
    the generated level when the ItemDesc's `UseGeneratedLevel` (desc+0x278, default true) is set. Fixed afterwards.
  - **Template level**: `UseGeneratedLevel = False` items (legendaries, DLC gear) keep their template's `Level`
    (e.g. Bheithir's Talons 15).
  - **Once on pickup**: `SetToDeathsLevelOnPickup` (item+0x30C, Item property) makes Item::onPickup (0x1405C27E4)
    call `setLevel(owner.getLevel())` once. Set on `weapon_dlc_hammer_p01`, `weapon_dlc_hammer_q01`,
    `weapon_dlc_axe_p01` (false on `weapon_dlc_mace_p01`, `armor_gloves_dlc_c01`). Levelled once, not scaling.
  - **Keeps scaling: the item's own script.** A few item script classes (scripts.obsp bytecode) do, in `onAttach`:
    `this.Level = getPlayer().Level; for (mod in this.Modifiers) mod.Level = this.Level + mod.LevelOffset;` and
    `MainPlayer.attachEventHandler(this)`. onAttach runs whenever the item object is set up: when it is picked up /
    given, and on every save load. `armor/armor_abyssal_base` (all Abyssal armor pieces) also has an `onLevelUp`
    handler doing the same with `MainPlayer.Level`, so it follows each level up at once; the weapons have no
    onLevelUp in their class chain (weapon_base / weaponclass_*), so they catch up with Death on the next load.
- There is no item flag for this: it lives in the class scripts, so DS2Fix uses a list generated from scripts.obsp
  by `tools/scalingitems.py` (bytecode pattern `this . Level = (getPlayer() | MainPlayer) . Level` in an item
  package, inherited by subclasses) into `src/fixes/scalingitems_list.h`, and matches the item's script class name
  (object vtable 0x08 -> class, class vtable 0x10 -> Name) against it.
- **Chaos Fang** is the second kind: `weapons/weapon_scythe_chaos_fang` has no template Level, `UseGeneratedLevel =
  False`, no SetToDeathsLevelOnPickup; its script's onAttach sets it to Death's level. It keeps scaling, updated on
  every save load. Seen in the user's save (dssave0.dsav, item level = the byte after the class name): at one autosave
  Death 28 / Chaos Fang 27, at the next one Chaos Fang 28; Mortis and Abyssal Hands 28 too, Bheithir's Talons stays
  15, `weapon_dlc_hammer_q01` (SetToDeathsLevelOnPickup) stays at its pickup level 27.
- Possessed weapons do not scale (their level comes from feeding); no talisman scales.

### The items (generated by `python tools/scalingitems.py`)

| Item | Class | Type | Re-levelled |
|---|---|---|---|
| Chaos Fang | `weapons/weapon_scythe_chaos_fang` | weapon (scythe) | on load (pickup, save load) |
| Demon Storm | `weapons/weapon_scythe_demon_storm` | weapon (scythe) | on load |
| Skeletal Axe | `weapons/weapon_axe_skeletal_axe` | weapon (axe) | on load |
| Abyssal Axe | `weapons/weapon_axe_forgedungeon` | weapon (axe) | on load |
| Abyssal Hammer | `weapons/weapon_hammer_forgeboss` | weapon (hammer) | on load |
| Hell Maul | `weapons/weapon_hammer_hell_maul` | weapon (hammer) | on load |
| Belial | `weapons/weapon_polearm_belial` | weapon (polearm) | on load |
| Mortis | `weapons/weapon_buckler_mortis` | weapon (buckler) | on load |
| Dark Talons | `weapons/weapon_claws_dark_talons` | weapon (claws) | on load |
| Ice Reaver | `weapons/weapon_tonfa_ice_reaver` | weapon (tonfa) | on load |
| Ice Dragon | `weapons/weapon_tonfa_icedragon` | weapon (tonfa) | on load |
| Abyssal Body | `armor/armor_body_abyssal_a01` | armor (chest) | on load and at every level up |
| Abyssal Feet | `armor/armor_feet_abyssal_a01` | armor (boots) | on load and at every level up |
| Abyssal Hands | `armor/armor_hands_abyssal_a01` | armor (gloves) | on load and at every level up |
| Abyssal Shoulder | `armor/armor_shoulder_abyssal_a01` | armor (shoulders) | on load and at every level up |

(`armor/armor_abyssal_base`, their base class, is in the list too.) Names are from the items' Description keys.
Dark Talons in the user's save sat at level 1 in a non-gear container (not attached there).

### Probe
`DS2Fix_itemhelptest` (src/itemhelptest.cpp, `delay=`, `wait=`): logs every gear item with class, level, Death's
level, scaling yes/no and its help; FAILs when an owned scaling item is not at Death's level, lacks the line, or a
non-listed item has it. With `wait=` it also waits for the help text under the rows of another item screen.

## 12. Merchants and the other item screens

The panel text (section 8) was only in the inventory; the More Info paragraph was everywhere already (one list
entry builder for all screens). The merchant movies (`ui_merchant/MerchantMenu`, `ui_merchant/BlackrootMenu`,
`ui_merchant/TrainerMenu`, `ui_vulgrim_menu/VenderMenu`, `ui_merchant/genericitempopup`, `ui_tome/tomemenu`,
`ui_chronicle/ChronicleMenu_QuestInventory`, `ui_core/InventoryOverlayMenu`, ...) are **not dumped**.
- The item details builder hook gets the screen's MovieRoot (`movie+0x18`), the item (help text) and the rows it sent
  (their labels, keys and translations). Outside the inventory window this goes to a per-movie state (3 kept).
- v0.5/v0.6 then walked every clip of that movie (`getInstanceAtDepth` over all depths, `_target`, `getBounds`) to
  find the rows. That walk faulted inside the game's Invoke (exe+0xC5A17E, a null read in the clip lookup) when
  Vulgrim's shop switched to Sell and with the tome open (2026-12-02, caught; "exception in the item panel code of
  another screen"), most likely also the game crash with the same address that day, and never found a panel in any
  logged session. **Removed.**
- Now only the panel layout of the dumped inventory movie is looked for, at fixed paths
  (`_root.m_PageMC.m_ItemSelection` / `_root.m_ItemSelection` holding `m_ItemStat1..8`, `m_MoreInfoMC`), with plain
  variable reads (`_currentframe`, the rows' text fields), and only 0.5 s after the screen's last details build or
  window switch (its lists are built by then). The rows' clip must hold a row whose label is one of the sent rows
  (itemhelplogic::PickRowParent). A screen without that layout gets no panel text, only the More Info paragraph.
- Where found: a text field `ds2Help` in that clip, under the lowest shown row, across all rows' width, with the row
  label's TextFormat. Hidden when the item has no help, no row is shown, or the layout's `m_MoreInfoMC` is shown.
  Looked for again after window switches and when the panel's clips are gone.
- Logged: `ItemHelp: panel rows in <path> (...) in <movie url> (window <name>)`, `no known item panel layout in ...`,
  `panel text field ...`, `panel text for N rows at ...`, `panel text shown|hidden in ... (window ...)`.
- Probe: `DS2Fix_itemtexttest` with `screens=<s>` watches the shops / tome after its menu parts and fails on any
  exception caught in the panel code.
- Not covered: the possessed weapon upgrade's sacrifice list (inventory movie, `_root.m_PossessedFeedInterface`)
  already shows DS2Fix's carry-over note in the free right column of its rows (sacrifice.cpp, sacrificelogic::PlaceNote; under the rows it ran onto the panel's lower frame); its More Info has the paragraph.

## 13. Formatting and fit

- The help is built as html (itemhelplogic.h `AbilityParagraph` / `ScalingParagraph` / `Colorize`). The More Info
  description shows it as html (`ScrollingTextBox`: `m_Text.htmlText = text`, decompiled SH_CLIK_Library; that field
  comes from the SWF with its own font). DS2Fix's own panel fields (`ds2Ability`, `ds2Help`) are **not** html fields:
  `itemhelplogic::HtmlToSpans` turns the html into plain text plus colour spans, the text is set with the row label's
  TextFormat (`setNewTextFormat`, `.text`) and each span gets `setTextFormat(begin, end, format)` with its colour
  (`SetHelpText` in itemhelp.cpp). v0.5.0 set `htmlText` on them: Scaleform's html parser starts a created field's text
  from the field's creation defaults, not from `setNewTextFormat`, so the text was in a font the movie doesn't embed
  and in black: the plain words were invisible and the coloured ones drew as rows of small boxes (user screenshot of
  GnoMAD Scythes: "You Mad?" and "freeze" as dots, nothing else). The body colour was also read from row 1's value,
  which is the comparison's red / green when that row compares a stat; it is the value white now. Colours, from the game's
  UI: the ability name in the gold of legendary item names (#EDE27C, measured in the inventory and merchant
  screenshots), the "Scales with Death's level" label in the row label colour (#8B88B9), Fire / Ice / Lightning /
  Arcane words in element colours (#FF9A4D / #9EE6FF / #8FB4FF / #C99BFF), numbers, chances and durations ("10%",
  "10-20%", "+3%", "5s") in a softened stat-arrow green (#8CF08C), key terms (critical hit, Critical Chance, Wrath,
  Life Steal, Defense, Resistance, heal, kill, gilt, combo count, loot, ...) in a light accent of the label colour
  (#BEBBEA). The body of DS2Fix's panel text takes the row value colour (`m_SubTextField.textColor`, white); in More
  Info it keeps the description's colour. `&`, `<`, `>` are escaped.
- The game's own "Special Ability: <name>" row value (plain text field `m_SubTextField`) is recoloured gold with
  `textColor` while the row shows the Special Ability label (inventory and run-time panels; re-applied every frame,
  since the movie refills the rows on each highlight).
- Fit: the inventory panel's right column is 209.7 x 120.6 px at the row font ($MenuFontSmall 14 px, ~17.7 px per
  line; measured in game): from row 5 (x 201.3) to x 411 (`itemhelplogic::kInventoryTextRight`), where the game's
  "Level" text ends. Wrapped at the row cell's edge (433.9) the text touched the panel's ragged frame (user screenshot,
  Guillotine), whose dark inner area ends near x 423 although the background shape reaches 452. The sacrifice panel's
  note keeps the same inset from its background's right bound (`kFrameTextInset`, 41). A unit test wraps every
  explanation (with the game-style name) plus the scaling line at 29 characters per line (7 px a character,
  conservative; about 6 measured) and requires at most 6 lines (5 for the ability alone).
  Demonfire was shortened to fit. Beyond that the field still never cuts: it shrinks to 75 % and the panel's backing
  extends below it; with 5+ rows it spans both columns; More Info scrolls.
