# `bat-bricks` — Status Dashboard

> Keep this file `<= 120` lines. Measured evidence only; never prose estimates.

## Gate 0 Lock
- **Status**: `LOCKED` (owner-approved in `implementation_plan.md`)
- **Architecture**: 1:1 Source Port of `wasdhjklxyz/lb1` (GPL-3.0) + Deterministic Link Bridge + `SDL3` + `dxvk-native` / `vkd3d-shader` + `NuArena`/`NuPtr32` + `HandleTable`
- **Targets**: Linux (`x86-32` baseline, `x86_64`) & Android (`arm64-v8a`, Vulkan 1.1+)

## Milestone Gates

| Gate | Name | Status | Evidence |
|---|---|---|---|
| M0 | Clean-Room, Manifest & Anti-Drift | `VERIFIED` | `LICENSE` (GPL-3.0), `.gitignore`, `AGENTS.md`, `binary-manifest.json`, `check_no_drift.py` (0 violations), `verify_assets.py` |
| M1 | `lb1` Submodule, Link Bridge & Core Port | `VERIFIED` | `third_party/lb1@e6298506` (100% matched, 0 stubs, Steam + GOG), `link_bridge.py --audit`, Linux `x86-32` (4/4 unit), Linux `x86_64` SDL3+FFmpeg (4/4 unit), Android `arm64-v8a` NDK `libbatbricks.so` |
| M2 | Retail Link-Up, `.DAT` Oracle & Headless Boot | `VERIFIED` | `make verify && make gen` PASS on GOG (`858365b6...`); **350/350** `lb1` TUs compiled & linked (`bat-bricks-game`, 7.70 MiB, 0 unresolved, reaches `WinMain`→`Batte_main`/`NuMain` with 0 traps); Recipe 3 `.DAT` oracle **7/7 archives, 10,645/10,645 files (442 LZ2K, 624 `.gsc`, 2,578 `.an3`, 6.99 GiB)** 1:1 SHA-256 parity + negative control PASS |
| M3 | D3D9→Vulkan (`dxvk-native` + `vkd3d-shader`) & Pixel Gate 1× | `IN_PROGRESS` | Vendored `vkd3d@2.2` (`libvkd3d_shader.a` built on Linux `x86-32`, `x86_64`, Android `arm64-v8a`) + `dxvk@3.2.1` (`libdxvk_d3d9.so` built on Linux `x86-32` & `x86_64`); `D3DXCompileShader` + `ID3DXConstantTable` live; `test_hlsl_compile_all` PASS (**126/126** `.rdata` blobs + **2/2** Bink HLSL + **198,795 B** uber-shader template, **0** failures); next: first Vulkan frame + `pixel_gate.py` |
| M4 | 64-bit Full Link (`x86_64` + Android `arm64-v8a` APK) | `PARTIALLY_VERIFIED` | `NuArena`/`NuPtr32` + `libbatbricks.so` (`arm64-v8a`) + `libvkd3d_shader.a` (`arm64-v8a`) green; full APK + 32v64 game lockstep pending M3 |
| M5 | Opt-In Modernizations (A/B `OFF == 1:1`) | `PENDING` | `PortOptions` contract + round-trip persistence verified; runtime hooks pending M3–M4 |

## Environment Gaps (`BLOCKED_ENVIRONMENT`)
- `wine` not installed on host (needed if capturing Wine/Proton reference frames `S-01..S-10`).

## Measured Counters
- `third_party/lb1` commit: `e6298506deb81b0e7b64c4a6b8c82ffb8bf8d3c9` (350 TUs, 14,642 matched / 0 stub functions, 5,965 undefined data VAs, `gog.tsv`: 7 sections / 115 address ranges)
- Vendored M3 graphics submodules: `third_party/vkd3d@vkd3d-2.2` (LGPL-2.1+, CMake static `libvkd3d_shader.a` on `x86-32` / `x86_64` / `arm64-v8a`) and `third_party/dxvk@v3.2.1` (zlib, `libdxvk_d3d9.so` on `x86-32` XCB+Wayland & `x86_64` SDL3+XCB+Wayland)
- Retail verification (`make verify && make gen`): PASS (`gog-2008`, SHA-1 `858365b6a2704fb6b50fe9a86e59e796caf534b1`, 7 `.DAT` archives + `Audio/` + `Movies/`, `build/generated/lb1_build_config.h` with `LB1_GOG=1`)
- Full `lb1` Linux `x86-32` link (`make build-game-linux32`): **350/350** TUs compiled (`30` anchor-patched in `build/generated/lb1_src`), `bat-bricks-game` (`9.51 MiB`, linked with `libvkd3d_shader.a`) has **0** unresolved symbols and reaches `FUN_00527f80` (`WinMain`) → `Batte_main` (`0x004b01d0` / `NuMain`) with **0** traps
- Recipe 3 `.DAT` archive oracle (`make test-dat-oracle`): **7/7** retail `.DAT` archives, **10,645/10,645** files (**442** LZ2K, **624** `.gsc`, **2,578** `.an3`, **6.99 GiB** unpacked), **0** SHA-256 mismatches, negative control PASS
- M3 HLSL SM1–3 & `dxvk-native` gate (`make test-hlsl-compile-all`): **126/126** precompiled `.rdata` shader blobs + **2/2** embedded Bink HLSL shaders + **198,795 B** embedded uber-shader template (`0x00969100` GOG) verified with **0** failures and **0** traps (`dxvk-native` exports `Direct3DCreate9` / `Direct3DCreate9Ex` on both `x86` and `x86_64`), negative control PASS
- `linux-x86-release` (`-m32`): **5/5** unit tests passing, 0 warnings
- `linux-x86_64-release` (SDL3 `3.4.22` + FFmpeg `63` + `vkd3d-shader 2.2`): **5/5** unit tests passing, 0 warnings
- `android-arm64-release` (NDK `arm64-v8a`, API 26): `libvkd3d_shader.a` + `libbat_bricks_port_core.a` + `libbatbricks.so` built cleanly, 0 warnings
- Differential suites (`test_oracle_manifest.py`, `test_dat_oracle.py`, `test_hlsl_compile_all.py`): all PASS
- `tools/check_no_drift.py`: PASS (0 violations)
