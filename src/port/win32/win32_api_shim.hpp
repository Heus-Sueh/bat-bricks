#pragma once

#include "port/vfs/vfs.hpp"

#include <cstdint>
#include <filesystem>

namespace batbricks::win32 {

struct ShimRuntimeConfig {
  vfs::VirtualFileSystem *vfs = nullptr;
  std::filesystem::path game_dir;
  std::filesystem::path save_dir;
  bool headless = false;
};

struct PeTextTrampoline {
  uint32_t pe_va;
  const void *elf_fn;
};

void InitializeWin32Shim(const ShimRuntimeConfig &config);
void ShutdownWin32Shim();
bool InstallPeTextTrampolines(uint32_t text_va, uint32_t text_size, const PeTextTrampoline *entries, size_t count);
uint64_t UnresolvedTrapCount();

} // namespace batbricks::win32
