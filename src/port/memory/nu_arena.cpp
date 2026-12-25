#include "port/memory/nu_arena.hpp"

#include <cstring>
#include <sys/mman.h>

namespace batbricks::memory {

NuArena::~NuArena() { Shutdown(); }

bool NuArena::Initialize(size_t reserve_bytes) {
  if (base_ != nullptr) {
    return true;
  }
  // Keep arena strictly below 4 GiB so every offset fits in uint32_t.
  constexpr size_t kMaxArenaBytes = 0xF0000000u;
  if (reserve_bytes < 64u * 1024u || reserve_bytes > kMaxArenaBytes) {
    return false;
  }

  void *mem = mmap(nullptr, reserve_bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (mem == MAP_FAILED) {
    return false;
  }

  base_ = static_cast<uint8_t *>(mem);
  capacity_ = reserve_bytes;
  bump_ = 16; // Reserve [0, 16) so offset 0 is always invalid/null
  return true;
}

void NuArena::Shutdown() {
  if (base_ != nullptr) {
    munmap(base_, capacity_);
    base_ = nullptr;
    capacity_ = 0;
    bump_ = 16;
  }
}

uint32_t NuArena::AllocateOffset(size_t size, size_t alignment) {
  if (base_ == nullptr || size == 0 || alignment == 0 || (alignment & (alignment - 1u)) != 0) {
    return 0;
  }
  const size_t aligned = (bump_ + (alignment - 1u)) & ~(alignment - 1u);
  if (aligned > capacity_ || size > capacity_ - aligned) {
    return 0;
  }
  std::memset(base_ + aligned, 0, size);
  bump_ = aligned + size;
  return static_cast<uint32_t>(aligned);
}

void *NuArena::ToHost(uint32_t offset) const {
  if (base_ == nullptr || offset == 0 || static_cast<size_t>(offset) >= capacity_) {
    return nullptr;
  }
  return base_ + offset;
}

uint32_t NuArena::ToOffset(const void *ptr) const {
  if (base_ == nullptr || ptr == nullptr) {
    return 0;
  }
  const auto p = reinterpret_cast<uintptr_t>(ptr);
  const auto b = reinterpret_cast<uintptr_t>(base_);
  if (p <= b || p >= b + capacity_) {
    return 0;
  }
  return static_cast<uint32_t>(p - b);
}

NuArena &NuArena::Global() {
  static NuArena instance;
  return instance;
}

} // namespace batbricks::memory
