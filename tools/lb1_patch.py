#!/usr/bin/env python3
"""Deterministic, anchor-checked VC8->Clang compatibility patcher for third_party/lb1/src.

NEVER modifies third_party/lb1/. Writes patched copies of only the handful of files that
rely on VC8-only C++ extensions into build/generated/lb1_src/ (gitignored).
Every patch asserts exact single-match anchoring (`if count != 1: raise ValueError`).
"""

from __future__ import annotations

import argparse
import pathlib
import sys

# Map of relative path (under third_party/lb1/src/) -> list of (exact_old, exact_new).
PATCHES: dict[str, list[tuple[str, str]]] = {
    # 1. Goto bypassing trivial local initialization (VC8 allows, standard C++ forbids).
    "batman/credits_unk.cpp": [
        (
            "  u32 ter_start = world->buf104.addr;\n",
            "  u32 ter_start;\n  ter_start = world->buf104.addr;\n",
        ),
    ],
    "batman/move_unk.cpp": [
        (
            "    } else if (*(f32 *)(o + 0x11e4) <= 0.0f) {\n"
            "      i32 difference =\n"
            "          RotDiff(*(u16 *)(o + 0x246), GamePad_InputAngle(go, pad));\n",
            "    } else if (*(f32 *)(o + 0x11e4) <= 0.0f) {\n"
            "      i32 difference;\n"
            "      difference =\n"
            "          RotDiff(*(u16 *)(o + 0x246), GamePad_InputAngle(go, pad));\n",
        ),
        (
            "  i32 joint = *(i8 *)(*(char **)(*(char **)(o + 0x54) + 0x24) + 0x1ec);\n",
            "  i32 joint;\n  joint = *(i8 *)(*(char **)(*(char **)(o + 0x54) + 0x24) + 0x1ec);\n",
        ),
        (
            'extern "C" i16 g_unk00941774[][8];\n',
            "extern i16 g_unk00941774[][8];\n",
        ),
        (
            "  if ((g_unk00942cb0[OF(i16, 0x9d0) * 2 + 1] & 0xe000) == 0) {\n"
            "    char *config = SHOOT_CONFIG;\n",
            "  if ((g_unk00942cb0[OF(i16, 0x9d0) * 2 + 1] & 0xe000) == 0) {\n"
            "    char *config;\n    config = SHOOT_CONFIG;\n",
        ),
    ],
    "gameapi/carrying_unk.cpp": [
        (
            "  if (e == 0)\n    goto done;\n  i32 n = OF(w, i32, 0x5228);\n",
            "  if (e == 0)\n    goto done;\n  i32 n;\n  n = OF(w, i32, 0x5228);\n",
        ),
    ],
    "gameapi/lighting_unk.cpp": [
        (
            "  if (e == 0)\n    goto done;\n  i32 n = OF(w, i32, 0x5228);\n",
            "  if (e == 0)\n    goto done;\n  i32 n;\n  n = OF(w, i32, 0x5228);\n",
        ),
    ],
    "gameapi/playeritems_unk.cpp": [
        (
            "  best = 16.0f;\n  u32 plug = *(u16 *)(obj + 0xb52);\n",
            "  best = 16.0f;\n  u32 plug;\n  plug = *(u16 *)(obj + 0xb52);\n",
        ),
        (
            "  type = -1;\n  i32 direct = 0;\n",
            "  type = -1;\n  i32 direct;\n  direct = 0;\n",
        ),
    ],
    "gameapi/unk_006763d0.cpp": [
        (
            "          } else if (down) {\n"
            "            i32 oy = part->y;\n"
            "            part->y = PUZZLE_INC(part->y);\n"
            "            if (oy != part->y) {\n"
            "            moved:\n",
            "          } else if (down) {\n"
            "            i32 oy;\n"
            "            oy = part->y;\n"
            "            part->y = PUZZLE_INC(part->y);\n"
            "            if (oy != part->y) {\n"
            "            moved:\n",
        ),
    ],
    "nu2api/nu3d/unk_00595380.cpp": [
        (
            "  Unk595670Rel **t = o->tex;\n",
            "  Unk595670Rel **t;\n  t = o->tex;\n",
        ),
    ],
    # 2. String literal -> char* / void* and function pointer -> void* conversions.
    "batman/levels_unk.cpp": [
        (
            '                            kind == 1 ? "hologram_lever" : "projectorLever");\n',
            '                            (char *)(kind == 1 ? "hologram_lever" : "projectorLever"));\n',
        ),
    ],
    "batman/unk_004782f0.cpp": [
        (
            '    FUN_0064c5d0("100%%", 0, 0.0f, -0.2f, scale_in,\n'
            '                 PANEL_COLOUR((u8)((1.0f - full_fade) * 64.0)), 0);\n'
            '    FUN_0064c5d0("100%%", 0, 0.0f, -0.2f, scale_out,\n',
            '    FUN_0064c5d0((char *)"100%%", 0, 0.0f, -0.2f, scale_in,\n'
            '                 PANEL_COLOUR((u8)((1.0f - full_fade) * 64.0)), 0);\n'
            '    FUN_0064c5d0((char *)"100%%", 0, 0.0f, -0.2f, scale_out,\n',
        ),
    ],
    "batman/unk_0048eee0.cpp": [
        (
            '  return output_index == 0 ? "Finished" : NULL;\n',
            '  return output_index == 0 ? (char *)"Finished" : NULL;\n',
        ),
    ],
    "batman/unk_004916c0.cpp": [
        (
            '  return output_index == 0 ? "Ready" : NULL;\n',
            '  return output_index == 0 ? (char *)"Ready" : NULL;\n',
        ),
    ],
    "batman/unk_004f6ca0.cpp": [
        (
            '  FUN_00649e40("stuff\\\\streak.pnt", (u32 *)&things_buffer,\n',
            '  FUN_00649e40((void *)"stuff\\\\streak.pnt", (u32 *)&things_buffer,\n',
        ),
        (
            '  Collection_Init("All", NULL, (Unk640420View *)g_unk00ad0bd8, 0xf,\n',
            '  Collection_Init((void *)"All", NULL, (Unk640420View *)g_unk00ad0bd8, 0xf,\n',
        ),
        (
            "  SetProceduralAnimationFn(NuAnimBuffProceduralAnimation);\n",
            "  SetProceduralAnimationFn((void *)NuAnimBuffProceduralAnimation);\n",
        ),
        (
            "  APICharacterSysInit(THINGS_BUF, things_buffer_end, CHARCOUNT, 0x30, 0x1a3,\n"
            "                      0x900, (APICHARDATA *)g_unk00acb81c, FUN_0063e9b0);\n",
            "  APICharacterSysInit(THINGS_BUF, things_buffer_end, CHARCOUNT, 0x30, 0x1a3,\n"
            "                      0x900, (APICHARDATA *)g_unk00acb81c, (void *)FUN_0063e9b0);\n",
        ),
    ],
    "batman/unk_0051e910.cpp": [
        (
            "  f->methods->enum_devices(f, 3, DIEnumDevicesCallback, NULL, 1);\n"
            "  f = factory;\n"
            "  f->methods->enum_devices(f, 2, DIEnumDevicesCallback, NULL, 1);\n"
            "  f = factory;\n"
            "  f->methods->enum_devices(f, 4, DIEnumDevicesCallback, NULL, 1);\n",
            "  f->methods->enum_devices(f, 3, (void *)DIEnumDevicesCallback, NULL, 1);\n"
            "  f = factory;\n"
            "  f->methods->enum_devices(f, 2, (void *)DIEnumDevicesCallback, NULL, 1);\n"
            "  f = factory;\n"
            "  f->methods->enum_devices(f, 4, (void *)DIEnumDevicesCallback, NULL, 1);\n",
        ),
    ],
    "nu2api/nu3d/unk_005941e0.cpp": [
        (
            "    BinkSetSoundSystem(BinkOpenDirectSound, (u32)NuSoundGetUnk009e7b48());\n",
            "    BinkSetSoundSystem((void *)BinkOpenDirectSound, (u32)NuSoundGetUnk009e7b48());\n",
        ),
    ],
    # 3. Missing extern / conflicting linkage / typedef struct / unnamed struct extern.
    "batman/cnuconsole_unk.cpp": [
        (
            "// GLOBAL: LEGOBATMAN 0x009d10c4\nextern i32 g_unk009d10c4;\n",
            '// GLOBAL: LEGOBATMAN 0x009d10c4\nextern "C" i32 g_unk009d10c4;\n',
        ),
        (
            "extern i32 g_unk009d697c;\n",
            "extern void *g_unk009d697c;\n",
        ),
        (
            "    g_unk009d697c = (i32)indices;\n",
            "    g_unk009d697c = (void *)indices;\n",
        ),
    ],
    "batman/unk_0040a860.cpp": [
        (
            "char g_unk008514a4[];\n",
            "extern char g_unk008514a4[];\n",
        ),
    ],
    "batman/unk_0041d1c0.cpp": [
        (
            "extern struct {\n  u32 flags;\n  char pad[24];\n} ClimbTypes[];\n",
            "extern struct ClimbTypeEntry {\n  u32 flags;\n  char pad[24];\n} ClimbTypes[];\n",
        ),
        (
            'extern "C" i32 IgnoreWallSplines;\n',
            "extern i32 IgnoreWallSplines;\n",
        ),
        (
            "  i32 mode = 1;\n  do {\n    i32 ch = 0;\n",
            "  i32 mode;\n  mode = 1;\n  do {\n    i32 ch;\n    ch = 0;\n",
        ),
    ],
    "gameapi/arcade_unk.cpp": [
        (
            "ARCADE_MODE_s Arcade_Mode[];\n",
            "extern ARCADE_MODE_s Arcade_Mode[];\n",
        ),
    ],
    "gameapi/gizflow_unk.cpp": [
        (
            "void GizmoSetVisibility(struct GIZMOSYS_s *gizmo_sys, struct GIZMO *gizmo,\n",
            "void GizmoSetVisibility(struct GIZMOSYS_s *gizmo_sys, GIZMO *gizmo,\n",
        ),
    ],
    "nu2api/nu3d/pc/nutex_pc.cpp": [
        (
            "extern struct {\n  void *p;\n  i32 v;\n} g_unk00b09808[16];\n",
            "extern struct Unk00b09808Slot {\n  void *p;\n  i32 v;\n} g_unk00b09808[16];\n",
        ),
    ],
    "nu2api/numusic/numusic_unk.cpp": [
        (
            "extern const char *NuMusicVoiceStatusText[8];\n",
            'extern "C" const char *NuMusicVoiceStatusText[8];\n',
        ),
    ],
    # 4. MSVC __m128.m128_f32[0] -> portable _mm_cvtss_f32(...).
    "nu2api/nu3d/nuanim_gen.cpp": [
        (
            "          if (products.m128_f32[0] < 0.0f) {\n"
            "            second_v = _mm_sub_ps(_mm_setzero_ps(), second_v);\n",
            "          if (_mm_cvtss_f32(products) < 0.0f) {\n"
            "            second_v = _mm_sub_ps(_mm_setzero_ps(), second_v);\n",
        ),
        (
            "          if (products.m128_f32[0] < 0.0f) {\n"
            "            *(__m128 *)&identity =\n",
            "          if (_mm_cvtss_f32(products) < 0.0f) {\n"
            "            *(__m128 *)&identity =\n",
        ),
        (
            "        if (products.m128_f32[0] < 0.0f) {\n",
            "        if (_mm_cvtss_f32(products) < 0.0f) {\n",
        ),
    ],
    "nu2api/nu3d/numainfilter_gen_unk.cpp": [
        (
            "  return t.m128_f32[0];\n",
            "  return _mm_cvtss_f32(t);\n",
        ),
    ],
    "nu2api/numath/nuvec_unk.cpp": [
        (
            "  return s.m128_f32[0];\n",
            "  return _mm_cvtss_f32(s);\n",
        ),
    ],
    # 5. VC8 ~unsigned int(15) syntax and SEH __try/__except SSE probe.
    "nu2api/nucore/nupad_gen.cpp": [
        (
            "  *cursor = reinterpret_cast<u8 *>(\n"
            "      (reinterpret_cast<unsigned int>(*cursor) + 15) & ~unsigned int(15));\n"
            "  i32 required_size = sizeof(nuqthdr_s)",
            "  *cursor = reinterpret_cast<u8 *>(\n"
            "      (reinterpret_cast<unsigned int>(*cursor) + 15) & ~(unsigned int)(15));\n"
            "  i32 required_size = sizeof(nuqthdr_s)",
        ),
        (
            "    *cursor = reinterpret_cast<u8 *>(\n"
            "        (reinterpret_cast<unsigned int>(*cursor) + 15) & ~unsigned int(15));\n"
            "    header->data = *cursor;\n",
            "    *cursor = reinterpret_cast<u8 *>(\n"
            "        (reinterpret_cast<unsigned int>(*cursor) + 15) & ~(unsigned int)(15));\n"
            "    header->data = *cursor;\n",
        ),
    ],
    "nu2api/nuwin32/d3dCalls_unk.cpp": [
        (
            "extern \"C\" void CpuDetectFeatures(void) {\n"
            "  __asm {\n"
            "    pushfd\n",
            "extern \"C\" void CpuDetectFeatures(void) {\n"
            "  CpuHasCpuid = 1;\n"
            "  CpuBasicLeafMax = 1;\n"
            "  CpuVendor = 1;\n"
            "  CpuVendorName = CpuVendorIntel;\n"
            "  CpuHasFpu = 1;\n"
            "  CpuHasTsc = 1;\n"
            "  CpuHasCmov = 1;\n"
            "  CpuHasMmx = 1;\n"
            "  CpuHasSse = 1;\n"
            "  CpuHasSse2 = 1;\n"
            "  CpuFeaturesDetected = 1;\n"
            "  return;\n"
            "#if 0\n"
            "  __asm {\n"
            "    pushfd\n",
        ),
        (
            "  CpuFeaturesDetected = 1;\n"
            "}\n"
            "\n"
            "static inline void CpuEnsureDetected(void) {\n",
            "  CpuFeaturesDetected = 1;\n"
            "#endif\n"
            "}\n"
            "\n"
            "static inline void CpuEnsureDetected(void) {\n",
        ),
    ],
    "nu2api/nu3d/unk_006f3b70.cpp": [
        (
            "void PCVecMtxTransformClipBlocks(NUVEC4BLOCK *destination, NUVEC4BLOCK *source,\n"
            "                                 NUMTX *matrix, i32 count, u32 *outcodes) {\n"
            "  count = (count + 3) >> 2;\n"
            "  if (count <= 0) {\n"
            "    return;\n"
            "  }\n"
            "  __asm {\n",
            "void PCVecMtxTransformClipBlocks(NUVEC4BLOCK *destination, NUVEC4BLOCK *source,\n"
            "                                 NUMTX *matrix, i32 count, u32 *outcodes) {\n"
            "  count = (count + 3) >> 2;\n"
            "  if (count <= 0) {\n"
            "    return;\n"
            "  }\n"
            "  const f32 *src = (const f32 *)source;\n"
            "  f32 *dst = (f32 *)destination;\n"
            "  const f32 *m = (const f32 *)matrix;\n"
            "  u32 *out = outcodes;\n"
            "  for (i32 blk = 0; blk < count; ++blk) {\n"
            "    const f32 *sx = src;\n"
            "    const f32 *sy = src + 4;\n"
            "    const f32 *sz = src + 8;\n"
            "    for (i32 j = 0; j < 4; ++j) {\n"
            "      f32 dx = ((m[12] + sx[j] * m[0]) + sy[j] * m[4]) + sz[j] * m[8];\n"
            "      f32 dy = ((m[13] + sx[j] * m[1]) + sy[j] * m[5]) + sz[j] * m[9];\n"
            "      f32 dz = ((m[14] + sx[j] * m[2]) + sy[j] * m[6]) + sz[j] * m[10];\n"
            "      dst[j] = dx;\n"
            "      dst[4 + j] = dy;\n"
            "      dst[8 + j] = dz;\n"
            "      u32 code = 0u;\n"
            "      if (dz < global_camera.near_clip) code |= 0x20u;\n"
            "      if (dz > ((const f32 *)&ClipFarLimits)[j]) code |= 0x10u;\n"
            "      f32 xz = dz * zx;\n"
            "      if (dx < -xz) code |= 0x01u;\n"
            "      if (dx > xz) code |= 0x02u;\n"
            "      f32 yz = dz * zy;\n"
            "      if (dy < -yz) code |= 0x08u;\n"
            "      if (dy > yz) code |= 0x04u;\n"
            "      out[j] = code;\n"
            "    }\n"
            "    src += 12;\n"
            "    dst += 12;\n"
            "    out += 4;\n"
            "  }\n"
            "  return;\n"
            "#if 0\n"
            "  __asm {\n",
        ),
        (
            "    pop esi\n"
            "  }\n"
            "}\n"
            "\n"
            "#define CLIP_CODE(code, v, far_clip)",
            "    pop esi\n"
            "  }\n"
            "#endif\n"
            "}\n"
            "\n"
            "#define CLIP_CODE(code, v, far_clip)",
        ),
    ],
    # 6. MSVC8 Dinkumware char_traits::_Copy_s / bad_alloc(const char*) & STL COMDAT instantiations.
    "nu2api/nu3d/unk_0069d2f0.cpp": [
        (
            "  std::char_traits<char>::_Copy_s(dst, size, src, count);\n"
            "  std::char_traits<char>::_Move_s(dst, size, src, count);\n",
            "  (void)size;\n"
            "  std::char_traits<char>::copy(dst, src, count);\n"
            "  std::char_traits<char>::move(dst, src, count);\n",
        ),
        (
            "  std::bad_alloc *p = new std::bad_alloc(message);\n",
            "  (void)message;\n  std::bad_alloc *p = new std::bad_alloc();\n",
        ),
    ],
    "nu2api/nu3d/unk_0069e110.cpp": [
        (
            "template bool\n"
            "std::basic_string<char, std::char_traits<char>, std::allocator<char>>::_Inside(\n"
            "    const char *);\n",
            "/* MSVC8 STL internal instantiation omitted on libstdc++ */\n",
        ),
        (
            "  friend std::bad_alloc::bad_alloc(const std::bad_alloc &);\n",
            "  /* MSVC8 std::bad_alloc copy-ctor anchor omitted on libstdc++ */\n",
        ),
        (
            "template void\n"
            "    std::basic_string<char, std::char_traits<char>, std::allocator<char>>::_Eos(\n"
            "        size_type);\n",
            "/* MSVC8 STL internal instantiation omitted on libstdc++ */\n",
        ),
        (
            "template std::_Vector_const_iterator<ShaderParserInclude *,\n"
            "                                     std::allocator<ShaderParserInclude *>>::\n"
            "    _Vector_const_iterator(ShaderParserInclude **,\n"
            "                           const std::_Container_base *);\n",
            "/* MSVC8 STL internal instantiation omitted on libstdc++ */\n",
        ),
        (
            "template void\n"
            "std::basic_string<char, std::char_traits<char>, std::allocator<char>>::_Tidy(\n"
            "    bool, unsigned int);\n"
            "\n"
            "// FUNCTION: LEGOBATMAN 0x0069eff0\n"
            "template std::_Vector_iterator<ShaderParserInclude *,\n"
            "                               std::allocator<ShaderParserInclude *>>::\n"
            "    _Vector_iterator(ShaderParserInclude **, const std::_Container_base *);\n",
            "/* MSVC8 STL internal instantiations omitted on libstdc++ */\n",
        ),
        (
            "template ShaderIncludeIt\n"
            "std::_Vector_iterator<ShaderParserInclude *,\n"
            "                      std::allocator<ShaderParserInclude *>>::operator+(int)\n"
            "    const;\n",
            "/* MSVC8 STL internal instantiation omitted on libstdc++ */\n",
        ),
        (
            "template bool\n"
            "std::basic_string<char, std::char_traits<char>, std::allocator<char>>::_Grow(\n"
            "    unsigned int, bool);\n",
            "/* MSVC8 STL internal instantiation omitted on libstdc++ */\n",
        ),
        (
            "template bool std::vector<ShaderParserInclude *>::_Buy(unsigned int);\n",
            "/* MSVC8 STL internal instantiation omitted on libstdc++ */\n",
        ),
    ],
    "nu2api/nucore/implode_unk.cpp": [
        # ImplodeInitGetBits() calls ImplodeFillBuf(0x20) with implode_bitbuf=0, subbitbuf=0, bitcount=0.
        # Under Clang -O1, shifting a 32-bit unsigned int by 32 is UB (folded to poison), leaving
        # implode_bitbuf uninitialized and causing ImplodeMakeTable("Bad table") on every LZ2K stream.
        (
            "void ImplodeFillBuf(int count) {\n"
            "  implode_bitbuf <<= count;\n"
            "\n"
            "  while (count > bitcount) {\n"
            "    implode_bitbuf |= subbitbuf << (count -= bitcount);\n",
            "void ImplodeFillBuf(int count) {\n"
            "  implode_bitbuf = (count >= 32) ? 0u : (implode_bitbuf << count);\n"
            "\n"
            "  while (count > (int)bitcount) {\n"
            "    count -= (int)bitcount;\n"
            "    implode_bitbuf |= (count >= 32) ? 0u : (subbitbuf << count);\n",
        ),
    ],
}


def apply_patches(lb1_src: pathlib.Path, out_src: pathlib.Path) -> list[pathlib.Path]:
    written: list[pathlib.Path] = []
    for rel, edits in sorted(PATCHES.items()):
        src_path = lb1_src / rel
        if not src_path.exists():
            raise FileNotFoundError(f"Expected upstream lb1 source missing: {src_path}")
        text = src_path.read_text(encoding="utf-8")
        for old, new in edits:
            count = text.count(old)
            if count != 1:
                raise ValueError(f"Anchor check failed for {rel}: expected 1 match, got {count} for:\n{old!r}")
            text = text.replace(old, new, 1)
        # Rewrite relative #include "../..." or "../../..." isn't needed if we mirror dir layout
        # AND pass -Ithird_party/lb1/src alongside the mirrored directory!
        # Wait: relative includes from build/generated/lb1_src/foo/bar.cpp resolve relative to
        # bar.cpp first; ensure all headers resolve by symlinking or mirroring headers?
        # Even simpler: keep a #line directive or place symlinks to headers? Better: mirror directory
        # and copy/symlink headers? Actually, rewriting `#include "../` -> `#include "<abs_or_rel>"`
        # OR symlinking non-patched files in build/generated/lb1_src/ preserves 100% of relative includes!
        dst_path = out_src / rel
        dst_path.parent.mkdir(parents=True, exist_ok=True)
        if dst_path.is_symlink():
            dst_path.unlink()
        dst_path.write_text(text, encoding="utf-8")
        written.append(dst_path)
    return written


def mirror_tree(lb1_src: pathlib.Path, out_src: pathlib.Path) -> tuple[int, int]:
    """Create a complete build/generated/lb1_src tree: symlinks for untouched files, patched copies for PATCHES."""
    patched_rel = set(PATCHES.keys())
    linked = 0
    for src_path in sorted(lb1_src.rglob("*")):
        if not src_path.is_file():
            continue
        rel = src_path.relative_to(lb1_src).as_posix()
        dst_path = out_src / rel
        dst_path.parent.mkdir(parents=True, exist_ok=True)
        if rel in patched_rel:
            continue
        target = src_path.resolve()
        if dst_path.is_symlink():
            if dst_path.resolve() == target:
                linked += 1
                continue
            dst_path.unlink()
        elif dst_path.exists():
            dst_path.unlink()
        dst_path.symlink_to(target)
        linked += 1

    written = apply_patches(lb1_src, out_src)
    return linked, len(written)


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate patched lb1 source tree under build/generated/lb1_src")
    parser.add_argument("--lb1-src", type=pathlib.Path, default=pathlib.Path("third_party/lb1/src"))
    parser.add_argument("--out-src", type=pathlib.Path, default=pathlib.Path("build/generated/lb1_src"))
    args = parser.parse_args()

    linked, patched = mirror_tree(args.lb1_src, args.out_src)
    print(f"PASS: lb1_patch generated {args.out_src} ({linked} symlinked, {patched} anchor-patched)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
