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
| M1 | `lb1` Submodule, Link Bridge & Core Port | `VERIFIED` | `third_party/lb1@25b38f3` (100% matched, 0 stubs, Steam + GOG), `link_bridge.py --audit`, Linux `x86-32` (5/5 unit), Linux `x86_64` SDL3+FFmpeg (5/5 unit), Android `arm64-v8a` NDK `libbatbricks.so` |
| M2 | Retail Link-Up, `.DAT` Oracle & Headless Boot | `VERIFIED` | `make verify && make gen` PASS on GOG (`858365b6...`); **350/350** `lb1` TUs compiled & linked (`bat-bricks-game`, 9.63 MiB, 0 unresolved); Recipe 3 `.DAT` oracle **7/7 archives, 10,645/10,645 files (442 LZ2K, 624 `.gsc`, 2,578 `.an3`, 6.99 GiB)** 1:1 SHA-256 parity + negative control PASS |
| M3 | D3D9→Vulkan (`dxvk-native` + `vkd3d-shader`) & Live Frame Bring-Up | `VERIFIED` | Live Vulkan 1.4 (`RADV NAVI33` + `dxvk-native v3.2.1` + `vkd3d-shader 2.2`) @ 1920×1080 60 FPS verified end-to-end vs GE-Proton retail `LEGOBatman.exe` D3D9 oracle (`S-01` Legal `MAE=0.0038`, `worst=1`, `pct(>1)=0.0000%`; `S-10` 3D Gotham rooftop `MAE=0.1364`, `pct(>1)=0.3554%`; `GS-03` live Gotham Streets gameplay `MAE=0.1517`, `pct(>1)=1.0533%`; `PAUSE-01` HUD Batman/Robin portraits `MAE=0.02`, `pct(>1)=0.00%/0.03%`); 9,200-frame live gameplay soak PASS (0 crashes, 0 traps, 0 D3D9/HLSL errors); `test_hlsl_compile_all` PASS (**126/126** `.rdata` blobs + **2/2** Bink HLSL + **198,795 B** uber-shader) |
| M4 | 64-bit Full Link (`x86_64` + Android `arm64-v8a` APK) | `PARTIALLY_VERIFIED` | `NuArena`/`NuPtr32` + `libbatbricks.so` (`arm64-v8a`) + `libvkd3d_shader.a` (`arm64-v8a`) green; full 64-bit game link + APK + 32v64 lockstep next |
| M5 | Opt-In Modernizations (A/B `OFF == 1:1`) | `PENDING` | `PortOptions` contract + round-trip persistence verified; runtime hooks pending M4 |

## Complementary Verification Note
- Cross-binary `S-01..S-10` retail captures via host GE-Proton (`$HOME/.config/heroic/tools/proton/GE-Proton-latest/files/bin/wine`) can be fed directly into `tools/oracle/pixel_gate.py --ref-dir ... --cand-dir ...` as gameplay/input advances in M4–M5.

## Measured Counters
- `third_party/lb1` commit: `b9de532` (313 top-level TUs + 32 unity-included sources, Steam + GOG `gog.tsv`)
- Vendored M3 graphics submodules: `third_party/vkd3d@vkd3d-2.2` (`libvkd3d_shader.a` on `x86-32` / `x86_64` / `arm64-v8a`) and `third_party/dxvk@v3.2.1` (`libdxvk_d3d9.so` on `x86-32` XCB+Wayland & `x86_64` SDL3+XCB+Wayland)
- Retail verification (`make verify && make gen`): PASS (`gog-2008`, SHA-1 `858365b6a2704fb6b50fe9a86e59e796caf534b1`, 7 `.DAT` archives + `Audio/` + `Movies/`, `LB1_GOG=1`)
- Full `lb1` Linux `x86-32` link (`build_lb1_linux32.py`): **313/313** TUs (`56` anchor-patched in `build/generated/lb1_src`), `bat-bricks-game` (`13.27 MiB`, **0** unresolved symbols, **12,719** PE `.text` trampolines, `logged_traps=9` [all vendor NvAPI/SLI; 0 game/render traps], `rtti_placeholder=3`)
- Live Vulkan 1.4 rendering + input + audio + oracle parity (`bat-bricks-game` @ `1920x1080`): Legal (`S-01` `0.0000%` bad) → 3D Gotham rooftop (`S-10` `MAE=0.1364`, `0.3554%` bad) → Title Menu (`M-02`) → Chapter 1 Cutscene (`G-01..G-04`) → Gotham Streets live gameplay (`GS-03` `MAE=0.1517`, `asphalt MAE=0.00`, `neon MAE=0.06`) → Full HUD & Pause (`hud_batman_portrait 0.00%` bad, `hud_robin_portrait 0.03%` bad); 9,200-frame live gameplay soak (`0` crashes, `0` traps, `0` D3D9/D3DX/HLSL errors); DirectSound SFX WAVs + 44.1 kHz stereo OGG music + FFmpeg Bink movies + SDL3 gamepad hot-plug live
- Recipe 3 `.DAT` archive oracle (`make test-dat-oracle`): **7/7** archives, **10,645/10,645** files (**442** LZ2K, **624** `.gsc`, **2,578** `.an3`, **6.99 GiB**), **0** SHA-256 mismatches, negative control PASS
- M3 HLSL SM1–3 & `dxvk-native` gate (`make test-hlsl-compile-all`): **126/126** `.rdata` blobs + **2/2** Bink HLSL + **198,795 B** uber-shader template verified with **0** failures, negative control PASS
- `linux-x86-release` (`-m32`): **5/5** unit tests passing (`test_hlsl_compile_all` covers 10/10 SM1–3 + legacy `half*`/FX `string` metadata + negative control)
- `linux-x86_64-release` (SDL3 + FFmpeg + `vkd3d-shader 2.2`): **5/5** unit tests passing
- `android-arm64-release` (NDK `30.0.16248370`, `arm64-v8a`, API 26): `libvkd3d_shader.a` + `libbat_bricks_port_core.a` + `libbatbricks.so` built cleanly
- Differential suites (`test_oracle_manifest.py`, `test_dat_oracle.py`, `test_hlsl_compile_all.py`): all PASS
- `tools/check_no_drift.py`: PASS (0 violations)
