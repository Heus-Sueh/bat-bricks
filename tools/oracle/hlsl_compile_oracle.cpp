#include "port/graphics/d3dx_shader_compiler.hpp"

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {

uint16_t ReadU16(const std::vector<uint8_t> &b, size_t off) {
  return static_cast<uint16_t>(b[off]) | (static_cast<uint16_t>(b[off + 1]) << 8u);
}
uint32_t ReadU32(const std::vector<uint8_t> &b, size_t off) {
  return static_cast<uint32_t>(b[off]) | (static_cast<uint32_t>(b[off + 1]) << 8u) |
         (static_cast<uint32_t>(b[off + 2]) << 16u) | (static_cast<uint32_t>(b[off + 3]) << 24u);
}

struct Sha256 {
  uint32_t s[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                   0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
  uint64_t total = 0;
  uint8_t buf[64]{};
  size_t len = 0;

  static uint32_t Rotr(uint32_t x, uint32_t n) { return (x >> n) | (x << (32u - n)); }

  void Block(const uint8_t *b) {
    static constexpr uint32_t k[64] = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
        0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
        0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
        0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
        0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
        0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
        0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
        0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
      w[i] = (uint32_t(b[i * 4]) << 24) | (uint32_t(b[i * 4 + 1]) << 16) |
             (uint32_t(b[i * 4 + 2]) << 8) | uint32_t(b[i * 4 + 3]);
    }
    for (int i = 16; i < 64; ++i) {
      uint32_t s0 = Rotr(w[i - 15], 7) ^ Rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
      uint32_t s1 = Rotr(w[i - 2], 17) ^ Rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = s[0], bb = s[1], c = s[2], d = s[3], e = s[4], f = s[5], g = s[6], h = s[7];
    for (int i = 0; i < 64; ++i) {
      uint32_t s1 = Rotr(e, 6) ^ Rotr(e, 11) ^ Rotr(e, 25);
      uint32_t ch = (e & f) ^ ((~e) & g);
      uint32_t t1 = h + s1 + ch + k[i] + w[i];
      uint32_t s0 = Rotr(a, 2) ^ Rotr(a, 13) ^ Rotr(a, 22);
      uint32_t maj = (a & bb) ^ (a & c) ^ (bb & c);
      uint32_t t2 = s0 + maj;
      h = g; g = f; f = e; e = d + t1;
      d = c; c = bb; bb = a; a = t1 + t2;
    }
    s[0] += a; s[1] += bb; s[2] += c; s[3] += d;
    s[4] += e; s[5] += f; s[6] += g; s[7] += h;
  }

  void Update(const uint8_t *p, size_t n) {
    total += n;
    while (n > 0) {
      size_t take = std::min(n, 64u - len);
      std::memcpy(buf + len, p, take);
      len += take; p += take; n -= take;
      if (len == 64u) { Block(buf); len = 0; }
    }
  }

  std::string FinalHex() {
    uint64_t bits = total * 8u;
    uint8_t pad = 0x80;
    Update(&pad, 1);
    uint8_t zero = 0;
    while (len != 56u) Update(&zero, 1);
    uint8_t be[8];
    for (int i = 0; i < 8; ++i) be[7 - i] = static_cast<uint8_t>((bits >> (i * 8)) & 0xffu);
    Update(be, 8);
    char out[65];
    for (int i = 0; i < 8; ++i) std::snprintf(out + i * 8, 9, "%08x", s[i]);
    return std::string(out, 64);
  }
};

std::string HashBytes(const uint8_t *p, size_t n) {
  Sha256 h;
  h.Update(p, n);
  return h.FinalHex();
}

struct PeSection {
  std::string name;
  uint32_t va = 0;
  uint32_t vsz = 0;
  uint32_t raw = 0;
  uint32_t rsz = 0;
};

struct PrecompiledBlob {
  uint32_t va = 0;
  std::string profile;
  size_t bytes = 0;
  size_t ctab_constants = 0;
  std::string sha256;
};

struct CompiledHlslEntry {
  std::string name;
  uint32_t va = 0;
  std::string profile;
  size_t source_bytes = 0;
  size_t bytecode_bytes = 0;
  size_t ctab_constants = 0;
  std::string bytecode_sha256;
};

} // namespace

int main(int argc, char **argv) {
  std::filesystem::path exe_path;
  std::filesystem::path out_json;
  for (int i = 1; i < argc; ++i) {
    std::string_view a(argv[i]);
    if (a == "--exe" && i + 1 < argc) {
      exe_path = argv[++i];
    } else if (a == "--out" && i + 1 < argc) {
      out_json = argv[++i];
    }
  }
  if (exe_path.empty()) {
    std::cerr << "Usage: bat_bricks_hlsl_oracle --exe <LEGOBatman.exe> [--out <hlsl_compile.oracle.json>]\n";
    return 2;
  }

  std::ifstream in(exe_path, std::ios::binary | std::ios::ate);
  if (!in.is_open()) {
    std::cerr << "FAIL: cannot open " << exe_path << "\n";
    return 1;
  }
  const auto fsize = static_cast<size_t>(in.tellg());
  in.seekg(0);
  std::vector<uint8_t> pe(fsize);
  in.read(reinterpret_cast<char *>(pe.data()), static_cast<std::streamsize>(fsize));

  if (fsize < 0x100 || pe[0] != 'M' || pe[1] != 'Z') {
    std::cerr << "FAIL: not a valid PE binary\n";
    return 1;
  }
  const uint32_t pe_off = ReadU32(pe, 0x3c);
  const uint16_t nsec = ReadU16(pe, pe_off + 6);
  const uint16_t opt_sz = ReadU16(pe, pe_off + 20);
  const uint32_t image_base = ReadU32(pe, pe_off + 24 + 28);
  size_t sec_off = pe_off + 24 + opt_sz;

  std::vector<PeSection> sections;
  const PeSection *rdata = nullptr;
  const PeSection *data_sec = nullptr;
  for (uint16_t i = 0; i < nsec; ++i) {
    PeSection s;
    char nb[9]{};
    std::memcpy(nb, pe.data() + sec_off, 8);
    s.name = nb;
    s.vsz = ReadU32(pe, sec_off + 8);
    s.va = image_base + ReadU32(pe, sec_off + 12);
    s.rsz = ReadU32(pe, sec_off + 16);
    s.raw = ReadU32(pe, sec_off + 20);
    sections.push_back(s);
    sec_off += 40;
  }
  for (const auto &s : sections) {
    if (s.name == ".rdata") rdata = &s;
    if (s.name == ".data") data_sec = &s;
  }
  if (!rdata || !data_sec) {
    std::cerr << "FAIL: missing .rdata or .data section\n";
    return 1;
  }

  // 1. Validate 100% of precompiled D3D9 shader bytecode blobs in .rdata
  std::vector<PrecompiledBlob> blobs;
  size_t failures = 0;
  size_t i = rdata->raw;
  const size_t rdata_end = std::min(fsize, static_cast<size_t>(rdata->raw) + rdata->rsz);
  while (i + 16 <= rdata_end) {
    const uint32_t tok = ReadU32(pe, i);
    const bool is_vs = (tok == 0xfffe0101u || tok == 0xfffe0200u || tok == 0xfffe0201u || tok == 0xfffe0300u);
    const bool is_ps = (tok == 0xffff0101u || tok == 0xffff0104u || tok == 0xffff0200u || tok == 0xffff0201u || tok == 0xffff0300u);
    if (is_vs || is_ps) {
      size_t j = i + 4;
      bool valid_end = false;
      while (j + 4 <= std::min(i + 65536u, rdata_end)) {
        const uint32_t w = ReadU32(pe, j);
        if (w == 0x0000ffffu) {
          valid_end = true;
          j += 4;
          break;
        }
        if ((w & 0xffffu) == 0xfffeu) {
          j += 4 + static_cast<size_t>((w >> 16u) & 0x7fffu) * 4u;
        } else {
          j += 4;
        }
      }
      if (valid_end && (j - i) >= 16u) {
        const size_t bsz = j - i;
        std::string msg;
        const bool ok = batbricks::graphics::ValidateD3d9BytecodeViaVkd3d(pe.data() + i, bsz, &msg);
        std::vector<batbricks::graphics::HlslConstantDesc> ctab;
        const bool ctab_ok = batbricks::graphics::ParseD3d9ConstantTable(pe.data() + i, bsz, ctab);
        const uint32_t va = rdata->va + static_cast<uint32_t>(i - rdata->raw);
        char prof[16];
        std::snprintf(prof, sizeof(prof), "%s_%u_%u", is_vs ? "vs" : "ps", (tok >> 8u) & 0xffu, tok & 0xffu);
        if (!ok || !ctab_ok) {
          std::cerr << "FAIL: precompiled .rdata shader at 0x" << std::hex << va << std::dec
                    << " (" << prof << "): " << msg << "\n";
          ++failures;
        } else {
          blobs.push_back({va, prof, bsz, ctab.size(), HashBytes(pe.data() + i, bsz)});
        }
        i = j;
        continue;
      }
    }
    i += 4;
  }

  // 2. Extract and compile 100% of embedded Bink HLSL pixel shaders in .rdata
  std::vector<CompiledHlslEntry> compiled;
  std::string_view rdata_view(reinterpret_cast<const char *>(pe.data() + rdata->raw), rdata_end - rdata->raw);
  const std::string_view bink_sig = " sampler tex0   : register( s0 );";
  size_t search_pos = 0;
  int bink_idx = 0;
  while ((search_pos = rdata_view.find(bink_sig, search_pos)) != std::string_view::npos) {
    const size_t nul = rdata_view.find('\0', search_pos);
    const size_t len = (nul == std::string_view::npos) ? (rdata_view.size() - search_pos) : (nul - search_pos);
    const std::string_view src = rdata_view.substr(search_pos, len);
    const uint32_t va = rdata->va + static_cast<uint32_t>(search_pos);
    const std::string name = (bink_idx == 0) ? "g_binkPixelShader" : "g_binkPixelShaderAlpha";
    auto res = batbricks::graphics::CompileHlslToD3d9Bytecode(src, "main", "ps_2_0", 0, {}, name);
    if (!res.ok || !batbricks::graphics::ValidateD3d9BytecodeViaVkd3d(res.bytecode.data(), res.bytecode.size())) {
      std::cerr << "FAIL: embedded HLSL " << name << " at 0x" << std::hex << va << std::dec
                << ": " << res.messages << "\n";
      ++failures;
    } else {
      compiled.push_back({name, va, "ps_2_0", src.size(), res.bytecode.size(), res.constants.size(),
                          HashBytes(res.bytecode.data(), res.bytecode.size())});
    }
    ++bink_idx;
    search_pos += len + 1;
  }

  // 3. Locate the 198,795-byte embedded HLSL uber-shader template in .data
  const size_t data_end = std::min(fsize, static_cast<size_t>(data_sec->raw) + data_sec->rsz);
  std::string_view data_view(reinterpret_cast<const char *>(pe.data() + data_sec->raw), data_end - data_sec->raw);
  const std::string_view uber_sig = "#if defined(_SHADERBUILDER_DEBUG)";
  const size_t uber_off = data_view.find(uber_sig);
  uint32_t uber_va = 0;
  size_t uber_len = 0;
  std::string uber_sha256;
  if (uber_off == std::string_view::npos) {
    std::cerr << "FAIL: embedded HLSL uber-shader template not found in .data\n";
    ++failures;
  } else {
    uber_va = data_sec->va + static_cast<uint32_t>(uber_off);
    uber_len = 0x3088bu;
    if (uber_off + uber_len > data_view.size()) {
      uber_len = data_view.size() - uber_off;
    }
    uber_sha256 = HashBytes(pe.data() + data_sec->raw + uber_off, uber_len);
  }

  if (blobs.size() < 120 || compiled.size() != 2) {
    std::cerr << "FAIL: unexpected embedded shader counts (precompiled=" << blobs.size()
              << ", bink_hlsl=" << compiled.size() << ")\n";
    ++failures;
  }

  if (!out_json.empty()) {
    std::filesystem::create_directories(out_json.parent_path());
    std::ofstream out(out_json, std::ios::trunc);
    out << "{\n";
    out << "  \"compiler\": \"" << batbricks::graphics::GetShaderCompilerVersion() << "\",\n";
    out << "  \"precompiled_rdata_count\": " << blobs.size() << ",\n";
    out << "  \"embedded_bink_hlsl_count\": " << compiled.size() << ",\n";
    out << "  \"uber_template\": {\"va\": \"0x" << std::hex << uber_va << std::dec
        << "\", \"bytes\": " << uber_len << ", \"sha256\": \"" << uber_sha256 << "\"},\n";
    out << "  \"failures\": " << failures << ",\n";
    out << "  \"embedded_hlsl\": [\n";
    for (size_t k = 0; k < compiled.size(); ++k) {
      const auto &c = compiled[k];
      out << "    {\"name\": \"" << c.name << "\", \"va\": \"0x" << std::hex << c.va << std::dec
          << "\", \"profile\": \"" << c.profile << "\", \"source_bytes\": " << c.source_bytes
          << ", \"bytecode_bytes\": " << c.bytecode_bytes << ", \"ctab_constants\": " << c.ctab_constants
          << ", \"sha256\": \"" << c.bytecode_sha256 << "\"}" << (k + 1 < compiled.size() ? "," : "") << "\n";
    }
    out << "  ],\n";
    out << "  \"precompiled_blobs\": [\n";
    for (size_t k = 0; k < blobs.size(); ++k) {
      const auto &b = blobs[k];
      out << "    {\"va\": \"0x" << std::hex << b.va << std::dec << "\", \"profile\": \"" << b.profile
          << "\", \"bytes\": " << b.bytes << ", \"ctab_constants\": " << b.ctab_constants
          << ", \"sha256\": \"" << b.sha256 << "\"}" << (k + 1 < blobs.size() ? "," : "") << "\n";
    }
    out << "  ]\n";
    out << "}\n";
  }

  if (failures != 0) {
    std::cerr << "FAIL: bat_bricks_hlsl_oracle reported " << failures << " failure(s)\n";
    return 1;
  }

  std::cout << "PASS: bat_bricks_hlsl_oracle (" << batbricks::graphics::GetShaderCompilerVersion()
            << ", precompiled_rdata=" << blobs.size() << "/" << blobs.size()
            << ", bink_hlsl=" << compiled.size() << "/" << compiled.size()
            << ", uber_template=" << uber_len << " bytes @ 0x" << std::hex << uber_va << std::dec
            << ", failures=0)\n";
  return 0;
}
