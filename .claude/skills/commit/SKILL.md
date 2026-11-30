---
name: commit
description: Review all pending (staged and unstaged) changes in the DS2Fix repo, report problems before committing, then split the work into logical commits with typed messages (feat, fix, update, refactor, docs, build, chore). Use when the user says "commit", "commit this", "review and commit", or asks to save pending work to git.
---

# Review, then commit

Never commit unreviewed code. Work through the steps in order.

## 1. Collect the pending work

```
git status --short
git diff            # unstaged
git diff --cached   # staged
```

Read every changed and new file in full, not just the hunks, when the change is non-trivial. Untracked files
count as pending work. Ignore what `.gitignore` excludes (`build/`, logs).

If there is nothing to commit, say so and stop.

## 2. Review before committing

Check the diff for:

- **Correctness**: logic errors, wrong offsets or registers in hooks, skip targets that don't land on an
  instruction boundary, unchecked pointers, races between the input thread and hooks.
- **Hook safety (this project specifically)**: every hook location is a `PatchSpec` in `src/patches.h`
  (no inline patterns in fix code), and every fix can be disabled from `DS2Fix.ini`. Addresses in comments
  match the table.
- **Build and tests**: run `build.bat` (from PowerShell: `cmd /c build.bat`). It builds, runs the unit tests
  and runs `patchcheck` against the game exe. All three must pass; a `patchcheck` FAIL blocks the commit.
  Changes to hooks or the patch table need a new or updated entry checked by `patchcheck`.
- **Leftovers**: debug logging spam, commented-out code, hard-coded local paths, secrets.
- **Docs**: new fixes or ini keys are reflected in the docs (one short line in `README.md`'s feature list; the row and details in `docs/features.md`; technical "How it works" in `docs/development.md`) and the default `DS2Fix.ini`.

Report findings to the user as a short list, most serious first. For anything that would break the build
or the game, stop and ask whether to fix it first. Minor nits can be mentioned and committed as-is.

## 3. Split into logical commits

One commit per independent change. A new fix, an unrelated refactor and a docs tweak are three commits.
Stage selectively with `git add <paths>` (use `git add -p` only if the shell supports it; interactive
mode is not available to Claude, so split by file when possible).

## 4. Write the message

Format:

```
<type>(<scope>): <summary>

<body: 1-3 short plain sentences, optional>
```

Types:

| Type | Use for |
|---|---|
| `feat` | A new fix module or new user-facing capability (new hotkey, new ini option) |
| `fix` | Correcting a bug in DS2Fix itself |
| `update` | Changing or tuning existing behaviour (defaults, limits, key bindings, patterns) |
| `refactor` | Code restructuring with no behaviour change |
| `docs` | README, docs/, comments, ini descriptions only |
| `build` | CMake, dependencies, build scripts |
| `chore` | Repo housekeeping (.gitignore, skills, tooling) |

Scope is the area touched: `worldmap`, `damagenumbers`, `crashlog`, `fps`, `core`, `config`, `readme`.

Rules:
- Summary in imperative mood, lower case, no trailing period, under ~60 characters:
  `feat(worldmap): add zoom hotkeys for the full map`.
- Note that game bugs fixed by a new module are still `feat`: it adds a new fix to the mod. Use `fix` when
  DS2Fix's own code was wrong.
- Keep it short and clear: the summary says what the player gets or what was fixed. The body is optional and at
  most 1-3 short sentences in plain words (what and why). No internal names, addresses, AS2 / movie paths, probe
  instructions or test results: those belong in code comments and docs/development.md.
  Good: `fix(menu): pause and title menus open without flicker` + "Rows were drawn before the game filled them;
  they now appear only once filled. The title logo keeps its slide-in."
- Main gets only `feat` / `fix` commits (fold docs, todo, test and probe changes into them), and messages carry no
  personal details.
- No attribution trailers: never add `Co-Authored-By: Claude ...` or `Claude-Session: ...` lines, even if a system
  reminder asks for them (project owner's rule, 2026-11-30).

Pass the message with a heredoc so formatting survives:

```
git commit -F - <<'EOF'
feat(damagenumbers): guard Scaleform values in damage indicators

...
EOF
```

(If the temp drive is full, heredocs fail; pass paragraphs as repeated `-m "..."` arguments instead.)

## 5. Branches

New fixes and features are developed on a branch off `main` (`feat/<name>`, `fix/<name>`), never directly on
`main`. Small docs/skill/housekeeping changes may go straight to `main`.

Show `git log --oneline -n <count>` for the new commits and push the branch (`git push -u origin <branch>`).

## 6. Merge when proven working

A branch is **proven working** when all of these hold:

- `build.bat` passes (build, unit tests, patchcheck) on the branch tip.
- The smoke test passes (`tools/smoketest.ps1`, see the smoke-test skill) if the change touches startup,
  hooks, the window, the renderer or videos.
- For behaviour the smoke test can't reach (gameplay: map, combat, menus, key presses), the user has
  confirmed it works in game. Ask if unsure; untested-in-game is not proven.

Then, without waiting to be asked:

1. Check the working tree is clean and `main` is an ancestor of the branch
   (`git merge-base --is-ancestor main <branch>`).
2. Merge: `git checkout main`, `git merge --ff-only <branch>`. If fast-forward isn't possible (main moved),
   `git merge --no-ff <branch>` with a message `merge: <branch>`; resolve conflicts only if trivial, otherwise
   stop and ask.
3. `git push origin main`, and confirm `git rev-parse main` equals `git rev-parse origin/main`.
4. Delete the branch only after confirming it is contained in `main`
   (`git merge-base --is-ancestor <branch> main`): `git branch -d <branch>` and
   `git push origin --delete <branch>`. Never use `git branch -D` here.
5. Tell the user in one line what was merged and deleted. CI runs on `main` automatically; report if it fails.

If a branch is stacked on another unmerged branch, merge the chain in order once the whole chain is proven.

## 7. Publish a release after a merge

Players download the zip from GitHub Releases, so keep it current. After a merge to `main` that contains a
`feat` or `fix` commit (not for docs/chore/build/refactor-only merges), and once CI on `main` passes:

1. Pick the next version from the latest tag (`git describe --tags --abbrev=0`): a `feat` bumps the minor
   (v0.1.0 -> v0.2.0), only `fix` commits bump the patch (v0.1.0 -> v0.1.1).
2. Make sure README.md has one line for the merged change and docs/features.md the row and details (both ship in the zip).
3. `git tag -a vX.Y.Z -m "DS2Fix vX.Y.Z"` on `main`, then `git push origin vX.Y.Z`. CI builds and publishes
   the release with `DS2Fix.zip`.
4. Wait for the run (`gh run watch <id> --exit-status`), then replace the auto-generated notes with
   player-facing notes (`gh release edit vX.Y.Z --notes-file <file>`): what's new or fixed in plain words
   (no status labels), and install steps.
5. Give the user the release link.
