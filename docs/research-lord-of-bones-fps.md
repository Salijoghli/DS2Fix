# Research: FPS drop at the Lord of Bones throne climb ("fixed by relaunching")

Source claim: a Reddit comment (found by the user): the only severe FPS drop with the "closed branch" was climbing to the
Lord of Bones' throne; closing and relaunching the game fixes it.

## 1. What the "closed" branch is

- Steam beta branch named `closed` (password-protected) for app 388410. The developer (MegalomaniacNG) posted on
  2024-10-15, the day the PS5/Xbox Series version launched, that the same build (the "Gen9" update, DirectX 12) was put
  on PC only in this branch.
  https://steamcommunity.com/app/388410/discussions/0/4702412621944779370/?ctp=2
- SteamDB lists the `closed` branch and a `-dx11` launch option for the DX11 build: https://steamdb.info/app/388410/config
- Reported problems: shader compilation stutter (new, the DX11 build had none), traversal stutter with CPU/GPU below
  100%, input bugs, no ray tracing settings in it.
  https://twistedvoxel.com/darksiders-2-deathfinitive-edition-pc-update-shader-stutter-dx12/
  https://overclock3d.net/news/software/darksiders-2-deathinitive-editions-gen9-pc-update-makes-the-game-worse/
  https://dsogaming.com/?p=183714
- Status: a 2024-12-02 Steam comment says it was still only on `closed`. No later announcement found, so current
  availability is unconfirmed (check the beta list in Steam).
- An unrelated older public beta branch existed in Nov 2015: https://steamcommunity.com/app/388410/discussions/0/496880503074695636

Important: the comment is about the DX12 `closed` build. DS2Fix targets the default (DX9) exe, so the report may not apply
to DS2Fix users at all.

## 2. Reports of the throne FPS drop / "restart fixes FPS"

Searches (Steam discussions, Reddit, PCGamingWiki, general web) found nothing on the Lord of Bones throne climb and no
"restart fixes FPS" report for Deathinitive Edition. The Reddit comment is the only source. Single anecdote; a DX12 build
shader-compile stutter on first sight of an area would be fixed by relaunch only if a shader cache persisted, which fits
equally well as a leak. Not distinguishable from the comment alone.

## 3. DS2Fix cross-check

- `docs/known-bugs.md`: not listed. Nearest rows: #71 stutter/frame drops (streaming, shader hitches remain), #72 low FPS
  on many-core CPUs, #62 sound gone after long sessions (a long-session degradation, Wwise memory), #81 max shadows cost FPS.
- Related features (`docs/features.md`): UI memory extension (`uimemory.cpp`), High-FPS streaming stutter fix
  (`gametiming.cpp`, `GameTiming: long frame` log), `[Shadows]` map size (a bigger map costs more VRAM), FOV shadow cascades
  (`shadows.cpp`). None targets a leak.
- Suggested: add a known-bugs row "FPS drop at Lord of Bones throne climb, fixed by relaunch" (1 source, Reddit, DX12 beta
  branch, status open/unconfirmed).

## 4. How to confirm and what to look for

Reproduce on the default build first: Kingdom of the Dead, walk to and climb to the Lord of Bones' throne (Bone Hollows /
Lord of Bones area), ideally after a long session and again fresh. Compare with a relaunch. Also test the `closed` branch
if still available (separate install, different exe).

What DS2Fix diagnostics would show:
| Cause | Health line | Long-frame breakdown / Perf: GPU cost |
|---|---|---|
| VRAM leak or fragmentation | GPU free shrinks over the session and is low at the throne; recovers after relaunch | GPU cost rises, CPU parts flat |
| Process memory / arena leak | Working set / private bytes grows across areas | Long frames in the streaming or alloc part |
| Light/particle/decal accumulation | Memory may be flat | GPU cost high only in this room, and grows the longer you stay or the more areas you passed |
| Streaming stall (not a leak) | Flat | Long frames in the streaming part, in bursts, no trend |
| Shader compile (DX12 build) | Flat | One-time long frames at first sight, gone on revisit |
Key discriminator: log Health at area transitions in one long session; a monotonic trend across areas means a leak, a
spike only at the throne means that room's content.

Candidate fixes if it is a leak (only after the trace shows which resource):
- Flush or trim a cache on area change (texture/streaming pool, dynamic light list, particle/decal pool) via a hook at
  the level-load point.
- Free unreferenced D3D resources (default-pool textures, shadow maps) when a level unloads; note the `[Shadows]` map
  size scales the cost.
- If the UI memory arena is the one that fills (see `uimemory.cpp`), reset or enlarge it on level change.
- Fallback mitigation: a log warning when GPU free falls below a threshold, and `[FrameLimiter]` / lower shadows as a
  workaround.
