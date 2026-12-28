#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace batbricks::vfs {

/// Case-insensitive virtual filesystem isolating read-only retail assets from writable saves/config.
/// Normalizes Windows separators (`\`) and drive prefixes (`C:\`) for Linux and Android filesystems.
class VirtualFileSystem {
public:
  bool Mount(std::filesystem::path game_root, std::filesystem::path save_root);

  /// Normalizes a legacy Windows/NuCore relative path into lowercase POSIX relative form.
  /// Rejects path traversal (`..`) returning std::nullopt.
  [[nodiscard]] static std::optional<std::string> NormalizeGuestPath(std::string_view guest_path);

  /// Resolves a read-only asset path (checking writable save overlay only when `allow_save_overlay` is true).
  [[nodiscard]] std::optional<std::filesystem::path> ResolveRead(std::string_view guest_path,
                                                                 bool allow_save_overlay = false) const;

  /// Resolves a writable destination strictly inside `save_root_`. Never writes into `game_root_`.
  [[nodiscard]] std::optional<std::filesystem::path> ResolveWrite(std::string_view guest_path) const;

  /// Atomically writes bytes into `save_root_` (temp file + rename) to prevent save corruption.
  bool WriteAtomic(std::string_view guest_path, const uint8_t *data, size_t size) const;

  /// Refreshes the case-folding lookup cache for `game_root_`.
  void RebuildIndex();

  [[nodiscard]] size_t IndexedFileCount() const { return game_index_.size(); }
  [[nodiscard]] const std::filesystem::path &GameRoot() const { return game_root_; }
  [[nodiscard]] const std::filesystem::path &SaveRoot() const { return save_root_; }

private:
  static std::string ToLowerAscii(std::string_view text);

  std::filesystem::path game_root_;
  std::filesystem::path save_root_;
  std::string normalized_game_root_;
  std::string normalized_raw_game_root_;
  std::unordered_map<std::string, std::filesystem::path> game_index_;
};

} // namespace batbricks::vfs
