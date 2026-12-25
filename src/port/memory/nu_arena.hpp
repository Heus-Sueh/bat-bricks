#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace batbricks::memory {

/// Contiguous virtual arena backing 32-bit guest offsets on 64-bit hosts (Linux x86_64 & Android arm64-v8a).
/// On 32-bit targets (Linux x86-32 baseline), guest offsets map 1:1 to native 32-bit virtual addresses.
class NuArena {
public:
  static constexpr size_t kDefaultReserveBytes = 256u * 1024u * 1024u; // 256 MiB committed on demand

  NuArena() = default;
  ~NuArena();

  NuArena(const NuArena &) = delete;
  NuArena &operator=(const NuArena &) = delete;

  /// Initializes the virtual arena (reserving `reserve_bytes`, up to < 4 GiB).
  bool Initialize(size_t reserve_bytes = kDefaultReserveBytes);

  /// Releases all arena memory back to the OS.
  void Shutdown();

  /// Allocates `size` bytes aligned to `alignment` (power of two) inside the arena.
  /// Returns 0 on failure. Non-zero offset 0 is reserved for null pointers.
  uint32_t AllocateOffset(size_t size, size_t alignment = 16);

  /// Converts a 32-bit guest offset to a native host pointer (nullptr if offset == 0 or out of bounds).
  [[nodiscard]] void *ToHost(uint32_t offset) const;

  /// Converts a native host pointer within the arena back to its 32-bit guest offset (0 if outside).
  [[nodiscard]] uint32_t ToOffset(const void *ptr) const;

  [[nodiscard]] bool IsInitialized() const { return base_ != nullptr; }
  [[nodiscard]] size_t Capacity() const { return capacity_; }
  [[nodiscard]] size_t Used() const { return bump_; }

  static NuArena &Global();

private:
  uint8_t *base_ = nullptr;
  size_t capacity_ = 0;
  size_t bump_ = 16; // Offset 0 reserved as null
};

/// 4-byte guest pointer preserving exact 32-bit VC8 struct layout on both 32-bit and 64-bit targets.
template <typename T>
class NuPtr32 {
public:
  constexpr NuPtr32() = default;
  constexpr explicit NuPtr32(uint32_t raw_offset) : raw_(raw_offset) {}

  static NuPtr32 FromHost(T *ptr, const NuArena &arena = NuArena::Global()) {
#if UINTPTR_MAX == 0xFFFFFFFFu
    (void)arena;
    return NuPtr32(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(ptr)));
#else
    return NuPtr32(arena.ToOffset(ptr));
#endif
  }

  [[nodiscard]] T *Get(const NuArena &arena = NuArena::Global()) const {
    if (raw_ == 0) {
      return nullptr;
    }
#if UINTPTR_MAX == 0xFFFFFFFFu
    (void)arena;
    return reinterpret_cast<T *>(static_cast<uintptr_t>(raw_));
#else
    return static_cast<T *>(arena.ToHost(raw_));
#endif
  }

  [[nodiscard]] constexpr uint32_t Raw() const { return raw_; }
  [[nodiscard]] constexpr bool IsNull() const { return raw_ == 0; }

  template <typename U = T>
    requires(!std::is_void_v<U>)
  U &operator*() const {
    return *Get();
  }
  T *operator->() const { return Get(); }

private:
  uint32_t raw_ = 0;
};

static_assert(sizeof(NuPtr32<void>) == 4, "NuPtr32 must remain strictly 4 bytes on all architectures");

/// 4-byte portable equivalent of NuCore's VARIPTR union (`lb1/src/nu2api/nucore/common.h`).
union NuVariPtr32 {
  NuPtr32<void> void_ptr;
  NuPtr32<char> char_ptr;
  NuPtr32<uint8_t> u8_ptr;
  NuPtr32<int16_t> i16_ptr;
  NuPtr32<uint32_t> u32_ptr;
  NuPtr32<float> f32_ptr;
  uint32_t addr;
};

static_assert(sizeof(NuVariPtr32) == 4, "NuVariPtr32 must remain strictly 4 bytes on all architectures");

} // namespace batbricks::memory
