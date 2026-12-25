# `bat-bricks` — Open Owner Questions

Log owner-only decisions or environment provisions here without halting unblocked work.

1. **Retail Game Dump (`BAT_BRICKS_GAME_DIR`)**: Please provide the path to your legally owned Steam copy of *LEGO Batman: The Videogame* (`LEGOBatman.exe` SHA-1 `ed6c37c5b896c0b91d90ebeebfe770c9a9630d32`, `GAME.DAT`, `HERO{1..3}.DAT`, `VILLAIN{1..3}.DAT`, `Audio/`, `Movies/`) when ready for M2 (`make verify && make gen`).
2. **Wine / Proton Reference Oracle**: `wine` is currently absent on this host; confirm whether you want to install Wine/Proton for M2–M3 reference frame captures (`S-01..S-10`) or supply reference `.ppm`/`.oracle.jsonl` dumps from another machine.
3. **`meson` & `vkd3d-shader` System/Vendored Deps**: For M3 (`dxvk-native` + `vkd3d-shader`), confirm whether to install `meson`/`vkd3d` via system packages or build them as vendored CMake/ExternalProject subprojects.
4. **Global Skill Symlinks**: Skills/templates from `akitaonrails/rea-research` are applied inside `bat-bricks` (`AGENTS.md`, `tools/check_no_drift.py`). Let us know if you also want symlinks created in `~/.agents/skills/`.
