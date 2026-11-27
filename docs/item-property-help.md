# Item special ability explanations

Also here: dropping the comparison rows for properties only the equipped item has (section 6) and turning DS2Fix's
menu scrolling off in the inventory grid (section 7).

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

## 6. Comparison rows

- The details builder's second loop (0x1402BEDCB) runs when the highlighted item is compared with another item
  (`r15` = compared item, not the highlighted one): for each of its modifiers whose `attributeID` is not in the
  first loop's ID list (`rbp+0x1A0`), it adds a row with the compared item's label, value 0 and a negative `diff`
  ("Health Per Kill 0", red arrow) **[C]**.
- DS2Fix hooks the builder again (`patches::kItemDetails`) and keeps only rows whose `name` is one of the
  highlighted item's own modifier labels (first 10 modifiers, `item+0x338[i]+0x330`, exactly what the first loop
  writes as `name`). The kept rows are copied into a new array (`root->CreateArray`, vtable 0x110, then GetElement
  / PushBack) and the new array replaces the old one only when complete; rows without a readable name are kept.
  Real comparisons (rows of the highlighted item with their `diff` arrow) are untouched. SEH guard as above.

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

## 8. Next: dump the inventory movie

Needed for: the special ability text directly in the panel (no More Info), a clear equipped marker in the grid,
and wheel scrolling of the More Info description. The user approved runtime-created clips / text fields positioned
from measured clip bounds; all of that needs the movie's clip paths, which only a dump gives.

Quickest way (no special build): the memory dumper `D:\dev\re\dumpswf.py` reads every movie from the running
game.

1. Start the game normally (current DS2Fix is fine), load a save, open the menu (O) > Inventory.
2. Highlight a weapon with a special ability, press **More Info**, leave the inventory open. Optionally also have
   compared an item once (so the comparison layout is loaded).
3. While the game stays on that screen, run:
   `D:\dev\re\venv\Scripts\python.exe D:\dev\re\dumpswf.py D:\dev\re\swf_inventory`
   (files are named `GFX_<size>_<hash>.swf`).
4. Find the inventory movie: the one containing `getItemDetails` / `CharacterMenu_Inventory`, e.g.
   `findstr /m getItemDetails D:\dev\re\swf_inventory\*.swf`.
5. Decompile its ActionScript with FFDec:
   `D:\dev\tools\ffdec\app\ffdec-cli.exe -export script D:\dev\re\as\CharacterMenu_Inventory <file>`
   (the other folders in `D:\dev\re\as` were made the same way).

Fallback: the research build (branch `research/map`, `src/research/swfdump.cpp`) dumps every movie file as the game
opens it: build it, put its `dinput8.dll` in the game folder with an empty file `DS2Fix_dumpswf` next to the exe,
open the inventory, quit; files are in `DS2Fix_swf\`. Restore the normal DS2Fix DLL afterwards.

What to read in the movie: the item panel clip (property row clips and their text format, the description text
field and its scroll bar, the More Info toggle), the grid item renderer (how `equipped`, `color`, `isNew` are drawn:
the orange border), and the input handler for `UI_UPDOWN_SECONDARY`.

## 9. To verify (in game)

1. Where the panel shows `description` (confirmed: in the "More Info" view).
2. Comparison: rows for properties only the equipped item has are gone; the highlighted item's rows keep their
   arrows. Log: `ItemHelp: dropped N comparison rows ...`.
3. Inventory: mouse wheel / W / S / right stick no longer move the grid; other menus still scroll. Log:
   `ItemHelp: inventory window active (menu scrolling off there)`.
4. Merchant, chronicle and tome item panels use the same builders: check they look right.

## 10. What the user should check in game

- Inventory, More Info on an item with a special ability: description ends with the ability paragraph (works).
- Compare a weapon with the equipped one: no more "Health Per Kill 0" / "Critical Damage 0%" red rows; rows like
  "Damage 78-90" with arrows still there.
- Inventory: the mouse wheel does nothing to the grid (W / S and the right stick neither). Other menus (options,
  key bindings, quests) still scroll with the wheel.
- Merchant (Vulgrim) panel: comparisons look right.
- `DS2Fix.log`: `ItemHelp: installed (description on, comparison rows on, window tracking on)`.
