# Renderers, ray tracing and screen-space effects

Research notes for the "Renderers, ray tracing and graphics presets" item in [TODO.md](TODO.md). Nothing here was
tried in game; the static findings are from `Darksiders2.exe` (Steam v1.0, ImageBase 0x140000000). What was built
from this item (graphics presets, DS2Fix's ambient occlusion, the game's SSAO override) is described in docs/features.md.

## What the game renders with

- The exe imports `d3d9.dll` (`Direct3DCreate9`, `D3DPERF_BeginEvent` / `EndEvent` / `SetMarker`), `d3d10.dll`
  (`D3D10CreateBlob` only), `d3dx9_43`, `d3dx11_43`, `D3DCOMPILER_43`. It does not import `d3d11.dll` or `dxgi.dll`:
  the Direct3D 11 renderer loads `d3d11.dll` at run time (`LoadLibrary`, string at 0x1412D6988, used at 0x140D6C839).
- The config value `Platform/Renderer` picks the renderer at startup (0x1409E22B4, default 1; read at 0x1400A32C0):
  1 = Direct3D 9 (loads the shader library named by `DX9.Filename`, default `./Darksiders2.dsl`, which ships with the
  game), 2 = Direct3D 11 (`DX11.Filename`, default `./Darksiders2.wsl`, which does **not** ship). The command line
  switch `-dx11` (0x1400A22E8) sets it to 2.
- The Direct3D 9 renderer (vtable 0x1415DE3D0) is a light pre-pass renderer: a depth pass writes scene depth into a
  render-target texture, a normals pass, light accumulation into diffuse / specular buffers, then the material pass
  and the post chain (0x14076BD74). The shader generator names the screen buffers `FrameBuffer`, `DepthBuffer`,
  `NormalsBuffer`, `DiffuseBuffer`, `SpecularBuffer`, `SSAOTexture` (0x1407FCDC0). There is no hardware depth
  texture (the exe never uses the INTZ / RAWZ / DF24 formats), so the readable depth is that colour target.
- The game's own SSAO (Options screen switch, `SSAOEnabled` = Options +0x58, mirrored into the renderer flags bit 4
  every frame) is a half-resolution sphere-sampling SSAO (`pSpherePoints`, `pHalfDepthBuffer`, `pProjectionParams` =
  {near, far / (far - near), tan of the two half FOVs}) applied to the ambient light only (`AmbientPS`).

## Screen-space effects in DS2Fix's post chain

DS2Fix runs its own passes right after the game's post chain returns (sharpening already did), on the render target
the chain leaves bound: the 3D picture after tone mapping, depth of field and colour grading, before the HUD. For
depth-based effects DS2Fix needs the engine's depth texture; it picks it out of the render-target textures the game
creates (a `CreateTexture` listener in `d3d9hook.cpp`): a single-channel float target the size of the frame. Its
encoding is decided from a 64x64 read-back (view depth in world units, view depth / far, or post-projection z / w),
and near / far / FOV come from the renderer (+0x60, +0x64, +0x358, +0x35C). The first in-game run logs every
screen-sized render target the game creates and the choice made (`PostFX: game render target texture ...`,
`PostFX: depth buffer ...`), so if the guess is wrong the log shows what to pick instead.

| Effect | Status | Notes |
|---|---|---|
| Ambient occlusion | Built: `[PostFX] AmbientOcclusion` (off by default), 40 % in the Ultra+ preset | Normal-oriented hemisphere test: 12 spiral samples at full resolution, radius 5 % of the view depth (a fixed size on screen, so it doesn't depend on the depth's absolute scale), normal rebuilt from the depth neighbours; each sample counts by its angle above the surface (cosine, less than 9 degrees ignored, so flat and gently curved ground stays open) and its distance, x2, at most 0.7; 4x4 rotation pattern removed by a depth-aware 4x4 blur. FOV from the frame's own camera projection (renderer+0x110, rebuilt every frame from World::GetFOV), so FOV changes in the F2 menu, camera zooms and cutscenes apply at once (the renderer's two angles are not a square-pixel pair). Faded out from 12x to 24x the near end of the scene. Sky / cleared depth excluded (the cleared value the read-back finds, e.g. 0.9496 in the first test scene). Bright pixels (flames, lamps, glow) are spared. First in-game run (session 6): the depth texture is R32F, post-projection z/w; at 100 % the first version darkened the whole frame (luma 29.5 to 18.5) and the torch flames; the crease-only second version (session 7c) changed nothing at all (it faded towards the farthest depth in the frame, a cliff face right behind the character, and its occlusion was too weak for its cut-off). The graphics test now wants a mean drop of 2-15 %, at most 10 % off the brightest 2 %, and the darkening concentrated in dark detailed areas. Not verified in game yet: the graphics test (`tools/gfxtest.ps1`) checks that it finds the depth buffer, changes the picture, and comes back when off. |
| Contact shadows | Not built | Needs the sun direction in view space: the shadow module already reads the sun cascade light rows (`shadows::GetSunState`) and the camera matrix is known (`camera::GameView`, the cascade fit snapshot), so a screen-space ray march from each pixel towards the sun over ~30 cm is feasible next, reusing the AO pass's depth and linearisation. Best only for the sun; point lights would need each light's position. |
| SSR (reflections) | Not built, doubtful | The post chain's target is after tone mapping and depth of field, and the game has few flat glossy surfaces; screen-space reflections would also need the material's gloss (the `NormalsBuffer` alpha holds the specular power, see `GeometryPS`), which makes it possible but the payoff small. |
| GI-style indirect light | Not built, doubtful | A one-bounce screen-space GI on the post-tone-mapping picture brightens and bleeds colour but can't add light that isn't on screen; with the game's baked lighting it would mostly wash colours out. Lower priority than contact shadows. |
| Camera motion blur | Possible now | The D3D9 renderer sets up MotionBlur / CameraBlur materials but never draws them. With the depth buffer and the previous frame's camera, a camera motion blur is straightforward; not requested. |

All of these run in Direct3D 9 shader model 3 (`ps_3_0` with a `vs_3_0` full-screen quad; DS2Fix checks the caps
and turns the effect off with a log line if the GPU lacks them).

## Vulkan through DXVK

DXVK's `d3d9.dll` translates Direct3D 9 to Vulkan. Linux / Steam Deck players already run this game that way (Proton
uses DXVK for Direct3D 9 games), so the game itself works on it; the question is DS2Fix.

**Do DS2Fix's hooks keep working?** By design, yes:

- Load order: `dinput8.dll` (DS2Fix) and `d3d9.dll` are both imports of the exe, so both load before the game
  starts; a `d3d9.dll` in the game folder wins over the system one (the application folder is searched first and
  d3d9 is not a KnownDLL). DS2Fix's DllMain rewrites the exe's import of `Direct3DCreate9`, which then points into
  whichever `d3d9.dll` the loader bound, so DS2Fix wraps DXVK's function exactly as it wraps Microsoft's.
- From there DS2Fix swaps entries in the `IDirect3D9` / `IDirect3DDevice9` vtables (CreateDevice, Reset, Present,
  CreateTexture). DXVK's objects are ordinary COM objects with vtables in its own image; the swap uses
  `VirtualProtect`, which works the same there (ReShade and similar tools hook DXVK's D3D9 the same way).
- The code hooks (post effects, shadows, light fade, draw distance, FOV) are in the game's renderer, above the API,
  and don't care what implements D3D9.
- What DS2Fix itself calls on the device is all supported by DXVK: state blocks, `StretchRect` between render targets
  (including R32F), `GetRenderTargetData`, `ps_3_0` / `vs_3_0` with `VPOS`, `D3DCREATE_MULTITHREADED`, a windowed
  device for borderless, and the Dear ImGui DX9 backend for the F2 menu.
- The exe's other `d3d9.dll` imports, `D3DPERF_BeginEvent` / `EndEvent` / `SetMarker`, are exported by DXVK too.

Things to check in a first DXVK run (none tried): the overlay draws (Present hook), the graphics test passes, the
depth buffer is found (DXVK may report a different `CreateTexture` order but not different formats), and the FPS cap
/ loading-screen 60 FPS hold still behave (they time `Present`, which DXVK may make asynchronous with
`dxvk.numPresentQueue`-style options; the defaults present synchronously).

**Built** (work/dxvk, 2026-12-01, not run in game yet): `[Graphics] Renderer = DirectX9 | Vulkan` (restart), the
second option below. DXVK 3.2's x64 `d3d9.dll` is fetched by CMake (pinned release, SHA-256 checked) into
`build/DS2Fix/dxvk/` with its licence and DS2Fix's `dxvk.conf`, and the release zip ships that folder. With Vulkan
`fixes/renderer.cpp` gives d3d9hook a provider: the game's first `Direct3DCreate9` loads `DS2Fix\dxvk\d3d9.dll` (full
path, outside the loader lock) after setting `DXVK_CONFIG_FILE` / `DXVK_LOG_PATH` (unless set), and hooks its
`IDirect3D9` (own original `CreateDevice` per vtable). Missing dll, failed load or `Direct3DCreate9`: the imported
one is used. `CreateDevice` failing on DXVK: the device is made with the system `d3d9.dll` instead (the game keeps
DXVK's `IDirect3D9` for its other calls, e.g. adapter queries). The log always names the `d3d9.dll` behind
`Direct3DCreate9` and behind the device. Probe: `DS2Fix_dxvktest` (`renderer=Vulkan|DirectX9`, `frames=<n>`; see
src/dxvktest.h). Not checked yet: everything in the list above.

**What an option could look like** (written before it was built):

- Simplest: the player copies DXVK's 64-bit `d3d9.dll` next to `Darksiders2.exe`. Nothing to build; DS2Fix only logs
  which `d3d9.dll` it wrapped (path and version resource) so a bug report shows it.
- A DS2Fix option `[Graphics] Renderer = Direct3D 9 | Vulkan (DXVK)` (restart): the player puts DXVK's `d3d9.dll`
  into a `DS2Fix\dxvk\` folder; with Vulkan chosen, DS2Fix's `Direct3DCreate9` wrapper loads that dll and calls its
  `Direct3DCreate9` instead of the one the exe imported (the system `d3d9.dll` stays loaded but unused apart from the
  D3DPERF markers, which do nothing without a profiler). Before loading it, DS2Fix would set `DXVK_CONFIG_FILE` and
  `DXVK_LOG_PATH` to that folder so DXVK's config and logs don't land in the game folder. If the dll is missing or
  `Direct3DCreate9` fails, fall back to Direct3D 9 with a log line. This keeps the game folder clean and makes the
  switch a menu setting. The menu should grey the option out when `DS2Fix\dxvk\d3d9.dll` isn't there.
- OpenGL (wined3d) has no benefit here (slower than both) and is dropped, as noted in TODO.md.

Benefit on Windows: mostly CPU-side (DXVK batches the game's many small draw calls better on some drivers) and
`DXVK_HUD` for frame timing. Worth offering only after a measured run shows it helps.

## The unused Direct3D 11 renderer

- The code is complete enough to have its own classes (`gfc::dx11Graphics`, `dx11RenderTexture`, `dx11Texture`,
  `dx11ShaderCompiler`, `dx11InstanceManager`, `dx11SamplerManager`, ... around 0x140D4xxxx-0x140D7xxxx), creates
  its device with `D3D11CreateDevice` from a run-time loaded `d3d11.dll`, and is selected with `-dx11` (above). It
  looks like the renderer of the console / later ports of the engine (the shader generator also has GLSL and PSSL
  paths: `GLSLAmbientPS`, `#pragma PSSL_target_output_format`, `StdCafePSInclude` for Wii U).
- It needs `./Darksiders2.wsl`, which the PC release doesn't ship (only `darksiders2.dsl`, the D3D9 library). So
  `-dx11` most likely fails at startup or renders without materials. Untested: one launch with `-dx11` (Steam launch
  options) and a look at `DS2Fix.log` / the crash log would settle it.
- Even if it ran, every DS2Fix graphics fix is a hook in the D3D9 renderer's code or on the D3D9 device (post effects,
  shadow resolution and cascades, light fade, the F2 overlay, borderless via the D3D9 present parameters); none would
  apply, and each would need a D3D11 counterpart. With DXVK available for a modern API path, reviving the D3D11
  renderer isn't worth it.

## RTX Remix

RTX Remix replaces a Direct3D 9 game's rendering with path tracing by capturing its draw calls, textures and
transforms. It targets fixed-function D3D9 games: it needs the world / view / projection matrices the game hands to
`SetTransform`, and it treats each draw as a mesh with its albedo texture. This game is the opposite case:

- Every draw uses vertex and pixel shaders with matrices in shader constants (`gWorldViewProj`, `gWorld`,
  `gViewProj`); the game never calls `SetTransform` for its 3D scene. Remix's vertex-shader capture (experimental, as far as
  known) can take positions after the vertex shader, but it still needs the camera, and without `SetTransform` it has
  none.
- The light pre-pass draws each object several times (depth, normals, then material, plus shadow-map passes), with
  material shaders that combine several textures; Remix would see the same mesh four times with no plain albedo.
- The exe is 64-bit; Remix's runtime can be used directly for 64-bit games (the bridge is for 32-bit ones), so that
  part isn't a blocker.

A DS2Fix shim could in principle feed Remix what it needs: call `SetTransform` with the camera and per-object world
matrices (both known in the renderer), and skip the depth / normals / shadow passes so Remix sees each mesh once with
its diffuse texture. That is a large project with an uncertain result (materials, skinned characters, particles and
the baked lighting would all need work), so the realistic "ray traced" path stays the screen-space effects above.
Compatibility verdict: not compatible as shipped; a test with the Remix runtime as `d3d9.dll` would most likely show
the game unchanged or a black scene.

## Graphics presets and the game's own options

The game's Options screen (CharacterMenu_Options, Video page) has resolution, fullscreen, V-sync, Shadow quality
(0-3), SSAO (on / off), anti-aliasing (post AA level) and gamma. DS2Fix's presets cover the two that are quality
settings, without touching the Options file:

- Shadow quality: DS2Fix's `[Shadows] Resolution` already replaces it while not `Game` (`shadows.cpp`).
- SSAO: `[Graphics] GameSSAO` (Game / On / Off) forces bit 4 of the renderer flags at its two reads in the scene pass
  (0x14076B8C0 before the SSAO pass, 0x14076B9C9 for the ambient pass). The SSAO target is created with the other
  screen targets whatever the option says (0x1407639F0), so forcing it on is the same as the option on.
- Anti-aliasing, V-sync and resolution stay with the game's Options (taste and monitor, not presets). If a preset
  should ever set the AA level: the Options object copies it from a config int (0x141C3C428, probably Options +0x54)
  and applies changes through `onAntiAliasingChanged` (Options vtable +0xB8); not verified.
