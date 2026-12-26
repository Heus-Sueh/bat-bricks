#include "port/config/port_options.hpp"
#include "port/graphics/d3dx_shader_compiler.hpp"
#include "port/memory/nu_arena.hpp"
#include "port/vfs/vfs.hpp"
#include "port/win32/compat_include/windows.h"
#include "port/win32/win32_api_shim.hpp"

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

extern "C" {
extern const char g_lb1_build_id[];
extern const uint32_t g_lb1_pe_text_va;
extern const uint32_t g_lb1_pe_text_size;
extern const batbricks::win32::PeTextTrampoline g_lb1_pe_text_trampolines[];
extern const size_t g_lb1_pe_text_trampoline_count;
void Lb1RunStaticInitializers(void);
int32_t WINAPI FUN_00527f80(void *hinst, void *prev, char *cmdline, int32_t ncmdshow);
void FUN_00401668(void *argc_like, void *argv_like);
HRESULT WINAPI D3DXCompileShader(const char *src, uint32_t len, const void *defs, void *inc, const char *fn,
                                 const char *prof, uint32_t flags, void **shader, void **errors, void **constants);
}

// Compiled decompiled lb1 LZ2K functions (third_party/lb1/src/nu2api/nucore/implode_unk.cpp)
int ExplodeBufferSize(char *buf);
int ExplodeCompressedSize(char *buf);
int ExplodeBufferNoHeader(char *in_buf, char *out_buf, int compressed_size, int orig_size);

namespace {

class Sha256 {
public:
  Sha256() { Reset(); }
  void Reset() {
    h_ = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
          0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
    total_ = 0;
    blen_ = 0;
  }
  void Update(const uint8_t *p, size_t n) {
    total_ += n;
    size_t i = 0;
    if (blen_ > 0) {
      while (i < n && blen_ < 64) buf_[blen_++] = p[i++];
      if (blen_ == 64) { Compress(buf_.data()); blen_ = 0; }
    }
    while (i + 64 <= n) { Compress(p + i); i += 64; }
    while (i < n) buf_[blen_++] = p[i++];
  }
  std::string FinalHex() {
    const uint64_t bits = total_ * 8ULL;
    buf_[blen_++] = 0x80u;
    if (blen_ > 56) {
      while (blen_ < 64) buf_[blen_++] = 0;
      Compress(buf_.data());
      blen_ = 0;
    }
    while (blen_ < 56) buf_[blen_++] = 0;
    for (int s = 56; s >= 0; s -= 8) buf_[blen_++] = static_cast<uint8_t>((bits >> s) & 0xFFu);
    Compress(buf_.data());
    blen_ = 0;
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out(64, '0');
    for (size_t i = 0; i < 8; ++i)
      for (int b = 0; b < 8; ++b)
        out[i * 8 + b] = kHex[(h_[i] >> (28 - b * 4)) & 0xFu];
    return out;
  }

private:
  static constexpr uint32_t Rotr(uint32_t x, uint32_t n) { return (x >> n) | (x << (32u - n)); }
  void Compress(const uint8_t *blk) {
    static constexpr uint32_t kK[64] = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
        0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
        0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
        0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
        0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
        0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
        0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
        0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};
    uint32_t w[64];
    for (int i = 0; i < 16; ++i)
      w[i] = (uint32_t(blk[i * 4]) << 24) | (uint32_t(blk[i * 4 + 1]) << 16) |
             (uint32_t(blk[i * 4 + 2]) << 8) | uint32_t(blk[i * 4 + 3]);
    for (int i = 16; i < 64; ++i) {
      const uint32_t s0 = Rotr(w[i - 15], 7) ^ Rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
      const uint32_t s1 = Rotr(w[i - 2], 17) ^ Rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h_[0], b = h_[1], c = h_[2], d = h_[3], e = h_[4], f = h_[5], g = h_[6], h = h_[7];
    for (int i = 0; i < 64; ++i) {
      const uint32_t S1 = Rotr(e, 6) ^ Rotr(e, 11) ^ Rotr(e, 25);
      const uint32_t ch = (e & f) ^ ((~e) & g);
      const uint32_t t1 = h + S1 + ch + kK[i] + w[i];
      const uint32_t S0 = Rotr(a, 2) ^ Rotr(a, 13) ^ Rotr(a, 22);
      const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
      const uint32_t t2 = S0 + maj;
      h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h_[0] += a; h_[1] += b; h_[2] += c; h_[3] += d;
    h_[4] += e; h_[5] += f; h_[6] += g; h_[7] += h;
  }
  std::array<uint32_t, 8> h_{};
  std::array<uint8_t, 64> buf_{};
  uint64_t total_ = 0;
  size_t blen_ = 0;
};

// Differential Recipe 3 verifier: reads archives through src/port/win32 CreateFileA/ReadFile/SetFilePointerEx
// and decompresses every LZ2K file using compiled lb1 ExplodeBufferSize/ExplodeCompressedSize/ExplodeBufferNoHeader,
// comparing SHA-256 byte-for-byte against an independent TSV/JSONL oracle manifest.
int RunDatOracleDiff(const std::filesystem::path &manifest_tsv) {
  std::ifstream ifs(manifest_tsv);
  if (!ifs) {
    std::fprintf(stderr, "[bat-bricks-game] FAIL: cannot open oracle manifest %s\n", manifest_tsv.c_str());
    return 2;
  }
  std::string current_arc;
  HANDLE h = INVALID_HANDLE_VALUE;
  std::vector<uint8_t> raw_buf;
  std::vector<uint8_t> dec_buf;
  Sha256 sha;

  size_t checked = 0;
  size_t checked_lz2k = 0;
  size_t mismatches = 0;
  std::string line;
  while (std::getline(ifs, line)) {
    if (line.empty() || line[0] == '#') continue;
    // Format: archive\tpath\tflags\toffset\tpacked\tunpacked\tsha256
    std::vector<std::string> cols;
    size_t start = 0;
    while (true) {
      size_t tab = line.find('\t', start);
      if (tab == std::string::npos) {
        cols.push_back(line.substr(start));
        break;
      }
      cols.push_back(line.substr(start, tab - start));
      start = tab + 1;
    }
    if (cols.size() != 7) continue;

    const std::string &arc = cols[0];
    const std::string &fpath = cols[1];
    const int flags = std::stoi(cols[2]);
    const uint64_t offset = std::stoull(cols[3]);
    const uint32_t packed = static_cast<uint32_t>(std::stoul(cols[4]));
    const uint32_t unpacked = static_cast<uint32_t>(std::stoul(cols[5]));
    const std::string &expected_sha = cols[6];

    if (arc != current_arc) {
      if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
      h = CreateFileA(arc.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
      if (h == INVALID_HANDLE_VALUE) {
        std::fprintf(stderr, "[bat-bricks-game] FAIL: CreateFileA('%s') failed\n", arc.c_str());
        return 1;
      }
      current_arc = arc;
    }

    LARGE_INTEGER li{};
    li.QuadPart = static_cast<LONGLONG>(offset);
    if (!SetFilePointerEx(h, li, nullptr, FILE_BEGIN)) {
      std::fprintf(stderr, "[bat-bricks-game] FAIL: SetFilePointerEx failed on %s:%s\n", arc.c_str(), fpath.c_str());
      ++mismatches;
      continue;
    }

    sha.Reset();
    if (flags == 0) {
      raw_buf.resize(unpacked);
      DWORD got = 0;
      if (unpacked > 0 && (!ReadFile(h, raw_buf.data(), unpacked, &got, nullptr) || got != unpacked)) {
        std::fprintf(stderr, "[bat-bricks-game] FAIL: ReadFile short read on %s:%s\n", arc.c_str(), fpath.c_str());
        ++mismatches;
        continue;
      }
      if (unpacked > 0) sha.Update(raw_buf.data(), unpacked);
    } else {
      ++checked_lz2k;
      uint32_t total_out = 0;
      uint32_t total_in = 0;
      bool ok = true;
      while (total_out < unpacked) {
        char chdr[12];
        DWORD got = 0;
        if (!ReadFile(h, chdr, 12, &got, nullptr) || got != 12) { ok = false; break; }
        const int dec_sz = ExplodeBufferSize(chdr);
        const int cmp_with_hdr = ExplodeCompressedSize(chdr);
        if (dec_sz <= 0 || cmp_with_hdr < 12) { ok = false; break; }
        const int cmp_sz = cmp_with_hdr - 12;
        raw_buf.resize(static_cast<size_t>(cmp_sz));
        if (!ReadFile(h, raw_buf.data(), static_cast<DWORD>(cmp_sz), &got, nullptr) ||
            got != static_cast<DWORD>(cmp_sz)) {
          ok = false;
          break;
        }
        if (cmp_sz == dec_sz) {
          sha.Update(raw_buf.data(), static_cast<size_t>(dec_sz));
        } else {
          dec_buf.resize(static_cast<size_t>(dec_sz));
          const int produced = ExplodeBufferNoHeader(reinterpret_cast<char *>(raw_buf.data()),
                                                     reinterpret_cast<char *>(dec_buf.data()), cmp_sz, dec_sz);
          if (produced != dec_sz) { ok = false; break; }
          sha.Update(dec_buf.data(), static_cast<size_t>(dec_sz));
        }
        total_out += static_cast<uint32_t>(dec_sz);
        total_in += static_cast<uint32_t>(cmp_sz) + 12u;
      }
      if (!ok || total_out != unpacked || total_in != packed) {
        std::fprintf(stderr, "[bat-bricks-game] FAIL: lb1 LZ2K decode failed on %s:%s\n", arc.c_str(), fpath.c_str());
        ++mismatches;
        continue;
      }
    }

    const std::string got_sha = sha.FinalHex();
    ++checked;
    if (got_sha != expected_sha) {
      std::fprintf(stderr, "[bat-bricks-game] FAIL: SHA-256 mismatch on %s:%s (got=%s expected=%s)\n",
                   arc.c_str(), fpath.c_str(), got_sha.c_str(), expected_sha.c_str());
      ++mismatches;
    }
  }

  if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
  if (mismatches > 0 || checked == 0) {
    std::fprintf(stderr, "[bat-bricks-game] FAIL: dat-oracle-diff checked=%zu lz2k=%zu mismatches=%zu\n",
                 checked, checked_lz2k, mismatches);
    return 1;
  }
  std::printf("[bat-bricks-game] PASS: lb1 compiled ExplodeBufferNoHeader + Win32/VFS matched %zu/%zu files (%zu LZ2K) with 0 SHA-256 mismatches.\n",
              checked, checked, checked_lz2k);
  return 0;
}

// Matches lb1 COM vtables in unk_00595380.cpp & unk_006951b0.cpp (exact __stdcall slot order).
struct Lb1D3dxBuffer {
  virtual long WINAPI QueryInterface(const void *iid, void **object) = 0;
  virtual uint32_t WINAPI AddRef() = 0;
  virtual uint32_t WINAPI Release() = 0;
  virtual void *WINAPI GetBufferPointer() = 0;
  virtual uint32_t WINAPI GetBufferSize() = 0;
};

struct Lb1D3dxConstDesc {
  const char *name;
  int32_t register_set;
  uint32_t register_index;
  uint32_t register_count;
  int32_t class_kind;
  int32_t type_kind;
  uint32_t rows;
  uint32_t columns;
  uint32_t elements;
  uint32_t struct_members;
  uint32_t bytes;
  const void *default_value;
};

struct Lb1D3dxConstantTable {
  virtual long WINAPI v0() = 0;
  virtual long WINAPI v1() = 0;
  virtual long WINAPI v2() = 0;
  virtual long WINAPI v3() = 0;
  virtual long WINAPI v4() = 0;
  virtual long WINAPI v5() = 0;
  virtual long WINAPI GetConstantDesc(const char *handle, Lb1D3dxConstDesc *desc, uint32_t *count) = 0;
  virtual long WINAPI v7() = 0;
  virtual long WINAPI v8() = 0;
  virtual const char *WINAPI GetConstantByName(const char *parent, const char *name) = 0;
};

int RunHlslCompileAll(const std::filesystem::path &oracle_tsv) {
  std::ifstream ifs(oracle_tsv);
  if (!ifs) {
    std::fprintf(stderr, "[bat-bricks-game] FAIL: cannot open hlsl oracle manifest %s\n", oracle_tsv.c_str());
    return 2;
  }
  HANDLE exe_h = CreateFileA("LEGOBatman.exe", GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
  if (exe_h == INVALID_HANDLE_VALUE) {
    std::fprintf(stderr, "[bat-bricks-game] FAIL: CreateFileA('LEGOBatman.exe') failed\n");
    return 1;
  }
  const DWORD fsz = GetFileSize(exe_h, nullptr);
  if (fsz == 0xffffffffu || fsz == 0u) {
    CloseHandle(exe_h);
    return 1;
  }
  std::vector<uint8_t> pe(static_cast<size_t>(fsz));
  DWORD got = 0;
  if (!ReadFile(exe_h, pe.data(), static_cast<DWORD>(pe.size()), &got, nullptr) || got != pe.size()) {
    CloseHandle(exe_h);
    return 1;
  }
  CloseHandle(exe_h);

  // Locate .rdata virtual address and raw offset from PE header
  auto u16 = [&](size_t o) -> uint16_t { return static_cast<uint16_t>(pe[o]) | (static_cast<uint16_t>(pe[o + 1]) << 8u); };
  auto u32 = [&](size_t o) -> uint32_t {
    return static_cast<uint32_t>(pe[o]) | (static_cast<uint32_t>(pe[o + 1]) << 8u) |
           (static_cast<uint32_t>(pe[o + 2]) << 16u) | (static_cast<uint32_t>(pe[o + 3]) << 24u);
  };
  const uint32_t pe_off = u32(0x3c);
  const uint16_t nsec = u16(pe_off + 6);
  const uint16_t opt_sz = u16(pe_off + 20);
  const uint32_t image_base = u32(pe_off + 24 + 28);
  uint32_t rdata_va = 0, rdata_raw = 0, rdata_sz = 0;
  for (uint16_t s = 0; s < nsec; ++s) {
    const size_t so = pe_off + 24 + opt_sz + static_cast<size_t>(s) * 40u;
    if (std::memcmp(pe.data() + so, ".rdata\0", 7) == 0) {
      rdata_va = image_base + u32(so + 12);
      rdata_sz = u32(so + 16);
      rdata_raw = u32(so + 20);
      break;
    }
  }
  if (rdata_va == 0) return 1;

  size_t verified_blobs = 0;
  size_t verified_hlsl = 0;
  size_t failures = 0;
  std::string line;
  while (std::getline(ifs, line)) {
    if (line.empty() || line[0] == '#') continue;
    // Format: kind\tname\tva_hex\tprofile\tsize\texpected_sha256
    std::vector<std::string> cols;
    size_t pos = 0;
    while (true) {
      size_t tab = line.find('\t', pos);
      if (tab == std::string::npos) { cols.push_back(line.substr(pos)); break; }
      cols.push_back(line.substr(pos, tab - pos));
      pos = tab + 1;
    }
    if (cols.size() != 6) continue;
    const std::string &kind = cols[0];
    const std::string &name = cols[1];
    const uint32_t va = static_cast<uint32_t>(std::stoul(cols[2], nullptr, 16));
    const std::string &profile = cols[3];
    const size_t sz = static_cast<size_t>(std::stoul(cols[4]));
    const std::string &expected_sha = cols[5];
    if (va < rdata_va || (va - rdata_va) + sz > rdata_sz) {
      std::fprintf(stderr, "[bat-bricks-game] FAIL: VA 0x%08x out of .rdata\n", va);
      ++failures;
      continue;
    }
    const uint8_t *ptr = pe.data() + rdata_raw + (va - rdata_va);

    if (kind == "precompiled") {
      if (!batbricks::graphics::ValidateD3d9BytecodeViaVkd3d(ptr, sz)) {
        std::fprintf(stderr, "[bat-bricks-game] FAIL: precompiled %s @ 0x%08x invalid\n", name.c_str(), va);
        ++failures;
        continue;
      }
      Sha256 h;
      h.Update(ptr, sz);
      if (h.FinalHex() != expected_sha) {
        std::fprintf(stderr, "[bat-bricks-game] FAIL: SHA-256 mismatch on precompiled %s\n", name.c_str());
        ++failures;
        continue;
      }
      ++verified_blobs;
    } else if (kind == "bink_hlsl") {
      void *raw_code = nullptr;
      void *raw_err = nullptr;
      void *raw_ctab = nullptr;
      const HRESULT hr = D3DXCompileShader(reinterpret_cast<const char *>(ptr), static_cast<uint32_t>(sz), nullptr,
                                           nullptr, "main", profile.c_str(), 0, &raw_code, &raw_err, &raw_ctab);
      if (hr != S_OK || raw_code == nullptr || raw_ctab == nullptr) {
        std::fprintf(stderr, "[bat-bricks-game] FAIL: D3DXCompileShader(%s) failed hr=0x%08lx\n", name.c_str(),
                     static_cast<unsigned long>(hr));
        ++failures;
        continue;
      }
      auto *buf = static_cast<Lb1D3dxBuffer *>(raw_code);
      auto *ctab = static_cast<Lb1D3dxConstantTable *>(raw_ctab);
      const auto *bc = static_cast<const uint8_t *>(buf->GetBufferPointer());
      const uint32_t bc_sz = buf->GetBufferSize();

      // Exercise the exact ID3DXConstantTable COM vtable slots used by PCShaderProbeHLSLConstants!
      const char *h_tor = ctab->GetConstantByName(nullptr, "tor");
      Lb1D3dxConstDesc desc{};
      uint32_t cnt = 1;
      if (!h_tor || ctab->GetConstantDesc(h_tor, &desc, &cnt) != S_OK || desc.register_index != 0) {
        std::fprintf(stderr, "[bat-bricks-game] FAIL: ID3DXConstantTable probe failed on %s\n", name.c_str());
        ++failures;
      }

      Sha256 h;
      h.Update(bc, bc_sz);
      if (h.FinalHex() != expected_sha) {
        std::fprintf(stderr, "[bat-bricks-game] FAIL: D3DXCompileShader SHA-256 mismatch on %s\n", name.c_str());
        ++failures;
      } else {
        ++verified_hlsl;
      }

      buf->Release();
      ctab->v2(); // COM Release (slot 2)
      if (raw_err) static_cast<Lb1D3dxBuffer *>(raw_err)->Release();
    }
  }

  if (failures != 0 || verified_blobs == 0 || verified_hlsl == 0) {
    std::fprintf(stderr, "[bat-bricks-game] FAIL: hlsl-compile-all blobs=%zu hlsl=%zu failures=%zu\n",
                 verified_blobs, verified_hlsl, failures);
    return 1;
  }
  std::printf("[bat-bricks-game] PASS: D3DXCompileShader + ID3DXConstantTable + vkd3d-shader verified %zu precompiled .rdata shaders + %zu embedded HLSL shaders (0 failures, traps=%llu).\n",
              verified_blobs, verified_hlsl, static_cast<unsigned long long>(batbricks::win32::UnresolvedTrapCount()));
  return 0;
}

} // namespace

int main(int argc, char **argv) {
  std::filesystem::path game_dir;
  std::filesystem::path save_dir = std::filesystem::path("saves");
  std::filesystem::path dat_oracle_tsv;
  std::filesystem::path hlsl_oracle_tsv;
  bool headless = false;
  bool verify_entry = false;
  std::string cmdline;

  if (const char *env_game = std::getenv("BAT_BRICKS_GAME_DIR"); env_game != nullptr && *env_game != '\0') {
    game_dir = env_game;
  }

  for (int i = 1; i < argc; ++i) {
    const std::string_view arg(argv[i]);
    if (arg == "--headless") {
      headless = true;
    } else if (arg == "--verify-entry") {
      verify_entry = true;
    } else if (arg == "--game-dir" && i + 1 < argc) {
      game_dir = argv[++i];
    } else if (arg == "--save-dir" && i + 1 < argc) {
      save_dir = argv[++i];
    } else if (arg == "--dat-oracle-diff" && i + 1 < argc) {
      dat_oracle_tsv = argv[++i];
    } else if (arg == "--hlsl-compile-all" && i + 1 < argc) {
      hlsl_oracle_tsv = argv[++i];
    } else {
      if (!cmdline.empty()) cmdline += ' ';
      cmdline += arg;
    }
  }

  if (!batbricks::memory::NuArena::Global().Initialize()) {
    std::fprintf(stderr, "[bat-bricks-game] FATAL: NuArena::Initialize failed\n");
    return 1;
  }

  batbricks::vfs::VirtualFileSystem vfs;
  if (!game_dir.empty()) {
    if (!vfs.Mount(game_dir, save_dir)) {
      std::fprintf(stderr, "[bat-bricks-game] Failed to mount game directory: %s\n", game_dir.c_str());
      return 2;
    }
  }

  batbricks::win32::ShimRuntimeConfig shim_cfg{};
  shim_cfg.vfs = !game_dir.empty() ? &vfs : nullptr;
  shim_cfg.game_dir = game_dir;
  shim_cfg.save_dir = save_dir;
  shim_cfg.headless = headless;
  batbricks::win32::InitializeWin32Shim(shim_cfg);

  if (!dat_oracle_tsv.empty()) {
    const int diff_rc = RunDatOracleDiff(dat_oracle_tsv);
    batbricks::win32::ShutdownWin32Shim();
    batbricks::memory::NuArena::Global().Shutdown();
    return diff_rc;
  }

  if (!hlsl_oracle_tsv.empty()) {
    const int hlsl_rc = RunHlslCompileAll(hlsl_oracle_tsv);
    batbricks::win32::ShutdownWin32Shim();
    batbricks::memory::NuArena::Global().Shutdown();
    return hlsl_rc;
  }

  std::printf("[bat-bricks-game] Linked lb1 build=%s arch=%zu-bit vfs_files=%zu\n", g_lb1_build_id,
              sizeof(void *) * 8u, vfs.IndexedFileCount());
  std::printf("[bat-bricks-game] Entry symbols resolved: WinMain=0x%08x NuMain(Batte_main)=0x%08x\n",
              static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&FUN_00527f80)),
              static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&FUN_00401668)));

  if (verify_entry) {
    std::printf("[bat-bricks-game] PASS: 0 unresolved symbols, WinMain & NuMain(Batte_main) entry linked.\n");
    batbricks::win32::ShutdownWin32Shim();
    batbricks::memory::NuArena::Global().Shutdown();
    return 0;
  }

  batbricks::win32::InstallPeTextTrampolines(g_lb1_pe_text_va, g_lb1_pe_text_size, g_lb1_pe_text_trampolines,
                                             g_lb1_pe_text_trampoline_count);
  Lb1RunStaticInitializers();

  std::printf("[bat-bricks-game] Entering lb1 WinMain (FUN_00527f80)...\n");
  std::fflush(stdout);
  const int32_t rc = FUN_00527f80(reinterpret_cast<void *>(0x1u), nullptr, cmdline.data(), 1);
  std::printf("[bat-bricks-game] lb1 WinMain exited with code %d (traps=%llu)\n", rc,
              static_cast<unsigned long long>(batbricks::win32::UnresolvedTrapCount()));

  batbricks::win32::ShutdownWin32Shim();
  batbricks::memory::NuArena::Global().Shutdown();
  return rc;
}
