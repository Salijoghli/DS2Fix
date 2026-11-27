# Item property explanations

Goal: when an item is highlighted in the inventory (and the other item screens), explain what its properties do,
first of all its named **Special Ability** (Bheithir's Fire, Midas Touch, ...), then the regular stats (Life Steal,
Critical Damage, ...).

Status: implemented statically (`src/fixes/itemhelp.cpp`), **untested in game**. The inventory movie is not
dumped yet, so the on-screen layout (how many rows fit, how wide a row is) is assumed. See "To verify".

Confidence tags: **[C]** confirmed from code/data, **[L]** likely, **[U]** unverified/inferred.

## 1. Where the property rows come from

### Movie
- The inventory page is the movie **`ui_inventory/CharacterMenu_Inventory`** (script class `CharacterMenu_Inventory`,
  `scripts.obsp` around 0x51EF64; opened by `CharacterMenu.SelectCategory("inventory")` via
  `WindowManager.swapWindow`) **[C]**. It is **not dumped** (`D:\dev\re\swf` has MoveList/Skills/... but not this
  one; there is no `040_CharacterMenu_Character` either, 040 is MenuTransition). **Dump it** with the research
  build (branch `research/map`, `DS2Fix_dumpswf` in the game folder): open the inventory, highlight an item with a
  special ability, then dump. Also worth dumping: `ui_inventory/CharacterMenu_Character` (character page).
- The inventory script sets navigation buttons `context2 = $UI.Character.Inventory.Nav.MoreInfo` and
  `dpad13 = $UI.Nav.ScrollDescription` **[C]**: the panel has a "More Info" view with a scrollable description.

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
- Related builders (not hooked): 0x1402BD550 builds the item list object (`name` from item vtable 0x4F0, `description`
  from item vtable 0x4B0, `image`, `rarity`, `levelRequirement`, `color`, `container`, `possessed*`, ...);
  0x1402BF9A8 builds the player stat block `Stat0..Stat9` + `Label`/`Diff` (Level, Experience, weapon DPS) **[C]**.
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

## 3. Property types (all `$Item.Attributes.*` keys in the game data)

Regular: AltFormDefense, Arcane, ArcaneCriticalChance, ArcaneCriticalDamage, CriticalChance, CriticalDamage,
Damage, DamageFast, DamageMod, DamageRange, DamageSlow, Defense, ElementalDamageMod, ExecutionChance, Experience,
FireDamage, FrostDamage, GiltFound (CurrencyMod), HealingBonus (HealthMod), Health, HealthDamageRange,
HealthOnCrit, HealthOnExecution, HealthPerHit, HealthPerKill, HealthRegen, HealthSteal (Life Steal), IceDamage,
InfernoDamage, KnockbackBonus, LightningDamage, MeleeDamageMod, OmegaFire, PiercingDamage, RangedDamage,
RangedDamageMod, ReaperEnergy, ReaperEnergyOnCrit, ReaperEnergyOnExecution, ReaperEnergyPerHit (AltFormPerHit),
ReaperEnergyPerKill, ReaperRegen, Resistance, ScytheDamageMod, ShockDamage, SnareResistance, SpecialAbility,
Strength, StrengthBonus (MeleeStrengthMod), Thorns, Wrath, WrathCost (WrathCostMod), WrathOnCrit,
WrathOnExecution, WrathPerHit, WrathPerKill, WrathRegen, WrathSteal.

Special abilities (`$Item.Attributes.Legendary.*`), 25: Absolution, Arcing, BheithirsFire, BlackenedHeart,
Blademaster, Bloodlust, DarkTalons, Defile, Demonfire, Demonheart, Execution, Fate, GazeOfSaron, Gnomad, Grim,
Hoardseeker, LichLightning, Lifebane, MidasTouch, MightOfSaron, Mortis, SearingVenom, Shielding, Skeletal,
StaticShock.

Regular stat explanations are the usual meaning of each stat **[U]** (how a percent is applied, e.g. Life Steal as
a share of damage dealt, was not traced in the exe; the attribute names are registered as HitInfo properties at
0x14067934D etc., the arithmetic is elsewhere).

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

- **Hook** the builder (inline, `patches::kItemDetails`, RVA 0x2BE52C). After the game fills the array, read each
  row's `name` / `value` (GetElement + GetMember) and **append rows** `{ name: <explanation text>, attributeID: -1,
  value: "" }` built with the movie's own CreateObject / PushBack.
- Special ability: matched by `name == $Item.Attributes.SpecialAbility`, ability from `value` (key suffix or
  translated text, compared as lowercase letters/digits, so "Bheithir's Fire" and `...Legendary.BheithirsFire` both
  match). Unmatched values are logged (`ItemHelp: no explanation for special ability "..."`, max 20).
- Regular stats: one short line per distinct key (`[ItemHelp] Stats = 1`, default on; F2 menu "Inventory").
- Text is wrapped at 36 characters per row; special-ability lines come first, then stat lines; the array is never
  grown beyond 10 rows (the builder's own cap), so special-ability help wins when space is short.
- Why rows and not the `value` text: the label/value are separate columns, `name` is a translation key (appending
  to it would break the translation), and the value column is short. Why not a new text box: needs the movie's
  clip names, fonts and layout (not dumped). Why not the description: "More Info" is an extra step, and the
  description is per item, not per property.
- Crash guard: the post-processing runs under SEH; on an exception the panel stays as the game built it (logged
  once). Non-array output or an empty array is left alone.

## 6. To verify (after dumping `ui_inventory/CharacterMenu_Inventory`)

1. How the panel draws the rows array: number of row clips (assumed 10), label width (36 characters assumed),
   whether long labels are clipped or wrap, whether `attributeID = -1` is harmless (icon/colour lookups).
2. Whether the Special Ability `value` is the key or translated text (both handled).
3. Whether the movie translates `name` itself (plain English text without `$` must pass through unchanged).
4. If rows don't fit, switch to a dedicated text field (create it in the movie, or reuse the description box).

## 7. What the user should check in game

- Inventory: highlight Bheithir's Talons (or any item with "Special Ability"): explanation lines appear under the
  properties; text not cut off; nothing overlaps; mouse and keyboard/controller selection both update it.
- An item with Life Steal / Critical Chance / Wrath Steal: one explanation line per property; `[ItemHelp] Stats = 0`
  (F2 menu) removes them.
- Merchant (Vulgrim) and the comparison panel look sane.
- `DS2Fix.log`: `ItemHelp: installed`, `ItemHelp: added N explanation rows ...`; any `no explanation for special
  ability` lines (send them so the table can be extended).
