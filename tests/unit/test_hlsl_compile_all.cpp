#include "port/graphics/d3dx_shader_compiler.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>

namespace {

// Exact Bink YUV->RGB pixel shader pair from LEGO Batman (2008) (.rdata 0x00868740 & 0x00868b60).
constexpr const char kBinkPs[] =
    " sampler tex0   : register( s0 );       "
    "sampler tex1   : register( s1 );       "
    "sampler tex2   : register( s2 );       "
    "float4  tor    : register( c0 );       "
    "float4  tog    : register( c1 );       "
    "float4  tob    : register( c2 );       "
    "float4  consts : register( c3 );       "
    "struct VS_OUT { float2 T0: TEXCOORD0; };"
    "float4 main( VS_OUT In ) : COLOR {     "
    "  float4 c; float4 p;                  "
    "  c.x = tex2D( tex0, In.T0 ).x;        "
    "  c.y = tex2D( tex1, In.T0 ).x;        "
    "  c.z = tex2D( tex2, In.T0 ).x;        "
    "  c.w = consts.x;                      "
    "  p.x = dot( tor, c );                 "
    "  p.y = dot( tog, c );                 "
    "  p.z = dot( tob, c );                 "
    "  p.w = consts.w;                      "
    "  return p;                            "
    "}                                      ";

constexpr const char kBinkPsAlpha[] =
    " sampler tex0   : register( s0 );       "
    "sampler tex1   : register( s1 );       "
    "sampler tex2   : register( s2 );       "
    "sampler tex3   : register( s3 );       "
    "float4  tor    : register( c0 );       "
    "float4  tog    : register( c1 );       "
    "float4  tob    : register( c2 );       "
    "float4  consts : register( c3 );       "
    "struct VS_OUT { float2 T0: TEXCOORD0; };"
    "float4 main( VS_OUT In ) : COLOR {     "
    "  float4 c; float4 p;                  "
    "  c.x = tex2D( tex0, In.T0 ).x;        "
    "  c.y = tex2D( tex1, In.T0 ).x;        "
    "  c.z = tex2D( tex2, In.T0 ).x;        "
    "  c.w = consts.x;                      "
    "  p.w = tex2D( tex3, In.T0 ).x;        "
    "  p.x = dot( tor, c );                 "
    "  p.y = dot( tog, c );                 "
    "  p.z = dot( tob, c );                 "
    "  p.w *= consts.w;                     "
    "  return p;                            "
    "}                                      ";

constexpr const char kNuVs[] = R"(
float4x4 worldViewProj;
float4 diffuseColour;
struct VertexInput {
  float4 pos : POSITION;
  float2 uv0 : TEXCOORD0;
};
struct VertexOutput {
  float4 pos : POSITION;
  float2 uv0 : TEXCOORD0;
  float4 col : COLOR0;
};
VertexOutput vertexProgram(VertexInput vin) {
  VertexOutput vout;
  vout.pos = mul(vin.pos, worldViewProj);
  vout.uv0 = vin.uv0;
  vout.col = diffuseColour;
  return vout;
}
)";

constexpr const char kNuPs[] = R"(
sampler2D diffuseSampler;
float4 ambientColour;
struct VertexOutput {
  float2 uv0 : TEXCOORD0;
  float4 col : COLOR0;
};
float4 fragmentProgram(VertexOutput vout) : COLOR0 {
  float4 t = tex2D(diffuseSampler, vout.uv0);
  return t * vout.col + ambientColour;
}
)";

const batbricks::graphics::HlslConstantDesc *FindConst(
    const std::vector<batbricks::graphics::HlslConstantDesc> &list, std::string_view name) {
  for (const auto &c : list) {
    if (c.name == name) {
      return &c;
    }
  }
  return nullptr;
}

} // namespace

int main() {
  using namespace batbricks::graphics;

  const auto ver = GetShaderCompilerVersion();
  assert(ver.find("vkd3d-shader") != std::string_view::npos);

  // 1. Bink shaders (also verify trailing-NUL sizeof() handling!)
  {
    auto r0 = CompileHlslToD3d9Bytecode(std::string_view(kBinkPs, sizeof(kBinkPs)), "main", "ps_2_0");
    assert(r0.ok);
    assert(r0.bytecode.size() >= 16u);
    assert(ValidateD3d9BytecodeViaVkd3d(r0.bytecode.data(), r0.bytecode.size()));
    const auto *tor = FindConst(r0.constants, "tor");
    const auto *consts = FindConst(r0.constants, "consts");
    const auto *tex2 = FindConst(r0.constants, "tex2");
    assert(tor && tor->register_set == 2 && tor->register_index == 0);
    assert(consts && consts->register_set == 2 && consts->register_index == 3);
    assert(tex2 && tex2->register_set == 3 && tex2->register_index == 2);

    auto r1 = CompileHlslToD3d9Bytecode(std::string_view(kBinkPsAlpha, sizeof(kBinkPsAlpha)), "main", "ps_2_0");
    assert(r1.ok);
    assert(ValidateD3d9BytecodeViaVkd3d(r1.bytecode.data(), r1.bytecode.size()));
    const auto *tex3 = FindConst(r1.constants, "tex3");
    assert(tex3 && tex3->register_set == 3 && tex3->register_index == 3);
  }

  // 2. All 4 SM profiles used by PCShaderObjectInitHLSLPc (vs_1_1..vs_3_0, ps_2_0..ps_3_0)
  const char *vs_profiles[] = {"vs_1_1", "vs_2_0", "vs_2_a", "vs_3_0"};
  for (const char *prof : vs_profiles) {
    auto r = CompileHlslToD3d9Bytecode(kNuVs, "vertexProgram", prof, 0x200u);
    assert(r.ok);
    assert(ValidateD3d9BytecodeViaVkd3d(r.bytecode.data(), r.bytecode.size()));
    const auto *mvp = FindConst(r.constants, "worldViewProj");
    assert(mvp != nullptr && mvp->register_count == 4u);
  }

  const char *ps_profiles[] = {"ps_2_0", "ps_2_a", "ps_3_0"};
  for (const char *prof : ps_profiles) {
    auto r = CompileHlslToD3d9Bytecode(kNuPs, "fragmentProgram", prof, 0x200u);
    assert(r.ok);
    assert(ValidateD3d9BytecodeViaVkd3d(r.bytecode.data(), r.bytecode.size()));
    const auto *samp = FindConst(r.constants, "diffuseSampler");
    assert(samp != nullptr && samp->register_set == 3);
  }

  // 3. Legacy D3D9 uber-shader constructs (half* types + global FX string metadata)
  {
    constexpr const char kLegacyUberPs[] = R"(
string shader_category = "Material";
string shader_name = "UberLegacy";
sampler2D diffuseSampler;
half4 tintColour;
half3 rimDir;
struct VertexOutput {
  half2 uv0 : TEXCOORD0;
  half3 normal : TEXCOORD1;
};
half4 fragmentProgram(VertexOutput vout) : COLOR0 {
  half4 t = tex2D(diffuseSampler, vout.uv0);
  half rim = saturate(dot(normalize(vout.normal), rimDir));
  return t * tintColour + half4(rim, rim, rim, 0.0h);
}
)";
    auto r = CompileHlslToD3d9Bytecode(kLegacyUberPs, "fragmentProgram", "ps_3_0", 0x200u);
    assert(r.ok);
    assert(ValidateD3d9BytecodeViaVkd3d(r.bytecode.data(), r.bytecode.size()));
    const auto *tint = FindConst(r.constants, "tintColour");
    const auto *rim = FindConst(r.constants, "rimDir");
    const auto *samp = FindConst(r.constants, "diffuseSampler");
    assert(tint != nullptr && rim != nullptr && samp != nullptr);
  }

  // 4. Negative control: syntax error MUST fail cleanly
  {
    auto bad = CompileHlslToD3d9Bytecode("float4 main() : COLOR0 { return undeclared_var; }", "main", "ps_2_0");
    assert(!bad.ok);
    assert(bad.bytecode.empty());
  }

  std::printf("PASS: test_hlsl_compile_all (%.*s, 10/10 SM1-3 + legacy half/FX shaders + CTAB reflection + negative control)\n",
              static_cast<int>(ver.size()), ver.data());
  return 0;
}
