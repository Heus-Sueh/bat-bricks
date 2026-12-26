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

void InitializeWin32Shim(const ShimRuntimeConfig &config);
void ShutdownWin32Shim();
uint64_t UnresolvedTrapCount();

} // namespace batbricks::win32
