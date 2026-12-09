# OBS VJ Deck (`obs-vj-deck`)

A minimal clip-grid VJ Deck for OBS. It's basically a control layer for source-switcher that allows grid-style clip triggering.

The intend of this project is to be as beginner friendly as possible, to allow simple source switching for multiple displays for a simple video feed. 

## How to use

1. Install the plugin according to the instructions below.
2. Once on OBS you can enable the **VJ-Deck** window by going to **Docks -> VJ-Deck** and checking it on.
3. The **VJ-Deck** window will appear, press **`+Layer`** to add a new **Source Switcher** source and **`Sync`** to update and detect manually added layers.

> From OBS you can use **Effects Filters** and add a **Scaling/Aspect Ratio** filter to allow you to transform the layer freely.

### Plugin Installation Guide

Download the latest plugin bundle for your operating system from [GitHub Releases](https://github.com/GalanLefont/obs-vj-deck/releases). Each package includes both **`obs-vj-deck`** and the bundled modified **`source-switcher`** plugin.

#### Windows (64-bit)
1. Download `obs-vj-deck-v0.1.0-windows-x64-plugins.zip` from [GitHub Releases](https://github.com/GalanLefont/obs-vj-deck/releases).
2. Close **OBS Studio** if it is currently running.
3. Extract the contents of the ZIP directly into your OBS Studio installation folder (default: `C:\Program Files\obs-studio\`), merging the `obs-plugins\` and `data\` folders when prompted.
   - If you use a portable OBS Studio folder, extract into the root of that folder instead.
4. Start **OBS Studio** and enable the dock under **Docks -> VJ Deck**.

#### Linux (64-bit)
1. Download `obs-vj-deck-v0.1.0-linux-x64-plugins.tar.gz` (or `.zip`) from [GitHub Releases](https://github.com/GalanLefont/obs-vj-deck/releases).
2. Close **OBS Studio** if it is currently running.
3. Extract the archive into your OBS user plugins directory (`~/.config/obs-studio/plugins/`):
   ```bash
   mkdir -p ~/.config/obs-studio/plugins
   tar -xzf obs-vj-deck-v0.1.0-linux-x64-plugins.tar.gz -C ~/.config/obs-studio/plugins
   ```
   - If you run OBS via Flatpak, extract into `~/.var/app/com.obsproject.Studio/config/obs-studio/plugins/` instead.
4. Start **OBS Studio** and enable the dock under **Docks -> VJ Deck**.

## Future
This is a fully vibecoded plugin.

This project its not designed to be used as a fully capable tool for professional VJ's, but more of a simple solution to let a beginner trigger clips without a way to break anything.

As such, I do not intend to add any extra features, specially features that might add complexity or unstability. 


## Features
- **Resolume-style grid:** Rows represent `source_switcher` layers in the active OBS scene (stacked top-to-bottom); columns represent clip slots.
- **Drag & drop clips:** Drop video (`.mp4`, `.mov`, `.mkv`, `.webm`, etc.) or image (`.png`, `.jpg`, `.webp`, `.gif`, etc.) files directly from your OS file manager onto any cell to create an OBS source and add it to that row's `source_switcher`.
- **Per-row Opacity (`OP`):** Smooth `0–100%` GPU opacity slider via a managed `color_filter_v2` filter (`VJ Deck Opacity`).
- **Per-row Transition Speed (`TR`):** Live `0.0s–5.0s` transition duration control (`fade_transition` enabled by default).
- **Column triggers & Row eject:** Click `COL 1..N` to launch an entire column across all rows, or `×` to clear a row.
- **Persistent grid layout:** Sparse column positions save directly inside your OBS Scene Collection JSON.

## Prepackaged Releases (Windows & Linux)

Prebuilt Windows x64 and Linux x64 plugin packages are built automatically via GitHub Actions (`.github/workflows/build.yml`) and attached to [GitHub Releases](https://github.com/GalanLefont/obs-vj-deck/releases):

- **Windows x64 Plugin Bundle (`obs-vj-deck-v0.1.0-windows-x64-plugins.zip`):** Extract directly into your existing OBS Studio folder (merging `obs-plugins/` and `data/`).
- **Linux x64 Plugin Bundle (`obs-vj-deck-v0.1.0-linux-x64-plugins.tar.gz` / `.zip`):** Extract into `~/.config/obs-studio/plugins/`.

## Building on Linux

Prerequisites: `cmake`, `ninja`, C++20 compiler, `obs-studio` dev headers (`libobs`, `obs-frontend-api`), `Qt6` (`Core`, `Gui`, `Widgets`).

```bash
cmake --preset linux-x64
cmake --build --preset linux-x64
ctest --test-dir build/linux-x64 --output-on-failure

# Install both plugins into a portable release folder (or directly into ~/.config/obs-studio/plugins)
cmake --install build/linux-x64 --prefix ~/.config/obs-studio/plugins

# Optional: generate a distributable ZIP/TGZ containing both obs-vj-deck and source-switcher
cpack --config build/linux-x64/CPackConfig.cmake -B release
```

## Building on Windows (x64)

Prerequisites:
- Visual Studio 2022 (Desktop development with C++)
- CMake 3.22+
- OBS Studio SDK (`libobs` + `obs-frontend-api` CMake packages, e.g. from an OBS build or `obs-deps` / `obs-plugintemplate` prebuilt SDK)
- Qt 6 (matching OBS Studio's Qt6 version)

```powershell
cmake --preset windows-x64 `
  -DCMAKE_PREFIX_PATH="C:/path/to/obs-sdk;C:/path/to/qt6"

cmake --build --preset windows-x64
ctest --test-dir build/windows-x64 -C RelWithDebInfo --output-on-failure

# Install both plugins into OBS's per-user plugins directory:
cmake --install build/windows-x64 --config RelWithDebInfo --prefix "$env:APPDATA/obs-studio/plugins"

# Or build a portable ZIP bundle containing both obs-vj-deck and source-switcher:
cpack --config build/windows-x64/CPackConfig.cmake -C RelWithDebInfo -B release
```

### Package Layout (Windows & Linux)
When packaged or installed with `OBS_USER_PLUGIN_LAYOUT=ON` (default), both plugins are placed in OBS 28+'s standard bundle structure:

```text
<plugins-dir>/
├── obs-vj-deck/
│   ├── bin/64bit/obs-vj-deck.{dll,so}
│   └── data/locale/en-US.ini
└── source-switcher/
    ├── bin/64bit/source-switcher.{dll,so}
    └── data/locale/*.ini
```

Extract the ZIP directly into `%APPDATA%\obs-studio\plugins\` (Windows) or `~/.config/obs-studio/plugins/` (Linux), then restart OBS and open **Docks -> VJ Deck**.

## Attribution & License

This project is licensed under the **GNU General Public License v2.0** ([LICENSE](LICENSE)).

### Base Plugin Attribution
`obs-vj-deck` builds on and packages a modified version of **[Source Switcher for OBS Studio](https://github.com/exeldro/obs-source-switcher)** by **[Exeldro](https://www.exeldro.com)** ([OBS Forums Resource](https://obsproject.com/forum/resources/source-switcher.941/), base `v0.4.4`, commit `821525c`, GPL-2.0), vendored under `third_party/obs-source-switcher/`.

Modifications to `source-switcher.c` (2026-12-08):
- Added `cleared` state tracking so modifying settings or dropping clips onto a cleared layer does not auto-trigger clip 0.
- Fixed `TRANSITION_HIDE` check in `switcher_video_render()`, safe release order on `SWITCH_NONE`, and initial transition sizing from empty.
- Added `proc_handler` procedures (`get_current_source`, `switch_to_source`, `switch_to_none`, `set_transition_duration`, `set_cleared`) for direct live control from `obs-vj-deck`.

See [NOTICE.md](NOTICE.md) for full third-party notices and [third_party/obs-source-switcher/LICENSE](third_party/obs-source-switcher/LICENSE) for the original license. If you appreciate Source Switcher, consider supporting [Exeldro](https://www.paypal.me/exeldro).

