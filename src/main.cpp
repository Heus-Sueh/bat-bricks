#include "port/config/port_options.hpp"
#include "port/memory/nu_arena.hpp"
#include "port/platform/platform_sdl3.hpp"
#include "port/vfs/vfs.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>

namespace {

void PrintUsage() {
  std::printf("bat-bricks — 1:1 Linux & Android port of LEGO Batman (wasdhjklxyz/lb1)\n"
              "Usage:\n"
              "  bat-bricks [--game-dir PATH] [--save-dir PATH] [--headless] [--verify-only]\n");
}

} // namespace

int main(int argc, char **argv) {
  std::filesystem::path game_dir;
  std::filesystem::path save_dir = std::filesystem::path("saves");
  bool headless = false;
  bool verify_only = false;

  if (const char *env_game = std::getenv("BAT_BRICKS_GAME_DIR"); env_game != nullptr && *env_game != '\0') {
    game_dir = env_game;
  }

  for (int i = 1; i < argc; ++i) {
    const std::string_view arg(argv[i]);
    if (arg == "--help" || arg == "-h") {
      PrintUsage();
      return 0;
    }
    if (arg == "--headless") {
      headless = true;
    } else if (arg == "--verify-only") {
      verify_only = true;
    } else if (arg == "--game-dir" && i + 1 < argc) {
      game_dir = argv[++i];
    } else if (arg == "--save-dir" && i + 1 < argc) {
      save_dir = argv[++i];
    }
  }

  if (!batbricks::memory::NuArena::Global().Initialize()) {
    std::fprintf(stderr, "[bat-bricks] FATAL: failed to initialize NuArena\n");
    return 1;
  }

  auto options = batbricks::config::PortOptions::LoadFromFile(save_dir / "bat-bricks.cfg");
  std::printf("[bat-bricks] Arch=%zu-bit | StrictParity=%s | Headless=%s\n", sizeof(void *) * 8u,
              options.IsStrictParityMode() ? "ON" : "OFF", headless ? "YES" : "NO");

  if (game_dir.empty()) {
    std::fprintf(stderr,
                 "[bat-bricks] No --game-dir or BAT_BRICKS_GAME_DIR supplied.\n"
                 "Provide your legally owned Steam copy of LEGO Batman to launch.\n");
    return verify_only ? 3 : 2;
  }

  batbricks::vfs::VirtualFileSystem vfs;
  if (!vfs.Mount(game_dir, save_dir)) {
    std::fprintf(stderr, "[bat-bricks] Failed to mount game directory: %s\n", game_dir.c_str());
    return 2;
  }
  std::printf("[bat-bricks] VFS mounted (%zu indexed files)\n", vfs.IndexedFileCount());

  if (verify_only) {
    return 0;
  }

  batbricks::platform::PlatformHost host;
  batbricks::platform::PlatformInitConfig cfg{};
  cfg.headless = headless;
  if (!host.Initialize(cfg)) {
    return 1;
  }

  std::printf("[bat-bricks] M1 host boundary initialized. Waiting for M2 lb1 NuMain link-up.\n");
  host.Shutdown();
  batbricks::memory::NuArena::Global().Shutdown();
  return 0;
}
