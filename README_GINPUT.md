# GInput Beta 4.3.3 — Apply controller scheme on resume

- Either Left or Right (or A/Cross) cycles the local Classic/Modern preview.
  The controls diagram updates instantly, with a note that the change applies
  on resume. No INI writes or GInput reloads occur while browsing.
- Only the final selection is retained; returning to the live scheme cancels
  the edit. The selected mapping is applied once after 250 ms of safe gameplay
  outside the menus, after relevant buttons are released. Startup settings
  similarly wait until the real game is loaded.
- The synchronous reload is guarded against the native focus-triggered pause
  request. If GInput still needs a genuine focus transition, Alt+Tab to finish.
- No map, cache, controller artwork or general menu-navigation changes.

---

# GInput Beta 4.3.2 — Control scheme selection hotfix

- In the controller Controls tab, either Left or Right (or A/Cross) cycles
  between Classic and Modern once per accepted press.
- Scheme switching waits for GInput to confirm the live change and for a stable
  250 ms neutral input period. Reload-related false button releases, held input,
  and duplicate press edges do not trigger another write.
- If GInput needs a real focus reload, Alt+Tab out and back to complete it.
- D-pad and stick held-repeat elsewhere are unchanged. No map, pause backdrop,
  gameplay mapping, controller artwork or cache format changes.

---

# Upstream 0.2.1 + GInput Beta 4.3.1

- The upstream 0.2.1 merge preserves controller snapshot consumption and
  the upstream typed-text buffer reset, as well as the map detail rendering
  improvements and the custom 540p distance cutoff. Default 720p is unchanged.
- Upstream scene format 6 / baker version 3 supersedes the older cache.
  Expect a one-time rebuild on first launch. Keep the new cache for subsequent
  launches; unchanged scene inputs should not trigger repeated bakes.
- Build in the fork clone with `bash build-on-github.sh`. The merged version
  identifies itself as 0.2.1-ginput.4.3.1. In-game testing is still required.

---

# Fork build — Beta 4.3.1

Development now targets `ninesixworm/parallax-hud-gta`, the fork of
`anc1eeent/parallax-hud-gta`. The private prototype repository is not pushed to.

- From the extracted update folder: `bash build-on-github.sh` applies this
  source update to the existing fork clone at `~/Downloads/parallax-hud-gta`
  (optional first argument: alternate clone path; second: `main` or `ginput-salf`).
  It locates a verified previous custom snapshot in the fork's own ancestry,
  creates an update commit from that snapshot, and merges it into the fork.
  It then merges upstream's current default branch. Conflicts stop before push;
  resolve them before invoking the fork's build runner.
- No new repository, history rewrite, force push or wholesale overwrite of
  upstream changes. Only known modification files are imported, as a Git merge.
- Enable Actions on the public fork if GitHub asks. The build workflow runs on
  pushes to `ginput-salf` and `main`. The script downloads the artifact for the
  exact pushed commit.
- For future builds in the fork clone itself use `bash build-on-github.sh`.
  If Actions was just enabled, use `bash build-on-github.sh --rebuild`.
- Keep the original upstream license and credits. Source and generated art
  only; no savegames, game files, personal settings or private repository history.
- Game behavior is the same as the Beta 4.3.1 hotfix. Retest the actual
  merged result because the creator's current changes may affect compatibility.

---

# Beta 4.3.1 — Windows compiler hotfix

- Renames the cached Direct3D surface member to avoid the Windows RPC `small` macro.
- No changes to pause rendering, gameplay, GInput switching, map quality or cache behavior.
- Run `bash build-on-github.sh` from this extracted folder to migrate Beta 4 through 4.3.1 into the merged fork.

---

# Beta 4.3 — Finished-frame pause backdrop and switchable schemes

- Pause captures the actual finished gameplay backbuffer outside the Direct3D scene,
  immediately before presentation. Native pause still stops simulation and preserves
  the existing green panel. Only a downsized GPU copy is made each gameplay frame,
  and readback + blur are performed on pause. The already-drawn HUD may be softly
  visible. Neither map quality nor cache files are changed.
- The map temporarily hides the native menu flag for frame limiters; the backdrop
  explicitly excludes map frames. If native opening bypasses the pause hook, the
  first paused render schedules a readback of the previous world frame.
- In Settings > Controls with GInput active, select the Control Scheme row with
  D-pad Up/Down, then Left/Right or A to switch **Classic** (ControlsSet=1) or
  **Modern** (ControlsSet=2). On Foot / In Vehicle remain independent views.
- Settings are saved to the INI beside the loaded GInputSA.asi, with a one-time
  .parallaxhud.bak backup. Only Pad1 ControlsSet is modified. GInput's documented
  WM_SETFOCUS reload is posted to the game window; the layout updates only when
  the live GInput API confirms the new scheme. If it does not reload automatically,
  the menu says to Alt+Tab out and back. MapPadOneToPadTwo mode is not modified.
- Run `bash build-on-github.sh` in this new source folder. It updates the existing
  Beta 4, 4.1 or 4.2 clone and downloads the matching Windows build; no new repo.
- Windows/Proton live rendering and GInput reload still require in-game verification.
  If the backdrop is still blank, send ParallaxHUD.log (look for "Pause backdrop",
  "Pause frame" and "Frame capture" lines).

---

# Beta 4.2 — Frozen pause backdrop

- On native pause (including GInput Start), the existing pause screen shows the
  actual last gameplay frame as a softly blurred backdrop behind the green panel.
- The world stays natively paused. No world update or synthetic controller input
  is required to draw the backdrop. The finished-frame fallback in Beta 4.3 can include blurred HUD elements.
- A small 270-pixel-high GPU surface is reused during gameplay. Readback and blur
  happen only at pause; this is intentionally separate from the 720p map renderer.
  If the renderer cannot copy a frame, the original dark backdrop is used instead.
  Device-specific behavior and frame-time impact still need in-game validation.
- Includes all Beta 4.1 controller artwork and layout improvements.
- Run `bash build-on-github.sh` in the extracted folder. It accepts the existing
  Beta 4 or Beta 4.1 checkout and downloads the Beta 4.2 build from the same repo.
  Preserve your existing map-scene.bin and settings.json when installing.

---

# Beta 4.1 — Controller screen visual polish

- New transparent Xbox One-style and DualShock 3-style illustrations, matching the original
  keyboard/mouse artwork. GInput's active button style selects the image automatically.
- Read-only action rows with the existing controller button PNGs, HUD fonts, highlights,
  category colors and consistent capitalization. D-pad selects On Foot or In Vehicle.
- Both GInput control schemes, Southpaw and sniper stick swapping are represented.
  Specialized optional motion/vehicle controls are not exhaustive.
- No changes to gameplay input, native pause, map caching, map resolution or performance code.
- Run `bash build-on-github.sh` from this extracted source folder. The script verifies
  the existing Beta 4 clone (default ~/Downloads/ParallaxHUD_Build), updates only these
  UI/build files, pushes to the same development repository and downloads the matching build.
  To use a different clone path, pass it as the first argument.
- Close GTA and extract the compiled ZIP over the existing mod files. Do not delete
  your existing map-scene.bin, settings.json, GInput configuration or other mods.
- Local tests: portable C++ controller mapping and snapshot tests. Full MSVC compilation
  and SALF runtime validation are still needed.

---

# ParallaxHUD 0.2.0 — GInput and Map Performance beta 4

Unofficial source modification of Ivan Fedorchuk's MIT-licensed ParallaxHUD.
Upstream: https://github.com/anc1eeent/parallax-hud-gta
Base revision: 67f95d315519f76c7baeaff61ac6b4edd66208b0.
All 51 non-license assets in the supplied release matched this base byte-for-byte before modifications.

## Status

This archive contains the **modified source**, original and new image assets, a pinned
32-bit Windows build recipe, and a Linux-to-GitHub build script. **It is not a compiled ASI**.
The original ASI is deliberately excluded: copying just these assets over your existing
release cannot enable the new code. The Windows build and in-game testing still need to be
performed. No guarantee of 60 FPS or zero stutter is made without measurements.

## Build on Linux Mint (recommended; no local Visual Studio needed)

Requires a GitHub account, Git and GitHub CLI. From the extracted source directory:

    sudo apt install git gh
    bash build-on-github.sh

The update script uses the existing **GitHub fork**,
then waits for the Windows build and downloads the generated installation ZIP
into build-output/. It does not create a new repository. No game files or user
settings are included. GitHub authentication is handled by GitHub CLI. A GitHub Actions
runner and available account minutes are required. If the build fails or times out, open
the Actions page printed by the script and share the failure log.

Alternatively, on Windows with Visual Studio 2026 Desktop C++ (v145) and Git, use the
Developer PowerShell:

    powershell -ExecutionPolicy Bypass -File BUILD_GINPUT.ps1

The script obtains plugin-sdk at upstream's exact pinned revision
(15f15b60bbf74c106e1b496ff92c98764abf4605), builds Win32 Release, and makes a ZIP in dist/.

## Installation (only AFTER a successful build)

1. Close GTA. Back up the existing modloader/ParallaxHUD/ParallaxHUD.SA.asi.
2. Extract the generated ParallaxHUD_GInput_Performance_v0.2.0-beta4.3.1.zip into your
   game's root folder, allowing its modloader/ParallaxHUD files to replace the old ones.
   If using an ASI loader without Mod Loader, put the ASI and its sibling ParallaxHUD folder
   in the existing scripts location instead.
3. Do not keep two copies of the ASI enabled. Keep GInputSA.asi and its own INI/model files
   installed normally. Leave your existing map-scene cache and settings.json in place.
4. Start GTA SA 1.0 US. This mod retains upstream's executable-version check.
   SALF/Project Eagle compatibility still needs to be tested.
5. In Settings > Display, **Map Performance** is ON by default. It is independently
   configurable in ParallaxHUD/settings.json: "mapPerformance": true (or false).
   Off restores the old quality-oriented renderer. It takes effect on opening the map.

## Controller

This integrates the GInput 1.11 interface at runtime (GetGInputInterface), gets
device ownership from HasPadInHands/IsPadConnected, reads its PlayStationButtons setting
using FetchGeneralSettings, and uses the game/GInput CPad button and stick snapshot.
No simulated keyboard, raw input injection, or replacement of the GInput ASI.
Beta 4.3 changes only the ControlsSet setting in the existing GInput INI. The INI's PlayStationButtons choice is checked periodically. If the API
isn't available, the stock front-end pad can still be used; its prompts default to Xbox.
Keyboard/mouse stay functional.

46 transparent, original PNGs are included under assets/ui/input/controller, split by style.
They use the existing RenderWare image loader and renderer, rather than ASCII approximations.

| Screen | Controller | Action |
|---|---|---|
| Start | A / Cross | Story or continue |
| Start | Y / Triangle | Settings or new game (story page) |
| Story | X / Square | Load game |
| Menus | D-pad or left stick | Navigate / change options |
| Menus | A / Cross | Select, apply, confirm |
| Menus | B / Circle | Back/cancel |
| Pause main | Menu/Options | Resume (B also resumes) |
| Settings | LB/RB / L1/R1 | Switch tab |
| Settings | X/Square | Restore current tab, clear selected keyboard binding |
| Settings | Y/Triangle | Restore all (confirmation required) |
| Save list | X/Square | Delete save (confirmation required) |
| Map | Left stick | Pan |
| Map | Right stick horizontal | Rotate |
| Map | Right stick vertical or LT/RT | Zoom |
| Map | LS/L3 | Center on player |
| Map | RS/R3 | Switch 2D/3D |
| Map | LB/L1 | Toggle gang territories |
| Map | D-pad right | Open index; enter a section |
| Map index | D-pad or left stick up/down | Browse |
| Map | A/Cross (X/Square alternate when index closed) | Set/remove waypoint; A selects index entry |
| Map | B/Circle | Back from index, then leave map |

Hold a direction to repeat; press edges are consumed across screen transitions. A physical
keyboard/mouse is still required to record actual keyboard/mouse gameplay bindings in the
Controls tab. The separate stock Brief/Stats/save-at-safehouse pages and gameplay GInput
prompts are still handled by the game/GInput, not replaced by this mod. Gameplay controller mappings remain GInput-owned; Beta 4.3 can select Classic or Modern from the Controls tab.

## Map performance

Default performance mode:
- Single-sample world-map render target, maximum 960 x 540 with original aspect preserved.
  The on-screen text, prompts, labels and blips retain full screen resolution.
- Direct render to the target texture; no intermediate multisample surface or per-redraw
  StretchRect copy in this mode. Linear upsampling.
- Earlier use of pre-baked mesh LODs, skip tiny road markings and the extra hidden-road pass,
  skip distant decorative bar geometry. Buildings, route, map index, fog, and gang boundaries
  remain functional. The background is softer and shows fewer details.
- Reuse per-frame visibility buffers, cache district ground outlines and overlay line bounds,
  and skip offscreen line meshes in performance mode.
- Reuse the current camera for the ground cursor query.
- No new map scene or game assets required; keeps upstream's map cache.

The original quality mode is available in the Display tab. The existing game limiter
handling is unchanged; third-party FPS caps, CPU bottlenecks and Proton/DXVK behavior may
still affect movement.

## Test plan (please test in-game)

1. Verify ParallaxHUD.log begins with 0.2.0-ginput.1 and contains GInput API attached.
2. Start screen: A, X/Y, B; switch to keyboard and verify prompt art switches automatically.
3. Pause: A/B, up/down repeat, Start to resume; settings LB/RB, edit/confirm/cancel,
   keyboard key capture and B to cancel; Alt+Tab and controller unplug/reconnect.
4. Map: pan/zoom/rotate in 3D and 2D, waypoint set/remove, center, index browsing,
   territory toggle and back. Check controller and mouse individually.
5. Pan continuously for ~20 seconds in a busy city, zoom to street level, rotate and
   pan again, then close map. In ParallaxHUD.log look for:
       Map: 960x540, 1 samples, performance mode
       Moving map: ... mean ... p95 ... max ... >33ms ... GPU last ...
   Resolution depends on your actual screen aspect. Compare Map Performance On vs Off
   with the same actions, resolution, and FPS caps. At 60 FPS the frame budget is
   16.67 ms; p95 and slow-frame count help identify stutter.
6. If a crash occurs, restore just the backed-up ASI and attached old assets as needed,
   and share ParallaxHUD.log plus the build log.

## Verification performed before delivery

- C++20 portable button snapshot tests: PASS (edge, hold-repeat, consume, release,
  focus/reconnect suppression, navigation).
- Checked every one of the 46 PNGs for RGBA mode, nonempty transparent image data and
  exact C++ manifest correspondence.
- Checked MSBuild project XML and new Controller.cpp registration.
- Checked shell script syntax and git diff whitespace.
- Full Windows linking, Proton runtime and actual FPS benchmarks: NOT PERFORMED.

References:
- Public GInput C++ API reference: https://github.com/gennariarmando/v-hud/blob/master/vendor/GInputAPI/GInputAPI.h
- GTA SA CPad definition: https://github.com/DK22Pac/plugin-sdk/blob/15f15b60bbf74c106e1b496ff92c98764abf4605/plugin_sa/game_sa/CPad.h
- Original MIT and dependency notices in LICENSE and assets/licenses/.

## Beta 2 changes (supersede earlier performance instructions)
Map Performance is now a four-choice resolution setting: 540p, 720p (default), 900p, Native. Existing Beta 1 disabled mode migrates to Native. JSON mapResolution uses 0–3. Balanced and High restore road detail and geometry distance thresholds while retaining single-sample rendering. Controller START is included in the pause opening trigger. Controls tab switches to a graphical menu-controller reference when a pad is active; gameplay-specific GInput scheme mapping is not implemented in this build. Windows compilation and in-game verification are pending.
