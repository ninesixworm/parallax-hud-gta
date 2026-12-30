# SALF campaign integration — 0.2.1-ginput.4.4.3

This update is for the existing ParallaxHUD GInput fork, running in **San Andreas 1.0 US** with optional SALF. It is not a standalone Vice City / GTA III ASI.

## Save and load

- In SALF, enable `SavePages = 1` in its own INI. Start SALF before ParallaxHUD.
- On launch SALF's own startup menu is retained rather than the ParallaxHUD panoramic startup. This prevents the SA-only Continue parser from choosing the wrong save.
- In the custom pause menu, **Game** opens the native Game page. Choose New Game / Load Game / Delete Game and use SALF's existing title selector (left/right on its save list).
- Save points retain SALF's native save pages. The mod doesn't implement or overwrite SALF's save files, or call reverse-engineered saving/loading functions.
- Without SALF the original ParallaxHUD menus remain.

The cross-title selector is currently SALF's native UI, not a restyled ParallaxHUD save-slot screen.

## Experimental 3D guest map

Guest maps are now enabled automatically, without any marker file. The previous `salf-guest-maps.enabled` is ignored. Only the campaign actually loaded is prepared. The pause menu shows cache checking, preparation progress, or a failure message, and uses the active campaign’s title and colors: San Andreas green, GTA III steel blue, and Vice City hot pink and rose with deep plum shadows. The blurred world backdrop and controller support are preserved. SALF's native save/load pages are still native.

For troubleshooting, you can opt out by creating the empty file `salf-guest-maps.disabled` in the ParallaxHUD asset folder beside its map-scene caches. With an ASI loader installation under `scripts`, this normally is `scripts/ParallaxHUD/salf-guest-maps.disabled` relative to the game. Remove the file to enable guest maps again. Restart the game after changing this setting.

Load the desired campaign. Initial preparation is asynchronous. Its map is kept on disk:
- `map-scene.bin` — San Andreas (existing cache name)
- `map-scene-iii.bin` — Liberty City preview
- `map-scene-vc.bin` — Vice City preview

Only the current scene is kept resident. A campaign change cancels the old bake, releases its scene and waits for the old worker to finish **without blocking the game thread** before starting another. Opening the map while the cache is unavailable or unsupported falls back to the native map. Do not delete the caches on routine updates. Cache headers are checked against the current inputs.

The preview reads locally installed files only. It supports legacy IMG/DIR directories, combined VER2 archives, standard III and VC DAT/IDE/IPL layouts, placement scales, and rectangle water files. It locates the game directory from the running GTA executable regardless of its folder name; GTA III is read from `update/gta3` and Vice City from `update/gtavc`. It no longer mistakes SALF display names for file paths. It uses standard `data/gta3.dat` or `data/gta_vc.dat` plus `models/gta3.img`; customized main DAT/archive names are not yet supported. The read-only active-title accessor is restricted to the inspected SALF binary (PE timestamp 2026-12-20 UTC, API v1, size 0x1a0, exact table RVAs); unknown guest builds stay on native maps. The SCM signatures additionally guard against cross-title scene reuse.

### 4.4.3: coastline correction and guest-city GPS

The guest baker now orders legacy water rectangles correctly, uses their inferred ocean height, treats uncharted surroundings as ocean rather than invented land, and skips the hardcoded SA-only road patches. The cache source revision changes **only for GTA III and Vice City**; their old caches are automatically rebuilt when the corresponding campaign loads. Keep the San Andreas cache and your user settings.

Guest road routing uses locally installed road data: Vice City IPL car path groups and Liberty City IDE car groups transformed by the corresponding outdoor IPL placements. Only compatible external path endpoints connect; stacked streets are kept separate. A local guest archive with converted SA-format path nodes is tried only if no legacy connections were found. Each campaign's route network is independent. Set a waypoint with Enter, left click or A/Cross; select the waypoint again to remove it. The route is displayed on the ParallaxHUD pause map when a connected road path is found. It is recomputed on map reopening. If no connected road route is found nearby, the waypoint remains and its card says NO ROAD ROUTE rather than drawing a false route across water.

Legacy lanes are initially treated as bidirectional; this is a route-preview implementation, not exact traffic simulation. This update does not implement new live driving/radar turn-by-turn guidance or change the separate GPS Redux mod. Access to the shared SA-engine native waypoint can be affected by other mods, so test that it works in each campaign. Guest terrain/building and road styling still uses the existing baker heuristics. Visual accuracy, game frame time, guest memory usage, SALF hook ordering, native waypoint integration and actual save/load switching require runtime verification. SA-specific POIs, districts, fog and gang territories remain disabled for guests. No game geometry, model archives, path files or saves are distributed.

## Verification checklist

1. Start SALF with any installed campaigns; confirm its native startup menu works.
2. In each campaign pause with the controller, select Game > Load Game, and cycle titles. Confirm slots belong to the selected campaign; do not overwrite a valuable save as a test.
3. Confirm a save point uses the corresponding native SALF page.
4. Confirm SA's existing 3D map is unchanged, including reopening and GInput scheme selection.
5. Load III and pause; check the blue menu and III title, wait for preparation, open the map, then switch to VC and repeat (pink menu and Vice City title). Verify a second visit reuses the correct cache. No enable file is needed.
6. Open both guest maps after the automatic rebake, check the west coast and set a waypoint across the city; verify the route follows connected streets, removal works, and no old-city path is drawn after switching campaigns.
7. If a crash, malformed map or heavy stutter occurs, use the opt-out marker and send `ParallaxHUD.log` and the SALF version. The stock map is the intended fallback. Do not share saves unless specifically required.

## Checks performed before delivery

Portable regression tests cover legacy map file readers, full rectangular water coverage, matching road endpoints, elevated road separation, lane graph route finding, and transformed Liberty City path coordinates. Windows-specific behavior requires the GitHub build and game test. Windows ASI build and game runtime have not been tested in this environment; the included GitHub build runner compiles the actual Win32 package.
