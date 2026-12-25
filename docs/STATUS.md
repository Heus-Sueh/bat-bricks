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
| M1 | `lb1` Submodule, Link Bridge & Core Port | `VERIFIED` | `third_party/lb1@f642541a`, `link_bridge.py --audit`, Linux `x86-32` (4/4 unit), Linux `x86_64` SDL3+FFmpeg (4/4 unit), Android `arm64-v8a` NDK `libbatbricks.so` |
| M2 | Retail Link-Up, `.DAT` Oracle & Headless Boot | `BLOCKED_ENVIRONMENT` | Awaiting user-supplied `LEGOBatman.exe` (`ed6c37c5...`) + `.DAT`/`Audio`/`Movies` via `BAT_BRICKS_GAME_DIR` |
| M3 | D3D9→Vulkan (`dxvk-native` + `vkd3d-shader`) & Pixel Gate 1× | `PENDING` | `pixel_gate.py` verified (pos/neg controls); awaiting `dxvk-native`, `vkd3d-shader`, and M2 |
| M4 | 64-bit Full Link (`x86_64` + Android `arm64-v8a` APK) | `PARTIALLY_VERIFIED` | `NuArena`/`NuPtr32` + `libbatbricks.so` (`arm64-v8a`) green; full APK + 32v64 game lockstep pending M2–M3 |
| M5 | Opt-In Modernizations (A/B `OFF == 1:1`) | `PENDING` | `PortOptions` contract + round-trip persistence verified; runtime hooks pending M3–M4 |

## Environment Gaps (`BLOCKED_ENVIRONMENT`)
- Retail `LEGOBatman.exe` + `*.DAT`/`Audio`/`Movies` not yet supplied (`BAT_BRICKS_GAME_DIR` unset).
- `wine` not installed on host (needed if capturing Wine/Proton reference frames `S-01..S-10`).
- `libvkd3d-shader` and `meson` not installed via system packages (needed for M3 `dxvk-native` + `vkd3d-shader`).

## Measured Counters
- `third_party/lb1` commit: `f642541a9af1d01f368052fe14f21584d985b594` (350 TUs, 14,635 matched / 7 stub functions, 5,955 undefined data VAs)
- `linux-x86-release` (`-m32`): **4/4** unit tests passing, 0 warnings
- `linux-x86_64-release` (SDL3 `3.4.22` + FFmpeg `63`): **4/4** unit tests passing, 0 warnings
- `android-arm64-release` (NDK `arm64-v8a`, API 26): `libbat_bricks_port_core.a` + `libbatbricks.so` built cleanly, 0 warnings
- `tests/differential/test_oracle_manifest.py`: PASS (manifest SHA-1 + `pixel_gate.py` positive & negative controls)
- `tools/check_no_drift.py`: PASS (0 violations)
