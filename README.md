<h1 align="center">
  <img src="docs/images/logo.png" alt="ParallaxHUD" width="600">
</h1>

<p align="center">
  A GTA 6-style user interface for the classic 3D-era GTA games, starting with <b>GTA San Andreas</b>.
</p>

<p align="center">
  <a href="https://github.com/ninesixworm/parallax-hud-gta/actions/workflows/ginput-build.yml"><img src="https://github.com/ninesixworm/parallax-hud-gta/actions/workflows/ginput-build.yml/badge.svg?branch=ginput-salf" alt="Build"></a>
</p>

<p align="center">
  <b><a href="https://github.com/ninesixworm/parallax-hud-gta/actions">Download the latest build</a></b>
  &nbsp;·&nbsp; <a href="#installation">Installation</a>
  &nbsp;·&nbsp; <a href="CHANGELOG.md">Changelog</a>
  &nbsp;·&nbsp; <a href="docs/ROADMAP.md">Roadmap</a>
</p>

## GInput & Performance Edition

This community fork combines upstream ParallaxHUD 0.2.1 with GInput Beta 4.3.3, focusing on controller accessibility, map performance and SALF compatibility. It retains the original project's design and features. See the [original project](https://github.com/anc1eeent/parallax-hud-gta) for upstream development.

<img src="docs/images/map.jpg" alt="Las Venturas on the 3D map: casinos as plain blue buildings, with icons and names" width="100%">

## The 3D map

The whole state in the style of GTA 6: flat from above, tilting into streets and towers as you zoom in. The mod makes it on your PC, from your own copy of the game.

- **Icons** for every kind of place, and an index that flies to the one you choose
- **A route** along the roads to your waypoint, with its length
- **Names** of cities and districts, in the language of the game
- **Gang territories**, shown or hidden with one key
- **Fog** over the places where you have never been

<img src="docs/images/map-route.jpg" alt="Los Santos from above, with a route from Jefferson to Mulholland" width="100%">

### Map performance

The fork adds configurable internal map rendering resolution, geometry culling, reusable rendering resources and frame-time diagnostics. The existing baked map cache is preloaded to reduce delays when opening the map.

| Preset | Resolution (16:9) |
|---|---|
| Performance | 960 × 540 |
| Balanced (default) | 1280 × 720 |
| High | 1600 × 900 |
| Native | Screen resolution |

## The menus

The game starts with a live view of San Andreas. With a save, it is the town where you saved, at the same time of day and in the same weather.

<img src="docs/images/start-screen.jpg" alt="The start screen: a live view of Grove Street with the title and three key prompts" width="100%">

The pause menu is a side panel over a blurred frame of the game, and Load Game shows the mission, the progress and a picture for each save. The settings have the game's options in one place, and keys are changed right on a picture of a keyboard and a mouse.

<p align="center">
  <img src="docs/images/pause-menu.jpg" alt="The pause menu: a green side panel over a blurred frame of the game" width="49%">
  <img src="docs/images/settings-controls.jpg" alt="The Controls tab: a keyboard and a mouse with the keys in use marked by color" width="49%">
</p>

### Controller integration

- Native GInput pause handling and controller navigation.
- Automatic keyboard/controller prompt switching, with Xbox and PlayStation button artwork.
- Graphical controller layouts for on-foot and vehicle controls, including Southpaw support.
- Classic and Modern (GTA IV-style) control schemes selectable in the Controls tab.
- Improved frozen-frame capture for the existing blurred pause backdrop.

Either D-pad direction cycles through the control schemes. The diagram previews the selection immediately, but GInput is not reloaded while paused. Only the final selection is applied after gameplay resumes; returning to the active scheme cancels the change. If GInput requires a genuine focus transition, Alt+Tab to complete the reload.

The original interface is in the game's five languages, English, French, German, Italian and Spanish, and also in Ukrainian and Russian.

Brief, Stats and the page for saving the game still look as in the original. A new HUD and a minimap come in the next version: see the [roadmap](docs/ROADMAP.md). Vice City and GTA III follow San Andreas.

## Installation

You need GTA San Andreas **1.0 US**. Install GInput separately for the enhanced controller features. With any other version the mod stays off, and the game runs as before.

1. Download the ParallaxHUD GInput Performance build artifact (extract the installation ZIP inside it if necessary) from [GitHub Actions](https://github.com/ninesixworm/parallax-hud-gta/actions).
2. Install it one of two ways:
   - **With [Mod Loader](https://github.com/thelink2012/modloader):** unpack the archive into the game folder.
   - **With an ASI loader only:** copy the contents of `modloader/ParallaxHUD` from the archive into the game's `scripts` folder.
3. Start the game.

**At the first start** the mod makes the 3D map from your game files, once and in the background. You can play meanwhile: a thin bar shows the progress, and the original map opens until the new one is ready. It takes from half a minute to a few minutes, with disk usage varying by map format and game files.

**To update,** unpack the new version over the old one. Your own keys are kept. If the new version makes a better map, it is made again.

**To remove the mod,** delete `ParallaxHUD.SA.asi` and the `ParallaxHUD` folder next to it. Settings and keys you changed stay in the game: to go back to the original ones, choose **Restore All** in the settings first.

**If something goes wrong,** [open an issue](https://github.com/ninesixworm/parallax-hud-gta/issues/new/choose) and attach `ParallaxHUD.log`, which is next to `ParallaxHUD.SA.asi`.

## Controls in the menus

The keys for each screen are shown at the bottom right.

| Key | What it does |
|---|---|
| **↑ ↓** | Choose a line |
| **← →** | Change an option |
| **Enter** | Open or apply |
| **Backspace**, **Esc** | Back |
| **Q**, **E** | Previous and next settings tab |
| **Del** | Restore the defaults of a tab, clear a key, or delete a save |

The mouse and gamepad work in the pause menu and on the map. With GInput, controller prompts adapt to the active input device.

### On the map

| Keyboard | Mouse | Gamepad | What it does |
|---|---|---|---|
| **W A S D**, arrows | drag | left stick | Move |
| **+ −**, **Page Up**, **Page Down** | wheel | right stick, **L2**, **R2** | Zoom |
| **Q**, **E** | drag with the right button | right stick | Turn |
| **T** | | press the right stick | 2D or 3D view |
| **C** | | press the left stick | Go to the player |
| **Enter** | click | **Square** | Set or remove the waypoint |
| **Tab** | click on an icon at the left | D-pad | Index of all places |
| **G** | | **L1** | Hide or show gang territories |
| **Backspace**, **Esc** | | **Triangle** | Back |

## Principles

- GTA 6 inspires the layout and behavior. Icons, fonts and colors are original — no GTA 6 assets are used.
- No game files are redistributed. The 3D map is made on the player's PC from their own copy of the game.
- Single-player only.

## Building

### Requirements

- Windows with Visual Studio 2026 and the **Desktop development with C++** workload (MSVC v145)
- GTA San Andreas 1.0 US for testing, with an ASI loader

[plugin-sdk](https://github.com/DK22Pac/plugin-sdk) is a submodule, so there is nothing to install for it.

### Environment variables

| Variable | Points to |
|---|---|
| `PLUGIN_SDK_DIR` | `third_party\plugin-sdk` in the repository, as a full path |
| `GTA_SA_DIR` | the game folder used for testing |

### Steps

1. Clone the repository together with the submodule:
   ```
   git clone --recurse-submodules --branch ginput-salf https://github.com/ninesixworm/parallax-hud-gta.git
   ```
2. In the repository folder, generate the plugin-sdk projects:
   ```
   third_party\plugin-sdk\tools\premake\premake5.exe vs2026 --file=third_party\plugin-sdk\tools\premake\premake5.lua
   ```
3. Open `third_party\plugin-sdk\plugin_sa\Plugin_SA.vcxproj` and build it for **Win32** in both the **zDebug** and **Release** configurations. This produces `Plugin_d.lib` and `Plugin.lib` in `output\lib`.
4. Open `ParallaxHUD.slnx` in the same Visual Studio, select **Debug | x86** and build. The ASI is written to `bin\Debug` and copied to `%GTA_SA_DIR%\scripts`, together with the mod's files from `assets` (into `scripts\ParallaxHUD`); **F5** starts the game with the debugger attached.

### Building from Linux

With Git, GitHub CLI (`gh`) and an authenticated GitHub account, run the fork’s `build-on-github.sh` script from the source directory. It uses GitHub Actions to compile the Windows ASI and download the resulting package. Repository write access is required to push changes.

## Roadmap

Fork priorities include further SALF compatibility testing, dedicated Liberty City and Vice City map support, and controller and performance refinements. The latest deferred scheme switching and backdrop changes still require in-game verification.

For the upstream roadmap, see [docs/ROADMAP.md](docs/ROADMAP.md).

## Author

ParallaxHUD is made by **Ivan Fedorchuk**: [GitHub](https://github.com/anc1eeent) · [LibertyCity](https://libertycity.net/user/Ivan+Fedorchuk/)

Fork maintained by [ninesixworm](https://github.com/ninesixworm). Original authorship and credits are retained.

## License

[MIT](LICENSE). plugin-sdk is licensed under zlib.

### Third-party

| Component | Author | License |
|---|---|---|
| [Rethink Sans](https://github.com/hans-thiessen/Rethink-Sans) font | The Rethink Sans Project Authors | [SIL OFL 1.1](assets/fonts/RethinkSans/OFL.txt) |
| [Saira ExtraCondensed](https://github.com/Omnibus-Type/Saira) font | The Saira Project Authors | [SIL OFL 1.1](assets/fonts/SairaExtraCondensed/OFL.txt) |
| [Wix Madefor Text](https://github.com/wix/wixmadefor) font, for Cyrillic names | The Wix Madefor Project Authors | [SIL OFL 1.1](assets/fonts/WixMadeforText/OFL.txt) |
| [Sofia Sans Extra Condensed](https://github.com/lettersoup/Sofia-Sans) font, for Cyrillic names | The Sofia Sans Project Authors | [SIL OFL 1.1](assets/fonts/SofiaSansExtraCondensed/OFL.txt) |
| [stb_truetype, stb_rect_pack, stb_image](https://github.com/nothings/stb) | Sean Barrett | [Public domain or MIT](third_party/stb/LICENSE) |
| [JSON for Modern C++](https://github.com/nlohmann/json) | Niels Lohmann | [MIT](third_party/nlohmann/LICENSE.MIT) |
| [meshoptimizer](https://github.com/zeux/meshoptimizer) | Arseny Kapoulkine | [MIT](third_party/meshoptimizer/LICENSE.md) |
| [Clipper2](https://github.com/AngusJohnson/Clipper2) | Angus Johnson | [Boost](third_party/clipper2/LICENSE) |
| [doctest](https://github.com/doctest/doctest), only for the tests | Viktor Kirilov | [MIT](third_party/doctest/LICENSE.txt) |

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md).

## Disclaimer

Grand Theft Auto and GTA are trademarks of Take-Two Interactive Software. This project is not affiliated with or endorsed by Rockstar Games or Take-Two Interactive.<h1 align="center">
  <img src="docs/images/logo.png" alt="ParallaxHUD" width="600">
</h1>

<p align="center">
  A GTA 6-style user interface for the classic 3D-era GTA games, starting with <b>GTA San Andreas</b>.
</p>

<p align="center">
  <a href="https://github.com/anc1eeent/parallax-hud-gta/actions/workflows/build.yml"><img src="https://github.com/anc1eeent/parallax-hud-gta/actions/workflows/build.yml/badge.svg" alt="Build"></a>
</p>

<p align="center">
  <b><a href="https://github.com/anc1eeent/parallax-hud-gta/releases">Download the latest version</a></b>
  &nbsp;·&nbsp; <a href="#installation">Installation</a>
  &nbsp;·&nbsp; <a href="CHANGELOG.md">Changelog</a>
  &nbsp;·&nbsp; <a href="docs/ROADMAP.md">Roadmap</a>
</p>

<img src="docs/images/map.jpg" alt="Las Venturas on the 3D map: casinos as plain blue buildings, with icons and names" width="100%">

## The 3D map

The whole state in the style of GTA 6: flat from above, tilting into streets and towers as you zoom in. The mod makes it on your PC, from your own copy of the game.

- **Icons** for every kind of place, and an index that flies to the one you choose
- **A route** along the roads to your waypoint, with its length
- **Names** of cities and districts, in the language of the game
- **Gang territories**, shown or hidden with one key
- **Fog** over the places where you have never been

<img src="docs/images/map-route.jpg" alt="Los Santos from above, with a route from Jefferson to Mulholland" width="100%">

## The menus

The game starts with a live view of San Andreas. With a save, it is the town where you saved, at the same time of day and in the same weather.

<img src="docs/images/start-screen.jpg" alt="The start screen: a live view of Grove Street with the title and three key prompts" width="100%">

The pause menu is a side panel over a blurred frame of the game, and Load Game shows the mission, the progress and a picture for each save. The settings have the game's options in one place, and keys are changed right on a picture of a keyboard and a mouse.

<p align="center">
  <img src="docs/images/pause-menu.jpg" alt="The pause menu: a green side panel over a blurred frame of the game" width="49%">
  <img src="docs/images/settings-controls.jpg" alt="The Controls tab: a keyboard and a mouse with the keys in use marked by color" width="49%">
</p>

Everything is in the game's five languages, English, French, German, Italian and Spanish, and also in Ukrainian and Russian.

Brief, Stats and the page for saving the game still look as in the original. A new HUD and a minimap come in the next version: see the [roadmap](docs/ROADMAP.md). Vice City and GTA III follow San Andreas.

## Installation

You need GTA San Andreas **1.0 US**. With any other version the mod stays off, and the game runs as before.

1. Download `ParallaxHUD-v….zip` from [Releases](https://github.com/anc1eeent/parallax-hud-gta/releases).
2. Install it one of two ways:
   - **With [Mod Loader](https://github.com/thelink2012/modloader):** unpack the archive into the game folder.
   - **With an ASI loader only:** copy the contents of `modloader/ParallaxHUD` from the archive into the game's `scripts` folder.
3. Start the game.

**At the first start** the mod makes the 3D map from your game files, once and in the background. You can play meanwhile: a thin bar shows the progress, and the original map opens until the new one is ready. It takes from half a minute to a few minutes, and 136 MB on the disk.

**To update,** unpack the new version over the old one. Your own keys are kept. If the new version makes a better map, it is made again.

**To remove the mod,** delete `ParallaxHUD.SA.asi` and the `ParallaxHUD` folder next to it. Settings and keys you changed stay in the game: to go back to the original ones, choose **Restore All** in the settings first.

**If something goes wrong,** [open an issue](https://github.com/anc1eeent/parallax-hud-gta/issues/new/choose) and attach `ParallaxHUD.log`, which is next to `ParallaxHUD.SA.asi`.

## Controls in the menus

The keys for each screen are shown at the bottom right.

| Key | What it does |
|---|---|
| **↑ ↓** | Choose a line |
| **← →** | Change an option |
| **Enter** | Open or apply |
| **Backspace**, **Esc** | Back |
| **Q**, **E** | Previous and next settings tab |
| **Del** | Restore the defaults of a tab, clear a key, or delete a save |

The mouse and the gamepad work in the pause menu and on the map.

### On the map

| Keyboard | Mouse | Gamepad | What it does |
|---|---|---|---|
| **W A S D**, arrows | drag | left stick | Move |
| **+ −**, **Page Up**, **Page Down** | wheel | right stick, **L2**, **R2** | Zoom |
| **Q**, **E** | drag with the right button | right stick | Turn |
| **T** | | press the right stick | 2D or 3D view |
| **C** | | press the left stick | Go to the player |
| **Enter** | click | **Square** | Set or remove the waypoint |
| **Tab** | click on an icon at the left | D-pad | Index of all places |
| **G** | | **L1** | Hide or show gang territories |
| **Backspace**, **Esc** | | **Triangle** | Back |

## Principles

- GTA 6 inspires the layout and behavior. Icons, fonts and colors are original — no GTA 6 assets are used.
- No game files are redistributed. The 3D map is made on the player's PC from their own copy of the game.
- Single-player only.

## Building

### Requirements

- Windows with Visual Studio 2026 and the **Desktop development with C++** workload (MSVC v145)
- GTA San Andreas 1.0 US for testing, with an ASI loader

[plugin-sdk](https://github.com/DK22Pac/plugin-sdk) is a submodule, so there is nothing to install for it.

### Environment variables

| Variable | Points to |
|---|---|
| `PLUGIN_SDK_DIR` | `third_party\plugin-sdk` in the repository, as a full path |
| `GTA_SA_DIR` | the game folder used for testing |

### Steps

1. Clone the repository together with the submodule:
   ```
   git clone --recurse-submodules https://github.com/anc1eeent/parallax-hud-gta.git
   ```
2. In the repository folder, generate the plugin-sdk projects:
   ```
   third_party\plugin-sdk\tools\premake\premake5.exe vs2026 --file=third_party\plugin-sdk\tools\premake\premake5.lua
   ```
3. Open `third_party\plugin-sdk\plugin_sa\Plugin_SA.vcxproj` and build it for **Win32** in both the **zDebug** and **Release** configurations. This produces `Plugin_d.lib` and `Plugin.lib` in `output\lib`.
4. Open `ParallaxHUD.slnx` in the same Visual Studio, select **Debug | x86** and build. The ASI is written to `bin\Debug` and copied to `%GTA_SA_DIR%\scripts`, together with the mod's files from `assets` (into `scripts\ParallaxHUD`); **F5** starts the game with the debugger attached.

## Roadmap

See [docs/ROADMAP.md](docs/ROADMAP.md).

## Author

ParallaxHUD is made by **Ivan Fedorchuk**: [GitHub](https://github.com/anc1eeent) · [LibertyCity](https://libertycity.net/user/Ivan+Fedorchuk/)

## License

[MIT](LICENSE). plugin-sdk is licensed under zlib.

### Third-party

| Component | Author | License |
|---|---|---|
| [Rethink Sans](https://github.com/hans-thiessen/Rethink-Sans) font | The Rethink Sans Project Authors | [SIL OFL 1.1](assets/fonts/RethinkSans/OFL.txt) |
| [Saira ExtraCondensed](https://github.com/Omnibus-Type/Saira) font | The Saira Project Authors | [SIL OFL 1.1](assets/fonts/SairaExtraCondensed/OFL.txt) |
| [Wix Madefor Text](https://github.com/wix/wixmadefor) font, for Cyrillic names | The Wix Madefor Project Authors | [SIL OFL 1.1](assets/fonts/WixMadeforText/OFL.txt) |
| [Sofia Sans Extra Condensed](https://github.com/lettersoup/Sofia-Sans) font, for Cyrillic names | The Sofia Sans Project Authors | [SIL OFL 1.1](assets/fonts/SofiaSansExtraCondensed/OFL.txt) |
| [stb_truetype, stb_rect_pack, stb_image](https://github.com/nothings/stb) | Sean Barrett | [Public domain or MIT](third_party/stb/LICENSE) |
| [JSON for Modern C++](https://github.com/nlohmann/json) | Niels Lohmann | [MIT](third_party/nlohmann/LICENSE.MIT) |
| [meshoptimizer](https://github.com/zeux/meshoptimizer) | Arseny Kapoulkine | [MIT](third_party/meshoptimizer/LICENSE.md) |
| [Clipper2](https://github.com/AngusJohnson/Clipper2) | Angus Johnson | [Boost](third_party/clipper2/LICENSE) |
| [doctest](https://github.com/doctest/doctest), only for the tests | Viktor Kirilov | [MIT](third_party/doctest/LICENSE.txt) |

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md).

## Disclaimer

Grand Theft Auto and GTA are trademarks of Take-Two Interactive Software. This project is not affiliated with or endorsed by Rockstar Games or Take-Two Interactive.
