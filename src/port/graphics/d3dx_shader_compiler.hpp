#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace batbricks::graphics {

/// Parsed D3D9 CTAB constant descriptor matching Microsoft D3DXCONSTANT_DESC layout.
struct HlslConstantDesc {
  std::string name;
  int32_t register_set = 0;   // D3DXRS_BOOL=0, INT4=1, FLOAT4=2, SAMPLER=3
  uint32_t register_index = 0;
  uint32_t register_count = 0;
  int32_t class_kind = 0;     // D3DXPC_SCALAR=0, VECTOR=1, MATRIX_ROWS=2, MATRIX_COLUMNS=3, OBJECT=4, STRUCT=5
  int32_t type_kind = 0;      // D3DXPT_VOID=0..FLOAT=3..SAMPLER=10..14
  uint32_t rows = 0;
  uint32_t columns = 0;
  uint32_t elements = 1;
  uint32_t struct_members = 0;
  uint32_t bytes = 0;
  std::vector<uint8_t> default_value;
};

struct HlslDefine {
  std::string name;
  std::string value;
};

struct HlslCompileResult {
  bool ok = false;
  std::vector<uint8_t> bytecode;
  std::vector<HlslConstantDesc> constants;
  std::string messages;
};

/// Returns the linked vkd3d-shader version string, or "unavailable" if built without vkd3d-shader.
std::string_view GetShaderCompilerVersion();

/// Compiles HLSL SM1-3 source (`vs_1_1`..`vs_3_0`, `ps_1_1`..`ps_3_0`) into D3D9 shader bytecode
/// with embedded CTAB reflection metadata using vendored `vkd3d-shader`.
HlslCompileResult CompileHlslToD3d9Bytecode(std::string_view source,
                                            std::string_view entry_point,
                                            std::string_view profile,
                                            uint32_t d3dx_flags = 0,
                                            const std::vector<HlslDefine> &defines = {},
                                            std::string_view source_name = "shader.hlsl");

/// Parses the D3D9 `CTAB` comment block from any D3D9 SM1-3 shader bytecode blob (compiled or precompiled).
bool ParseD3d9ConstantTable(const uint8_t *bytecode, size_t bytecode_size,
                            std::vector<HlslConstantDesc> &out_constants);

/// Validates a D3D9 SM1-3 shader bytecode blob by translating it to SPIR-V via `vkd3d-shader`
/// (verifies structural integrity of precompiled `.rdata` shader blobs and compiled outputs).
bool ValidateD3d9BytecodeViaVkd3d(const uint8_t *bytecode, size_t bytecode_size, std::string *out_messages = nullptr);

} // namespace batbricks::graphics
