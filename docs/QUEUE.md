# `bat-bricks` — Active Execution Queue (`[NORTH STAR]`)

Work strictly top-to-bottom. Each item must have a concrete, automated verification gate.

## M0 — Clean-Room Governance & Anti-Drift
- [x] Initialize Git repository, GPL-3.0 `LICENSE`, strict `.gitignore`, `AGENTS.md`, `docs/binary-manifest.json`, `tools/check_no_drift.py`, and `tools/verify_assets.py` — **Gate**: `python3 tools/check_no_drift.py --sim-dir src --diff-test-dir tests/differential --queue docs/QUEUE.md` exits `0`.

## M1 — Upstream `lb1`, Link Bridge & Core Port Infrastructure
- [x] Pin `third_party/lb1` submodule (`e6298506`, Steam + GOG) and implement `tools/link_bridge.py` (`--audit` + `--generate-prelude` + `--generate` modes) — **Gate**: `python3 tools/link_bridge.py --audit` reports exact `lb1` symbol gap from `tools/symbols/*.tsv` with exit `0`.
- [x] Implement core `src/port/` libraries (`HandleTable`, `NuArena`/`NuPtr32`, Case-Insensitive VFS, `PortOptions`, Win32 queue & gamepad mapper, SDL3 platform host, DirectSound8 shim, FFmpeg Bink player) and `CMakePresets.json` — **Gate**: `linux-x86` (`-m32`) AND `linux-x86_64` builds pass `ctest --output-on-failure` with `0` failures.
- [x] Scaffold `android/` Gradle/NDK `arm64-v8a` project and verify cross-compilation of `bat_bricks_port_core` + `libbatbricks.so` with Android NDK CMake toolchain — **Gate**: `cmake --preset android-arm64-release && cmake --build --preset android-arm64-release` exits `0`.

## M2 — Retail Link-Up, `.DAT` Self-Checking Oracle & Headless Boot (Requires Retail Files)
- [x] Supply retail `LEGOBatman.exe` (Steam `ed6c37c5...` or GOG `858365b6...`) + `.DAT`/`Audio`/`Movies` via `BAT_BRICKS_GAME_DIR` / `game_files/` and pass `make verify && make gen` — **Gate**: `tools/verify_assets.py` exits `0` and `build/generated/` synthesizes cleanly.
- [x] Compile & link `third_party/lb1/src/{nu2api,gameapi,batman}` against `build/generated/` + `src/port/` on `linux-x86-release` (`-m32`) — **Gate**: executable links with `0` unresolved symbols and reaches `NuMain` entry.
- [x] Run Recipe 3 `.DAT`/`.gsc`/`.an3` archive integrity oracle across all 7 `.DAT` files — **Gate**: 100% file decompression & SHA-256 parity.

## M3 — Graphics Bring-Up (`dxvk-native` + `vkd3d-shader`) & 1× Pixel Gate
- [x] Vendor/build `dxvk-native` and `vkd3d-shader` and compile 100% of embedded HLSL SM1–3 shaders from `.rdata` — **Gate**: `test_hlsl_compile_all` reports `0` shader compilation failures.
- [x] Present first authentic frame on Linux Vulkan 1.1 and pass `tools/oracle/pixel_gate.py` (`S-01` Legal → ESRB → 3D Gotham cutscene verified @ 1920×1080 60 FPS, 2,400 frames, 222 draws/frame, 0 traps, `worst_channel_delta=0`, `pct_bad=0.0000%`).

## M4 — Full 64-bit Migration (`x86_64` & Android `arm64-v8a`)
- [ ] Wire `NuArena`/`NuPtr32<T>` across `lb1` heap/file loaders and pass `tools/oracle/compare_32_vs_64.py` (`0` state divergences across 600+ frames).
- [ ] Build signed debug APK (`cd android && ./gradlew assembleDebug`) and pass Android `arm64-v8a` Vulkan boot + lifecycle smoke test via `adb`.

## M5 — Opt-In Modernizations (`OFF == 1:1`)
- [ ] Wire resolution scaling, Hor+ widescreen, on-screen touch overlay, Nintendo button layout, FPS counter, and skip cutscenes behind `PortOptions` A/B switches.
- [ ] Research and document an Enhanced Rendering Framework in `docs/ERF_DESIGN.md`: audit NuCore rendering and extension points; compare rendering backends; assess temporal, lighting, geometry, and post-processing techniques; propose configuration, performance budgets, validation, risks, and an incremental roadmap. **Research only**: do not implement rendering features or modify `third_party/lb1/` — **Gate**: each deliverable in the design brief has evidence or is explicitly marked unknown, with no unsupported compatibility or benchmark claims.
