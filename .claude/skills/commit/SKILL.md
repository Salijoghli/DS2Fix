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
- **Docs**: new fixes or ini keys are reflected in `README.md` and the default `DS2Fix.ini`.

Report findings to the user as a short list, most serious first. For anything that would break the build
or the game, stop and ask whether to fix it first. Minor nits can be mentioned and committed as-is.

## 3. Split into logical commits

One commit per independent change. A new fix, an unrelated refactor and a README tweak are three commits.
Stage selectively with `git add <paths>` (use `git add -p` only if the shell supports it; interactive
mode is not available to Claude, so split by file when possible).

## 4. Write the message

Format:

```
<type>(<scope>): <summary>

<body: what changed and why, wrapped at ~72 columns>
```

Types:

| Type | Use for |
|---|---|
| `feat` | A new fix module or new user-facing capability (new hotkey, new ini option) |
| `fix` | Correcting a bug in DS2Fix itself |
| `update` | Changing or tuning existing behaviour (defaults, limits, key bindings, patterns) |
| `refactor` | Code restructuring with no behaviour change |
| `docs` | README, comments, ini descriptions only |
| `build` | CMake, dependencies, build scripts |
| `chore` | Repo housekeeping (.gitignore, skills, tooling) |

Scope is the area touched: `worldmap`, `damagenumbers`, `crashlog`, `fps`, `core`, `config`, `readme`.

Rules:
- Summary in imperative mood, lower case, no trailing period, under ~60 characters:
  `feat(worldmap): add zoom hotkeys for the full map`.
- Note that game bugs fixed by a new module are still `feat`: it adds a new fix to the mod. Use `fix` when
  DS2Fix's own code was wrong.
- The body explains *why* and anything non-obvious (game addresses, what was verified, what is untested).
  Say plainly if a change is untested in-game.
- End every message with the attribution trailer given in the session's system reminder, if there is one.

Pass the message with a heredoc so formatting survives:

```
git commit -F - <<'EOF'
feat(damagenumbers): guard Scaleform values in damage indicators

...

Co-Authored-By: ...
EOF
```

## 5. Finish

Show `git log --oneline -n <count>` for the new commits. Do not push unless the user asks. If on `main` and
the change is experimental or untested in-game, suggest a branch first.
