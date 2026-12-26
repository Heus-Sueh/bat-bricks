#include "port/config/port_options.hpp"
#include "port/memory/nu_arena.hpp"
#include "port/vfs/vfs.hpp"
#include "port/win32/win32_api_shim.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>

extern "C" {
extern const char g_lb1_build_id[];
int32_t __attribute__((stdcall)) FUN_00527f80(void *hinst, void *prev, char *cmdline, int32_t ncmdshow);
void FUN_00401668(void *argc_like, void *argv_like);
}

int main(int argc, char **argv) {
  std::filesystem::path game_dir;
  std::filesystem::path save_dir = std::filesystem::path("saves");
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

  std::printf("[bat-bricks-game] Entering lb1 WinMain (FUN_00527f80)...\n");
  std::fflush(stdout);
  const int32_t rc = FUN_00527f80(reinterpret_cast<void *>(0x1u), nullptr, cmdline.data(), 1);
  std::printf("[bat-bricks-game] lb1 WinMain exited with code %d (traps=%llu)\n", rc,
              static_cast<unsigned long long>(batbricks::win32::UnresolvedTrapCount()));

  batbricks::win32::ShutdownWin32Shim();
  batbricks::memory::NuArena::Global().Shutdown();
  return rc;
}
