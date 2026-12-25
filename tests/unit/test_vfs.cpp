#include "port/vfs/vfs.hpp"
#include "test_check.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

using batbricks::vfs::VirtualFileSystem;

int main() {
  // Normalization contract checks.
  BAT_CHECK(VirtualFileSystem::NormalizeGuestPath(R"(C:\Levels\Hero1\Intro.GSC)") == "levels/hero1/intro.gsc");
  BAT_CHECK(VirtualFileSystem::NormalizeGuestPath(R"(.\Audio\Music\Theme.OGG)") == "audio/music/theme.ogg");
  BAT_CHECK(!VirtualFileSystem::NormalizeGuestPath(R"(..\secret.txt)").has_value());
  BAT_CHECK(!VirtualFileSystem::NormalizeGuestPath("").has_value());

  namespace fs = std::filesystem;
  const fs::path base = fs::temp_directory_path() / "bat_bricks_test_vfs";
  fs::remove_all(base);
  const fs::path game_dir = base / "game";
  const fs::path save_dir = base / "saves";
  fs::create_directories(game_dir / "Audio" / "SFX");

  {
    std::ofstream f(game_dir / "GAME.DAT", std::ios::binary);
    f << "MKDAT";
  }
  {
    std::ofstream f(game_dir / "Audio" / "SFX" / "Batarang.OGG", std::ios::binary);
    f << "OGGS";
  }

  VirtualFileSystem vfs;
  BAT_CHECK(vfs.Mount(game_dir, save_dir));
  BAT_CHECK(vfs.IndexedFileCount() == 2);

  // Case-insensitive lookup with Windows backslashes.
  const auto p_dat = vfs.ResolveRead("game.dat");
  const auto p_ogg = vfs.ResolveRead(R"(AUDIO\sfx\batarang.ogg)");
  BAT_CHECK(p_dat.has_value() && fs::exists(*p_dat));
  BAT_CHECK(p_ogg.has_value() && fs::exists(*p_ogg));
  BAT_CHECK(!vfs.ResolveRead("missing.dat").has_value());

  // Atomic save writes strictly inside save_dir, never mutating game_dir.
  const uint8_t payload[] = {'S', 'A', 'V', 'E', '1'};
  BAT_CHECK(vfs.WriteAtomic(R"(Slot1\LegoBatman.sav)", payload, sizeof(payload)));
  const auto p_save_no_overlay = vfs.ResolveRead(R"(slot1\legobatman.sav)", false);
  const auto p_save_overlay = vfs.ResolveRead(R"(slot1\legobatman.sav)", true);
  BAT_CHECK(!p_save_no_overlay.has_value());
  BAT_CHECK(p_save_overlay.has_value() && fs::exists(*p_save_overlay));
  BAT_CHECK(!fs::exists(game_dir / "slot1"));

  fs::remove_all(base);
  std::printf("PASS: test_vfs\n");
  return 0;
}
