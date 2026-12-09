# AGENTS.md — Contributor & AI Agent Guide for `obs-vj-deck`

This file gives coding agents and contributors the exact context, architecture invariants, build commands, and conventions needed to work safely and efficiently in this repository.

---

## 1. Project Overview & Design Principles

`obs-vj-deck` is a minimal, matte dark-theme clip grid dock plugin for **OBS Studio**, built on and packaged together with a modified version of Exeldro's **OBS Source Switcher** (`third_party/obs-source-switcher/`).

- **Keep it barebones and minimal:** Rows represent `source_switcher` layers in the active OBS scene; columns represent clip slots. Avoid UI clutter, unnecessary dialogs, or heavy external runtime dependencies.
- **Cross-platform first (Windows MSVC x64 + Linux GCC/Clang):** Every change must compile cleanly with **both** MSVC (`/W4 /utf-8 /DNOMINMAX`) and GCC/Clang (`-Wall -Wextra`) under C++20 (C11 for `source-switcher.c`).
- **License (GPL-2.0):** Preserve Exeldro's copyright/license in `third_party/obs-source-switcher/`. If you modify `source-switcher.c`, update its top modification header (with date) and `NOTICE.md`.

---

## 2. Repository Structure

```text
obs-vj-deck/
├── CMakeLists.txt                       # Builds obs-vj-deck-core, obs-vj-deck, bundled source-switcher, and tests
├── CMakePresets.json                    # Presets: linux-x64, windows-x64, windows-x64-ninja
├── LICENSE                              # GPL-2.0
├── NOTICE.md                            # Third-party attribution & source-switcher modification log
├── .github/workflows/build.yml          # Native Windows x64 + Linux x64 builds, tests, packages & Releases
├── cmake/simde-fallback/                # x86/x86_64 <emmintrin.h> shim when system SIMDe headers are absent
├── data/locale/en-US.ini                # Plugin localization strings
├── src/
│   ├── deck-utils.{hpp,cpp}             # Pure C++20 core (zero OBS/Qt deps): extension classification, volume curve,
│   │                                    #   transition formatting, sparse grid reconciliation, rename tracking
│   ├── switcher-bridge.{hpp,cpp}        # libobs + obs-frontend-api bridge to source_switcher & color_filter_v2
│   ├── deck-style.hpp                   # Self-contained dark Qt Stylesheet (QSS)
│   ├── clip-cell-widget.{hpp,cpp}       # Drag-and-drop cell (click clip = trigger, click empty = clear row)
│   ├── layer-row-widget.{hpp,cpp}       # One layer row: name, eject (×), OP, TR, VOL + M mute, cell strip
│   ├── vj-deck-widget.{hpp,cpp}         # Main dock widget, column headers, scene sync, JSON persistence
│   └── plugin-main.cpp                  # OBS_DECLARE_MODULE, dock registration, frontend/save/rename callbacks
├── tests/
│   └── deck-utils-test.cpp              # Standalone CTest suite for obs-vj-deck-core (no OBS runtime needed)
└── third_party/obs-source-switcher/     # Vendored & enhanced Exeldro Source Switcher (v0.4.4-vj, GPL-2.0)
```

---

## 3. Build, Test & Install Commands

### Linux (Arch / Ubuntu / Fedora)
```bash
cmake --preset linux-x64
cmake --build build/linux-x64
ctest --test-dir build/linux-x64 --output-on-failure

# Verify zero undefined symbols in compiled plugins
ldd -r build/linux-x64/obs-vj-deck.so
ldd -r build/linux-x64/source-switcher.so

# Install both plugins into OBS's per-user plugins directory
cmake --install build/linux-x64 --prefix ~/.config/obs-studio/plugins

# Optional: build portable ZIP/TGZ bundle in release/
cpack --config build/linux-x64/CPackConfig.cmake -B release
```

> **Linux note:** `CMakeLists.txt` prefers `pkg-config` (`libobs`, `obs-frontend-api`) on Linux so distros whose `libobsConfig.cmake` requires optional `SIMDe` still build cleanly using `cmake/simde-fallback/` on x86_64.

### Windows (Visual Studio 2022, x64)
```powershell
cmake --preset windows-x64 -DCMAKE_PREFIX_PATH="C:/path/to/obs-sdk;C:/path/to/qt6"
cmake --build --preset windows-x64
ctest --test-dir build/windows-x64 -C RelWithDebInfo --output-on-failure
cmake --install build/windows-x64 --config RelWithDebInfo --prefix "$env:APPDATA/obs-studio/plugins"
```

- **Automated CI Builds (Windows + Linux):** `.github/workflows/build.yml` builds native MSVC x64 `Release` DLLs against official OBS Studio `33.0.3` and matching `obs-deps` Qt6 (`2026-10-23`) AND native Linux x64 `.so` plugins on `ubuntu-24.04`, runs `ctest`, checks `dumpbin /DEPENDENTS` and `ldd -r`, and packages:
  1. `obs-vj-deck-v<ver>-windows-x64-plugins.zip` (Windows plugin-only drop-in bundle)
  2. `OBS-Studio-<obs>-VJ-Deck-v<ver>-Windows-x64-Portable.zip` (full all-in-one portable Windows OBS with `portable_mode.txt`)
  3. `obs-vj-deck-v<ver>-linux-x64-plugins.{tar.gz,zip}` (Linux OBS 28+ user plugin bundle)
- **Important ABI rule:** Do **not** cross-compile Windows `.dll`s with MinGW GCC — official Windows OBS Studio and Qt6 are built with MSVC, and C++ Qt6 plugins must match the MSVC ABI.

---

## 4. Critical Architecture & OBS Invariants (Read Before Editing)

1. **Composite Audio Propagation (`OBS_SOURCE_COMPOSITE`):**
   - `source_switcher` is a composite source; `libobs` (`obs-audio.c`) does **not** apply volume or mute from a composite parent to its children.
   - `SwitcherBridge::SetVolume()` and `SetMuted()` persist the row's canonical state on the `source_switcher` **and** propagate recursively to every child/derivative source via `obs_source_enum_full_tree()` + `S_SOURCES`.
   - Newly dropped (`AddDroppedFileToSwitcher`) and triggered (`TriggerClip`) clips must always inherit the row's current volume and mute state.
   - Volume slider uses a cubic perceptual taper (`SliderPercentToVolumeGain` / `VolumeGainToSliderPercent` in `src/deck-utils.cpp`).

2. **Per-Row Opacity (`color_filter_v2`):**
   - OBS has no native per-scene-item opacity. `SwitcherBridge::SetOpacity()` lazily attaches and updates a managed built-in `"color_filter_v2"` filter named `"VJ Deck Opacity"` (`"opacity"` double in `[0.0, 1.0]`).

3. **Deferred `obs_source_update()` Refcount Handoff:**
   - Because `source_switcher` sets `OBS_OUTPUT_VIDEO`, `obs_source_update()` defers `switcher_update()` to the next video frame (~16 ms).
   - Never immediately release a freshly created dropped clip source before `switcher_update()` calls `obs_get_source_by_name()`. Keep it in `VJDeckWidget::pendingKeepAlive_` briefly (350 ms) and always clear `pendingKeepAlive_` in `VJDeckWidget::shutdown()` on `OBS_FRONTEND_EVENT_EXIT`.

4. **Modified `source-switcher` `proc_handler` Contract:**
   `third_party/obs-source-switcher/source-switcher.c` adds five `proc_handler` procedures used by `SwitcherBridge` (with fallbacks for upstream compatibility):
   - `void get_current_source(out string source_name)`
   - `void switch_to_source(in string source_name, in bool restart_if_active)`
   - `void switch_to_none()`
   - `void set_transition_duration(in int duration_ms)` — updates transition speed live without re-running `switcher_update()`
   - `void set_cleared(in bool cleared)` — prevents `switcher_update()` from auto-triggering Clip 0 on a cleared layer

5. **RAII & Thread Safety:**
   - Always use `<obs.hpp>` RAII wrappers (`OBSSourceAutoRelease`, `OBSDataAutoRelease`, `OBSDataArrayAutoRelease`, `OBSWeakSource`).
   - OBS signals (`source_rename`, `obs_frontend_event`) can fire off the Qt GUI thread — always marshal UI updates with `QMetaObject::invokeMethod(..., Qt::QueuedConnection)`.
   - Never hold strong `OBSSource` references in widgets across OBS shutdown (`OBS_FRONTEND_EVENT_EXIT`); hold `OBSWeakSource` and lock with `OBSGetStrongRef()`.

6. **Cross-Platform & Qt Hygiene:**
   - **No POSIX-only headers** (`unistd.h`, `sys/stat.h`, etc.) in `src/` or `tests/`. Always include standard headers explicitly (`<algorithm>`, `<cmath>`, `<cstring>`, `<cstdint>`) — MSVC does not pull them transitively like libstdc++.
   - **Avoid Qt keyword collisions:** Do not name members/variables `slots`, `signals`, or `emit` (Qt macros expand them in headers included by Qt files).
   - **Paths:** Convert OS paths via `QUrl::toLocalFile().toUtf8().toStdString()`. Ensure pure path helpers handle both `/` and `\`.

---

## 5. Testing & Contribution Checklist

Before committing any change:
1. Keep pure business logic in `obs-vj-deck-core` (`src/deck-utils.*`) and add unit tests in `tests/deck-utils-test.cpp`.
2. Build cleanly with zero warnings (`cmake --build build/linux-x64`).
3. Run `ctest --test-dir build/linux-x64 --output-on-failure` and verify `100% tests passed`.
4. Confirm `ldd -r build/linux-x64/obs-vj-deck.so` reports zero undefined symbols.
5. Check that no POSIX-only headers or missing standard includes were introduced (for Windows MSVC CI compatibility).
6. Do not commit `build/`, `release/`, or `dist/` artifacts (covered by `.gitignore`).
