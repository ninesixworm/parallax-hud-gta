# Changelog

Every released version of ParallaxHUD. Version numbers follow [Semantic Versioning](https://semver.org/).

## 0.2.1

The 3D map, repaired. Roads, walls, yards and the coast are now much closer to what one sees in the game.

### Installation

You need GTA San Andreas **1.0 US**. With any other version the mod stays off and says so in `ParallaxHUD.log`.

- **With [Mod Loader](https://github.com/thelink2012/modloader):** unpack the archive into the game folder.
- **With an ASI loader only:** copy the contents of `modloader/ParallaxHUD` from the archive into the game's `scripts` folder.

**To update,** unpack the archive over the old version. Your keys are kept. After an update from 0.2.0 the mod makes the map again by itself, once and in the background: it took 35 seconds on a laptop with eight threads. The new map needs 136 MB on the disk instead of 112.

### Added

- **Walls, fences, railings and posts**, seen from nearby. From above the map stays as calm as before.
- **Dirt roads, paths in parks** and about 70 streets that were missing, among them the winding street of San Fierro.
- **Tunnels** have dark openings, and roads lead up to them.

### Fixed

- Streets in parks, on golf courses and airports that the game doesn't have, and roads that led through houses.
- Roads that ended under bridges, and cracks at junctions on slopes.
- Missing roofs, and missing posts under canopies and cranes.
- Missing walls of canals and highways.
- Gaps between the coast and the quays.
- Wrong colors of yards, lawns and the banks of canals.

### Known issues

- Two players report that the 3D map doesn't work together with Proper Shaders. If you use both, please [open an issue](https://github.com/anc1eeent/parallax-hud-gta/issues/new/choose) and attach `ParallaxHUD.log` and `ProperShaders.log`.
- Small flaws are left on the map, such as sharp edges on some rocks.
- The [known issues of 0.2.0](https://github.com/anc1eeent/parallax-hud-gta/releases/tag/v0.2.0) are still open.

## 0.2.0

The map of San Andreas in 3D, in the style of GTA 6: flat from above, and tilting into streets and towers as you zoom in. The mod makes it on your PC, from your own copy of the game.

![Las Venturas on the 3D map](https://raw.githubusercontent.com/anc1eeent/parallax-hud-gta/v0.2.0/docs/images/map.jpg)

### Installation

You need GTA San Andreas **1.0 US**. With any other version the mod stays off and says so in `ParallaxHUD.log`.

- **With [Mod Loader](https://github.com/thelink2012/modloader):** unpack the archive into the game folder.
- **With an ASI loader only:** copy the contents of `modloader/ParallaxHUD` from the archive into the game's `scripts` folder.

**To update from 0.1.0,** unpack the archive over the old version. Your keys are kept.

### The first start

The mod makes the 3D map once, in the background. You can play meanwhile: a thin bar on the start screen and in the pause menu shows the progress, and the original map opens until the new one is ready. It took 34 seconds on a laptop with eight threads, and takes longer with fewer. The finished map needs 112 MB on the disk.

### Added

- **3D map** instead of the map page in the pause menu, with a 2D view as well. It works with the keyboard, the mouse and a gamepad.
- **Icons** for the places on the map, and an index that lists them by kind and flies to the one you choose.
- **Names** of cities and districts in the game's language, and a border around the district you point at.
- **A route** along the roads to your waypoint, with its length.
- **Gang territories**, each with its own frame. **G** hides them and shows them again.
- **Fog** over the places where you have never been. **Map Fog** in Settings, Display turns it off.
- **Ukrainian and Russian** for the menus, the map with its names, and the missions on the Load Game screen. Choose them with **Menu Language** in Settings, Language. In a game with the Russian translation of SanLtd Team the mod is in Russian by itself.

### Screenshots

![A route from Jefferson to a house in Mulholland](https://raw.githubusercontent.com/anc1eeent/parallax-hud-gta/v0.2.0/docs/images/map-route.jpg)

### Known issues

- Maps and buildings that other mods add through Mod Loader are not on the 3D map: it shows the original ones.
- With many large mods the game can have too little memory left to make the map. The original map stays then, and `ParallaxHUD.log` says so.
- The map hasn't been tested on a weak PC yet.
- The prompts show the keys of the keyboard, also when you play with a gamepad.
- The start screen, Load Game and the settings are used with the keyboard. The mouse and the gamepad work in the pause menu and on the map.
- While one of the mod's screens is open, the mouse can't leave the game window without Alt+Tab.
- Brief, Stats and the page for saving the game still look as in the original.
- Mod Loader's own menu can't be opened from the new menus yet.
- With some keyboard layouts, such as Ukrainian, two keys on the Controls tab can show the same sign.
- Mission summaries on the Load Game screen are only in English, Ukrainian and Russian.
- Ukrainian and Russian are for the mod. Subtitles, Brief and Stats stay in the language of the game.
- With other fan translations, names on the map can have wrong letters. `ParallaxHUD.log` says so then.

## 0.1.0

The first public release: the menus of GTA San Andreas in the style of GTA 6. The HUD, the minimap and the map page are still the game's own.

![The start screen](https://raw.githubusercontent.com/anc1eeent/parallax-hud-gta/v0.1.0/docs/images/start-screen.jpg)

### Installation

You need GTA San Andreas **1.0 US**. With any other version the mod stays off and says so in `ParallaxHUD.log`.

- **With [Mod Loader](https://github.com/thelink2012/modloader):** unpack the archive into the game folder.
- **With an ASI loader only:** copy the contents of `modloader/ParallaxHUD` from the archive into the game's `scripts` folder.

### Added

- **Start screen** over a live view of San Andreas. With a save, it shows the town where you saved, at the time and in the weather of the save.
- **Load Game** screen with the mission, progress, date, town and a picture for each save. Deleted saves go to the Recycle Bin.
- **Pause menu**: a side panel over a blurred frame of the game.
- **Settings** in six tabs: Controls, Mouse, Display, Graphics, Audio and Language.
- **Controls** tab with every key on a picture of a keyboard and a mouse. Keys are changed right there, and there are four schemes: Default, Modern, Left-Handed and Custom.
- The mod's texts in the game's five languages: English, French, German, Italian and Spanish.

### Screenshots

![The pause menu](https://raw.githubusercontent.com/anc1eeent/parallax-hud-gta/v0.1.0/docs/images/pause-menu.jpg)
![The Controls tab](https://raw.githubusercontent.com/anc1eeent/parallax-hud-gta/v0.1.0/docs/images/settings-controls.jpg)
![The Display tab](https://raw.githubusercontent.com/anc1eeent/parallax-hud-gta/v0.1.0/docs/images/settings-display.jpg)

### Known issues

- The start screen, Load Game and the settings are used with the keyboard. The mouse and the gamepad work in the pause menu.
- While one of the mod's screens is open, the mouse can't leave the game window without Alt+Tab.
- Map, Brief, Stats and the page for saving the game still look as in the original.
- Mod Loader's own menu can't be opened from the new menus yet.
- With some keyboard layouts, such as Ukrainian, two keys on the Controls tab can show the same sign.
- Mission summaries on the Load Game screen are in English only.
