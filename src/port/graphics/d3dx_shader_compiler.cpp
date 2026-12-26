#include "port/graphics/d3dx_shader_compiler.hpp"

#include <cstring>

#if defined(BAT_BRICKS_WITH_VKD3D_SHADER) && BAT_BRICKS_WITH_VKD3D_SHADER
#include <vkd3d_shader.h>
#endif

namespace batbricks::graphics {

namespace {

uint16_t ReadU16Le(const uint8_t *p) {
  return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8u);
}

uint32_t ReadU32Le(const uint8_t *p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8u) |
         (static_cast<uint32_t>(p[2]) << 16u) | (static_cast<uint32_t>(p[3]) << 24u);
}

bool ReadCStringSafe(const uint8_t *base, size_t size, uint32_t offset, std::string &out) {
  if (offset >= size) {
    return false;
  }
  const size_t max_len = size - offset;
  const void *nul = std::memchr(base + offset, '\0', max_len);
  const size_t len = nul ? static_cast<size_t>(static_cast<const uint8_t *>(nul) - (base + offset)) : max_len;
  out.assign(reinterpret_cast<const char *>(base + offset), len);
  return true;
}

} // namespace

std::string_view GetShaderCompilerVersion() {
#if defined(BAT_BRICKS_WITH_VKD3D_SHADER) && BAT_BRICKS_WITH_VKD3D_SHADER
  const char *v = vkd3d_shader_get_version(nullptr, nullptr);
  return v ? std::string_view(v) : std::string_view("vkd3d-shader");
#else
  return "unavailable";
#endif
}

bool ParseD3d9ConstantTable(const uint8_t *bytecode, size_t bytecode_size,
                            std::vector<HlslConstantDesc> &out_constants) {
  out_constants.clear();
  if (bytecode == nullptr || bytecode_size < 8u || (bytecode_size % 4u) != 0u) {
    return false;
  }

  const uint32_t version = ReadU32Le(bytecode);
  const uint32_t stage = version >> 16u;
  if (stage != 0xfffeu && stage != 0xffffu) {
    return false;
  }

  size_t pos = 4u;
  while (pos + 4u <= bytecode_size) {
    const uint32_t token = ReadU32Le(bytecode + pos);
    pos += 4u;
    if (token == 0x0000ffffu) {
      break;
    }
    if ((token & 0xffffu) != 0xfffeu) {
      // Past leading comment blocks; CTAB is always in a comment block.
      continue;
    }
    const uint32_t dword_count = (token >> 16u) & 0x7fffu;
    const size_t comment_bytes = static_cast<size_t>(dword_count) * 4u;
    if (pos + comment_bytes > bytecode_size) {
      return false;
    }
    if (dword_count >= 8u && ReadU32Le(bytecode + pos) == 0x42415443u /* 'CTAB' */) {
      const uint8_t *ctab = bytecode + pos + 4u;
      const size_t ctab_size = comment_bytes - 4u;
      if (ctab_size < 28u) {
        return false;
      }
      const uint32_t hdr_size = ReadU32Le(ctab + 0u);
      const uint32_t constant_count = ReadU32Le(ctab + 12u);
      const uint32_t constant_info_off = ReadU32Le(ctab + 16u);
      if (hdr_size < 28u || constant_info_off > ctab_size) {
        return false;
      }
      if (static_cast<size_t>(constant_count) * 20u > ctab_size - constant_info_off) {
        return false;
      }
      out_constants.reserve(constant_count);
      for (uint32_t i = 0; i < constant_count; ++i) {
        const uint8_t *ci = ctab + constant_info_off + static_cast<size_t>(i) * 20u;
        const uint32_t name_off = ReadU32Le(ci + 0u);
        const uint16_t reg_set = ReadU16Le(ci + 4u);
        const uint16_t reg_idx = ReadU16Le(ci + 6u);
        const uint16_t reg_cnt = ReadU16Le(ci + 8u);
        const uint32_t type_off = ReadU32Le(ci + 12u);
        const uint32_t def_off = ReadU32Le(ci + 16u);

        HlslConstantDesc desc;
        if (!ReadCStringSafe(ctab, ctab_size, name_off, desc.name)) {
          return false;
        }
        desc.register_set = static_cast<int32_t>(reg_set);
        desc.register_index = reg_idx;
        desc.register_count = reg_cnt;

        if (type_off + 16u <= ctab_size) {
          const uint8_t *ti = ctab + type_off;
          desc.class_kind = static_cast<int32_t>(ReadU16Le(ti + 0u));
          desc.type_kind = static_cast<int32_t>(ReadU16Le(ti + 2u));
          desc.rows = ReadU16Le(ti + 4u);
          desc.columns = ReadU16Le(ti + 6u);
          desc.elements = ReadU16Le(ti + 8u);
          if (desc.elements == 0u) {
            desc.elements = 1u;
          }
          desc.struct_members = ReadU16Le(ti + 10u);
          desc.bytes = desc.rows * desc.columns * desc.elements * 4u;
        }

        if (def_off != 0u && def_off < ctab_size && desc.register_count > 0u) {
          const size_t def_bytes = static_cast<size_t>(desc.register_count) * 16u;
          if (def_off + def_bytes <= ctab_size) {
            desc.default_value.assign(ctab + def_off, ctab + def_off + def_bytes);
          }
        }
        out_constants.push_back(std::move(desc));
      }
      return true;
    }
    pos += comment_bytes;
  }
  return true;
}

HlslCompileResult CompileHlslToD3d9Bytecode(std::string_view source,
                                            std::string_view entry_point,
                                            std::string_view profile,
                                            uint32_t d3dx_flags,
                                            const std::vector<HlslDefine> &defines,
                                            std::string_view source_name) {
  HlslCompileResult result;
#if defined(BAT_BRICKS_WITH_VKD3D_SHADER) && BAT_BRICKS_WITH_VKD3D_SHADER
  // D3DX callers frequently pass `sizeof(literal)` including a trailing NUL byte;
  // vkd3d-shader expects exact non-NUL source length.
  while (!source.empty() && source.back() == '\0') {
    source.remove_suffix(1u);
  }
  if (source.empty()) {
    result.messages = "Empty HLSL source";
    return result;
  }

  std::string entry_str(entry_point.empty() ? std::string_view("main") : entry_point);
  std::string profile_str(profile);
  std::string name_str(source_name.empty() ? std::string_view("shader.hlsl") : source_name);

  std::vector<vkd3d_shader_macro> macros;
  macros.reserve(defines.size());
  for (const auto &d : defines) {
    vkd3d_shader_macro m{};
    m.name = d.name.c_str();
    m.value = d.value.c_str();
    macros.push_back(m);
  }

  std::vector<vkd3d_shader_compile_option> options;
  options.push_back({VKD3D_SHADER_COMPILE_OPTION_API_VERSION, VKD3D_SHADER_API_VERSION_2_2});

  // D3DXSHADER_PACKMATRIX_ROWMAJOR = 0x8, D3DXSHADER_PACKMATRIX_COLUMNMAJOR = 0x10
  if ((d3dx_flags & 0x8u) != 0u) {
    options.push_back({VKD3D_SHADER_COMPILE_OPTION_PACK_MATRIX_ORDER,
                       VKD3D_SHADER_COMPILE_OPTION_PACK_MATRIX_ROW_MAJOR});
  } else if ((d3dx_flags & 0x10u) != 0u) {
    options.push_back({VKD3D_SHADER_COMPILE_OPTION_PACK_MATRIX_ORDER,
                       VKD3D_SHADER_COMPILE_OPTION_PACK_MATRIX_COLUMN_MAJOR});
  }

  // Legacy D3DX9 SM1-3 compatibility (double alias as float, legacy semantics).
  options.push_back({VKD3D_SHADER_COMPILE_OPTION_BACKWARD_COMPATIBILITY,
                     VKD3D_SHADER_COMPILE_OPTION_DOUBLE_AS_FLOAT_ALIAS});

  vkd3d_shader_preprocess_info preproc_info{};
  preproc_info.type = VKD3D_SHADER_STRUCTURE_TYPE_PREPROCESS_INFO;
  preproc_info.next = nullptr;
  preproc_info.macros = macros.empty() ? nullptr : macros.data();
  preproc_info.macro_count = static_cast<unsigned int>(macros.size());

  vkd3d_shader_hlsl_source_info hlsl_info{};
  hlsl_info.type = VKD3D_SHADER_STRUCTURE_TYPE_HLSL_SOURCE_INFO;
  hlsl_info.next = macros.empty() ? nullptr : &preproc_info;
  hlsl_info.entry_point = entry_str.c_str();
  hlsl_info.profile = profile_str.c_str();

  vkd3d_shader_compile_info compile_info{};
  compile_info.type = VKD3D_SHADER_STRUCTURE_TYPE_COMPILE_INFO;
  compile_info.next = &hlsl_info;
  compile_info.source.code = source.data();
  compile_info.source.size = source.size();
  compile_info.source_type = VKD3D_SHADER_SOURCE_HLSL;
  compile_info.target_type = VKD3D_SHADER_TARGET_D3D_BYTECODE;
  compile_info.options = options.data();
  compile_info.option_count = static_cast<unsigned int>(options.size());
  compile_info.log_level = VKD3D_SHADER_LOG_WARNING;
  compile_info.source_name = name_str.c_str();

  vkd3d_shader_code out_code{};
  char *messages = nullptr;
  const int rc = vkd3d_shader_compile(&compile_info, &out_code, &messages);
  if (messages != nullptr) {
    result.messages.assign(messages);
    vkd3d_shader_free_messages(messages);
  }
  if (rc != VKD3D_OK || out_code.code == nullptr || out_code.size == 0u) {
    if (out_code.code != nullptr) {
      vkd3d_shader_free_shader_code(&out_code);
    }
    return result;
  }

  const auto *bytes = static_cast<const uint8_t *>(out_code.code);
  result.bytecode.assign(bytes, bytes + out_code.size);
  vkd3d_shader_free_shader_code(&out_code);

  ParseD3d9ConstantTable(result.bytecode.data(), result.bytecode.size(), result.constants);
  result.ok = true;
  return result;
#else
  (void)source;
  (void)entry_point;
  (void)profile;
  (void)d3dx_flags;
  (void)defines;
  (void)source_name;
  result.messages = "vkd3d-shader not enabled in this build";
  return result;
#endif
}

bool ValidateD3d9BytecodeViaVkd3d(const uint8_t *bytecode, size_t bytecode_size, std::string *out_messages) {
#if defined(BAT_BRICKS_WITH_VKD3D_SHADER) && BAT_BRICKS_WITH_VKD3D_SHADER
  if (bytecode == nullptr || bytecode_size < 8u || (bytecode_size % 4u) != 0u) {
    if (out_messages) {
      *out_messages = "Invalid D3D9 bytecode buffer";
    }
    return false;
  }
  vkd3d_shader_compile_option options[1] = {
      {VKD3D_SHADER_COMPILE_OPTION_API_VERSION, VKD3D_SHADER_API_VERSION_2_2},
  };
  vkd3d_shader_compile_info info{};
  info.type = VKD3D_SHADER_STRUCTURE_TYPE_COMPILE_INFO;
  info.source.code = bytecode;
  info.source.size = bytecode_size;
  info.source_type = VKD3D_SHADER_SOURCE_D3D_BYTECODE;
  info.target_type = VKD3D_SHADER_TARGET_D3D_ASM;
  info.options = options;
  info.option_count = 1u;
  info.log_level = VKD3D_SHADER_LOG_ERROR;

  vkd3d_shader_code out_asm{};
  char *messages = nullptr;
  const int rc = vkd3d_shader_compile(&info, &out_asm, &messages);
  if (messages != nullptr) {
    if (out_messages) {
      *out_messages = messages;
    }
    vkd3d_shader_free_messages(messages);
  }
  if (out_asm.code != nullptr) {
    vkd3d_shader_free_shader_code(&out_asm);
  }
  return rc == VKD3D_OK;
#else
  (void)bytecode;
  (void)bytecode_size;
  if (out_messages) {
    *out_messages = "vkd3d-shader not enabled";
  }
  return false;
#endif
}

} // namespace batbricks::graphics
