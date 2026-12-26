# Upstream compiler and ABI compatibility notes

`third_party/lb1` is a read-only decompilation of a Windows game built with Visual C++ 2005 (VC8). The native port builds generated copies with Clang/LLVM and the platform C++ runtime. The two toolchains differ in accepted language extensions, standard library implementation, object ABI, and calling conventions. The patches below are deterministic build adaptations, not edits to the upstream submodule.

The source of truth is [`tools/lb1_patch.py`](../tools/lb1_patch.py). Its exact-text anchors require one match per patch and write changed files only under `build/generated/lb1_src/`. The current patch table contains 48 patched translation units and 87 exact replacements (counted from the `PATCHES` dictionary in the current source). The earlier status counter of 42 was stale; that count is translation units, not individual fixes. Some entries are grouped as compatibility fixes; others address missing link definitions or runtime faults found while bringing up the game. Do not describe every patch as an upstream gameplay bug.

## Categories

### VC8 extensions and stricter language rules

VC8 accepted constructs rejected by standard-conforming Clang, including declarations initialized after a `goto` target path, assigning string literals to mutable `char *`, and converting function pointers to object pointers. The patcher moves declarations before control-flow jumps or adds explicit compatibility casts where the upstream code relies on the Windows compiler's permissive behavior.

Examples include `batman/credits_unk.cpp`, `batman/move_unk.cpp`, `gameapi/carrying_unk.cpp`, `gameapi/lighting_unk.cpp`, and the string/function-pointer cases in `batman/levels_unk.cpp` and other `batman/unk_*.cpp` files. These edits are intended to preserve the original operation; casts do not make string storage writable.

### Declarations, linkage, and missing definitions

Some TUs disagree about `extern "C"` versus C++ linkage, omit declarations needed by another TU, or declare the same data with incompatible types. Other routines are referenced but commented out in the decompilation. The patch set aligns declarations and exposes required definitions, including `NuLinkedListAppend` and `NuLinkedListRemove` from `nu2api/nucore/nulist_unk.cpp`.

These are primarily compile/link integration defects in the decompiled source set. They are not evidence that the retail game lacks those functions: the reference executable contains the corresponding behavior.

### MSVC versus Itanium C++ ABI

Linux Clang uses the Itanium C++ ABI, while the retail executable uses the MSVC ABI. Virtual destructor entries, virtual method order, key-function selection, and vtable emission can differ. A class declaration that compiles can still dispatch calls through the wrong slot.

The patcher adds compatibility declarations or adjusts class views so generated vtables match the slots expected by the retail call sites. Examples cover `ThingManager`/`SfxThingManager` in `gameapi/sfx_unk.cpp`, peer class views in `batman/unk_004aed90.cpp`, `batman/unk_004dbbc0.cpp`, and `gameapi/unk_00674840.cpp`, and shader-related classes in `nu2api/nu3d/unk_*.cpp`. These require binary-layout reasoning and should not be generalized into gameplay refactors.

### Standard library and data layout assumptions

The Microsoft VC8 Dinkumware library and Linux libstdc++ do not expose identical private helpers or object layouts. Patches replace unavailable `char_traits`/exception interfaces and account for code that accesses `std::vector` fields using raw offsets. Related fixes ensure shader caches and other globals use canonical shared storage rather than per-TU copies.

Raw STL layout assumptions are especially fragile. These adaptations are tied to the observed retail binary and must be checked against exact offsets and behavior; they are not portable C++ design patterns.

### Intrinsics and platform-specific exception handling

MSVC intrinsic field access such as `__m128.m128_f32[0]` is replaced with portable intrinsic accessors. A VC8 SEH probe (`__try`/`__except`) is adapted because that Windows exception mechanism is not available in the Linux build. This allows the host build to compile while keeping the intended SSE capability path explicit.

### Runtime correctness defects exposed during porting

A small subset is more than compiler compatibility:

- In `batman/unk_0051e910.cpp`, the upstream `sprintf` call did not forward the folder-name arguments to the matching format placeholders. It could interpret unrelated stack contents as pointers and crash. The patch forwards the intended arguments.
- In `nu2api/nucore/implode_unk.cpp`, a 32-bit shift by 32 in the LZ2K bit-buffer initialization is undefined behavior. Clang optimization could fold the operation incorrectly, leaving the table builder with invalid state (`"Bad table"`). The patch handles the full-width shift case explicitly.

These were observed port/runtime failures, not proof that the original Windows build exhibited the same failure. Compiler behavior, optimization, and platform differences exposed them in the native build.

## How to maintain the patch set

1. Do not edit `third_party/lb1/` or generated copies by hand.
2. Add or update a patch in `tools/lb1_patch.py` with an exact, unique anchor. The patcher must fail if the anchor count is not exactly one.
3. Keep the patch minimal and explain whether it addresses language acceptance, library differences, ABI/layout, linkage, or observed runtime behavior.
4. Regenerate `build/generated/lb1_src/` through the build workflow, then run the affected build and relevant unit/differential/runtime oracle.
5. For ABI and runtime fixes, document the evidence and exact offsets or failure signature in `docs/REVERSE_ENGINEERING.md` where applicable.
6. Preserve clean-room boundaries: generated output stays ignored and retail binaries/assets are not committed.

## Limits of the current record

The patcher is the authoritative inventory, but its entries are not all annotated with issue IDs or independent reference tests. The categories above summarize the documented rationale in the patch comments. Where a patch has no direct comment or oracle, treat the precise retail equivalence as unverified and add evidence before claiming it is proven. Successful compilation and linking alone do not establish full gameplay correctness.


## Patch inventory

Counts below come from the current `PATCHES` dictionary: **48 translation units, 87 exact replacements**. Categories summarize the edits and comments in the patcher; a file can contain more than one category. The “evidence” column describes current coverage, not a claim that each replacement has an independent retail oracle.

| Upstream source file | Replacements | Main reason / category | Current evidence |
|---|---:|---|---|
| `batman/credits_unk.cpp` | 2 | VC8 control-flow declaration; vtable slot view | build/link; no per-patch differential test |
| `batman/move_unk.cpp` | 4 | declarations across control flow; C/C++ linkage | build/link |
| `gameapi/carrying_unk.cpp` | 1 | declaration across `goto` | build/link |
| `gameapi/lighting_unk.cpp` | 1 | declaration across `goto` | build/link |
| `gameapi/playeritems_unk.cpp` | 2 | declaration/initialization compatibility | build/link |
| `gameapi/unk_006763d0.cpp` | 1 | declaration around label/control flow | build/link |
| `nu2api/nu3d/unk_00595380.cpp` | 1 | declaration/initialization compatibility | build/link |
| `batman/levels_unk.cpp` | 1 | string literal to legacy mutable pointer | build/link |
| `batman/unk_004782f0.cpp` | 1 | legacy string/function pointer conversion | build/link |
| `batman/unk_0048eee0.cpp` | 1 | legacy pointer conversion | build/link |
| `batman/unk_004916c0.cpp` | 1 | legacy pointer conversion | build/link |
| `batman/unk_004f6ca0.cpp` | 7 | pointer conversions and class/vtable declarations | build/link; exact runtime parity not isolated |
| `batman/unk_0051e910.cpp` | 4 | folder formatting arguments; runtime crash fix | runtime path exercised; no dedicated unit test |
| `nu2api/nu3d/unk_005941e0.cpp` | 1 | legacy pointer conversion | build/link |
| `batman/cnuconsole_unk.cpp` | 3 | missing/conflicting declarations and linkage | build/link |
| `batman/unk_0040a860.cpp` | 1 | missing declaration/linkage | build/link |
| `batman/unk_0041d1c0.cpp` | 3 | missing/conflicting declarations | build/link |
| `gameapi/arcade_unk.cpp` | 1 | missing declaration/linkage | build/link |
| `gameapi/gizflow_unk.cpp` | 1 | missing declaration/linkage | build/link |
| `nu2api/nu3d/pc/nutex_pc.cpp` | 1 | missing/conflicting declaration | build/link |
| `nu2api/numusic/numusic_unk.cpp` | 1 | missing/conflicting declaration | build/link |
| `nu2api/nu3d/nuanim_gen.cpp` | 3 | MSVC SIMD intrinsic access and shared data declarations | build/link; no isolated animation oracle |
| `nu2api/nu3d/numainfilter_gen_unk.cpp` | 1 | MSVC SIMD intrinsic access | build/link |
| `nu2api/numath/nuvec_unk.cpp` | 1 | MSVC SIMD intrinsic access | build/link |
| `nu2api/nucore/nupad_gen.cpp` | 2 | VC8 conversion syntax and SEH probe portability | build/link |
| `nu2api/nuwin32/d3dCalls_unk.cpp` | 2 | Windows-only compiler/exception compatibility | build/link |
| `nu2api/nu3d/unk_006f3b70.cpp` | 3 | MSVC STL/compiler compatibility | build/link |
| `nu2api/nu3d/unk_0069d2f0.cpp` | 3 | Dinkumware `char_traits`/exception compatibility | HLSL oracle exercises compiler path; not every edit isolated |
| `nu2api/nu3d/unk_0069e110.cpp` | 9 | STL compatibility and shader compiler state/layout | HLSL oracle exercises shader path; not every edit isolated |
| `nu2api/nu3d/unk_00694a00.cpp` | 2 | MSVC vtable layout; forwarding shader profile arguments | HLSL compiler and runtime shader path |
| `nu2api/nu3d/unk_006951b0.cpp` | 3 | HLSL builder vtable slot compatibility | HLSL compile-all oracle |
| `nu2api/nu3d/unk_0069c7f0.cpp` | 2 | virtual overload order/vtable compatibility | HLSL compile-all oracle |
| `nu2api/nu3d/unk_006fa8f0.cpp` | 2 | MSVC versus libstdc++ vector layout | build/link; no isolated cache oracle |
| `nu2api/nu3d/unk_0069cae0.cpp` | 1 | canonical shared shader lexical table | HLSL compile-all oracle |
| `nu2api/nu3d/numtl_unk.cpp` | 4 | canonical material/texture globals across TUs | rendering path; no per-global differential assertion |
| `gameapi/cutscene_unk.cpp` | 1 | missing declaration/linkage | opening cutscene runs; no isolated patch oracle |
| `gameapi/cutscene/gcutscn.cpp` | 2 | missing/conflicting cutscene declarations | opening cutscene runs; no isolated patch oracle |
| `batman/pc/nusound.cpp` | 1 | shared retail data address for sound manager | build/link; audio parity not established by this patch alone |
| `nu2api/nu3d/unk_00728fe0.cpp` | 1 | missing post-filter vtable methods | build/link/render path |
| `nu2api/nu3d/unk_00734e80.cpp` | 4 | canonical texture-animation/order globals | render path; no per-global differential assertion |
| `nu2api/nuportal_unk.cpp` | 2 | canonical timebar globals | build/link |
| `nu2api/nucore/implode_unk.cpp` | 1 | avoid undefined full-width shift in LZ2K bit buffer | DAT oracle verifies LZ2K archive parity |
| `gameapi/sfx_unk.cpp` | 1 | complete base manager virtual interface for ABI layout | build/link; no isolated vtable oracle |
| `batman/unk_004aed90.cpp` | 1 | second virtual destructor slot compatibility | build/link |
| `batman/unk_004dbbc0.cpp` | 1 | second virtual destructor slot compatibility | build/link |
| `gameapi/unk_00674840.cpp` | 1 | second virtual destructor slot compatibility | build/link |
| `gameapi/unk_005d77c0.cpp` | 1 | canonical shared global declaration | build/link/runtime path |
| `nu2api/nucore/nulist_unk.cpp` | 2 | restore called linked-list definitions commented out upstream | game link; no isolated list test |

This table intentionally does not call compile success a semantic proof. For the rows marked “build/link”, the demonstrated evidence is that the target compiles/links; a follow-up task is to add targeted assertions or independent oracle coverage where behavior matters.
