// Clean-room independent Recipe 3 .DAT / .gsc / .an3 archive integrity oracle for bat-bricks.
// Parses TT Games MkDat V3.26 archives, walks NUDFNODE directory trees, decompresses 100% of
// raw (flags=0) and LZ2K chunked (flags=2) files, validates exact byte counts and container
// headers, and emits a SHA-256 oracle ledger for differential parity against compiled lb1 code.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

// --- FIPS 180-4 SHA-256 (self-verified against NIST "abc" vector) ---
class Sha256 {
public:
  Sha256() { Reset(); }

  void Reset() {
    h_ = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
          0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
    total_bytes_ = 0;
    buf_len_ = 0;
  }

  void Update(const uint8_t *data, size_t len) {
    total_bytes_ += len;
    size_t i = 0;
    if (buf_len_ > 0) {
      while (i < len && buf_len_ < 64) {
        buf_[buf_len_++] = data[i++];
      }
      if (buf_len_ == 64) {
        Compress(buf_.data());
        buf_len_ = 0;
      }
    }
    while (i + 64 <= len) {
      Compress(data + i);
      i += 64;
    }
    while (i < len) {
      buf_[buf_len_++] = data[i++];
    }
  }

  std::string FinalHex() {
    const uint64_t total_bits = total_bytes_ * 8ULL;
    buf_[buf_len_++] = 0x80u;
    if (buf_len_ > 56) {
      while (buf_len_ < 64) buf_[buf_len_++] = 0;
      Compress(buf_.data());
      buf_len_ = 0;
    }
    while (buf_len_ < 56) buf_[buf_len_++] = 0;
    for (int shift = 56; shift >= 0; shift -= 8) {
      buf_[buf_len_++] = static_cast<uint8_t>((total_bits >> shift) & 0xFFu);
    }
    Compress(buf_.data());
    buf_len_ = 0;

    static constexpr char kHex[] = "0123456789abcdef";
    std::string out(64, '0');
    for (size_t i = 0; i < 8; ++i) {
      for (int b = 0; b < 8; ++b) {
        out[i * 8 + b] = kHex[(h_[i] >> (28 - b * 4)) & 0xFu];
      }
    }
    return out;
  }

  static bool SelfTest() {
    Sha256 s;
    const uint8_t msg[] = {'a', 'b', 'c'};
    s.Update(msg, 3);
    return s.FinalHex() == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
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
    for (int i = 0; i < 16; ++i) {
      w[i] = (static_cast<uint32_t>(blk[i * 4]) << 24) | (static_cast<uint32_t>(blk[i * 4 + 1]) << 16) |
             (static_cast<uint32_t>(blk[i * 4 + 2]) << 8) | static_cast<uint32_t>(blk[i * 4 + 3]);
    }
    for (int i = 16; i < 64; ++i) {
      const uint32_t s0 = Rotr(w[i - 15], 7) ^ Rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
      const uint32_t s1 = Rotr(w[i - 2], 17) ^ Rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    uint32_t a = h_[0], b = h_[1], c = h_[2], d = h_[3];
    uint32_t e = h_[4], f = h_[5], g = h_[6], h = h_[7];
    for (int i = 0; i < 64; ++i) {
      const uint32_t S1 = Rotr(e, 6) ^ Rotr(e, 11) ^ Rotr(e, 25);
      const uint32_t ch = (e & f) ^ ((~e) & g);
      const uint32_t t1 = h + S1 + ch + kK[i] + w[i];
      const uint32_t S0 = Rotr(a, 2) ^ Rotr(a, 13) ^ Rotr(a, 22);
      const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
      const uint32_t t2 = S0 + maj;
      h = g;
      g = f;
      f = e;
      e = d + t1;
      d = c;
      c = b;
      b = a;
      a = t1 + t2;
    }
    h_[0] += a;
    h_[1] += b;
    h_[2] += c;
    h_[3] += d;
    h_[4] += e;
    h_[5] += f;
    h_[6] += g;
    h_[7] += h;
  }

  std::array<uint32_t, 8> h_{};
  std::array<uint8_t, 64> buf_{};
  uint64_t total_bytes_ = 0;
  size_t buf_len_ = 0;
};

// --- Clean-room Okumura ar002 / LZ2K Decompressor ---
class Lz2kDecoder {
public:
  bool DecodeBlock(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_len) {
    src_ = src;
    src_left_ = src_len;
    bitbuf_ = 0;
    subbitbuf_ = 0;
    bitcount_ = 0;
    blocksize_ = 0;
    bytes_to_copy_ = 0;
    copy_idx_ = 0;
    FillBuf(32);

    size_t produced = 0;
    std::array<uint8_t, 0x2000> window{};
    while (produced < dst_len) {
      const size_t chunk = std::min<size_t>(0x2000u, dst_len - produced);
      if (!DecodeWindow(chunk, window.data())) {
        return false;
      }
      std::memcpy(dst + produced, window.data(), chunk);
      produced += chunk;
    }
    return true;
  }

private:
  void FillBuf(int n) {
    if (n == 32) {
      bitbuf_ = 0;
    } else {
      bitbuf_ <<= n;
    }
    while (n > bitcount_) {
      n -= bitcount_;
      bitbuf_ |= (n == 32 ? 0u : (subbitbuf_ << n));
      if (src_left_ > 0) {
        --src_left_;
        subbitbuf_ = *src_++;
      } else {
        subbitbuf_ = 0;
      }
      bitcount_ = 8;
    }
    bitcount_ -= n;
    bitbuf_ |= subbitbuf_ >> bitcount_;
  }

  uint32_t GetBits(int n) {
    if (n == 0) return 0;
    const uint32_t val = bitbuf_ >> (32 - n);
    FillBuf(n);
    return val;
  }

  bool MakeTable(int nchar, const uint8_t *bitlen, int tablebits, uint16_t *table) {
    uint16_t count[17]{};
    uint16_t weight[17]{};
    uint16_t start[18]{};
    for (int i = 0; i < nchar; ++i) {
      if (bitlen[i] > 16) return false;
      count[bitlen[i]]++;
    }
    start[1] = 0;
    for (int i = 1; i <= 16; ++i) {
      start[i + 1] = static_cast<uint16_t>(start[i] + (count[i] << (16 - i)));
    }
    if (start[17] != 0) return false;

    const int jutbits = 16 - tablebits;
    for (int i = 1; i <= tablebits; ++i) {
      start[i] >>= jutbits;
      weight[i] = static_cast<uint16_t>(1u << (tablebits - i));
    }
    for (int i = tablebits + 1; i <= 16; ++i) {
      weight[i] = static_cast<uint16_t>(1u << (16 - i));
    }

    int i = start[tablebits + 1] >> jutbits;
    if (i != 0) {
      const int k = 1 << tablebits;
      while (i != k) table[i++] = 0;
    }

    int avail = nchar;
    const uint32_t mask = 1u << (15 - tablebits);
    for (int ch = 0; ch < nchar; ++ch) {
      const int len = bitlen[ch];
      if (len == 0) continue;
      const uint32_t nextcode = start[len] + weight[len];
      if (len <= tablebits) {
        for (uint32_t j = start[len]; j < nextcode; ++j) {
          table[j] = static_cast<uint16_t>(ch);
        }
      } else {
        uint32_t k = start[len];
        uint16_t *p = &table[k >> jutbits];
        for (int rem = len - tablebits; rem > 0; --rem) {
          if (*p == 0) {
            if (avail >= 0x3fb) return false;
            left_[avail] = right_[avail] = 0;
            *p = static_cast<uint16_t>(avail++);
          }
          p = (k & mask) ? &right_[*p] : &left_[*p];
          k <<= 1;
        }
        *p = static_cast<uint16_t>(ch);
      }
      start[len] = static_cast<uint16_t>(nextcode);
    }
    return true;
  }

  bool ReadPtLen(int nn, int nbit, int i_special) {
    const int n = static_cast<int>(GetBits(nbit));
    if (n == 0) {
      const uint16_t c = static_cast<uint16_t>(GetBits(nbit));
      std::fill(pt_len_.begin(), pt_len_.begin() + nn, 0);
      std::fill(pt_table_.begin(), pt_table_.end(), c);
      return true;
    }
    if (n > nn) return false;
    int i = 0;
    while (i < n) {
      int c = static_cast<int>(bitbuf_ >> 29);
      if (c == 7) {
        uint32_t mask = 0x10000000u;
        while (mask & bitbuf_) {
          mask >>= 1;
          ++c;
        }
      }
      FillBuf(c < 7 ? 3 : c - 3);
      pt_len_[i++] = static_cast<uint8_t>(c);
      if (i == i_special) {
        int zeros = static_cast<int>(GetBits(2));
        while (--zeros >= 0 && i < nn) pt_len_[i++] = 0;
      }
    }
    while (i < nn) pt_len_[i++] = 0;
    return MakeTable(nn, pt_len_.data(), 8, pt_table_.data());
  }

  bool ReadCLen() {
    const int n = static_cast<int>(GetBits(9));
    if (n == 0) {
      const uint16_t c = static_cast<uint16_t>(GetBits(9));
      std::fill(c_len_.begin(), c_len_.end(), 0);
      std::fill(c_table_.begin(), c_table_.end(), c);
      return true;
    }
    if (n > 0x1fe) return false;
    int i = 0;
    while (i < n) {
      uint32_t c = pt_table_[bitbuf_ >> 24];
      if (c >= 19) {
        uint32_t mask = 0x800000u;
        do {
          c = (bitbuf_ & mask) ? right_[c] : left_[c];
          mask >>= 1;
        } while (c >= 19);
      }
      FillBuf(pt_len_[c]);
      if (c <= 2) {
        int zeros = (c == 0) ? 1 : (c == 1 ? static_cast<int>(GetBits(4)) + 3 : static_cast<int>(GetBits(9)) + 20);
        while (--zeros >= 0 && i < 0x1fe) c_len_[i++] = 0;
      } else {
        c_len_[i++] = static_cast<uint8_t>(c - 2);
      }
    }
    while (i < 0x1fe) c_len_[i++] = 0;
    return MakeTable(0x1fe, c_len_.data(), 12, c_table_.data());
  }

  bool DecodeC(uint32_t &out) {
    if (blocksize_ == 0) {
      blocksize_ = GetBits(16);
      if (!ReadPtLen(19, 5, 3)) return false;
      if (!ReadCLen()) return false;
      if (!ReadPtLen(14, 4, -1)) return false;
    }
    --blocksize_;
    uint32_t j = c_table_[bitbuf_ >> 20];
    if (j >= 0x1fe) {
      uint32_t mask = 0x80000u;
      do {
        j = (bitbuf_ & mask) ? right_[j] : left_[j];
        mask >>= 1;
      } while (j >= 0x1fe);
    }
    FillBuf(c_len_[j]);
    out = j;
    return true;
  }

  uint32_t DecodeP() {
    uint32_t j = pt_table_[bitbuf_ >> 24];
    if (j >= 14) {
      uint32_t mask = 0x800000u;
      do {
        j = (bitbuf_ & mask) ? right_[j] : left_[j];
        mask >>= 1;
      } while (j >= 14);
    }
    FillBuf(pt_len_[j]);
    if (j != 0) {
      j = (1u << (j - 1)) + GetBits(static_cast<int>(j - 1));
    }
    return j;
  }

  bool DecodeWindow(size_t count, uint8_t *buf) {
    size_t n = 0;
    while (--bytes_to_copy_ >= 0) {
      buf[n] = buf[copy_idx_];
      copy_idx_ = (copy_idx_ + 1) & 0x1fffu;
      if (++n == count) return true;
    }
    for (;;) {
      uint32_t c = 0;
      if (!DecodeC(c)) return false;
      if (c <= 0xffu) {
        buf[n] = static_cast<uint8_t>(c);
        if (++n == count) return true;
      } else {
        bytes_to_copy_ = static_cast<int>(c) - 0xfd;
        copy_idx_ = static_cast<uint32_t>((n - DecodeP() - 1) & 0x1fffu);
        while (--bytes_to_copy_ >= 0) {
          buf[n] = buf[copy_idx_];
          copy_idx_ = (copy_idx_ + 1) & 0x1fffu;
          if (++n == count) return true;
        }
      }
    }
  }

  const uint8_t *src_ = nullptr;
  size_t src_left_ = 0;
  uint32_t bitbuf_ = 0;
  uint32_t subbitbuf_ = 0;
  int bitcount_ = 0;
  uint32_t blocksize_ = 0;
  int bytes_to_copy_ = 0;
  uint32_t copy_idx_ = 0;

  std::array<uint16_t, 0x3fb> left_{};
  std::array<uint16_t, 0x3fb> right_{};
  std::array<uint16_t, 0x100> pt_table_{};
  std::array<uint8_t, 19> pt_len_{};
  std::array<uint16_t, 0x1000> c_table_{};
  std::array<uint8_t, 0x1fe> c_len_{};
};

struct DatFileEntry {
  int32_t index = 0;
  uint64_t offset = 0;
  uint32_t packed_size = 0;
  uint32_t unpacked_size = 0;
  int32_t flags = 0;
  std::string path;
  std::string sha256;
  std::string magic4;
};

struct ArchiveReport {
  std::string name;
  int32_t version = 0;
  uint64_t file_size = 0;
  size_t file_count = 0;
  size_t compressed_count = 0;
  size_t raw_count = 0;
  size_t gsc_count = 0;
  size_t an3_count = 0;
  uint64_t total_packed_bytes = 0;
  uint64_t total_unpacked_bytes = 0;
  std::string aggregate_sha256;
  std::vector<DatFileEntry> files;
};

int32_t ReadI32(const uint8_t *p) {
  int32_t v = 0;
  std::memcpy(&v, p, 4);
  return v;
}
uint32_t ReadU32(const uint8_t *p) {
  uint32_t v = 0;
  std::memcpy(&v, p, 4);
  return v;
}
int16_t ReadI16(const uint8_t *p) {
  int16_t v = 0;
  std::memcpy(&v, p, 2);
  return v;
}

std::string Printable4(const uint8_t *p, size_t n) {
  std::string s;
  for (size_t i = 0; i < std::min<size_t>(4, n); ++i) {
    char c = static_cast<char>(p[i]);
    s.push_back((c >= 32 && c < 127) ? c : '.');
  }
  return s;
}

std::string JsonEscape(std::string_view in) {
  std::string out;
  out.reserve(in.size() + 8);
  for (char c : in) {
    if (c == '\\') out += "\\\\";
    else if (c == '"') out += "\\\"";
    else out.push_back(c);
  }
  return out;
}

bool ProcessArchive(const std::filesystem::path &path, ArchiveReport &out, std::string &err) {
  std::ifstream ifs(path, std::ios::binary | std::ios::ate);
  if (!ifs) {
    err = "failed to open archive: " + path.string();
    return false;
  }
  const uint64_t fsize = static_cast<uint64_t>(ifs.tellg());
  ifs.seekg(0, std::ios::beg);

  uint8_t hdr[64]{};
  ifs.read(reinterpret_cast<char *>(hdr), sizeof(hdr));
  const int32_t hdr0 = ReadI32(hdr);
  const int32_t hdr1 = ReadI32(hdr + 4);
  const uint64_t idx_off = (hdr0 < 0) ? (static_cast<uint64_t>(-static_cast<int64_t>(hdr0)) << 8)
                                      : static_cast<uint64_t>(hdr0);
  if (hdr1 <= 0 || idx_off + static_cast<uint64_t>(hdr1) != fsize) {
    err = "archive index bounds mismatch in " + path.filename().string();
    return false;
  }

  std::vector<uint8_t> idx(static_cast<size_t>(hdr1));
  ifs.seekg(static_cast<std::streamoff>(idx_off), std::ios::beg);
  ifs.read(reinterpret_cast<char *>(idx.data()), hdr1);
  if (!ifs) {
    err = "failed to read archive index in " + path.filename().string();
    return false;
  }

  size_t pos = 0;
  out.name = path.filename().string();
  out.file_size = fsize;
  out.version = ReadI32(idx.data() + pos);
  pos += 4;
  const int32_t file_count = ReadI32(idx.data() + pos);
  pos += 4;
  if (file_count < 0) {
    err = "negative file_count";
    return false;
  }
  out.file_count = static_cast<size_t>(file_count);
  out.files.resize(out.file_count);

  for (int32_t i = 0; i < file_count; ++i) {
    const int32_t off_f = ReadI32(idx.data() + pos);
    const uint32_t packed = ReadU32(idx.data() + pos + 4);
    const uint32_t unpacked = ReadU32(idx.data() + pos + 8);
    const int32_t flags = ReadI32(idx.data() + pos + 12);
    pos += 16;

    auto &e = out.files[static_cast<size_t>(i)];
    e.index = i;
    e.offset = (out.version <= -2) ? (static_cast<uint64_t>(static_cast<uint32_t>(off_f)) << 8)
                                   : static_cast<uint64_t>(static_cast<uint32_t>(off_f));
    e.packed_size = packed;
    e.unpacked_size = unpacked;
    e.flags = flags;
    out.total_packed_bytes += packed;
    out.total_unpacked_bytes += unpacked;
    if (flags == 2) ++out.compressed_count;
    else if (flags == 0) ++out.raw_count;
    else {
      err = "unexpected compression flag " + std::to_string(flags) + " in " + out.name;
      return false;
    }
  }

  const int32_t tree_count = ReadI32(idx.data() + pos);
  pos += 4;
  const size_t tree_off = pos;
  pos += static_cast<size_t>(tree_count) * 8;
  const int32_t names_len = ReadI32(idx.data() + pos);
  pos += 4;
  const uint8_t *names_base = idx.data() + pos;

  // Walk NUDFNODE tree iteratively to reconstruct exact full paths for all file_count entries.
  struct Frame {
    int16_t node;
    std::string prefix;
  };
  std::vector<Frame> stack;
  if (tree_count > 0) {
    const int16_t root_child = ReadI16(idx.data() + tree_off);
    if (root_child > 0) stack.push_back({root_child, ""});
  }
  size_t mapped_paths = 0;
  while (!stack.empty()) {
    Frame cur = std::move(stack.back());
    stack.pop_back();
    int16_t n = cur.node;
    while (n > 0 && n < tree_count) {
      const uint8_t *np = idx.data() + tree_off + static_cast<size_t>(n) * 8;
      const int16_t child = ReadI16(np);
      const int16_t sibling = ReadI16(np + 2);
      const uint32_t name_off = ReadU32(np + 4);
      std::string seg;
      if (name_off < static_cast<uint32_t>(names_len)) {
        seg = reinterpret_cast<const char *>(names_base + name_off);
      }
      std::string full = cur.prefix.empty() ? seg : (cur.prefix + "\\" + seg);
      if (child <= 0) {
        const int32_t fidx = -static_cast<int32_t>(child);
        if (fidx >= 0 && static_cast<size_t>(fidx) < out.files.size()) {
          out.files[static_cast<size_t>(fidx)].path = full;
          ++mapped_paths;
        }
      } else {
        stack.push_back({child, full});
      }
      n = sibling;
    }
  }
  if (mapped_paths != out.file_count) {
    err = "tree walk mapped " + std::to_string(mapped_paths) + " of " + std::to_string(out.file_count) +
          " files in " + out.name;
    return false;
  }

  // Decompress and SHA-256 hash 100% of files!
  Lz2kDecoder decoder;
  std::vector<uint8_t> raw_buf;
  std::vector<uint8_t> dec_buf;
  Sha256 agg_sha;
  Sha256 file_sha;

  for (auto &e : out.files) {
    std::string lower_path = e.path;
    std::transform(lower_path.begin(), lower_path.end(), lower_path.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (lower_path.size() >= 4 && lower_path.ends_with(".gsc")) ++out.gsc_count;
    if (lower_path.size() >= 4 && lower_path.ends_with(".an3")) ++out.an3_count;

    ifs.seekg(static_cast<std::streamoff>(e.offset), std::ios::beg);
    file_sha.Reset();

    if (e.flags == 0) {
      if (e.packed_size != e.unpacked_size) {
        err = "raw file size mismatch for " + e.path;
        return false;
      }
      raw_buf.resize(e.unpacked_size);
      if (e.unpacked_size > 0) {
        ifs.read(reinterpret_cast<char *>(raw_buf.data()), static_cast<std::streamsize>(e.unpacked_size));
        if (!ifs) {
          err = "read error on raw file " + e.path;
          return false;
        }
        file_sha.Update(raw_buf.data(), e.unpacked_size);
        e.magic4 = Printable4(raw_buf.data(), e.unpacked_size);
      }
    } else {
      // Chunked LZ2K stream until unpacked_size bytes produced.
      uint32_t total_out = 0;
      uint32_t total_in = 0;
      bool first_chunk = true;
      while (total_out < e.unpacked_size) {
        uint8_t chdr[12];
        ifs.read(reinterpret_cast<char *>(chdr), 12);
        if (!ifs || std::memcmp(chdr, "LZ2K", 4) != 0) {
          err = "bad LZ2K chunk magic in " + out.name + ":" + e.path;
          return false;
        }
        const uint32_t dec_sz = ReadU32(chdr + 4);
        const uint32_t cmp_sz = ReadU32(chdr + 8);
        if (dec_sz == 0 || total_out + dec_sz > e.unpacked_size) {
          err = "LZ2K chunk size overflow in " + out.name + ":" + e.path;
          return false;
        }
        raw_buf.resize(cmp_sz);
        ifs.read(reinterpret_cast<char *>(raw_buf.data()), static_cast<std::streamsize>(cmp_sz));
        if (!ifs) {
          err = "truncated LZ2K chunk in " + out.name + ":" + e.path;
          return false;
        }
        if (cmp_sz == dec_sz) {
          file_sha.Update(raw_buf.data(), dec_sz);
          if (first_chunk) e.magic4 = Printable4(raw_buf.data(), dec_sz);
        } else {
          dec_buf.resize(dec_sz);
          if (!decoder.DecodeBlock(raw_buf.data(), cmp_sz, dec_buf.data(), dec_sz)) {
            err = "LZ2K decode failed in " + out.name + ":" + e.path;
            return false;
          }
          file_sha.Update(dec_buf.data(), dec_sz);
          if (first_chunk) e.magic4 = Printable4(dec_buf.data(), dec_sz);
        }
        first_chunk = false;
        total_out += dec_sz;
        total_in += cmp_sz + 12u;
      }
      if (total_out != e.unpacked_size || total_in != e.packed_size) {
        err = "LZ2K total byte mismatch in " + out.name + ":" + e.path +
              " (out=" + std::to_string(total_out) + "/" + std::to_string(e.unpacked_size) +
              " in=" + std::to_string(total_in) + "/" + std::to_string(e.packed_size) + ")";
        return false;
      }
    }

    e.sha256 = file_sha.FinalHex();
    const std::string line = e.path + ":" + std::to_string(e.unpacked_size) + ":" + e.sha256 + "\n";
    agg_sha.Update(reinterpret_cast<const uint8_t *>(line.data()), line.size());
  }

  out.aggregate_sha256 = agg_sha.FinalHex();
  return true;
}

} // namespace

int main(int argc, char **argv) {
  if (!Sha256::SelfTest()) {
    std::fprintf(stderr, "FATAL: SHA-256 self-test failed\n");
    return 2;
  }

  std::filesystem::path game_dir;
  std::filesystem::path out_json;
  for (int i = 1; i < argc; ++i) {
    std::string_view arg(argv[i]);
    if (arg == "--game-dir" && i + 1 < argc) game_dir = argv[++i];
    else if (arg == "--out" && i + 1 < argc) out_json = argv[++i];
  }
  if (game_dir.empty()) {
    std::fprintf(stderr, "Usage: bat_bricks_dat_oracle --game-dir <dir> [--out <path.oracle.json>]\n");
    return 2;
  }

  static constexpr const char *kArchives[7] = {
      "GAME.DAT", "HERO1.DAT", "HERO2.DAT", "HERO3.DAT", "VILLAIN1.DAT", "VILLAIN2.DAT", "VILLAIN3.DAT"};

  std::vector<ArchiveReport> reports;
  size_t total_files = 0;
  size_t total_compressed = 0;
  size_t total_gsc = 0;
  size_t total_an3 = 0;
  uint64_t total_unpacked = 0;

  for (const char *arc : kArchives) {
    ArchiveReport rep;
    std::string err;
    if (!ProcessArchive(game_dir / arc, rep, err)) {
      std::fprintf(stderr, "FAIL: %s\n", err.c_str());
      return 1;
    }
    std::printf("PASS: %-12s files=%5zu (lz2k=%3zu raw=%5zu gsc=%3zu an3=%4zu) unpacked=%7.1f MiB sha256=%s\n",
                rep.name.c_str(), rep.file_count, rep.compressed_count, rep.raw_count, rep.gsc_count, rep.an3_count,
                static_cast<double>(rep.total_unpacked_bytes) / (1024.0 * 1024.0),
                rep.aggregate_sha256.substr(0, 16).c_str());
    total_files += rep.file_count;
    total_compressed += rep.compressed_count;
    total_gsc += rep.gsc_count;
    total_an3 += rep.an3_count;
    total_unpacked += rep.total_unpacked_bytes;
    reports.push_back(std::move(rep));
  }

  std::printf("PASS: Recipe 3 DAT Oracle verified 7/7 archives, %zu/%zu files (%zu LZ2K, %zu .gsc, %zu .an3), %.2f GiB unpacked, 0 errors.\n",
              total_files, total_files, total_compressed, total_gsc, total_an3,
              static_cast<double>(total_unpacked) / (1024.0 * 1024.0 * 1024.0));

  if (!out_json.empty()) {
    std::filesystem::create_directories(out_json.parent_path());
    std::ofstream ofs(out_json);
    ofs << "{\n  \"schema_version\": 1,\n  \"total_archives\": " << reports.size()
        << ",\n  \"total_files\": " << total_files
        << ",\n  \"total_compressed_files\": " << total_compressed
        << ",\n  \"total_gsc_files\": " << total_gsc
        << ",\n  \"total_an3_files\": " << total_an3
        << ",\n  \"total_unpacked_bytes\": " << total_unpacked
        << ",\n  \"archives\": [\n";
    for (size_t ai = 0; ai < reports.size(); ++ai) {
      const auto &r = reports[ai];
      ofs << "    {\n"
          << "      \"name\": \"" << r.name << "\",\n"
          << "      \"version\": " << r.version << ",\n"
          << "      \"file_size\": " << r.file_size << ",\n"
          << "      \"file_count\": " << r.file_count << ",\n"
          << "      \"compressed_count\": " << r.compressed_count << ",\n"
          << "      \"raw_count\": " << r.raw_count << ",\n"
          << "      \"gsc_count\": " << r.gsc_count << ",\n"
          << "      \"an3_count\": " << r.an3_count << ",\n"
          << "      \"total_packed_bytes\": " << r.total_packed_bytes << ",\n"
          << "      \"total_unpacked_bytes\": " << r.total_unpacked_bytes << ",\n"
          << "      \"aggregate_sha256\": \"" << r.aggregate_sha256 << "\",\n"
          << "      \"files\": [\n";
      for (size_t fi = 0; fi < r.files.size(); ++fi) {
        const auto &f = r.files[fi];
        ofs << "        {\"index\":" << f.index
            << ",\"path\":\"" << JsonEscape(f.path)
            << "\",\"flags\":" << f.flags
            << ",\"offset\":" << f.offset
            << ",\"packed\":" << f.packed_size
            << ",\"unpacked\":" << f.unpacked_size
            << ",\"sha256\":\"" << f.sha256 << "\"}"
            << (fi + 1 < r.files.size() ? ",\n" : "\n");
      }
      ofs << "      ]\n    }" << (ai + 1 < reports.size() ? ",\n" : "\n");
    }
    ofs << "  ]\n}\n";
  }

  return 0;
}
