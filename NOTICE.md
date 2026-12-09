# Third-Party Notices & Attribution

This project is licensed under the **GNU General Public License v2.0** (see [LICENSE](LICENSE)) and builds upon the following open-source projects:

---

## 1. Source Switcher for OBS Studio (`obs-source-switcher`)

- **Author:** Exeldro (https://www.exeldro.com)
- **Repository:** https://github.com/exeldro/obs-source-switcher
- **OBS Resource Page:** https://obsproject.com/forum/resources/source-switcher.941/
- **Base Version:** `v0.4.4` (commit `821525c4043addca4c381995b7c36158aac8b9bf`)
- **License:** GNU General Public License v2.0 (see [third_party/obs-source-switcher/LICENSE](third_party/obs-source-switcher/LICENSE))
- **Location in this repository:** `third_party/obs-source-switcher/`

### Summary of Modifications (2026-12-08)
To enable smooth, glitch-free integration with `obs-vj-deck`, the following changes were made to `third_party/obs-source-switcher/source-switcher.c`:
1. Added `cleared` state tracking (`switcher->cleared`) so updating settings or adding clips to an empty/cleared layer does not unexpectedly trigger Clip 0.
2. Fixed a `TRANSITION_SHOW` vs. `TRANSITION_HIDE` check in `switcher_video_render()`, improved reference release ordering when clearing (`SWITCH_NONE`), and avoided a `0x0` initial transition size when fading in from empty.
3. Added `proc_handler` procedures (`get_current_source`, `switch_to_source`, `switch_to_none`, `set_transition_duration`, and `set_cleared`) for live control from `obs-vj-deck`.

---

## 2. OBS Studio

- **Authors:** OBS Studio Contributors (https://obsproject.com)
- **Repository:** https://github.com/obsproject/obs-studio
- **License:** GNU General Public License v2.0
- **Usage:** Links against `libobs` and `obs-frontend-api`; media and image drag-and-drop file extension classification in `src/deck-utils.cpp` follows OBS Studio's `OBSBasic_Dropfiles.cpp` conventions.
