# bat-bricks

[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE)
[![Targets](https://img.shields.io/badge/Targets-Linux%20x86%2F64%20%7C%20Android%20arm64--v8a-brightgreen)](#targets--build-presets)
[![Upstream Decomp](https://img.shields.io/badge/Upstream-wasdhjklxyz%2Flb1-orange)](https://github.com/wasdhjklxyz/lb1)
[![Methodology](https://img.shields.io/badge/Standard-rea--research%201%3A1-purple)](https://github.com/akitaonrails/rea-research)

**`bat-bricks`** is an open-source, clean-room native **Linux** (`x86-32` / `x86_64`) and **Android** (`arm64-v8a`, Vulkan 1.1+) source port of ***LEGO® Batman™: The Videogame* (2008)** built directly on top of the byte-matching C/C++ decompilation [`wasdhjklxyz/lb1`](https://github.com/wasdhjklxyz/lb1).

The project follows the strict **1:1 anti-drift** and **oracle-first (`M0 → M5`)** engineering discipline of [`akitaonrails/rea-research`](https://github.com/akitaonrails/rea-research): **zero gameplay, physics, AI, or level logic is rewritten by hand** — all port effort lives exclusively at the deterministic link boundary and OS/graphics/audio/video/input layers.

> [!IMPORTANT]
> **Legal & Clean-Room Notice**: This repository contains **zero** copyrighted game code, binaries, or assets. You must provide your own legally purchased **Steam** or **GOG** PC copy of *LEGO Batman: The Videogame* (`LEGOBatman.exe`, `*.DAT`, `Audio/`, `Movies/`). `bat-bricks` is an independent preservation and portability project and is not affiliated with, endorsed by, or sponsored by TT Games, Warner Bros., DC, or the LEGO Group.

---

## Project Status

Current live counters and blockers are tracked in [`docs/STATUS.md`](docs/STATUS.md) and [`docs/QUEUE.md`](docs/QUEUE.md).
Compiler and ABI adaptations needed to build the VC8-era decompilation with Clang are documented in [`docs/COMPILER_COMPATIBILITY.md`](docs/COMPILER_COMPATIBILITY.md).

This project is not yet a complete or fully playable port. Linux live rendering has been demonstrated through the opening sequence, but that does not establish full gameplay, platform, or visual parity. See [`TODO.md`](TODO.md) for the known work summary and [`CONTRIBUTING.md`](CONTRIBUTING.md) for contribution requirements.

| Gate | Milestone | Status | Notes |
|---|---|---|---|
| **M0** | Clean-Room Repo, Manifest & Anti-Drift Gates | ✅ `VERIFIED` | `AGENTS.md`, `binary-manifest.json`, `check_no_drift.py`, `verify_assets.py` |
| **M1** | `lb1` Submodule, Link Bridge & Core Port | ✅ `VERIFIED` | `lb1@e6298506` (100% matched, Steam + GOG), `link_bridge.py`, Linux `x86-32` & `x86_64` (4/4 unit tests), Android `arm64-v8a` `libbatbricks.so` |
| **M2** | Retail Link-Up, `.DAT` Integrity Oracle & Headless Boot | ✅ `VERIFIED` | `make verify && make gen` PASS on GOG (`858365b6...`); 350/350 `lb1` TUs linked (`0` unresolved, reaches `WinMain`→`Batte_main`); Recipe 3 `.DAT` oracle 10,645/10,645 files (7/7 archives, 6.99 GiB) 1:1 SHA-256 parity |
| **M3** | D3D9 → Vulkan 1.1 (`dxvk-native` + `vkd3d-shader`) & 1× Pixel Gate | ✅ `VERIFIED` | Live Vulkan rendering (2,400 frames at 1920×1080, 60 FPS), 262 SM3 shaders compiled, 0 traps; deterministic pixel gate (`worst_channel_delta=0`) |
| **M4** | Full 64-bit Port (`x86_64` + Android `arm64-v8a` APK) & 32v64 Lockstep | 🟡 `PARTIAL` | `NuArena`/`NuPtr32` + NDK `libbatbricks.so` green; full game lockstep & APK pending M2–M3 |
| **M5** | Opt-In Modernizations (`OFF == 1:1` identical) | ⬜ `PENDING` | `PortOptions` config ready; runtime hooks behind A/B switches after M3–M4 |

---

## Live Frame

Captured from the game running through the Linux Vulkan port at 1920×1080.

![LEGO Batman running in bat-bricks](docs/images/live-game-frame.png)

## Architecture

```mermaid
flowchart LR
    LB1["third_party/lb1 (Read-Only)<br/>NuCore · gameapi · batman · libvorbis"] --> MEM["src/port/memory/<br/>NuArena · NuPtr32 · HandleTable"]
    BRIDGE["tools/link_bridge.py<br/>build/generated/ (gitignored)"] --> MEM
    MEM --> BOUNDARY["src/port/<br/>Win32 · VFS · SDL3 · Audio · Bink · D3D9→Vulkan"]
    BOUNDARY --> LIN32["Linux x86-32<br/>Baseline M1–M3"]
    BOUNDARY --> LIN64["Linux x86_64<br/>SDL3 + FFmpeg"]
    BOUNDARY --> AND64["Android arm64-v8a<br/>NDK + Vulkan 1.1"]
```

### Core Components

| Path | Responsibility |
|---|---|
| `third_party/lb1/` | Read-only upstream submodule of [`wasdhjklxyz/lb1`](https://github.com/wasdhjklxyz/lb1) (GPL-3.0, 100% byte-matched, Steam + GOG). Never edited by hand. |
| `third_party/vkd3d/` | Read-only upstream submodule of WineHQ [`vkd3d`](https://gitlab.winehq.org/wine/vkd3d) (`vkd3d-2.2`, LGPL-2.1+), built out-of-tree via CMake (`libvkd3d_shader.a`) for Linux `x86-32`, `x86_64`, and Android `arm64-v8a`. |
| `third_party/dxvk/` | Read-only upstream submodule of [`doitsujin/dxvk`](https://github.com/doitsujin/dxvk) (`v3.2.1`, zlib), built out-of-tree as `dxvk-native` (`libdxvk_d3d9.so`) for D3D9 → Vulkan 1.1. |
| `tools/link_bridge.py` | Audits `lb1` symbol tables (`tools/symbols/*.tsv`), generates VC8→Clang/GCC prelude, and synthesizes missing `.rdata`/`.data` definitions from a SHA-1-verified `LEGOBatman.exe` into `build/generated/`. |
| `src/port/memory/` | 32-bit generational `HandleTable` (eliminates 64-bit host pointer truncation) and `NuArena` + `NuPtr32<T>` / `NuVariPtr32` (preserves exact 4-byte NuCore struct offsets and `.gsc`/`.ghg` pointer fixups on `x86_64` and `arm64-v8a`). |
| `src/port/vfs/` | Case-insensitive Virtual Filesystem normalizing Windows `\` paths and drive prefixes, mounting retail media read-only and writing saves atomically to user storage. |
| `src/port/win32/` | Exact 32-bit `MSG` / `XINPUT_STATE` ABI layouts, FIFO message queue (`PM_REMOVE`, filters, real `WndProc` dispatch), SDL3-backed XInput/DirectInput and DirectSound shims, plus the Bink 1.x import bridge. |
| `src/port/platform/` | `SDL3` host windowing, Vulkan surface setup, monotonic clock, input translation, and Android JNI bridge (`android_jni.cpp`). |
| `src/port/audio/` | DirectSound 8 circular secondary buffer shim (`Lock`/`Unlock`, dB attenuation) feeding `SDL_AudioStream` alongside `libogg`/`libvorbis`. |
| `src/port/video/` | FFmpeg library-backed Bink (`.BIK`) decoding for the port core. The full Linux x86-32 game's Bink import bridge decodes video and audio through the host `ffmpeg` executable and SDL3 audio. |
| `src/port/graphics/` | Graphics abstraction targeting `dxvk-native` (D3D9 → Vulkan 1.1) + `vkd3d-shader` (runtime HLSL SM1–3, replacing `d3dx9_35.dll`) and `1×` PPM P6 frame capture. |
| `src/port/config/` | `PortOptions` A/B switches for M5 QoL features (resolution scale, Hor+ widescreen, touch overlay, gyro aim, Nintendo layout, FPS counter, skip cutscenes) — all **OFF by default for 1:1 parity**. |
| `android/` | Gradle + CMake + Android NDK project targeting `arm64-v8a` (API 26+, Vulkan 1.1+). |

---

## Required Game Files

Both the **Steam PC** (2025-07-04 unpacked re-link, Steam App `21000`) and **GOG PC** (2008-09-05 unpacked build) releases pinned in [`docs/binary-manifest.json`](docs/binary-manifest.json) are supported:

- `LEGOBatman.exe` — Steam SHA-1 `ed6c37c5b896c0b91d90ebeebfe770c9a9630d32` **or** GOG SHA-1 `858365b6a2704fb6b50fe9a86e59e796caf534b1`
- `GAME.DAT`, `HERO1.DAT`, `HERO2.DAT`, `HERO3.DAT`, `VILLAIN1.DAT`, `VILLAIN2.DAT`, `VILLAIN3.DAT`
- `Audio/` and `Movies/`

> Proprietary Windows DLLs (`binkw32.dll`, `d3dx9_35.dll`, `GameExplorerHelper.dll`, `goggame-1423058542.dll`) are **not** required.

---

## Getting Started

### Prerequisites

- **Linux**: `git`, `cmake >= 3.22`, `ninja`, `clang` / `clang++` (with `-m32` multilib for the 32-bit baseline), `python3`, `ffmpeg` on `PATH` for Bink cutscenes, FFmpeg development libraries (`libavformat`, `libavcodec`, `libswscale`, `libavutil`) for the x86_64 port core, and Vulkan headers. SDL3 is pinned as a source submodule and built statically.
- **Android**: Android SDK + NDK (`r28+` / `r30+`), JDK 17+, Gradle.

### Clone

```bash
git clone --recurse-submodules https://github.com/Heus-Sueh/bat-bricks.git
cd bat-bricks
```

### Targets & Build Presets

```bash
# Run full verification gate:
# lb1 symbol audit + Linux x86-32 build/tests + Linux x86_64 build/tests
# + Android arm64-v8a NDK cross-compile + oracle checks + check_no_drift.py
make check

# Individual targets
make audit                 # Inspect third_party/lb1 linkability counters & emit compat prelude
make test-linux32          # Build & test Linux x86-32 baseline (-m32)
make test-linux64          # Build & test Linux x86_64 (SDL3 + FFmpeg)
make build-android-native  # Cross-compile libbatbricks.so for Android arm64-v8a
```

### Verify Retail Files & Generate Link Bridge

```bash
# Point to your legally owned Steam or GOG install directory (read-only)
export BAT_BRICKS_GAME_DIR="/path/to/LEGO Batman"

make verify   # Verifies SHA-1 & required .DAT/Audio/Movies against docs/binary-manifest.json
make gen      # Generates build/generated/ link bridge artifacts (gitignored)
```

---

## Anti-Drift & Verification Gates

Every milestone change must pass `make check`:

1. **`tools/check_no_drift.py`**: blocks wall-clock/host-RNG injection in simulation code, OS `#ifdef` leaks outside `src/port/`, raw 64→32-bit pointer truncation casts, and tautological differential tests — printing the active `[NORTH STAR]` item from [`docs/QUEUE.md`](docs/QUEUE.md).
2. **`tests/unit/`**: validates `HandleTable`, `NuArena`/`NuPtr32`, case-insensitive VFS, Win32 `MessageQueue`, XInput deadzones/remapping, DirectSound circular buffers, and `PortOptions` on both 32-bit and 64-bit architectures.
3. **`tests/differential/` & `tools/oracle/`**: verifies manifest pinning and Recipe 4 `1×` reference pixel diffing (`pixel_gate.py`, `max_delta <= 1`, `pct_bad <= 0.05%`).

---

## Acknowledgements

- [**`wasdhjklxyz/lb1`**](https://github.com/wasdhjklxyz/lb1) — matching PC decompilation of *LEGO Batman: The Videogame*.
- [**`opensagadev/saga`**](https://github.com/opensagadev/saga) & [**`saga-pc`**](https://github.com/opensagadev/saga-pc) — pioneering NuCore decompilation and cross-platform reference work.
- [**`akitaonrails/rea-research`**](https://github.com/akitaonrails/rea-research) — 1:1 reverse-engineering, anti-drift, and oracle-first porting methodology.

## License

`bat-bricks` is licensed under the **GNU General Public License v3.0** — see [LICENSE](LICENSE) for details.
