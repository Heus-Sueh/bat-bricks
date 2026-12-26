# `bat-bricks` — Reverse Engineering & Evidence Register

Maintained per `recomp-research` and `rea-research` standards. Every claim must carry a confidence level (`Confirmed`, `Probable`, `Suspected`, `Ruled Out`) and exact tool/evidence provenance.

## Binary Identity (`Confirmed`)

| Field | Steam (`steam-2025-relink`) | GOG (`gog-2008`) | Provenance |
|---|---|---|---|
| Binary | `LEGOBatman.exe` (Steam app `21000`, build `19129138`, 2025-07-04 re-link) | `LEGOBatman.exe` / `LEGOBatmanGOG.exe` (2008-09-05 unpacked build) | `wasdhjklxyz/lb1/docs/recon.md`, `orig/checksum.sha1` |
| SHA-1 | `ed6c37c5b896c0b91d90ebeebfe770c9a9630d32` | `858365b6a2704fb6b50fe9a86e59e796caf534b1` | `wasdhjklxyz/lb1/orig/checksum.sha1`, local `sha1sum` |
| Image Base / Entry | `0x00400000` / `0x0073d6d3` (GUI 4.0, relocs stripped) | `0x00400000` / `0x0073d6a3` (GUI 4.0, relocs stripped) | `lb1/docs/recon.md`, PE header inspection |
| Toolchain | Visual C++ 2005 SP1 (VC8 `14.00.50727.762`), `/MT`, no LTCG, x87 FP | Visual C++ 2005 SP1 (VC8), `/MT`, no LTCG, x87 FP (`#ifdef LB1_GOG` for 9 differing functions) | `lb1/docs/recon.md`, `lb1/tools/symbols/gog.tsv` |
| Sections | `.text` `0x401000`, `.rdata` `0x850000`, `.data`/`.bss` `0x934000` | `.text` `0x401000`, `.rdata` `0x850000`, `.data`/`.bss` `0x933000` | `lb1/docs/recon.md`, PE header inspection |

## Platform & External API Boundaries (`Confirmed`)

| Subsystem | Original Dependency | `bat-bricks` Replacement | Provenance |
|---|---|---|---|
| Window / OS / Input | Win32 (`user32`, `kernel32`, `winmm`), `dinput8`, `XINPUT1_3` | `SDL3` + `src/port/win32/` + `HandleTable` | `lb1/src/batman/pc/windows.cpp`, `recon.md` |
| Graphics / Shaders | `d3d9`, `d3dx9_35` (`D3DXCompileShader` SM1–3 embedded HLSL) | `dxvk-native` (D3D9→Vulkan 1.1) + `vkd3d-shader` | `lb1/src/batman/pc/d3dCore.cpp`, `recon.md` |
| Audio | `dsound` (`DirectSoundCreate8`) + static `libvorbis` 1.2.0 / `libogg` | `SDL_AudioStream` + `libogg`/`libvorbis` | `lb1/src/batman/pc/nusound.cpp`, `lb1/src/lib/` |
| Video | `binkw32.dll` (17 dynamic imports, `NuFmvStreamPCBink`) | FFmpeg `libavcodec` Bink decoder | `lb1/docs/recon.md`, `lb1/src/nu2api/nucore/pc/nuvideo_pc.cpp` |
| Archives / VFS | `CreateFileA` / `NuDatOpenEx` (`MkDat V3.26`, `*.DAT`) | Case-insensitive VFS (`src/port/vfs/`) | `lb1/docs/recon.md`, `lb1/src/nu2api/nucore/pc/nufile_pc.cpp` |

## Known Upstream Linkability Gaps (`Confirmed`)
- Source: `wasdhjklxyz/lb1` Issue `#468`, `docs/exe-inventory.md`, & `tools/symbols/link.tsv` (measured automatically by `tools/link_bridge.py --audit` and `--objs-dir`).
- Across all 350 compiled x86-32 TUs (`9,418` initially undefined ELF symbols): `6,839` map to verified PE `.data`/`.rdata`/`.shr` offsets (`lb1_missing_data.c` + `lb1_data_aliases.inc`), `2,017` resolve via verified basename/VA/`manifest.tsv` call-site aliases (`lb1_symbol_bridge.S`), `170` route to `src/port/win32/win32_api_shim.cpp` & IAT pointers, `97` resolve to libc/libm/libstdc++, `23` RTTI placeholders, and `272` unmapped symbols (including `24` `static` cross-TU references and vendor `nvapi` stubs) are guarded by logged/counted diagnostic traps (`batbricks_log_unresolved_trap`, recorded in `build/generated/lb1_link_report.json`).
- Entry chain verified live under GDB (`x86-32`): `main()` (`src/lb1_entry.cpp`) → `FUN_00527f80` (`WinMain` in `windows.cpp`) → `FUN_00401668` (ILT thunk `0x00401668` → `0x004b01d0`) → `Batte_main(int, char**)` (`NuMain` main loop in `unk_004aed90.cpp`).
- **Clang `-O1` shift-by-32 UB in `nu2api/nucore/implode_unk.cpp` (`Confirmed`)**: `ImplodeInitGetBits()` calls `ImplodeFillBuf(0x20)` with `implode_bitbuf = 0, subbitbuf = 0, bitcount = 0`. In `ImplodeFillBuf(int count)` (`0x006d6a00`), both `implode_bitbuf <<= count` and `subbitbuf << (count -= bitcount)` shift a 32-bit `unsigned int` by `32`. VC8 emits x86 `shl reg, cl` (masked mod 32 = 0), whereas Clang `-O1` folds `0 << 32` to LLVM `poison`, leaving `implode_bitbuf` uninitialized (`mov %ebx, %eax; or %eax, %ebx` verified in GDB disassembly of `_Z18ImplodeInitGetBitsv`) and failing `ImplodeMakeTable("Bad table")` on every LZ2K stream. Caught immediately by the Recipe 3 `.DAT` differential oracle (`tests/differential/test_dat_oracle.py`) and fixed deterministically via anchor-checked patch in `tools/lb1_patch.py`; verified 10,645/10,645 files (442 LZ2K, 6.99 GiB) 1:1 SHA-256 parity across all 7 retail `.DAT` archives.
- **Embedded Shader Inventory (`Confirmed`)**: Zero shader files reside in `.DAT` archives; all shaders live inside `LEGOBatman.exe`:
  1. **126 precompiled D3D9 SM1–3 shader bytecode blobs** in `.rdata` (`0x00872fb0`..`0x00897198` on GOG: `vs_1_1`, `ps_1_1`, `vs_2_0`, `ps_2_0`, `vs_3_0`, `ps_3_0`), 126/126 validated + CTAB-parsed via `vkd3d-shader 2.2`.
  2. **2 embedded Bink YUV→RGB HLSL pixel shaders** in `.rdata` (`g_binkPixelShader`, `g_binkPixelShaderAlpha`, compiled via `D3DXCompileShader(..., "main", "ps_2_0", ...)` in `unk_00595380.cpp`, passing `sizeof(literal)` including trailing NUL — trimmed cleanly in `d3dx_shader_compiler.cpp`).
  3. **1 embedded 198,795-byte (`0x3088b`) `#pragma nu2_*` HLSL uber-shader template** in `.data` (`0x0096a100` Steam / `0x00969100` GOG), instantiated at runtime by `ShaderManagerHLSL` / `HLSLShaderBuilder` → `PCShaderObjectInitHLSLPc` → `D3DXCompileShader` + `ID3DXConstantTable` (`GetConstantByName` slot 9, `GetConstantDesc` slot 6, COM vtable with non-virtual destructor and `__stdcall` methods).
- **M3 Live Vulkan Bring-Up ABI & Upstream Decomp Findings (`Confirmed`)**:
  1. **MSVC x86-32 vs Linux i386 struct alignment (`-malign-double`)**: MSVC aligns `__int64`/`double` fields on 8-byte boundaries (`NUDATHDR::open_files` at `+0x30`, `fileinfo_s::pos` at `+0x08`), whereas Linux i386 defaults to 4-byte alignment; compiling `lb1` TUs with `-malign-double` (isolated from glibc/XCB shims) restores exact retail layouts.
  2. **Legacy MSVC `this == NULL` checks (`-fno-delete-null-pointer-checks`)**: 40+ `lb1` TUs rely on `if (this == NULL) return 0;` (e.g., `Unk5399c0::Calc`); `-fno-delete-null-pointer-checks` preserves VC8 semantics.
  3. **`.CRT$XCU` dynamic initializers (`Lb1RunStaticInitializers`)**: All 88 PE `.CRT$XCU` initializers (`0x0085011c..0x0085027c` GOG) must execute before `WinMain` (post-filter allocator, `PC_DEVICE_STATE_CACHE::Invalidate`, `CRC16`, identity matrices, critical sections) via `steam_to_target_va()` + `batbricks_vector_constructor_iterator`.
  4. **`__ImageBase` stream buffer size**: `InitOnce` passes `&__ImageBase` (`0x00400000` = 4 MiB in PE) as `stream_size` to `NuInitHardware`; binding `-Wl,--defsym=__ImageBase=0x00400000` avoids 269 MiB stream-arena exhaustion in `BoltSys_Init`.
  5. **Legacy D3D9 HLSL compatibility in `vkd3d-shader 2.2`**: `NormalizeLegacyD3d9Hlsl()` maps `half`/`half[1-4]`/`half[1-4]x[1-4]` → `float*` (identical 32-bit registers in D3D9 SM1–3) and strips global FX `string <id> = "...";` metadata; 262/262 live uber-shader variants compile with 0 errors.
  6. **Upstream `lb1` `NuDisplayListLinkItems` (`0x006f16d0`) return-type mismatch**: Declared returning `VARIPTR *` (`g_unk029f3d18`) in 3 callers (`unk_00734e80.cpp`, `nulgt_unk.cpp`), defined `void` in `unk_006f3b70.cpp`; under Clang `-O1`, `eax` held `list` instead of `g_unk029f3d18`, causing `DisplayListCreateGeomTransformPS` to overwrite `scene` with a 4×4 matrix and advance `list->scene` by `+0x40`. Fixed deterministically via anchor patch in `tools/lb1_patch.py`.
  7. **Itanium C++ ABI key-function vtable emission**: `Unk729390` (`NuEdgeAAFilter`), `WorldMapBase`, `WorldMap`, and `SecurityCamera` had out-of-TU key functions declared without `virtual` in peer TUs; placing already-defined virtual overrides (`GetClassNameA`, etc.) first in `tools/lb1_patch.py` emits full real vtables without altering inherited slot indices.
  8. **Split ELF vs PE globals & overload arity**: `link_bridge.py` unifies ELF-defined globals with peer `extern` aliases via `-Wl,--defsym`, selects overload targets by parameter arity (`pick_best_overload`, fixing 8-arg vs 1-arg `NuShaderObjectInit`), and routes `pcconfig.txt` writes through `batbricks_fopen` (normalizing `\` → `/`).
- 32-bit pointer assumptions: `VARIPTR` (`union { void*; unsigned int addr; }`) in `nu2api/nucore/common.h` and `pad_0xNN` offsets across 183 duplicated struct definitions (`lb1#55`).

## Ruled Out / Negative Findings
- **Android `armeabi-v7a` only**: `Ruled Out` — modern ARM64 Android devices (Snapdragon 8 Gen 3+, Tensor G4+, Android 14–16) dropped 32-bit execution; Android must target `arm64-v8a`.
- **Hand-rewriting game logic from disassembly prose**: `Ruled Out` — violates `rea-research` Gate 0 and causes guaranteed behavioral drift (`rea-research/docs/03-postmortem-why-llms-drift.md`).
