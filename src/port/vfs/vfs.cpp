#include "port/vfs/vfs.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <system_error>

namespace batbricks::vfs {

std::string VirtualFileSystem::ToLowerAscii(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (unsigned char c : text) {
    out.push_back(static_cast<char>(std::tolower(c)));
  }
  return out;
}

std::optional<std::string> VirtualFileSystem::NormalizeGuestPath(std::string_view guest_path) {
  if (guest_path.empty()) {
    return std::nullopt;
  }

  std::string working(guest_path);
  std::replace(working.begin(), working.end(), '\\', '/');

  // Strip Windows drive prefix such as "C:/" or "d:".
  if (working.size() >= 2 && std::isalpha(static_cast<unsigned char>(working[0])) && working[1] == ':') {
    working.erase(0, 2);
  }

  // Strip leading slashes and "./" prefixes.
  while (!working.empty() && working.front() == '/') {
    working.erase(0, 1);
  }

  std::vector<std::string> segments;
  size_t pos = 0;
  while (pos < working.size()) {
    size_t slash = working.find('/', pos);
    if (slash == std::string::npos) {
      slash = working.size();
    }
    std::string seg = working.substr(pos, slash - pos);
    pos = slash + 1;

    if (seg.empty() || seg == ".") {
      continue;
    }
    if (seg == "..") {
      // Never allow guest paths to escape mounted roots.
      return std::nullopt;
    }
    segments.push_back(ToLowerAscii(seg));
  }

  if (segments.empty()) {
    return std::nullopt;
  }

  std::string normalized;
  for (size_t i = 0; i < segments.size(); ++i) {
    if (i > 0) {
      normalized.push_back('/');
    }
    normalized += segments[i];
  }
  return normalized;
}

bool VirtualFileSystem::Mount(std::filesystem::path game_root, std::filesystem::path save_root) {
  std::error_code ec;
  if (!std::filesystem::exists(game_root, ec) || !std::filesystem::is_directory(game_root, ec)) {
    return false;
  }
  std::filesystem::create_directories(save_root, ec);
  if (ec) {
    return false;
  }

  auto raw_norm = NormalizeGuestPath(game_root.generic_string());
  normalized_raw_game_root_ = raw_norm.value_or(std::string{});

  game_root_ = std::filesystem::weakly_canonical(game_root, ec);
  if (ec) {
    game_root_ = std::move(game_root);
  }
  auto canon_norm = NormalizeGuestPath(game_root_.generic_string());
  normalized_game_root_ = canon_norm.value_or(std::string{});

  save_root_ = std::filesystem::weakly_canonical(save_root, ec);
  if (ec) {
    save_root_ = std::move(save_root);
  }

  RebuildIndex();
  return true;
}

void VirtualFileSystem::RebuildIndex() {
  game_index_.clear();
  if (game_root_.empty()) {
    return;
  }

  std::error_code ec;
  for (auto it = std::filesystem::recursive_directory_iterator(
           game_root_, std::filesystem::directory_options::skip_permission_denied, ec);
       !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
    if (!it->is_regular_file(ec)) {
      continue;
    }
    auto rel = std::filesystem::relative(it->path(), game_root_, ec);
    if (ec) {
      continue;
    }
    auto norm = NormalizeGuestPath(rel.generic_string());
    if (norm.has_value()) {
      game_index_.emplace(*norm, it->path());
    }
  }
}

std::optional<std::filesystem::path> VirtualFileSystem::ResolveRead(std::string_view guest_path,
                                                                    bool allow_save_overlay) const {
  auto norm = NormalizeGuestPath(guest_path);
  if (!norm.has_value()) {
    return std::nullopt;
  }

  // Strip case-folded host game_root prefix when guest code (e.g. NuSound/OggReader)
  // builds "<NuFileGetAppDirectory()><relpath>" and lowercases the whole path.
  auto strip_root = [](std::string &path, const std::string &prefix) {
    if (!prefix.empty() && path.size() > prefix.size() + 1 &&
        path.compare(0, prefix.size(), prefix) == 0 && path[prefix.size()] == '/') {
      path.erase(0, prefix.size() + 1);
      return true;
    }
    return false;
  };
  if (!strip_root(*norm, normalized_game_root_)) {
    strip_root(*norm, normalized_raw_game_root_);
  }

  if (allow_save_overlay && !save_root_.empty()) {
    std::filesystem::path candidate = save_root_ / *norm;
    std::error_code ec;
    if (std::filesystem::is_regular_file(candidate, ec)) {
      return candidate;
    }
  }

  if (auto it = game_index_.find(*norm); it != game_index_.end()) {
    return it->second;
  }
  return std::nullopt;
}

std::optional<std::filesystem::path> VirtualFileSystem::ResolveWrite(std::string_view guest_path) const {
  if (save_root_.empty()) {
    return std::nullopt;
  }
  auto norm = NormalizeGuestPath(guest_path);
  if (!norm.has_value()) {
    return std::nullopt;
  }
  return save_root_ / *norm;
}

bool VirtualFileSystem::WriteAtomic(std::string_view guest_path, const uint8_t *data, size_t size) const {
  auto dest = ResolveWrite(guest_path);
  if (!dest.has_value()) {
    return false;
  }

  std::error_code ec;
  std::filesystem::create_directories(dest->parent_path(), ec);
  if (ec) {
    return false;
  }

  std::filesystem::path tmp = *dest;
  tmp += ".tmp";

  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
      return false;
    }
    if (size > 0 && data != nullptr) {
      out.write(reinterpret_cast<const char *>(data), static_cast<std::streamsize>(size));
    }
    out.flush();
    if (!out.good()) {
      std::filesystem::remove(tmp, ec);
      return false;
    }
  }

  std::filesystem::rename(tmp, *dest, ec);
  if (ec) {
    std::filesystem::remove(tmp, ec);
    return false;
  }
  return true;
}

} // namespace batbricks::vfs
