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
| M3 | D3D9→Vulkan (`dxvk-native` + `vkd3d-shader`) & Live Frame Bring-Up | `VERIFIED` | Live Vulkan 1.4 (`RADV NAVI33` + `dxvk-native v3.2.1` + `vkd3d-shader 2.2`) renders **2,400 consecutive frames @ 1920×1080 60 FPS** through Legal → ESRB → **3D Gotham opening cutscene** (up to **222 draw calls/frame**, **2,073,600** non-zero pixels, **262** live-compiled SM3.0 shaders: 129 VS + 133 PS, **0** shader failures, **0** traps, exit 0); `pixel_gate.py` determinism PASS (`worst_channel_delta=0, pct_bad=0.0000%`); `test_hlsl_compile_all` PASS (**126/126** `.rdata` blobs + **2/2** Bink HLSL + **198,795 B** uber-shader) |
| M4 | 64-bit Full Link (`x86_64` + Android `arm64-v8a` APK) | `PARTIALLY_VERIFIED` | `NuArena`/`NuPtr32` + `libbatbricks.so` (`arm64-v8a`) + `libvkd3d_shader.a` (`arm64-v8a`) green; full 64-bit game link + APK + 32v64 lockstep next |
| M5 | Opt-In Modernizations (A/B `OFF == 1:1`) | `PENDING` | `PortOptions` contract + round-trip persistence verified; runtime hooks pending M4 |

## Complementary Verification Note
- Cross-binary `S-01..S-10` retail captures via host GE-Proton (`$HOME/.config/heroic/tools/proton/GE-Proton-latest/files/bin/wine`) can be fed directly into `tools/oracle/pixel_gate.py --ref-dir ... --cand-dir ...` as gameplay/input advances in M4–M5.

## Measured Counters
- `third_party/lb1` commit: `25b38f3` (350 TUs, 100% game code matched, 0 stub functions, Steam + GOG `gog.tsv`)
- Vendored M3 graphics submodules: `third_party/vkd3d@vkd3d-2.2` (`libvkd3d_shader.a` on `x86-32` / `x86_64` / `arm64-v8a`) and `third_party/dxvk@v3.2.1` (`libdxvk_d3d9.so` on `x86-32` XCB+Wayland & `x86_64` SDL3+XCB+Wayland)
- Retail verification (`make verify && make gen`): PASS (`gog-2008`, SHA-1 `858365b6a2704fb6b50fe9a86e59e796caf534b1`, 7 `.DAT` archives + `Audio/` + `Movies/`, `LB1_GOG=1`)
- Full `lb1` Linux `x86-32` link (`build_lb1_linux32.py`): **350/350** TUs (`48` anchor-patched in `build/generated/lb1_src`; 87 exact replacements in `tools/lb1_patch.py`), `bat-bricks-game` (`9.63 MiB`, **0** unresolved symbols, **14,084** PE `.text` trampolines, **88** `.CRT$XCU` static initializers replayed, `logged_traps=140`, `rtti_placeholder=21`)
- Live Vulkan 1.4 rendering (`bat-bricks-game` @ `1920x1080`, `DXVK_CONFIG="d3d9.maxFrameRate = 60"`): **2,400/2,400** frames presented (`hr=0x00000000`), **262** live SM3.0 shaders compiled (`129` VS + `133` PS, **0** failures), **0** unresolved traps hit, Legal (`240,821` nonzero px) → ESRB (`275,226` nonzero px) → 3D Gotham cutscene (**173–222** draw calls/frame, up to **2,073,600** nonzero px); `pixel_gate.py` determinism `worst_channel_delta=0, pct_bad=0.0000%`
- Recipe 3 `.DAT` archive oracle (`make test-dat-oracle`): **7/7** archives, **10,645/10,645** files (**442** LZ2K, **624** `.gsc`, **2,578** `.an3`, **6.99 GiB**), **0** SHA-256 mismatches, negative control PASS
- M3 HLSL SM1–3 & `dxvk-native` gate (`make test-hlsl-compile-all`): **126/126** `.rdata` blobs + **2/2** Bink HLSL + **198,795 B** uber-shader template verified with **0** failures, negative control PASS
- `linux-x86-release` (`-m32`): **5/5** unit tests passing (`test_hlsl_compile_all` covers 10/10 SM1–3 + legacy `half*`/FX `string` metadata + negative control)
- `linux-x86_64-release` (SDL3 + FFmpeg + `vkd3d-shader 2.2`): **5/5** unit tests passing
- `android-arm64-release` (NDK `30.0.16248370`, `arm64-v8a`, API 26): `libvkd3d_shader.a` + `libbat_bricks_port_core.a` + `libbatbricks.so` built cleanly
- Differential suites (`test_oracle_manifest.py`, `test_dat_oracle.py`, `test_hlsl_compile_all.py`): all PASS
- `tools/check_no_drift.py`: PASS (0 violations)
