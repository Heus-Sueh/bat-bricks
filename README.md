# bat-bricks

Native **Linux** (`x86-32` / `x86_64`) and **Android** (`arm64-v8a`, Vulkan 1.1+) port of the matching C/C++ decompilation [`wasdhjklxyz/lb1`](https://github.com/wasdhjklxyz/lb1) of ***LEGO Batman: The Videogame* (2008)**.

Engineered under the 1:1 anti-drift and oracle-first methodology of [`akitaonrails/rea-research`](https://github.com/akitaonrails/rea-research).

> **Legal Notice**: This repository contains **zero** copyrighted game code, binaries, or assets. You must supply your own legally obtained Steam PC copy of *LEGO Batman: The Videogame* (`LEGOBatman.exe`, `*.DAT`, `Audio/`, `Movies/`). This project is not affiliated with or endorsed by TT Games, Warner Bros., DC, or the LEGO Group.

## Architecture Summary

- **1:1 Game Logic (`third_party/lb1`)**: Upstream `wasdhjklxyz/lb1` kept read-only — zero LLM rewrites of physics, AI, or gameplay.
- **Deterministic Link Bridge (`tools/link_bridge.py`)**: Synthesizes missing `.rdata`/`.data`/`.bss` definitions and symbol aliases into `build/generated/` (gitignored) from your verified `orig/LEGOBatman.exe` + `lb1` symbol tables.
- **64-bit Portability (`src/port/memory/`)**: `NuArena4G` + `NuPtr32<T>` preserve exact 32-bit NuCore struct offsets and `.gsc`/`.ghg` pointer fixups on `x86_64` and Android `arm64-v8a`, while `HandleTable` prevents 64-bit host pointer truncation.
- **Platform Boundary (`src/port/`)**: `SDL3` (window, Vulkan surface, gamepad, touch, gyro, audio streams), case-insensitive VFS, D3D9→Vulkan (`dxvk-native` + `vkd3d-shader`), and FFmpeg Bink video playback.

## Quick Start

```bash
# 1. Verify anti-drift gates, symbol audit, Linux 32-bit/64-bit builds & unit tests
make check

# 2. Verify your retail Steam game files (read-only)
BAT_BRICKS_GAME_DIR=/path/to/LEGOBatman make verify

# 3. Generate deterministic link bridge (into build/generated/, gitignored)
BAT_BRICKS_GAME_DIR=/path/to/LEGOBatman make gen

# 4. Cross-compile native Android arm64-v8a port library
make build-android-native
```

## License

Distributed under the **GNU General Public License v3.0** (see [LICENSE](LICENSE)), matching upstream `wasdhjklxyz/lb1`.
