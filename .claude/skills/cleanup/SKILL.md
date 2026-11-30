---
name: cleanup
description: Clean up the player-facing files of DS2Fix — remove extra, stale or developer-only content from DS2Fix.ini and bring README.md and docs/features.md up to date with the code. Use when the user asks for a cleanup, after a feature or fix changes settings or behaviour, and before tagging a release.
---

# Cleanup: DS2Fix.ini, README.md and docs/features.md

`DS2Fix.ini`, `README.md` and `docs/features.md` (as `FEATURES.md`) ship in the release zip, so players read them. Keep them short, true and free of
developer leftovers. Work on a branch (`chore/cleanup` or as part of the feature branch), then follow the commit
skill (types: `docs` for README/docs-only, `chore`/`update` for the ini).

## 1. Collect the facts from the code

- Every key the code reads: `grep -rn "config::Get" src` plus the `kSection, L"..."` calls in each fix.
- The menu registry: `src/settings.cpp` (labels, defaults, ranges, which settings need a restart).
- What each fix actually does: the fix's header comment, `git log`, and what the user confirmed in game.

## 2. DS2Fix.ini — keep only what a player needs

Remove:
- **Developer or test switches** (`[Test]`, diagnostics, fault injection, anything that only changes logging or
  fakes values). Players never need them. Once the fix they test is confirmed working, remove them from the
  code as well, not just the ini.
- **On/off switches for fixes that only prevent a crash or freeze** (crash guards, the loading-screen FPS cap).
  These are fixes, not preferences: make them always on and drop the setting.
- **Dead keys**: keys no code reads anymore (renamed or removed settings).
- **Implementation detail** in comments: addresses, function names, hook mechanics, "likely cause" guesses that
  have since been confirmed or disproved.
- **Stale statements**: e.g. "changes apply after a restart" for settings the menu applies live, old option
  names, old defaults.
- Duplicate explanations (say a thing once; e.g. key names are listed once and referred to).

Keep and check:
- Every key in the `settings.cpp` registry, with the registry's default value.
- One short plain-language block per section: what it does, what the values mean, allowed range, and whether a
  restart is needed (only if it is).
- The header: how to edit, that the F2 menu changes the same settings, that deleting the file is safe.

## 3. README.md and docs/features.md — true, current, and in order

- **README.md stays short** (~80 lines): intro, install, a bulleted feature list grouped by theme (one plain line
  per feature, no settings keys), settings, reporting a problem, links. Remove lines for removed
  features; move anything long to the docs.
- **docs/features.md**: the full table, one row per fix or feature, notes name the ini section. No rows for removed features, no option names that no
  longer exist. Player-facing detail sections (graphics presets, cheats, restoring a backup, camera editor) live here.
- **docs/development.md**: build, testing, code layout and the "How X works" sections. They describe the current code
  (addresses, hooks); delete sections for code that was removed. Build requirements match `CMakeLists.txt`.
- No duplicated paragraphs, no TODO notes, no references to branches or commits.

## 4. Verify

- `build.bat` passes. The settings tests enforce that every shipped ini key is in the menu registry (and vice
  versa) with matching defaults, so any leftover developer key in the shipped ini fails the build.
- Update the player's installed ini the same way (keep their values, drop removed keys), only while the game is
  not running.
- Show the user a short list of what was removed or rewritten, then commit, merge, and release per the commit
  skill (README/ini-only changes don't need a release on their own; they go out with the next one).
