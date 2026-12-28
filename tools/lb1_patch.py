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
        # Itanium C++ ABI emits 2 vtable slots for virtual ~ThingManager() (D1 + D0),
        # shifting all subsequent ThingManager virtual methods by +1 slot vs MSVC.
        (
            "struct Unk00ad2a50 {\n"
            "  virtual void v00();\n",
            "struct Unk00ad2a50 {\n"
            "  virtual void v00();\n"
            "  virtual void v00_dtor2();\n",
        ),
    ],
    "batman/move_unk.cpp": [
        (
            "    } else if (*(f32 *)(o + 0x11e4) <= 0.0f) {\n"
            "      i32 difference = RotDiff(*(u16 *)(o + 0x246),\n"
            "                               GamePad_InputAngle(go, (GAMEPAD_s *)pad));\n",
            "    } else if (*(f32 *)(o + 0x11e4) <= 0.0f) {\n"
            "      i32 difference;\n"
            "      difference = RotDiff(*(u16 *)(o + 0x246),\n"
            "                           GamePad_InputAngle(go, (GAMEPAD_s *)pad));\n",
        ),
        (
            "  i32 joint = *(i8 *)(*(char **)(*(char **)(o + 0x54) + 0x24) + 0x1ec);\n",
            "  i32 joint;\n  joint = *(i8 *)(*(char **)(*(char **)(o + 0x54) + 0x24) + 0x1ec);\n",
        ),
        (
            "  if ((((u32 *)g_unk00942cb0)[OF(i16, 0x9d0) * 2 + 1] & 0xe000) == 0) {\n"
            "    char *config = SHOOT_CONFIG;\n",
            "  if ((((u32 *)g_unk00942cb0)[OF(i16, 0x9d0) * 2 + 1] & 0xe000) == 0) {\n"
            "    char *config;\n"
            "    config = SHOOT_CONFIG;\n",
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
    "gameapi/unk_00642690.cpp": [
        (
            "  if (e == 0)\n    goto done;\n  i32 n = OF(w, i32, 0x5228);\n",
            "  if (e == 0)\n    goto done;\n  i32 n;\n  n = OF(w, i32, 0x5228);\n",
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
        # InteractiveDisplay has 22 virtual slots [0..21]; truncating at slot 18
        # caused _ZTV12ShopComputer and _ZTV14SecurityCamera to lack slots 19..21,
        # so InteractiveDisplayManager::GetTransitioningDisplay() (slot 21) jumped
        # directly into _ZTI18InteractiveDisplay (SEGV_ACCERR during gameplay).
        (
            "  virtual f32 GetDisplayAspectRatio() const;                               // 17\n"
            "  virtual void LoadSettings(char *name);                                   // 18\n",
            "  virtual f32 GetDisplayAspectRatio() const;                               // 17\n"
            "  virtual void LoadSettings(char *name);                                   // 18\n"
            "  virtual f32 GetTextScaleMultiplier() const;                              // 19\n"
            "  virtual void Unk005c6df0(f32 *pos, f32 *target);                         // 20\n"
            "  virtual i32 IsCameraTransitioning() const;                               // 21\n",
        ),
    ],
    "batman/unk_00512060.cpp": [
        (
            "  virtual f32 GetDisplayAspectRatio() const;                               // 17\n"
            "  virtual void LoadSettings(char *name);                                   // 18\n",
            "  virtual f32 GetDisplayAspectRatio() const;                               // 17\n"
            "  virtual void LoadSettings(char *name);                                   // 18\n"
            "  virtual f32 GetTextScaleMultiplier() const;                              // 19\n"
            "  virtual void Unk005c6df0(f32 *pos, f32 *target);                         // 20\n"
            "  virtual i32 IsCameraTransitioning() const;                               // 21\n",
        ),
    ],
    "batman/unk_00431950.cpp": [
        (
            "     Unk_00433910,\n"
            "     FUN_00433970,\n",
            "     (void *)Unk_00433910,\n"
            "     (void *)FUN_00433970,\n",
        ),
        (
            "     0,\n"
            "     FUN_00433b50,\n",
            "     0,\n"
            "     (void *)FUN_00433b50,\n",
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
        (
            '    FUN_0064c5d0("?", idx, 0.0f, 0.0f, (f32)(c * (f64)1.2f), colour, idx);\n',
            '    FUN_0064c5d0((char *)"?", idx, 0.0f, 0.0f, (f32)(c * (f64)1.2f), colour, idx);\n',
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
        # GCC x86-32 miscompiles casting NuGHGRead(..., variptr_u end) to void*
        # by dereferencing `end` (`mov (%eax), %eax`), loading "MEMB" (0x424d454d)
        # so FUN_00731b70 rejects *buf >= end and fails to load all 4 BatIdent chars.
        (
            "        c->result = ((void *(*)(char *, u32 *, void *))NuGHGRead)(\n"
            "            buf, p, AsPtr_004f5440(end));\n",
            "        c->result = (void *)NuGHGRead(buf, (variptr_u *)p, *(variptr_u *)&end);\n",
        ),
        (
            '  FUN_00649e40("stuff\\\\streak.pnt", (u32 *)&permbuffer_ptr,\n',
            '  FUN_00649e40((void *)"stuff\\\\streak.pnt", (u32 *)&permbuffer_ptr,\n',
        ),
        (
            '  Collection_Init("All", NULL, (Unk640420View *)((i32 *)&g_unk00ad0bd8), 0xf,\n',
            '  Collection_Init((void *)"All", NULL, (Unk640420View *)((i32 *)&g_unk00ad0bd8), 0xf,\n',
        ),
        (
            "  SetProceduralAnimationFn(NuAnimBuffProceduralAnimation);\n",
            "  SetProceduralAnimationFn((void *)NuAnimBuffProceduralAnimation);\n",
        ),
        (
            "  APICharacterSysInit(THINGS_BUF, permbuffer_end, CHARCOUNT, 0x30, 0x1a3, 0x900,\n"
            "                      (APICHARDATA *)CDataList, FUN_0063e9b0);\n",
            "  APICharacterSysInit(THINGS_BUF, permbuffer_end, CHARCOUNT, 0x30, 0x1a3, 0x900,\n"
            "                      (APICHARDATA *)CDataList, (void *)FUN_0063e9b0);\n",
        ),
        # Itanium key function: declare GetClassNameA() first so Clang emits _ZTV12WorldMapBase and _ZTV8WorldMap
        # in this TU (slot order is unchanged because both override InteractiveDisplay virtuals).
        (
            "  virtual void Unk005c6df0(f32 *pos, f32 *target);                         // 20\n"
            "  virtual i32 IsCameraTransitioning() const;                               // 21\n"
            "\n"
            "  char level_name[0x40];      // 0x010\n",
            "  virtual void Unk005c6df0(f32 *pos, f32 *target);                         // 20\n"
            "  virtual i32 IsCameraTransitioning() const;                               // 21\n"
            "\n"
            "  u8 pad004[0x10 - 4];\n"
            "  char level_name[0x40];      // 0x010\n",
        ),
        (
            "class WorldMapBase : public InteractiveDisplay {\n"
            "public:\n"
            "  WorldMapBase();\n"
            "  virtual void InitializePerm(char *name, variptr_u *buf, variptr_u *end);\n"
            "  virtual void InitializeLevel(WORLDINFO_s *world);\n"
            "  virtual void DumpLevel(WORLDINFO_s *world);\n"
            "  virtual void Update(f32 dt);\n"
            "  virtual void LoadSettings(char *name);\n"
            "  virtual const char *GetClassNameA() const;\n",
            "class WorldMapBase : public InteractiveDisplay {\n"
            "public:\n"
            "  WorldMapBase();\n"
            "  virtual const char *GetClassNameA() const;\n"
            "  virtual void InitializePerm(char *name, variptr_u *buf, variptr_u *end);\n"
            "  virtual void InitializeLevel(WORLDINFO_s *world);\n"
            "  virtual void DumpLevel(WORLDINFO_s *world);\n"
            "  virtual void Update(f32 dt);\n"
            "  virtual void LoadSettings(char *name);\n",
        ),
        (
            "class WorldMap : public WorldMapBase {\n"
            "public:\n"
            "  WorldMap();\n"
            "  virtual void InitializePerm(char *name, variptr_u *buf, variptr_u *end);\n"
            "  virtual void InitializeLevel(WORLDINFO_s *world);\n"
            "  virtual void ActivateLevel(WORLDINFO_s *world);\n"
            "  virtual void DumpLevel(WORLDINFO_s *world);\n"
            "  virtual char *GetPointerSpecialName(WORLDINFO_s *world, i32 pointer) const;\n"
            "  virtual i32 GetDoesLevelLoadRender() const;\n"
            "  virtual const char *GetClassNameA() const;\n",
            "class WorldMap : public WorldMapBase {\n"
            "public:\n"
            "  WorldMap();\n"
            "  virtual const char *GetClassNameA() const;\n"
            "  virtual void InitializePerm(char *name, variptr_u *buf, variptr_u *end);\n"
            "  virtual void InitializeLevel(WORLDINFO_s *world);\n"
            "  virtual void ActivateLevel(WORLDINFO_s *world);\n"
            "  virtual void DumpLevel(WORLDINFO_s *world);\n"
            "  virtual char *GetPointerSpecialName(WORLDINFO_s *world, i32 pointer) const;\n"
            "  virtual i32 GetDoesLevelLoadRender() const;\n",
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
        # Upstream decomp passed g_unk0094d3a8/g_unk0094d3ac only to PcGetUserFolder instead of
        # forwarding them as the 2nd and 3rd `%s` arguments to sprintf("%s\\%s\\%s\\", ...).
        (
            'void Unk0051ccb0::FUN_0051ccb0() {\n'
            '  char buf[0x400];\n'
            '  sprintf(buf, "%s\\\\%s\\\\%s\\\\",\n'
            '          PcGetUserFolder((char *)g_unk0094d3a8, (char *)g_unk0094d3ac));',
            'void Unk0051ccb0::FUN_0051ccb0() {\n'
            '  char buf[0x400];\n'
            '  sprintf(buf, "%s\\\\%s\\\\%s\\\\",\n'
            '          PcGetUserFolder((char *)g_unk0094d3a8, (char *)g_unk0094d3ac),\n'
            '          (char *)g_unk0094d3a8, (char *)g_unk0094d3ac);',
        ),
        (
            'void InputRemapClass::FUN_00522d00() {\n'
            '  char buf[0x400];\n'
            '  sprintf(buf, "%s\\\\%s\\\\%s\\\\",\n'
            '          PcGetUserFolder((char *)g_unk0094d3a8, (char *)g_unk0094d3ac));',
            'void InputRemapClass::FUN_00522d00() {\n'
            '  char buf[0x400];\n'
            '  sprintf(buf, "%s\\\\%s\\\\%s\\\\",\n'
            '          PcGetUserFolder((char *)g_unk0094d3a8, (char *)g_unk0094d3ac),\n'
            '          (char *)g_unk0094d3a8, (char *)g_unk0094d3ac);',
        ),
        (
            'void PCSettingsManager::FUN_00524330() {\n'
            '  char buf[0x100];\n'
            '  HKEY key;\n'
            '  i32 value;\n'
            '  FILE *fp;\n'
            '  if (f408 != 0)\n'
            '    return;\n'
            '  fp = fopen(path, "w");\n',
            'extern "C" FILE *batbricks_fopen(const char *, const char *);\n'
            'void PCSettingsManager::FUN_00524330() {\n'
            '  char buf[0x100];\n'
            '  HKEY key;\n'
            '  i32 value;\n'
            '  FILE *fp;\n'
            '  if (f408 != 0)\n'
            '    return;\n'
            '  fp = batbricks_fopen(path, "w");\n',
        ),
    ],
    "gameapi/gizflock_unk.cpp": [
        (
            'void *g_unk00967db8[4] = {"anim_speed", (void *)GizFlock_Config_anim_speed, 0,\n',
            'void *g_unk00967db8[4] = {(void *)"anim_speed", (void *)GizFlock_Config_anim_speed, 0,\n',
        ),
    ],
    "nu2api/nu3d/unk_005941e0.cpp": [
        (
            "    BinkSetSoundSystem(BinkOpenDirectSound, (u32)NuSoundGetUnk009e7b48());\n",
            "    BinkSetSoundSystem((void *)BinkOpenDirectSound, (u32)NuSoundGetUnk009e7b48());\n",
        ),
    ],
    # 3. Conflicting language linkage / VC8 lvalue casts / global static operator new.
    "batman/cnuconsole_unk.cpp": [
        (
            "u8 PCDeviceStateCacheEnabled = 1;\n",
            'extern "C" u8 PCDeviceStateCacheEnabled;\nu8 PCDeviceStateCacheEnabled = 1;\n',
        ),
        (
            "i32 PCDeviceLastResult = 0;\n",
            'extern "C" i32 PCDeviceLastResult;\ni32 PCDeviceLastResult = 0;\n',
        ),
        (
            "extern HWND g_hwnd;\n"
            "extern i32 PCDeviceSamplerInvalidation[][2];\n",
            "extern HWND g_hwnd;\n"
            'extern "C" i32 PCDeviceSamplerInvalidation[][2];\n',
        ),
        (
            "extern i32 PCDeviceHardwareVertexProcessingPC;\n"
            "\n"
            "// FUNCTION: LEGOBATMAN 0x0052fe90\n",
            'extern "C" i32 PCDeviceHardwareVertexProcessingPC;\n'
            "\n"
            "// FUNCTION: LEGOBATMAN 0x0052fe90\n",
        ),
    ],
    "batman/unk_0041d1c0.cpp": [
        (
            'extern "C" i32 IgnoreWallSplines;\n',
            "extern i32 IgnoreWallSplines;\n",
        ),
        (
            "  i32 mode = 1;\n  do {\n    i32 ch = 0;\n",
            "  i32 mode;\n  mode = 1;\n  do {\n    i32 ch;\n    ch = 0;\n",
        ),
    ],
    "batman/unk_004b18d0.cpp": [
        (
            "extern i32 MenuA;\n",
            'extern "C" i32 MenuA;\n',
        ),
    ],
    "gameapi/customiser_unk.cpp": [
        (
            "namespace CustomiserMenu {\n"
            "struct Head {\n"
            "  u8 *saved;\n"
            "  CustomiserChars *chars;\n"
            "};\n"
            'extern "C" Head g_obj00acad30;\n'
            "} // namespace CustomiserMenu\n",
            "namespace CustomiserMenu {\n"
            "struct Head {\n"
            "  u8 *saved;\n"
            "  CustomiserChars *chars;\n"
            "};\n"
            'extern Head g_obj00acad30 __asm__("g_obj00acad30");\n'
            "} // namespace CustomiserMenu\n",
        ),
    ],
    "gameapi/cutscene/gcutscn.cpp": [
        (
            "    (INSTNUGCUTSCENE *)active_cutscene_instances =\n"
            "        (INSTNUGCUTSCENE *)inst->link.next;\n",
            "    *(INSTNUGCUTSCENE **)&active_cutscene_instances =\n"
            "        (INSTNUGCUTSCENE *)inst->link.next;\n",
        ),
        (
            "    (INSTNUGCUTSCENE *)active_cutscene_instances = g_unk00ad74d0;\n",
            "    *(INSTNUGCUTSCENE **)&active_cutscene_instances = g_unk00ad74d0;\n",
        ),
        # Unify split globals g_listA_ad74d0/g_unk00ad74d0 (0x00ad74d0) and
        # g_listB_ad7534/active_cutscene_instances (0x00ad7534) in lb1@b9de532:
        # NuGCutSceneSysInit/Reset cleared g_listB_ad7534 leaving stale freed
        # cutscene nodes (e.g. ttbatident) dangling on active_cutscene_instances,
        # causing SIGSEGV in FUN_006d14e0 when starting New Game.
        (
            "// GLOBAL: LEGOBATMAN 0x00ad74d0\n"
            "static ListNodeView *g_listA_ad74d0 = 0;\n"
            "// GLOBAL: LEGOBATMAN 0x00ad7534\n"
            "static ListNodeView *g_listB_ad7534 = 0;\n",
            "extern INSTNUGCUTSCENE *g_unk00ad74d0;\n"
            "#define g_listA_ad74d0 (*(ListNodeView **)&g_unk00ad74d0)\n"
            "#define g_listB_ad7534 (*(ListNodeView **)&active_cutscene_instances)\n",
        ),
    ],
    "nu2api/nu3d/unk_00692fa0.cpp": [
        (
            "  (ShaderManagerHLSL *)PCShaderSlots = r;\n",
            "  *(ShaderManagerHLSL **)&PCShaderSlots = r;\n",
        ),
        (
            "  (ShaderManagerHLSL *)PCShaderSlots = 0;\n",
            "  *(ShaderManagerHLSL **)&PCShaderSlots = 0;\n",
        ),
        (
            "class ShaderSlotsRetr {\n"
            "public:\n"
            "  virtual void v0();\n",
            "class ShaderSlotsRetr {\n"
            "public:\n"
            "  virtual void v0();\n"
            "  virtual void v0_dtor2();\n",
        ),
    ],
    "nu2api/nu3d/unk_006951b0.cpp": [
        (
            "static __forceinline void *operator new(size_t size, VirtualStackAllocator &a,\n",
            "inline void *operator new(size_t size, VirtualStackAllocator &a,\n",
        ),
    ],
    "nu2api/nu3d/unk_00728fe0.cpp": [
        (
            "  DESTROY_POST_FILTER((NuPostFilterGen *)g_v6ff600B);\n",
            "  DESTROY_POST_FILTER(*(NuPostFilterGen **)&g_v6ff600B);\n",
        ),
    ],
    "nu2api/numusic/numusic_unk.cpp": [
        (
            "extern const char *NuMusicVoiceStatusText[8];\n"
            "\n"
            "// FUNCTION: LEGOBATMAN 0x005364e0\n",
            'extern "C" const char *NuMusicVoiceStatusText[8];\n'
            "\n"
            "// FUNCTION: LEGOBATMAN 0x005364e0\n",
        ),
        (
            'extern "C" {\n'
            "// GLOBAL: LEGOBATMAN 0x0094eb94\n"
            'extern "C" extern const char *NuMusicVoiceStatusText[8];\n'
            "// GLOBAL: LEGOBATMAN 0x0094ebb4\n"
            'extern "C" extern u32 NuMusicDebugColour;\n'
            "}\n",
            'extern "C" {\n'
            "// GLOBAL: LEGOBATMAN 0x0094eb94\n"
            "extern const char *NuMusicVoiceStatusText[8];\n"
            "// GLOBAL: LEGOBATMAN 0x0094ebb4\n"
            "extern u32 NuMusicDebugColour;\n"
            "}\n",
        ),
        (
            'extern "C" extern const char *NuMusicVoiceStatusText[8];\n'
            "// GLOBAL: LEGOBATMAN 0x0094ebb4\n"
            'extern "C" extern "C" u32 NuMusicDebugColour;\n',
            'extern "C" const char *NuMusicVoiceStatusText[8];\n'
            "// GLOBAL: LEGOBATMAN 0x0094ebb4\n"
            'extern "C" u32 NuMusicDebugColour;\n',
        ),
        (
            'extern "C" extern "C" u32 NuMusicDebugColour = 0x80ffffff;\n',
            'extern "C" u32 NuMusicDebugColour = 0x80ffffff;\n',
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
            "        if (products.m128_f32[0] < 0.0f) {\n"
            "          second_v = _mm_sub_ps(_mm_setzero_ps(), second_v);\n",
            "        if (_mm_cvtss_f32(products) < 0.0f) {\n"
            "          second_v = _mm_sub_ps(_mm_setzero_ps(), second_v);\n",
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
    # 5. VC8 ~unsigned int(15) syntax and SEH __try/__except / MSVC __asm blocks.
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
        (
            "// FUNCTION: LEGOBATMAN 0x006dc3a0\n"
            "inline int NuStrICmp(const char *a, const char *b) {\n",
            "// FUNCTION: LEGOBATMAN 0x006dc3a0\n"
            "int NuStrICmp(const char *a, const char *b) {\n",
        ),
    ],
    "nu2api/nuwin32/d3dCalls_unk.cpp": [
        (
            'extern "C" void CpuDetectFeatures(void) {\n'
            "  __asm {\n"
            "    pushfd\n",
            'extern "C" void CpuDetectFeatures(void) {\n'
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
            "#define CPU_ENSURE_DETECTED()",
            "  CpuFeaturesDetected = 1;\n"
            "#endif\n"
            "}\n"
            "\n"
            "#define CPU_ENSURE_DETECTED()",
        ),
    ],
    "nu2api/nu3d/nu3d_pc_includes.cpp": [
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
            "// clang-format off: the order is the original's.\n",
            "    pop esi\n"
            "  }\n"
            "#endif\n"
            "}\n"
            "\n"
            "// clang-format off: the order is the original's.\n",
        ),
    ],
    # 6. MSVC8 std::vector<T> size pad (16 B on MSVC8 vs 12 B on libstdc++).
    "nu2api/nu3d/unk_0069e110.cpp": [
        (
            "  std::vector<ShaderParserInclude *> includes; // 0x100\n"
            "  ShaderLexicalReader lexer;                   // 0x110\n",
            "  std::vector<ShaderParserInclude *> includes; // 0x100 (12 B on libstdc++)\n"
            "  u32 msvc8_vector_size_pad;                   // 0x10c -> restores exact 0x110 offset\n"
            "  ShaderLexicalReader lexer;                   // 0x110\n",
        ),
    ],
    # 7. Shift-by-32 UB fix in LZ2K decompressor under Clang -O1.
    "nu2api/nucore/implode_unk.cpp": [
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
    # 8. Peer vtable alignment with Itanium C++ ABI's 2-slot virtual destructor (D1 + D0).
    "batman/unk_004aed90.cpp": [
        (
            "struct GameThings004afd60 {\n"
            "  virtual void f0();\n",
            "struct GameThings004afd60 {\n"
            "  virtual void f0();\n"
            "  virtual void f0_dtor2();\n",
        ),
    ],
    "batman/unk_004dbbc0.cpp": [
        (
            "struct Unk4e2520Disp {\n"
            "  virtual void v0();\n",
            "struct Unk4e2520Disp {\n"
            "  virtual void v0();\n"
            "  virtual void v0_dtor2();\n",
        ),
    ],
    "gameapi/unk_00674840.cpp": [
        (
            "struct GameThings004afd60 {\n"
            "  virtual void f0();\n",
            "struct GameThings004afd60 {\n"
            "  virtual void f0();\n"
            "  virtual void f0_dtor2();\n",
        ),
    ],
    "nu2api/nu3d/unk_00528e10.cpp": [
        (
            "struct Unk00528eb0Vt {\n"
            "  virtual void v0();\n",
            "struct Unk00528eb0Vt {\n"
            "  virtual void v0();\n"
            "  virtual void v0_dtor2();\n",
        ),
    ],
    "batman/unk_00679840.cpp": [
        (
            "  // members start at 0x10: the vfptr is padded to the 16-byte alignment\n"
            "  char level_name[0x40];      // 0x010\n",
            "  // members start at 0x10: the vfptr is padded to the 16-byte alignment\n"
            "  u8 pad004[0x10 - 4];\n"
            "  char level_name[0x40];      // 0x010\n",
        ),
    ],
    "batman/pc/nusound.cpp": [
        (
            "class WavReader {\n"
            "public:\n"
            "  WavReader();\n"
            "  virtual ~WavReader();\n"
            "  virtual HRESULT Open(nudathdr_s *hdr, char *name, WAVEFORMATEX *wfx);\n",
            "class WavReader {\n"
            "public:\n"
            "  WavReader();\n"
            "  virtual ~WavReader();\n"
            "  virtual HRESULT Open(char *name, WAVEFORMATEX *wfx);\n"
            "  virtual HRESULT Open(nudathdr_s *hdr, char *name, WAVEFORMATEX *wfx);\n",
        ),
    ],
    # Unify split global g_sfxEntIdx with g_unk00a28b2c (0x00a28b2c) in lb1@b9de532:
    # InitSfx() populates music tracks 0..g_sfxFileCount-1 incrementing g_sfxEntIdx,
    # while fnAudioSample() appends SFX starting at g_unk00a28b2c (0 -> overwrote all
    # 224 music tracks and gave them index < 0x1000, breaking both music and SFX).
    "nu2api/numusic/sfx_unk.cpp": [
        (
            "extern NUFPCOMJMP g_audioCom2[];\n"
            "i32 g_sfxEntIdx;\n",
            "extern NUFPCOMJMP g_audioCom2[];\n"
            "#define g_sfxEntIdx g_unk00a28b2c\n",
        ),
    ],
    # Unify debris lock g_unk00a28c74 (0x00a28c74) across gameapi/sfx_unk.cpp and
    # nu2api/numusic/sfx_unk.cpp: gameapi/sfx_unk.cpp declared a file-local
    # `static volatile i32 g_unk00a28c74 = 0;` while calling the global
    # FUN_0055bb40() lock (which sets the global g_unk00a28c74 = 1), so unlocking
    # `g_unk00a28c74 = 0;` cleared the static shadow and permanently deadlocked
    # DebrisProcessControlChunks() during GothamStreets_Intro.
    "gameapi/sfx_unk.cpp": [
        (
            "void FUN_0055bb40();\n"
            "// GLOBAL: LEGOBATMAN 0x00a28c74\n"
            "static volatile i32 g_unk00a28c74 = 0;\n",
            "void FUN_0055bb40();\n"
            "// GLOBAL: LEGOBATMAN 0x00a28c74\n"
            "extern volatile i32 g_unk00a28c74;\n",
        ),
    ],
    # Retail NuRndrAllocDWABlock indexes `g_dwa_block_pool + g_dwa_limit * 0x208`
    # with g_dwa_limit starting at 0xef00 (61184 * 520 = 31,815,680 bytes).
    # In lb1, g_dwa_block_pool was split across g_dwa_block_pool[7506528] +
    # g_unk012449d0[24309152]; in ELF .bss they are not guaranteed contiguous,
    # causing SIGSEGV when Chapter 1 renders DWA blend shapes.
    "nu2api/nu3d/nurndrstat_android_unk.cpp": [
        (
            "extern void *g_dwa_pool[2048];\n\n"
            "// GLOBAL: LEGOBATMAN 0x00b1bf70\n"
            "extern char g_dwa_block_pool[7506528];\n",
            "extern void *g_dwa_pool[2048];\n\n"
            "// GLOBAL: LEGOBATMAN 0x00b1bf70\n"
            "extern char g_dwa_block_pool[31815680];\n",
        ),
        (
            "extern char g_dwa_block_pool[7506528];\n"
            "// GLOBAL: LEGOBATMAN 0x012449d0\n",
            "extern char g_dwa_block_pool[31815680];\n"
            "// GLOBAL: LEGOBATMAN 0x012449d0\n",
        ),
        (
            "// GLOBAL: LEGOBATMAN 0x00b1bf70\n"
            "char g_dwa_block_pool[7506528] = {0};\n",
            "// GLOBAL: LEGOBATMAN 0x00b1bf70\n"
            "char g_dwa_block_pool[31815680] = {0};\n",
        ),
    ],
    "nu2api/nu3d/unk_006ef210.cpp": [
        (
            "// FUNCTION: LEGOBATMAN 0x006f16d0\n"
            "void NuDisplayListLinkItems(Unk006f16d0Item *item, i32 count) {\n"
            "  (*(Unk006f16d0Cursor **)&NuDisplayListStreamCursor)->p =\n"
            "      (u8 *)(((u32)(*(Unk006f16d0Cursor **)&NuDisplayListStreamCursor)->p +\n"
            "              15) &\n"
            "             ~15);\n"
            "  Unk006f16d0Cursor *c = (*(Unk006f16d0Cursor **)&NuDisplayListStreamCursor);\n"
            "  item->first->next = c->p;\n"
            "  item->start = c->p;\n"
            "  c->p += count << 4;\n"
            "  c->p[0] = 0x8d;\n"
            "  c->p[1] = 1;\n"
            "  *(u8 **)(c->p + 4) = item->tail_next + 0x10;\n"
            "  item->first = (Unk006f16d0Cmd *)c->p;\n"
            "  c->p += 0x10;\n"
            "}\n",
            "// FUNCTION: LEGOBATMAN 0x006f16d0\n"
            "Unk006f16d0Cursor *NuDisplayListLinkItems(Unk006f16d0Item *item, i32 count) {\n"
            "  (*(Unk006f16d0Cursor **)&NuDisplayListStreamCursor)->p =\n"
            "      (u8 *)(((u32)(*(Unk006f16d0Cursor **)&NuDisplayListStreamCursor)->p +\n"
            "              15) &\n"
            "             ~15);\n"
            "  Unk006f16d0Cursor *c = (*(Unk006f16d0Cursor **)&NuDisplayListStreamCursor);\n"
            "  item->first->next = c->p;\n"
            "  item->start = c->p;\n"
            "  c->p += count << 4;\n"
            "  c->p[0] = 0x8d;\n"
            "  c->p[1] = 1;\n"
            "  *(u8 **)(c->p + 4) = item->tail_next + 0x10;\n"
            "  item->first = (Unk006f16d0Cmd *)c->p;\n"
            "  c->p += 0x10;\n"
            "  return c;\n"
            "}\n",
        ),
    ],
    # 7. Functions defined `inline` inside a .cpp TU in MSVC that are called out-of-line from other TUs.
    "batman/pc/d3dCore.cpp": [
        (
            "// FUNCTION: LEGOBATMAN 0x0052a240\n"
            "inline bool PC_DEVICE_BACKEND::SupportsMultisample(i32 type) {\n",
            "// FUNCTION: LEGOBATMAN 0x0052a240\n"
            "bool PC_DEVICE_BACKEND::SupportsMultisample(i32 type) {\n",
        ),
    ],
    "batman/hub_unk.cpp": [
        (
            "// FUNCTION: LEGOBATMAN 0x00492cb0\n"
            "inline void Unk00492cb0::SetPos(const f32 *v) {\n",
            "// FUNCTION: LEGOBATMAN 0x00492cb0\n"
            "void Unk00492cb0::SetPos(const f32 *v) {\n",
        ),
        (
            "// FUNCTION: LEGOBATMAN 0x00492c30\n"
            "inline f32 PC_DEVICE_BACKEND::GetActiveAspect() {\n",
            "// FUNCTION: LEGOBATMAN 0x00492c30\n"
            "f32 PC_DEVICE_BACKEND::GetActiveAspect() {\n",
        ),
    ],
    # FUN_0065f200 (polyline nearest point) is called out-of-line from move_unk.cpp,
    # aiactions_unk.cpp, unk_005e23d0.cpp, and unk_005d5590.cpp; marking it
    # __forceinline suppressed its out-of-line symbol, causing a logged_trap hit
    # and SIGSEGV in NuVecSub during gameplay from uninitialized vertex indices.
    "gameapi/unk_0065e670.cpp": [
        (
            "// FUNCTION: LEGOBATMAN 0x0065f200\n"
            "// Nearest point on a polyline path: returns the squared distance, writes the\n"
            "// closest point, the two bracketing node indices and the path fractions.\n"
            "__forceinline f32 FUN_0065f200(void *surf, nuvec_s *pos, nuvec_s *out,\n",
            "// FUNCTION: LEGOBATMAN 0x0065f200\n"
            "// Nearest point on a polyline path: returns the squared distance, writes the\n"
            "// closest point, the two bracketing node indices and the path fractions.\n"
            "f32 FUN_0065f200(void *surf, nuvec_s *pos, nuvec_s *out,\n",
        ),
    ],
    # Emit ChainOwnerB::Release (0x00589330) out-of-line so AIBugPit.cpp and
    # gcutscn.cpp resolve to the real pool release instead of a logged_trap.
    "gameapi/edtools/edref_unk.h": [
        (
            "inline void ChainOwnerB::Release(ChainNodeB *node, i32 size, char keep) {\n"
            "  if (node == NULL) {\n"
            "    return;\n"
            "  }\n"
            "  i32 rounded = ((size - 1 > 0 ? size - 1 : 0) / 32 + 1) * 32;\n"
            "  i32 index = (rounded - 1 > 0 ? rounded - 1 : 0) / 32;\n"
            "  Unlink((char *)node, rounded);\n"
            "  if (index < 0x8b && !keep) {\n"
            "    node->next = bucket[index];\n"
            "    bucket[index] = node;\n"
            "    count++;\n"
            "    bucket_count[index]++;\n"
            "    return;\n"
            "  }\n"
            "  i32 used = Fn590ca0(node, rounded);\n"
            "  if (used > peak) {\n"
            "    peak = used;\n"
            "  }\n"
            "}\n",
            "/* Out-of-line definition emitted in gameapi/unk_0058b6d0.cpp */\n",
        ),
    ],
    "gameapi/unk_0058b6d0.cpp": [
        (
            "// SYNTHETIC: LEGOBATMAN 0x00589330 ChainOwnerB::Release\n",
            "// SYNTHETIC: LEGOBATMAN 0x00589330 ChainOwnerB::Release\n"
            "void ChainOwnerB::Release(ChainNodeB *node, i32 size, char keep) {\n"
            "  if (node == NULL) {\n"
            "    return;\n"
            "  }\n"
            "  i32 rounded = ((size - 1 > 0 ? size - 1 : 0) / 32 + 1) * 32;\n"
            "  i32 index = (rounded - 1 > 0 ? rounded - 1 : 0) / 32;\n"
            "  Unlink((char *)node, rounded);\n"
            "  if (index < 0x8b && !keep) {\n"
            "    node->next = bucket[index];\n"
            "    bucket[index] = node;\n"
            "    count++;\n"
            "    bucket_count[index]++;\n"
            "    return;\n"
            "  }\n"
            "  i32 used = Fn590ca0(node, rounded);\n"
            "  if (used > peak) {\n"
            "    peak = used;\n"
            "  }\n"
            "}\n",
        ),
    ],
    # Emit NuPostFilterGen::{init,destroy}TextureResources out-of-line so
    # nu3dall_unk.cpp resolves them without hitting logged_trap.
    "nu2api/nu3d/pc/nupostfilter_pc_unk.h": [
        (
            "  virtual void initTextureResources(i32 width, i32 height) {}\n"
            "  virtual void destroyTextureResources() {}\n",
            "  virtual void initTextureResources(i32 width, i32 height);\n"
            "  virtual void destroyTextureResources();\n",
        ),
    ],
    "nu2api/nu3d/pc/nutex_pc.cpp": [
        (
            "// SYNTHETIC: LEGOBATMAN 0x006e46c0 NuPostFilterGen::initTextureResources\n"
            "// SYNTHETIC: LEGOBATMAN 0x006e46d0 NuPostFilterGen::destroyTextureResources\n",
            "// SYNTHETIC: LEGOBATMAN 0x006e46c0 NuPostFilterGen::initTextureResources\n"
            "void NuPostFilterGen::initTextureResources(i32 width, i32 height) {\n"
            "  (void)width;\n"
            "  (void)height;\n"
            "}\n"
            "// SYNTHETIC: LEGOBATMAN 0x006e46d0 NuPostFilterGen::destroyTextureResources\n"
            "void NuPostFilterGen::destroyTextureResources() {}\n",
        ),
    ],
    # Fix MSVC tail-call void-function UB under GCC -O2:
    # FUN_00719db0 is called as `i32 (*)(...)` by NuHGobjRndrMtxDwa to obtain the
    # frustum clip result from NuCameraClipTestExtents. Because lb1 declared it
    # `void`, GCC -O2 discarded/clobbered EAX inside nu3dall_unk.cpp, causing
    # clip==0 -> skipped object draws, object->drawn==0 on all characters,
    # missing blob shadows, and unlit/pitch-black enemies (LightGameObject skipped).
    "nu2api/nuportal_unk.cpp": [
        (
            "// FUNCTION: LEGOBATMAN 0x00719db0\n"
            "void FUN_00719db0(NUHGOBJ_EVAL *object, NUMTX *mtx, NUMTX *mtxs) {\n"
            "  NUVEC half;\n"
            "  NUVEC min;\n"
            "  NUMTX m;\n"
            "  if (g_unk_029f400c == 0) {\n"
            "    min = object->bounds_min;\n"
            "    half = object->bounds_max;\n"
            "    NuCameraClipTestExtents(&min, &half, mtx, 0.0f, 0);\n"
            "  } else {\n"
            "    g_unk_029f400c = 0;\n"
            "    NuVecSub(&half, &object->bounds_max, &object->bounds_min);\n"
            "    NuVecScale(&half, &half, 0.5f);\n"
            "    NuVecNeg(&min, &half);\n"
            "    m = *mtx;\n"
            "    NuMtxPreTranslate(&m,\n"
            "                      (NUVEC *)((char *)mtxs + g_unk_029f400d * 0x40 + 0x30));\n"
            "    NuCameraClipTestExtents(&min, &half, &m, 0.0f, 0);\n"
            "  }\n"
            "}\n",
            "// FUNCTION: LEGOBATMAN 0x00719db0\n"
            "i32 FUN_00719db0(NUHGOBJ_EVAL *object, NUMTX *mtx, NUMTX *mtxs) {\n"
            "  NUVEC half;\n"
            "  NUVEC min;\n"
            "  NUMTX m;\n"
            "  if (g_unk_029f400c == 0) {\n"
            "    min = object->bounds_min;\n"
            "    half = object->bounds_max;\n"
            "    return NuCameraClipTestExtents(&min, &half, mtx, 0.0f, 0);\n"
            "  } else {\n"
            "    g_unk_029f400c = 0;\n"
            "    NuVecSub(&half, &object->bounds_max, &object->bounds_min);\n"
            "    NuVecScale(&half, &half, 0.5f);\n"
            "    NuVecNeg(&min, &half);\n"
            "    m = *mtx;\n"
            "    NuMtxPreTranslate(&m,\n"
            "                      (NUVEC *)((char *)mtxs + g_unk_029f400d * 0x40 + 0x30));\n"
            "    return NuCameraClipTestExtents(&min, &half, &m, 0.0f, 0);\n"
            "  }\n"
            "}\n",
        ),
    ],
    "nu2api/nu3d/unk_00734e80.cpp": [
        (
            "    if (f == 0) {\n"
            "      return ((void *(*)(i32))Unk_006fcec0)(a);\n"
            "    }\n",
            "    if (f == 0) {\n"
            "      Unk_006fcec0();\n"
            "      return 0;\n"
            "    }\n",
        ),
        (
            "// FUNCTION: LEGOBATMAN 0x00737880\n"
            "void FUN_00737880(i32 a, i32 b, i32 c) {\n"
            "  i32 v = 0;\n"
            "  FUN_00737780(a, b, c, &v);\n"
            "}\n",
            "// FUNCTION: LEGOBATMAN 0x00737880\n"
            "void *FUN_00737880(i32 a, i32 b, i32 c) {\n"
            "  i32 v = 0;\n"
            "  return FUN_00737780(a, b, c, &v);\n"
            "}\n",
        ),
        (
            "void FUN_00719db0(NUHGOBJ_EVAL *object, NUMTX *mtx, NUMTX *mtxs);\n",
            "i32 FUN_00719db0(NUHGOBJ_EVAL *object, NUMTX *mtx, NUMTX *mtxs);\n",
        ),
        (
            "    clip = ((i32 (*)(NUHGOBJ_EVAL *, NUMTX *, NUMTX *))FUN_00719db0)(\n"
            "        (NUHGOBJ_EVAL *)hier, world, joints);\n",
            "    clip = FUN_00719db0((NUHGOBJ_EVAL *)hier, world, joints);\n",
        ),
    ],
    "nu2api/nu3d/numtl_unk.cpp": [
        (
            "// FUNCTION: LEGOBATMAN 0x007284b0\n"
            "void FUN_007284b0(i32 a, i32 b) {\n"
            "  Unk_006e4790(a, b);\n"
            "  i32 w = g_d3dCoreGrab.parameters.back_buffer_width;\n"
            "  i32 h = g_d3dCoreGrab.parameters.back_buffer_height;\n"
            "  NudxFw_D3DBeginCriticalSection();\n"
            "  nueffecttex_s *tex = NuEffectTexCreate2D(w, h, 1, 1, 1);\n"
            "  NudxFw_D3DEndCriticalSection();\n"
            "  Unk_006e47a0();\n"
            "  FUN_006fa630((Unk006fa630Src *)tex);\n"
            "}\n",
            "// FUNCTION: LEGOBATMAN 0x007284b0\n"
            "i32 FUN_007284b0(i32 a, i32 b) {\n"
            "  Unk_006e4790(a, b);\n"
            "  i32 w = g_d3dCoreGrab.parameters.back_buffer_width;\n"
            "  i32 h = g_d3dCoreGrab.parameters.back_buffer_height;\n"
            "  NudxFw_D3DBeginCriticalSection();\n"
            "  nueffecttex_s *tex = NuEffectTexCreate2D(w, h, 1, 1, 1);\n"
            "  NudxFw_D3DEndCriticalSection();\n"
            "  Unk_006e47a0();\n"
            "  return FUN_006fa630((Unk006fa630Src *)tex);\n"
            "}\n",
        ),
    ],
    "gameapi/apiobject_unk.cpp": [
        (
            "void FUN_00737880(i32 a, i32 b, i32 c);\n",
            "void *FUN_00737880(i32 a, i32 b, i32 c);\n",
        ),
        (
            "    void *r = ((void *(*)(char *, i32 *, i32))FUN_00737880)(name, block, tag);\n",
            "    void *r = FUN_00737880((i32)name, (i32)block, tag);\n",
        ),
    ],
    "gameapi/screen_unk.cpp": [
        (
            "void FUN_007284b0(i32 a, i32 b);\n",
            "i32 FUN_007284b0(i32 a, i32 b);\n",
        ),
        (
            "  g_unk00a97d58 = ((i32 (*)(i32, i32))FUN_007284b0)(a, b);\n",
            "  g_unk00a97d58 = FUN_007284b0(a, b);\n",
        ),
    ],
    "gameapi/cutscene_unk.cpp": [
        # Same GCC x86-32 void*-to-variptr_u-by-value dereference UB as LoadPermData:
        # dereferencing world->buffend loaded "MEMB" and broke CutScenes_LoadLevelCharacters.
        (
            "        entry->obj = ((void *(*)(char *, u32 *, void *))NuGHGRead)(\n"
            "            path, &world->buffptr, world->buffend);\n",
            "        entry->obj = (void *)NuGHGRead(\n"
            "            path, (variptr_u *)&world->buffptr, *(variptr_u *)&world->buffend);\n",
        ),
    ],
    "gameapi/cutscene/gcutscn.cpp_keep_unused_marker": [],
}

PATCHES.pop("gameapi/cutscene/gcutscn.cpp_keep_unused_marker", None)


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
        dst_path = out_src / rel
        dst_path.parent.mkdir(parents=True, exist_ok=True)
        if dst_path.is_symlink():
            dst_path.unlink()
        if not dst_path.exists() or dst_path.read_text(encoding="utf-8") != text:
            dst_path.write_text(text, encoding="utf-8")
        written.append(dst_path)
    return written


def mirror_tree(lb1_src: pathlib.Path, out_src: pathlib.Path) -> tuple[int, int]:
    """Create a complete build/generated/lb1_src tree: symlinks for untouched files, patched copies for PATCHES."""
    patched_rel = set(PATCHES.keys())
    expected_rel: set[str] = set()
    linked = 0
    for src_path in sorted(lb1_src.rglob("*")):
        if not src_path.is_file():
            continue
        rel = src_path.relative_to(lb1_src).as_posix()
        expected_rel.add(rel)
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

    # Prune stale mirrored files/symlinks removed by upstream lb1 updates.
    if out_src.exists():
        for dst_path in list(out_src.rglob("*")):
            if dst_path.is_file() or dst_path.is_symlink():
                rel = dst_path.relative_to(out_src).as_posix()
                if rel not in expected_rel:
                    dst_path.unlink()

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
