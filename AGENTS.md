# AGENTS.md — `bat-bricks` 1:1 Port Standard (`rea-research`)

This file governs every AI coding agent working in `bat-bricks`. `CLAUDE.md` symlinks here.

Read `docs/STATUS.md`, `docs/QUEUE.md`, and `docs/binary-manifest.json` before starting any work. This project follows the anti-drift and oracle-first standards of [`akitaonrails/rea-research`](https://github.com/akitaonrails/rea-research) (`rea-game-recomp`, `rea-1to1-engine-port`) and `recomp-project` / `platform-port`.

---

## 0. Gate 0 — Owner-Approved Architecture Lock

- **Target**: *LEGO Batman: The Videogame* (2008, PC Steam `ed6c37c5b896c0b91d90ebeebfe770c9a9630d32` & GOG `858365b6a2704fb6b50fe9a86e59e796caf534b1`).
- **Locked Architecture**: **1:1 Source Port of `wasdhjklxyz/lb1` (GPL-3.0)** + **Deterministic Link Bridge** + **Clean Platform Boundary (`src/port/`)** targeting **Linux (`x86-32` baseline → `x86_64`)** and **Android (`arm64-v8a`, Vulkan 1.1+)**.
  - **Game Logic (`third_party/lb1`)**: Read-only upstream submodule. **Never** rewrite gameplay, physics, AI, animation, or level scripts by hand.
  - **Link Bridge (`tools/link_bridge.py`)**: Deterministically synthesizes missing `.rdata`/`.data`/`.bss` definitions and symbol aliases into `build/generated/` (gitignored) from the user's verified retail `LEGOBatman.exe` + `lb1` symbol tables.
  - **32→64-bit Portability (Strategy P1a)**: Linux `x86-32` (`-m32`) baseline through M3; 64-bit `x86_64` and Android `arm64-v8a` via `NuArena4G` / `NuPtr32<T>` (preserving exact 32-bit struct offsets and `.gsc`/`.ghg` pointer fixups) + 32-bit generational `HandleTable` for all host pointers.
  - **Graphics (Option G1)**: D3D9 → Vulkan 1.1 via `dxvk-native` + open-source runtime HLSL SM1–3 compilation via `vkd3d-shader` (no `d3dx9_35.dll`).
  - **Platform / Audio / Video**: `SDL3` (window, Vulkan surface, gamepad, touch, gyro, `SDL_AudioStream`), `libogg`/`libvorbis`, FFmpeg Bink decoder (no `binkw32.dll`), case-insensitive VFS.

---

## 1. Non-Negotiable Copyright, License & Clean-Room Rules

1. **Zero Copyrighted Bytes in Git**: Never commit `.exe`, `.dll`, `.DAT`, `.BIK`, `.ogg`, `Audio/`, `Movies/`, `orig/`, `game_files/`, or `build/generated/`.
2. **Read Retail Media In Place**: Verify user-supplied files via `tools/verify_assets.py` against `docs/binary-manifest.json`; refuse unknown builds with their observed SHA-1.
3. **Outside This Repo Is Read-Only**: Never modify user game directories, Steam installs, or sibling repos.
4. **License Integrity**: `bat-bricks` is **GNU GPL v3** (matching `wasdhjklxyz/lb1`). Keep all third-party licenses compatible and attributed.
5. **No Unapproved Push/Release**: Commit locally on green gates; push/tag/release only when explicitly requested.

---

## 2. Hard Rules Against Drift

- **NEVER** edit files inside `third_party/lb1/` or `build/generated/` by hand. All compiler-compatibility fixes must go through deterministic, anchor-checked scripts (`if match_count != 1: raise ValueError`).
- **NEVER** place `#ifdef __linux__`, `#ifdef __ANDROID__`, or `#ifdef _WIN32` inside game logic. Keep OS conditionals strictly inside `src/port/platform/`, `src/port/win32/`, and `src/port/vfs/`.
- **NEVER** cast 64-bit host pointers (`void*`, `SDL_Window*`, `FILE*`, `IDirect3DDevice9*`) to 32-bit `HANDLE`/`HWND`/`u32` — always use `HandleTable`.
- **NEVER** multiply guest simulation ticks by host `float delta` or inject wall-clock/host RNG into gameplay simulation.
- **NEVER** write tautological tests in `tests/differential/`. Every differential test must load an independent `.oracle.` artifact or verify against the pinned reference binary/archives.
- **NEVER** hide unresolved functions or MMIO/API calls behind silent no-op stubs — log, count, and record them in `docs/REVERSE_ENGINEERING.md` / `docs/STATUS.md`.

---

## 3. Execution Discipline & Context Hygiene

1. **`docs/QUEUE.md`** drives execution: work only on the top unchecked item.
2. **`docs/PARKING.md`** captures side-leads (1 line each); never detour unless it blocks the current gate.
3. **`docs/STATUS.md`** stays `<= 120` lines with measured counters only (never prose estimates).
4. **Timebox**: 3 commits without advancing the current gate → record the blocker in `docs/REVERSE_ENGINEERING.md` + failing test → move to next item or log in `docs/QUESTIONS.md`.
5. **Single Writer**: Do not fan out parallel code-writing sub-agents; any read-only research sub-agent must return verbatim addresses, raw disassembly, and exact offsets.

---

## 4. Mandatory Milestone Gates (`M0 → M5`)

Do not advance to `M(k+1)` while `M(k)` is red:
- **M0**: Clean-room repo, `binary-manifest.json`, `AGENTS.md`, `check_no_drift.py`, `verify_assets.py`.
- **M1**: `third_party/lb1` pinned, `link_bridge.py` operational, Linux `x86-32` core build + unit tests green.
- **M2**: VFS, SDL3 platform, Win32 shims, audio/video bridges, `.DAT`/`.gsc` self-checking oracle & headless lockstep green.
- **M3**: `dxvk-native` + `vkd3d-shader` D3D9→Vulkan backend + `1×` Reference Pixel Gate (`S-01..S-10`, `max_delta <= 1`, `pct_bad < 0.05%`).
- **M4**: 64-bit `NuArena4G`/`NuPtr32` port (`x86_64` Linux + `arm64-v8a` Android NDK/Gradle APK) + 32-bit vs 64-bit lockstep (`0` diffs).
- **M5**: Opt-in modernizations behind A/B flags (`OFF == 1:1` identical to original): resolution scale, Hor+ widescreen, touch overlay, gyro aim, Nintendo layout, FPS counter, skip cutscenes.

---

## 5. Pre-Commit Checklist (`make check`)

Every milestone commit must pass freshly in the current tree:
1. Build succeeds with zero errors on changed targets.
2. `python3 tools/check_no_drift.py --sim-dir src --diff-test-dir tests/differential --queue docs/QUEUE.md` exits `0`.
3. `ctest` unit + available differential suites pass.
4. `docs/STATUS.md` updated with measured results.
