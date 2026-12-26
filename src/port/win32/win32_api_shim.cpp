#include "port/graphics/d3dx_shader_compiler.hpp"
#include "port/win32/d3d9_dxvk_proxy.hpp"
#include "port/win32/dinput8_shim.hpp"
#include "port/win32/win32_api_shim.hpp"

#include "port/memory/handle_table.hpp"
#include "port/win32/compat_include/d3d9.h"
#include "port/win32/compat_include/shellapi.h"
#include "port/win32/compat_include/windows.h"
#include "port/win32/win32_queue.hpp"

#include <atomic>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <filesystem>
#include <mutex>
#include <pthread.h>
#include <string>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <unordered_map>
#include <vector>

#if defined(__linux__)
#include <xcb/xcb.h>
#endif

namespace batbricks::win32 {
namespace {

ShimRuntimeConfig g_cfg{};
memory::HandleTable g_handles;
MessageQueue g_msg_queue;

// Exact ABI layout of third_party/dxvk/include/native/wsi/native_xcb.h
struct DxvkXcbWindow {
  void *connection = nullptr;
  uint32_t window = 0;
  uint32_t width = 800;
  uint32_t height = 600;
  uint32_t minimized = 0;
};

#if defined(__linux__)
struct XcbApi {
  void *lib = nullptr;
  xcb_connection_t *(*connect)(const char *, int *) = nullptr;
  void (*disconnect)(xcb_connection_t *) = nullptr;
  int (*connection_has_error)(xcb_connection_t *) = nullptr;
  const xcb_setup_t *(*get_setup)(xcb_connection_t *) = nullptr;
  xcb_screen_iterator_t (*setup_roots_iterator)(const xcb_setup_t *) = nullptr;
  uint32_t (*generate_id)(xcb_connection_t *) = nullptr;
  xcb_void_cookie_t (*create_window)(xcb_connection_t *, uint8_t, xcb_window_t, xcb_window_t,
                                     int16_t, int16_t, uint16_t, uint16_t, uint16_t, uint16_t,
                                     xcb_visualid_t, uint32_t, const void *) = nullptr;
  xcb_void_cookie_t (*change_property)(xcb_connection_t *, uint8_t, xcb_window_t, xcb_atom_t,
                                       xcb_atom_t, uint8_t, uint32_t, const void *) = nullptr;
  xcb_void_cookie_t (*map_window)(xcb_connection_t *, xcb_window_t) = nullptr;
  xcb_void_cookie_t (*configure_window)(xcb_connection_t *, xcb_window_t, uint16_t, const void *) = nullptr;
  xcb_void_cookie_t (*destroy_window)(xcb_connection_t *, xcb_window_t) = nullptr;
  int (*flush)(xcb_connection_t *) = nullptr;
  xcb_generic_event_t *(*poll_for_event)(xcb_connection_t *) = nullptr;
  bool loaded = false;
  bool Load() {
    if (loaded) return lib != nullptr;
    loaded = true;
    lib = dlopen("libxcb.so.1", RTLD_LAZY | RTLD_LOCAL);
    if (!lib) return false;
    connect = reinterpret_cast<decltype(connect)>(dlsym(lib, "xcb_connect"));
    disconnect = reinterpret_cast<decltype(disconnect)>(dlsym(lib, "xcb_disconnect"));
    connection_has_error = reinterpret_cast<decltype(connection_has_error)>(dlsym(lib, "xcb_connection_has_error"));
    get_setup = reinterpret_cast<decltype(get_setup)>(dlsym(lib, "xcb_get_setup"));
    setup_roots_iterator = reinterpret_cast<decltype(setup_roots_iterator)>(dlsym(lib, "xcb_setup_roots_iterator"));
    generate_id = reinterpret_cast<decltype(generate_id)>(dlsym(lib, "xcb_generate_id"));
    create_window = reinterpret_cast<decltype(create_window)>(dlsym(lib, "xcb_create_window"));
    change_property = reinterpret_cast<decltype(change_property)>(dlsym(lib, "xcb_change_property"));
    map_window = reinterpret_cast<decltype(map_window)>(dlsym(lib, "xcb_map_window"));
    configure_window = reinterpret_cast<decltype(configure_window)>(dlsym(lib, "xcb_configure_window"));
    destroy_window = reinterpret_cast<decltype(destroy_window)>(dlsym(lib, "xcb_destroy_window"));
    flush = reinterpret_cast<decltype(flush)>(dlsym(lib, "xcb_flush"));
    poll_for_event = reinterpret_cast<decltype(poll_for_event)>(dlsym(lib, "xcb_poll_for_event"));
    if (!connect || !get_setup || !setup_roots_iterator || !generate_id || !create_window || !map_window || !flush) {
      dlclose(lib);
      lib = nullptr;
      return false;
    }
    return true;
  }
};
XcbApi g_xcb;
#endif

DxvkXcbWindow *g_primary_window = nullptr;
void *g_dxvk_d3d9_lib = nullptr;
InputSharedState g_input_state;

void PumpNativeWindowEvents() {
#if defined(__linux__)
  if (!g_primary_window || !g_primary_window->connection || !g_xcb.poll_for_event) return;
  auto *conn = static_cast<xcb_connection_t *>(g_primary_window->connection);
  while (xcb_generic_event_t *ev = g_xcb.poll_for_event(conn)) {
    const uint8_t type = ev->response_type & 0x7fu;
    if (type == XCB_CONFIGURE_NOTIFY) {
      auto *cfg = reinterpret_cast<xcb_configure_notify_event_t *>(ev);
      if (cfg->width > 0 && cfg->height > 0) {
        g_primary_window->width = cfg->width;
        g_primary_window->height = cfg->height;
      }
    } else if (type == XCB_KEY_PRESS) {
      auto *kp = reinterpret_cast<xcb_key_press_event_t *>(ev);
      g_input_state.SetXcbKey(kp->detail, true);
    } else if (type == XCB_KEY_RELEASE) {
      auto *kr = reinterpret_cast<xcb_key_release_event_t *>(ev);
      g_input_state.SetXcbKey(kr->detail, false);
    } else if (type == XCB_BUTTON_PRESS) {
      auto *bp = reinterpret_cast<xcb_button_press_event_t *>(ev);
      g_input_state.SetXcbMouseButton(bp->detail, true);
    } else if (type == XCB_BUTTON_RELEASE) {
      auto *br = reinterpret_cast<xcb_button_release_event_t *>(ev);
      g_input_state.SetXcbMouseButton(br->detail, false);
    } else if (type == XCB_MOTION_NOTIFY) {
      auto *mm = reinterpret_cast<xcb_motion_notify_event_t *>(ev);
      g_input_state.SetMousePosition(mm->event_x, mm->event_y);
    } else if (type == XCB_FOCUS_OUT) {
      g_input_state.ClearAllKeys();
    } else if (type == XCB_DESTROY_NOTIFY) {
      GuestMsg gm{};
      gm.message = wm::kQuit;
      gm.wparam = 0;
      g_msg_queue.Post(gm);
    }
    std::free(ev);
  }
#endif
}

thread_local DWORD g_last_error = ERROR_SUCCESS;
std::atomic<uint64_t> g_trap_count{0};
std::mutex g_log_mu;
std::unordered_map<std::string, uint64_t> g_trap_hits;
std::unordered_map<std::string, uint64_t> g_stub_hits;

constexpr uint16_t kTagFile = memory::HandleTag::kFile;
constexpr uint16_t kTagFind = memory::HandleTag::kFindHandle;
constexpr uint16_t kTagEvent = memory::HandleTag::kEvent;
constexpr uint16_t kTagMutex = memory::HandleTag::kMutex;
constexpr uint16_t kTagSemaphore = 9;
constexpr uint16_t kTagThread = memory::HandleTag::kThread;

struct PosixFileHandle {
  int fd = -1;
  bool writable = false;
};

struct FindHandle {
  std::vector<std::filesystem::directory_entry> entries;
  size_t index = 0;
};

struct SyncHandle {
  pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
  pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
  bool manual_reset = false;
  bool signaled = false;
  int count = 0;
};

struct ThreadHandle {
  pthread_t tid{};
  LPTHREAD_START_ROUTINE fn = nullptr;
  LPVOID param = nullptr;
  DWORD exit_code = 0;
  bool started = false;
  bool finished = false;
};

void LogStubCall(const char *api) {
  std::lock_guard<std::mutex> lock(g_log_mu);
  uint64_t &cnt = g_stub_hits[api];
  ++cnt;
  if (cnt == 1 || cnt == 100) {
    std::fprintf(stderr, "[bat-bricks:win32] API shim '%s' invoked (count=%llu)\n", api,
                 static_cast<unsigned long long>(cnt));
  }
}

uint32_t HandleToId(HANDLE h) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(h)); }
HANDLE IdToHandle(uint32_t id) { return reinterpret_cast<HANDLE>(static_cast<uintptr_t>(id)); }

std::filesystem::path ResolvePath(LPCSTR path, bool for_write) {
  if (path == nullptr || *path == '\0') {
    return {};
  }
  if (g_cfg.vfs != nullptr) {
    if (for_write) {
      if (auto dst = g_cfg.vfs->ResolveWrite(path); dst.has_value()) {
        return *dst;
      }
    } else if (auto found = g_cfg.vfs->ResolveRead(path, true); found.has_value()) {
      return *found;
    }
  }
  std::string norm(path);
  for (char &ch : norm) {
    if (ch == '\\') {
      ch = '/';
    }
  }
  if (norm.size() >= 2 && norm[1] == ':') {
    norm = norm.substr(2);
  }
  while (!norm.empty() && norm.front() == '/') {
    norm.erase(norm.begin());
  }
  if (!g_cfg.game_dir.empty()) {
    auto candidate = g_cfg.game_dir / norm;
    if (std::filesystem::exists(candidate)) {
      return candidate;
    }
  }
  return for_write && !g_cfg.save_dir.empty() ? (g_cfg.save_dir / norm) : std::filesystem::path(norm);
}

void UnixTimeToFileTime(time_t t, FILETIME *ft) {
  if (ft == nullptr) {
    return;
  }
  const uint64_t ticks = (static_cast<uint64_t>(t) + 11644473600ULL) * 10000000ULL;
  ft->dwLowDateTime = static_cast<DWORD>(ticks & 0xFFFFFFFFULL);
  ft->dwHighDateTime = static_cast<DWORD>(ticks >> 32);
}

uint64_t MonotonicNs() {
  struct timespec ts {};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<uint64_t>(ts.tv_sec) * 1000000000ULL + static_cast<uint64_t>(ts.tv_nsec);
}

void *ThreadTrampoline(void *arg) {
  auto *th = static_cast<ThreadHandle *>(arg);
  if (th != nullptr && th->fn != nullptr) {
    th->exit_code = th->fn(th->param);
    th->finished = true;
  }
  return nullptr;
}

} // namespace

void InitializeWin32Shim(const ShimRuntimeConfig &config) {
  g_cfg = config;
  g_last_error = ERROR_SUCCESS;
}

void ShutdownWin32Shim() {
  std::lock_guard<std::mutex> lock(g_log_mu);
  if (!g_trap_hits.empty()) {
    std::fprintf(stderr, "[bat-bricks:trap-summary] %zu unique trap(s), %llu total hit(s)\n",
                 g_trap_hits.size(), static_cast<unsigned long long>(g_trap_count.load()));
  }
}

uint64_t UnresolvedTrapCount() { return g_trap_count.load(); }

bool InstallPeTextTrampolines(uint32_t text_va, uint32_t text_size, const PeTextTrampoline *entries, size_t count) {
  if (sizeof(void *) != 4u || text_va == 0u || text_size == 0u || entries == nullptr) {
    return false;
  }
  const uintptr_t map_addr = static_cast<uintptr_t>(text_va) & ~uintptr_t(0xfffu);
  size_t map_len = ((static_cast<size_t>(text_va) - map_addr) + text_size + 0xfffu) & ~size_t(0xfffu);
  // Stop cleanly before the ELF header/orig .rdata page at 0x0084f000 so MAP_FIXED_NOREPLACE succeeds.
  constexpr uintptr_t kOrigTextCeiling = 0x0084f000u;
  if (map_addr < kOrigTextCeiling && map_addr + map_len > kOrigTextCeiling) {
    map_len = kOrigTextCeiling - map_addr;
  }
  void *mapped = mmap(reinterpret_cast<void *>(map_addr), map_len, PROT_READ | PROT_WRITE | PROT_EXEC,
                      MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  if (mapped == MAP_FAILED) {
    std::fprintf(stderr, "[bat-bricks] WARN: mmap PE .text trampoline arena @ 0x%08x (%zu B) failed: %s\n",
                 text_va, map_len, std::strerror(errno));
    return false;
  }
  // Fill with INT3 (0xCC) so any unmapped PE .text indirect jump traps immediately.
  std::memset(mapped, 0xCC, map_len);
  size_t installed = 0;
  for (size_t i = 0; i < count; ++i) {
    const uintptr_t src = static_cast<uintptr_t>(entries[i].pe_va);
    const uintptr_t dst = reinterpret_cast<uintptr_t>(entries[i].elf_fn);
    if (src < map_addr || src + 5u > map_addr + map_len || dst == 0u) {
      continue;
    }
    auto *patch = reinterpret_cast<uint8_t *>(src);
    const int32_t rel = static_cast<int32_t>(dst - (src + 5u));
    patch[0] = 0xE9u; // JMP rel32
    std::memcpy(patch + 1, &rel, 4);
    ++installed;
  }
  mprotect(mapped, map_len, PROT_READ | PROT_EXEC);
  std::fprintf(stderr, "[bat-bricks] Installed %zu/%zu PE .text trampolines @ 0x%08x..0x%08x\n",
               installed, count, text_va, text_va + text_size);
  return true;
}

} // namespace batbricks::win32

using namespace batbricks::win32;

extern "C" {

void batbricks_log_unresolved_trap(const char *sym_name, uint32_t hint_va) {
  g_trap_count.fetch_add(1);
  std::lock_guard<std::mutex> lock(g_log_mu);
  uint64_t &cnt = g_trap_hits[sym_name ? sym_name : "<null>"];
  ++cnt;
  if (cnt <= 3 || (cnt % 1000) == 0) {
    std::fprintf(stderr, "[bat-bricks:TRAP] unresolved symbol '%s' (va=0x%08x, hits=%llu)\n",
                 sym_name ? sym_name : "<null>", hint_va, static_cast<unsigned long long>(cnt));
  }
}

void __cdecl _invalid_parameter_noinfo(void) {
  std::fprintf(stderr, "[bat-bricks:crt] _invalid_parameter_noinfo()\n");
}
void __cdecl __invalid_parameter_noinfo(void) { _invalid_parameter_noinfo(); }

int __cdecl memmove_s(void *dst, size_t dst_size, const void *src, size_t count) {
  if (!dst || !src || count > dst_size) return 22;
  std::memmove(dst, src, count);
  return 0;
}

DWORD WINAPI GetLastError(void) { return g_last_error; }
void WINAPI SetLastError(DWORD err) { g_last_error = err; }
void WINAPI DebugBreak(void) { LogStubCall("DebugBreak"); }

HANDLE WINAPI CreateFileA(LPCSTR name, DWORD access, DWORD /*share*/, LPSECURITY_ATTRIBUTES /*sa*/,
                          DWORD creation, DWORD /*flags*/, HANDLE /*tmpl*/) {
  const bool write_mode = (access & GENERIC_WRITE) != 0;
  const auto resolved = ResolvePath(name, write_mode);
  int oflags = write_mode ? ((access & GENERIC_READ) ? O_RDWR : O_WRONLY) : O_RDONLY;
  if (creation == CREATE_ALWAYS) {
    oflags |= O_CREAT | O_TRUNC;
  } else if (creation == CREATE_NEW) {
    oflags |= O_CREAT | O_EXCL;
  } else if (creation == OPEN_ALWAYS) {
    oflags |= O_CREAT;
  } else if (creation == TRUNCATE_EXISTING) {
    oflags |= O_TRUNC;
  }
  if (write_mode && !resolved.parent_path().empty()) {
    std::error_code ec;
    std::filesystem::create_directories(resolved.parent_path(), ec);
  }
  const int fd = ::open(resolved.c_str(), oflags, 0644);
  if (fd < 0) {
    g_last_error = (errno == ENOENT) ? ERROR_FILE_NOT_FOUND : ERROR_INVALID_PARAMETER;
    return INVALID_HANDLE_VALUE;
  }
  auto *fh = new PosixFileHandle{fd, write_mode};
  const uint32_t id = g_handles.Register(fh, kTagFile);
  g_last_error = ERROR_SUCCESS;
  return IdToHandle(id);
}

BOOL WINAPI ReadFile(HANDLE h, LPVOID buf, DWORD to_read, LPDWORD read, LPOVERLAPPED /*ov*/) {
  auto *fh = g_handles.Get<PosixFileHandle>(HandleToId(h), kTagFile);
  if (fh == nullptr || buf == nullptr) {
    g_last_error = ERROR_INVALID_PARAMETER;
    return FALSE;
  }
  const ssize_t n = ::read(fh->fd, buf, to_read);
  if (n < 0) {
    if (read) *read = 0;
    return FALSE;
  }
  if (read) *read = static_cast<DWORD>(n);
  return TRUE;
}

BOOL WINAPI WriteFile(HANDLE h, LPCVOID buf, DWORD to_write, LPDWORD written, LPOVERLAPPED /*ov*/) {
  auto *fh = g_handles.Get<PosixFileHandle>(HandleToId(h), kTagFile);
  if (fh == nullptr || buf == nullptr) {
    g_last_error = ERROR_INVALID_PARAMETER;
    return FALSE;
  }
  const ssize_t n = ::write(fh->fd, buf, to_write);
  if (n < 0) {
    if (written) *written = 0;
    return FALSE;
  }
  if (written) *written = static_cast<DWORD>(n);
  return TRUE;
}

DWORD WINAPI SetFilePointer(HANDLE h, LONG dist, LPLONG high, DWORD method) {
  auto *fh = g_handles.Get<PosixFileHandle>(HandleToId(h), kTagFile);
  if (fh == nullptr) return INVALID_SET_FILE_POINTER;
  int whence = (method == FILE_CURRENT) ? SEEK_CUR : (method == FILE_END ? SEEK_END : SEEK_SET);
  int64_t off = static_cast<int64_t>(static_cast<uint32_t>(dist));
  if (high != nullptr) {
    off |= (static_cast<int64_t>(*high) << 32);
  } else {
    off = static_cast<int64_t>(dist);
  }
  const off64_t res = ::lseek64(fh->fd, off, whence);
  if (res < 0) return INVALID_SET_FILE_POINTER;
  if (high != nullptr) *high = static_cast<LONG>(res >> 32);
  return static_cast<DWORD>(res & 0xFFFFFFFFULL);
}

BOOL WINAPI SetFilePointerEx(HANDLE h, LARGE_INTEGER dist, PLARGE_INTEGER new_pos, DWORD method) {
  auto *fh = g_handles.Get<PosixFileHandle>(HandleToId(h), kTagFile);
  if (fh == nullptr) return FALSE;
  int whence = (method == FILE_CURRENT) ? SEEK_CUR : (method == FILE_END ? SEEK_END : SEEK_SET);
  const off64_t res = ::lseek64(fh->fd, dist.QuadPart, whence);
  if (res < 0) return FALSE;
  if (new_pos != nullptr) new_pos->QuadPart = res;
  return TRUE;
}

DWORD WINAPI GetFileSize(HANDLE h, LPDWORD high) {
  auto *fh = g_handles.Get<PosixFileHandle>(HandleToId(h), kTagFile);
  if (fh == nullptr) return INVALID_FILE_ATTRIBUTES;
  struct stat64 st {};
  if (::fstat64(fh->fd, &st) != 0) return INVALID_FILE_ATTRIBUTES;
  if (high != nullptr) *high = static_cast<DWORD>(static_cast<uint64_t>(st.st_size) >> 32);
  return static_cast<DWORD>(static_cast<uint64_t>(st.st_size) & 0xFFFFFFFFULL);
}

BOOL WINAPI CloseHandle(HANDLE h) {
  if (h == nullptr || h == INVALID_HANDLE_VALUE) return FALSE;
  const uint32_t id = HandleToId(h);
  if (auto *fh = g_handles.Get<PosixFileHandle>(id, kTagFile)) {
    ::close(fh->fd);
    delete fh;
    return g_handles.Release(id, kTagFile) ? TRUE : FALSE;
  }
  if (auto *sh = g_handles.Get<SyncHandle>(id, kTagEvent)) {
    pthread_cond_destroy(&sh->cv);
    pthread_mutex_destroy(&sh->mu);
    delete sh;
    return g_handles.Release(id, kTagEvent) ? TRUE : FALSE;
  }
  if (auto *sh = g_handles.Get<SyncHandle>(id, kTagMutex)) {
    pthread_mutex_destroy(&sh->mu);
    delete sh;
    return g_handles.Release(id, kTagMutex) ? TRUE : FALSE;
  }
  if (auto *sh = g_handles.Get<SyncHandle>(id, kTagSemaphore)) {
    pthread_cond_destroy(&sh->cv);
    pthread_mutex_destroy(&sh->mu);
    delete sh;
    return g_handles.Release(id, kTagSemaphore) ? TRUE : FALSE;
  }
  if (auto *th = g_handles.Get<ThreadHandle>(id, kTagThread)) {
    delete th;
    return g_handles.Release(id, kTagThread) ? TRUE : FALSE;
  }
  return FALSE;
}

BOOL WINAPI DeleteFileA(LPCSTR path) {
  std::error_code ec;
  return std::filesystem::remove(ResolvePath(path, true), ec) ? TRUE : FALSE;
}

BOOL WINAPI MoveFileA(LPCSTR src, LPCSTR dst) {
  std::error_code ec;
  std::filesystem::rename(ResolvePath(src, true), ResolvePath(dst, true), ec);
  return !ec ? TRUE : FALSE;
}

BOOL WINAPI CopyFileA(LPCSTR src, LPCSTR dst, BOOL fail_if_exists) {
  std::error_code ec;
  const auto opt = fail_if_exists ? std::filesystem::copy_options::none
                                  : std::filesystem::copy_options::overwrite_existing;
  return std::filesystem::copy_file(ResolvePath(src, false), ResolvePath(dst, true), opt, ec) ? TRUE : FALSE;
}

BOOL WINAPI CreateDirectoryA(LPCSTR path, LPSECURITY_ATTRIBUTES /*sa*/) {
  std::error_code ec;
  const auto p = ResolvePath(path, true);
  if (std::filesystem::exists(p, ec)) {
    g_last_error = ERROR_ALREADY_EXISTS;
    return FALSE;
  }
  return std::filesystem::create_directories(p, ec) ? TRUE : FALSE;
}

DWORD WINAPI GetFileAttributesA(LPCSTR path) {
  struct stat64 st {};
  const auto p = ResolvePath(path, false);
  if (::stat64(p.c_str(), &st) != 0) {
    g_last_error = ERROR_FILE_NOT_FOUND;
    return INVALID_FILE_ATTRIBUTES;
  }
  return S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
}

BOOL WINAPI GetFileAttributesExA(LPCSTR path, GET_FILEEX_INFO_LEVELS /*level*/, LPVOID info) {
  if (info == nullptr) return FALSE;
  struct stat64 st {};
  const auto p = ResolvePath(path, false);
  if (::stat64(p.c_str(), &st) != 0) return FALSE;
  auto *out = static_cast<WIN32_FILE_ATTRIBUTE_DATA *>(info);
  out->dwFileAttributes = S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
  UnixTimeToFileTime(st.st_ctime, &out->ftCreationTime);
  UnixTimeToFileTime(st.st_atime, &out->ftLastAccessTime);
  UnixTimeToFileTime(st.st_mtime, &out->ftLastWriteTime);
  out->nFileSizeHigh = static_cast<DWORD>(static_cast<uint64_t>(st.st_size) >> 32);
  out->nFileSizeLow = static_cast<DWORD>(static_cast<uint64_t>(st.st_size) & 0xFFFFFFFFULL);
  return TRUE;
}

BOOL WINAPI SetFileAttributesA(LPCSTR /*path*/, DWORD /*attrs*/) { return TRUE; }

HANDLE WINAPI FindFirstFileA(LPCSTR pattern, LPWIN32_FIND_DATAA data) {
  if (pattern == nullptr || data == nullptr) return INVALID_HANDLE_VALUE;
  std::string pat(pattern);
  for (char &ch : pat) {
    if (ch == '\\') ch = '/';
  }
  std::filesystem::path p(pat);
  auto dir = ResolvePath(p.parent_path().c_str(), false);
  if (dir.empty()) dir = g_cfg.game_dir.empty() ? std::filesystem::current_path() : g_cfg.game_dir;
  auto *fh = new FindHandle{};
  std::error_code ec;
  if (std::filesystem::is_directory(dir, ec)) {
    for (const auto &entry : std::filesystem::directory_iterator(dir, ec)) {
      fh->entries.push_back(entry);
    }
  }
  if (fh->entries.empty()) {
    delete fh;
    g_last_error = ERROR_FILE_NOT_FOUND;
    return INVALID_HANDLE_VALUE;
  }
  const uint32_t id = g_handles.Register(fh, kTagFind);
  HANDLE h = IdToHandle(id);
  if (!FindNextFileA(h, data)) {
    FindClose(h);
    return INVALID_HANDLE_VALUE;
  }
  return h;
}

BOOL WINAPI FindNextFileA(HANDLE h, LPWIN32_FIND_DATAA data) {
  auto *fh = g_handles.Get<FindHandle>(HandleToId(h), kTagFind);
  if (fh == nullptr || data == nullptr || fh->index >= fh->entries.size()) return FALSE;
  const auto &e = fh->entries[fh->index++];
  std::memset(data, 0, sizeof(*data));
  std::error_code ec;
  data->dwFileAttributes = e.is_directory(ec) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
  if (e.is_regular_file(ec)) {
    const uint64_t sz = e.file_size(ec);
    data->nFileSizeHigh = static_cast<DWORD>(sz >> 32);
    data->nFileSizeLow = static_cast<DWORD>(sz & 0xFFFFFFFFULL);
  }
  const auto name = e.path().filename().string();
  std::strncpy(data->cFileName, name.c_str(), MAX_PATH - 1);
  return TRUE;
}

BOOL WINAPI FindClose(HANDLE h) {
  const uint32_t id = HandleToId(h);
  auto *fh = g_handles.Get<FindHandle>(id, kTagFind);
  if (fh == nullptr) return FALSE;
  delete fh;
  return g_handles.Release(id, kTagFind) ? TRUE : FALSE;
}

DWORD WINAPI GetCurrentDirectoryA(DWORD len, LPSTR buf) {
  const std::string cwd = (!g_cfg.game_dir.empty() ? g_cfg.game_dir : std::filesystem::current_path()).string();
  if (buf == nullptr || len == 0) return static_cast<DWORD>(cwd.size() + 1);
  std::strncpy(buf, cwd.c_str(), len - 1);
  buf[len - 1] = '\0';
  return static_cast<DWORD>(std::strlen(buf));
}

BOOL WINAPI SetCurrentDirectoryA(LPCSTR path) {
  return (path != nullptr && ::chdir(path) == 0) ? TRUE : FALSE;
}

DWORD WINAPI ExpandEnvironmentStringsA(LPCSTR src, LPSTR dst, DWORD size) {
  if (src == nullptr || dst == nullptr || size == 0) return 0;
  std::strncpy(dst, src, size - 1);
  dst[size - 1] = '\0';
  return static_cast<DWORD>(std::strlen(dst) + 1);
}

DWORD WINAPI GetModuleFileNameA(HMODULE /*mod*/, LPSTR buf, DWORD size) {
  if (buf == nullptr || size == 0) return 0;
  const auto exe = (!g_cfg.game_dir.empty() ? (g_cfg.game_dir / "LEGOBatman.exe")
                                            : std::filesystem::path("LEGOBatman.exe"))
                       .string();
  std::strncpy(buf, exe.c_str(), size - 1);
  buf[size - 1] = '\0';
  return static_cast<DWORD>(std::strlen(buf));
}

HMODULE WINAPI GetModuleHandleA(LPCSTR /*name*/) { return reinterpret_cast<HMODULE>(0x1u); }
HMODULE WINAPI LoadLibraryA(LPCSTR name) { LogStubCall(name ? name : "LoadLibraryA"); return nullptr; }
HMODULE WINAPI LoadLibraryW(LPCWSTR /*name*/) { LogStubCall("LoadLibraryW"); return nullptr; }
FARPROC WINAPI GetProcAddress(HMODULE /*mod*/, LPCSTR name) { LogStubCall(name ? name : "GetProcAddress"); return nullptr; }
BOOL WINAPI FreeLibrary(HMODULE /*mod*/) { return TRUE; }

void WINAPI InitializeCriticalSection(LPCRITICAL_SECTION cs) {
  if (cs == nullptr) return;
  std::memset(cs, 0, sizeof(*cs));
  auto *mu = new pthread_mutex_t;
  pthread_mutexattr_t attr;
  pthread_mutexattr_init(&attr);
  pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
  pthread_mutex_init(mu, &attr);
  pthread_mutexattr_destroy(&attr);
  cs->DebugInfo = mu;
  cs->LockCount = -1;
}

void WINAPI EnterCriticalSection(LPCRITICAL_SECTION cs) {
  if (cs == nullptr) return;
  if (cs->DebugInfo == nullptr) InitializeCriticalSection(cs);
  pthread_mutex_lock(static_cast<pthread_mutex_t *>(cs->DebugInfo));
  ++cs->LockCount;
  ++cs->RecursionCount;
}

void WINAPI LeaveCriticalSection(LPCRITICAL_SECTION cs) {
  if (cs == nullptr || cs->DebugInfo == nullptr) return;
  --cs->RecursionCount;
  --cs->LockCount;
  pthread_mutex_unlock(static_cast<pthread_mutex_t *>(cs->DebugInfo));
}

void WINAPI DeleteCriticalSection(LPCRITICAL_SECTION cs) {
  if (cs == nullptr || cs->DebugInfo == nullptr) return;
  auto *mu = static_cast<pthread_mutex_t *>(cs->DebugInfo);
  pthread_mutex_destroy(mu);
  delete mu;
  cs->DebugInfo = nullptr;
}

HANDLE WINAPI CreateEventA(LPSECURITY_ATTRIBUTES /*sa*/, BOOL manual_reset, BOOL initial, LPCSTR /*name*/) {
  auto *sh = new SyncHandle{};
  sh->manual_reset = manual_reset != 0;
  sh->signaled = initial != 0;
  return IdToHandle(g_handles.Register(sh, kTagEvent));
}

BOOL WINAPI SetEvent(HANDLE h) {
  auto *sh = g_handles.Get<SyncHandle>(HandleToId(h), kTagEvent);
  if (sh == nullptr) return FALSE;
  pthread_mutex_lock(&sh->mu);
  sh->signaled = true;
  pthread_cond_broadcast(&sh->cv);
  pthread_mutex_unlock(&sh->mu);
  return TRUE;
}

BOOL WINAPI ResetEvent(HANDLE h) {
  auto *sh = g_handles.Get<SyncHandle>(HandleToId(h), kTagEvent);
  if (sh == nullptr) return FALSE;
  pthread_mutex_lock(&sh->mu);
  sh->signaled = false;
  pthread_mutex_unlock(&sh->mu);
  return TRUE;
}

HANDLE WINAPI CreateMutexA(LPSECURITY_ATTRIBUTES /*sa*/, BOOL /*initial_owner*/, LPCSTR /*name*/) {
  auto *sh = new SyncHandle{};
  g_last_error = ERROR_SUCCESS;
  return IdToHandle(g_handles.Register(sh, kTagMutex));
}

BOOL WINAPI ReleaseMutex(HANDLE h) {
  auto *sh = g_handles.Get<SyncHandle>(HandleToId(h), kTagMutex);
  return sh != nullptr ? TRUE : FALSE;
}

HANDLE WINAPI CreateSemaphoreA(LPSECURITY_ATTRIBUTES /*sa*/, LONG initial, LONG /*max_cnt*/, LPCSTR /*name*/) {
  auto *sh = new SyncHandle{};
  sh->count = static_cast<int>(initial);
  return IdToHandle(g_handles.Register(sh, kTagSemaphore));
}

BOOL WINAPI ReleaseSemaphore(HANDLE h, LONG rel_cnt, LPLONG prev_cnt) {
  auto *sh = g_handles.Get<SyncHandle>(HandleToId(h), kTagSemaphore);
  if (sh == nullptr) return FALSE;
  pthread_mutex_lock(&sh->mu);
  if (prev_cnt != nullptr) *prev_cnt = sh->count;
  sh->count += static_cast<int>(rel_cnt);
  pthread_cond_broadcast(&sh->cv);
  pthread_mutex_unlock(&sh->mu);
  return TRUE;
}

HANDLE WINAPI CreateThread(LPSECURITY_ATTRIBUTES /*sa*/, SIZE_T /*stack_size*/, LPTHREAD_START_ROUTINE fn,
                           LPVOID param, DWORD flags, LPDWORD tid) {
  auto *th = new ThreadHandle{};
  th->fn = fn;
  th->param = param;
  const uint32_t id = g_handles.Register(th, kTagThread);
  if (tid != nullptr) *tid = id;
  if ((flags & CREATE_SUSPENDED) == 0) {
    th->started = true;
    pthread_create(&th->tid, nullptr, ThreadTrampoline, th);
    pthread_detach(th->tid);
  }
  return IdToHandle(id);
}

DWORD WINAPI ResumeThread(HANDLE h) {
  auto *th = g_handles.Get<ThreadHandle>(HandleToId(h), kTagThread);
  if (th == nullptr) return 0xFFFFFFFFu;
  if (!th->started) {
    th->started = true;
    pthread_create(&th->tid, nullptr, ThreadTrampoline, th);
    pthread_detach(th->tid);
  }
  return 1;
}

DWORD WINAPI SuspendThread(HANDLE /*h*/) { return 0; }
BOOL WINAPI SetThreadPriority(HANDLE /*h*/, INT /*prio*/) { return TRUE; }
BOOL WINAPI GetExitCodeThread(HANDLE h, LPDWORD code) {
  auto *th = g_handles.Get<ThreadHandle>(HandleToId(h), kTagThread);
  if (th == nullptr || code == nullptr) return FALSE;
  *code = th->finished ? th->exit_code : 259u; /* STILL_ACTIVE */
  return TRUE;
}

DWORD WINAPI WaitForSingleObject(HANDLE h, DWORD ms) {
  if (auto *sh = g_handles.Get<SyncHandle>(HandleToId(h), kTagEvent)) {
    pthread_mutex_lock(&sh->mu);
    if (!sh->signaled && ms == 0) {
      pthread_mutex_unlock(&sh->mu);
      return WAIT_TIMEOUT;
    }
    while (!sh->signaled) {
      if (ms == INFINITE) {
        pthread_cond_wait(&sh->cv, &sh->mu);
      } else {
        struct timespec ts {};
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec += ms / 1000u;
        ts.tv_nsec += static_cast<long>((ms % 1000u) * 1000000u);
        if (ts.tv_nsec >= 1000000000L) {
          ts.tv_sec += 1;
          ts.tv_nsec -= 1000000000L;
        }
        if (pthread_cond_timedwait(&sh->cv, &sh->mu, &ts) == ETIMEDOUT) {
          pthread_mutex_unlock(&sh->mu);
          return WAIT_TIMEOUT;
        }
      }
    }
    if (!sh->manual_reset) sh->signaled = false;
    pthread_mutex_unlock(&sh->mu);
    return WAIT_OBJECT_0;
  }
  if (auto *sh = g_handles.Get<SyncHandle>(HandleToId(h), kTagSemaphore)) {
    pthread_mutex_lock(&sh->mu);
    if (sh->count <= 0 && ms == 0) {
      pthread_mutex_unlock(&sh->mu);
      return WAIT_TIMEOUT;
    }
    while (sh->count <= 0) {
      pthread_cond_wait(&sh->cv, &sh->mu);
    }
    --sh->count;
    pthread_mutex_unlock(&sh->mu);
    return WAIT_OBJECT_0;
  }
  return WAIT_OBJECT_0;
}

DWORD WINAPI WaitForMultipleObjects(DWORD count, const HANDLE *handles, BOOL /*wait_all*/, DWORD ms) {
  if (count == 0 || handles == nullptr) return WAIT_FAILED;
  return WaitForSingleObject(handles[0], ms);
}

DWORD WINAPI WaitForMultipleObjectsEx(DWORD count, const HANDLE *handles, BOOL wait_all, DWORD ms, BOOL /*alertable*/) {
  return WaitForMultipleObjects(count, handles, wait_all, ms);
}

DWORD WINAPI GetCurrentThreadId(void) { return static_cast<DWORD>(static_cast<uintptr_t>(pthread_self())); }
HANDLE WINAPI GetCurrentThread(void) { return reinterpret_cast<HANDLE>(0xFFFFFFFEu); }
HANDLE WINAPI GetCurrentProcess(void) { return reinterpret_cast<HANDLE>(0xFFFFFFFFu); }
DWORD_PTR WINAPI SetThreadAffinityMask(HANDLE /*th*/, DWORD_PTR mask) { return mask ? mask : 1u; }
BOOL WINAPI GetProcessAffinityMask(HANDLE /*proc*/, DWORD_PTR *pm, DWORD_PTR *sm) {
  if (pm) *pm = 1u;
  if (sm) *sm = 1u;
  return TRUE;
}
BOOL WINAPI SetProcessAffinityMask(HANDLE /*proc*/, DWORD_PTR /*mask*/) { return TRUE; }
void WINAPI Sleep(DWORD ms) { ::usleep(static_cast<useconds_t>(ms) * 1000u); }

BOOL WINAPI QueryPerformanceCounter(LARGE_INTEGER *out) {
  if (out == nullptr) return FALSE;
  out->QuadPart = static_cast<LONGLONG>(MonotonicNs());
  return TRUE;
}
BOOL WINAPI QueryPerformanceFrequency(LARGE_INTEGER *out) {
  if (out == nullptr) return FALSE;
  out->QuadPart = 1000000000LL;
  return TRUE;
}
DWORD WINAPI GetTickCount(void) { return static_cast<DWORD>(MonotonicNs() / 1000000ULL); }
DWORD WINAPI timeGetTime(void) { return GetTickCount(); }
UINT WINAPI timeSetEvent(UINT /*delay*/, UINT /*res*/, LPVOID /*cb*/, DWORD_PTR /*user*/, UINT /*fu*/) {
  LogStubCall("timeSetEvent");
  return 1u;
}
UINT WINAPI timeKillEvent(UINT /*id*/) { return 0u; }

void WINAPI GetLocalTime(LPSYSTEMTIME st) {
  if (st == nullptr) return;
  const time_t now = ::time(nullptr);
  struct tm t {};
  localtime_r(&now, &t);
  st->wYear = static_cast<WORD>(t.tm_year + 1900);
  st->wMonth = static_cast<WORD>(t.tm_mon + 1);
  st->wDayOfWeek = static_cast<WORD>(t.tm_wday);
  st->wDay = static_cast<WORD>(t.tm_mday);
  st->wHour = static_cast<WORD>(t.tm_hour);
  st->wMinute = static_cast<WORD>(t.tm_min);
  st->wSecond = static_cast<WORD>(t.tm_sec);
  st->wMilliseconds = 0;
}

void WINAPI GetSystemTime(LPSYSTEMTIME st) {
  if (st == nullptr) return;
  const time_t now = ::time(nullptr);
  struct tm t {};
  gmtime_r(&now, &t);
  st->wYear = static_cast<WORD>(t.tm_year + 1900);
  st->wMonth = static_cast<WORD>(t.tm_mon + 1);
  st->wDayOfWeek = static_cast<WORD>(t.tm_wday);
  st->wDay = static_cast<WORD>(t.tm_mday);
  st->wHour = static_cast<WORD>(t.tm_hour);
  st->wMinute = static_cast<WORD>(t.tm_min);
  st->wSecond = static_cast<WORD>(t.tm_sec);
  st->wMilliseconds = 0;
}

BOOL WINAPI FileTimeToLocalFileTime(const FILETIME *ft, LPFILETIME local_ft) {
  if (!ft || !local_ft) return FALSE;
  *local_ft = *ft;
  return TRUE;
}

BOOL WINAPI FileTimeToSystemTime(const FILETIME *ft, LPSYSTEMTIME st) {
  if (!ft || !st) return FALSE;
  const uint64_t ticks = (static_cast<uint64_t>(ft->dwHighDateTime) << 32) | ft->dwLowDateTime;
  const time_t sec = (ticks / 10000000ULL > 11644473600ULL) ? static_cast<time_t>(ticks / 10000000ULL - 11644473600ULL) : 0;
  struct tm t {};
  gmtime_r(&sec, &t);
  st->wYear = static_cast<WORD>(t.tm_year + 1900);
  st->wMonth = static_cast<WORD>(t.tm_mon + 1);
  st->wDayOfWeek = static_cast<WORD>(t.tm_wday);
  st->wDay = static_cast<WORD>(t.tm_mday);
  st->wHour = static_cast<WORD>(t.tm_hour);
  st->wMinute = static_cast<WORD>(t.tm_min);
  st->wSecond = static_cast<WORD>(t.tm_sec);
  st->wMilliseconds = 0;
  return TRUE;
}

BOOL WINAPI SystemTimeToFileTime(const SYSTEMTIME *st, LPFILETIME ft) {
  if (!st || !ft) return FALSE;
  struct tm t {};
  t.tm_year = st->wYear - 1900;
  t.tm_mon = st->wMonth - 1;
  t.tm_mday = st->wDay;
  t.tm_hour = st->wHour;
  t.tm_min = st->wMinute;
  t.tm_sec = st->wSecond;
  UnixTimeToFileTime(timegm(&t), ft);
  return TRUE;
}

int WINAPI GetDateFormatA(LCID /*loc*/, DWORD /*flags*/, const SYSTEMTIME *date, LPCSTR /*fmt*/, LPSTR buf, int cch) {
  SYSTEMTIME st{};
  if (date) st = *date;
  else GetLocalTime(&st);
  const int n = std::snprintf(buf, cch > 0 ? static_cast<size_t>(cch) : 0u, "%04u-%02u-%02u", st.wYear, st.wMonth, st.wDay);
  return n + 1;
}

int WINAPI GetTimeFormatA(LCID /*loc*/, DWORD /*flags*/, const SYSTEMTIME *tm_in, LPCSTR /*fmt*/, LPSTR buf, int cch) {
  SYSTEMTIME st{};
  if (tm_in) st = *tm_in;
  else GetLocalTime(&st);
  const int n = std::snprintf(buf, cch > 0 ? static_cast<size_t>(cch) : 0u, "%02u:%02u:%02u", st.wHour, st.wMinute, st.wSecond);
  return n + 1;
}

int WINAPI MultiByteToWideChar(UINT /*cp*/, DWORD /*flags*/, LPCSTR src, int src_len, LPWSTR dst, int dst_len) {
  if (src == nullptr) return 0;
  const int len = (src_len < 0) ? static_cast<int>(std::strlen(src)) + 1 : src_len;
  if (dst == nullptr || dst_len == 0) return len;
  const int n = len < dst_len ? len : dst_len;
  for (int i = 0; i < n; ++i) dst[i] = static_cast<WCHAR>(static_cast<unsigned char>(src[i]));
  return n;
}

int WINAPI WideCharToMultiByte(UINT /*cp*/, DWORD /*flags*/, LPCWSTR src, int src_len, LPSTR dst, int dst_len,
                               LPCSTR /*def_ch*/, LPBOOL /*used_def*/) {
  if (src == nullptr) return 0;
  const int len = (src_len < 0) ? static_cast<int>(std::wcslen(src)) + 1 : src_len;
  if (dst == nullptr || dst_len == 0) return len;
  const int n = len < dst_len ? len : dst_len;
  for (int i = 0; i < n; ++i) dst[i] = static_cast<char>(src[i] & 0x7Fu);
  return n;
}

void WINAPI OutputDebugStringA(LPCSTR msg) {
  if (msg != nullptr) std::fprintf(stderr, "[lb1:dbg] %s", msg);
}

int WINAPI MessageBoxA(HWND /*hwnd*/, LPCSTR text, LPCSTR caption, UINT /*type*/) {
  std::fprintf(stderr, "[lb1:MessageBox] %s: %s\n", caption ? caption : "", text ? text : "");
  return IDOK;
}

BOOL WINAPI PeekMessageA(LPMSG msg, HWND hwnd, UINT min_f, UINT max_f, UINT remove_f) {
  PumpNativeWindowEvents();
  GuestMsg gm{};
  if (!g_msg_queue.Peek(gm, HandleToId(hwnd), min_f, max_f, remove_f)) return FALSE;
  if (msg != nullptr) {
    msg->hwnd = static_cast<HWND>(IdToHandle(gm.hwnd));
    msg->message = gm.message;
    msg->wParam = gm.wparam;
    msg->lParam = gm.lparam;
    msg->time = gm.time;
    msg->pt.x = gm.pt.x;
    msg->pt.y = gm.pt.y;
  }
  return TRUE;
}

BOOL WINAPI TranslateMessage(const MSG * /*msg*/) { return TRUE; }
LRESULT WINAPI DispatchMessageA(const MSG *msg) {
  if (msg == nullptr) return 0;
  GuestMsg gm{};
  gm.hwnd = HandleToId(msg->hwnd);
  gm.message = msg->message;
  gm.wparam = static_cast<uint32_t>(msg->wParam);
  gm.lparam = static_cast<int32_t>(msg->lParam);
  return g_msg_queue.Dispatch(gm);
}
BOOL WINAPI PostMessageA(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  GuestMsg gm{};
  gm.hwnd = HandleToId(hwnd);
  gm.message = msg;
  gm.wparam = static_cast<uint32_t>(wp);
  gm.lparam = static_cast<int32_t>(lp);
  gm.time = GetTickCount();
  g_msg_queue.Post(gm);
  return TRUE;
}
LRESULT WINAPI SendMessageA(HWND /*hwnd*/, UINT /*msg*/, WPARAM /*wp*/, LPARAM /*lp*/) { return 0; }
void WINAPI PostQuitMessage(int code) {
  GuestMsg gm{};
  gm.message = wm::kQuit;
  gm.wparam = static_cast<uint32_t>(code);
  gm.time = GetTickCount();
  g_msg_queue.Post(gm);
}
LRESULT WINAPI DefWindowProcA(HWND /*hwnd*/, UINT /*msg*/, WPARAM /*wp*/, LPARAM /*lp*/) { return 0; }
BOOL WINAPI DestroyWindow(HWND hwnd) {
#if defined(__linux__)
  if (g_primary_window && hwnd == reinterpret_cast<HWND>(g_primary_window)) {
    if (g_primary_window->connection && g_xcb.destroy_window && g_xcb.disconnect) {
      auto *conn = static_cast<xcb_connection_t *>(g_primary_window->connection);
      g_xcb.destroy_window(conn, g_primary_window->window);
      g_xcb.flush(conn);
      g_xcb.disconnect(conn);
    }
    delete g_primary_window;
    g_primary_window = nullptr;
  }
#else
  (void)hwnd;
#endif
  return TRUE;
}
BOOL WINAPI ShowWindow(HWND /*hwnd*/, int /*cmd*/) { return TRUE; }
BOOL WINAPI UpdateWindow(HWND /*hwnd*/) { return TRUE; }
BOOL WINAPI SetForegroundWindow(HWND /*hwnd*/) { return TRUE; }
BOOL WINAPI GetClientRect(HWND hwnd, LPRECT rc) {
  if (rc) {
    uint32_t w = 800, h = 600;
    if (g_primary_window && (hwnd == nullptr || hwnd == reinterpret_cast<HWND>(g_primary_window))) {
      w = g_primary_window->width;
      h = g_primary_window->height;
    }
    rc->left = 0; rc->top = 0; rc->right = static_cast<LONG>(w); rc->bottom = static_cast<LONG>(h);
  }
  return TRUE;
}
BOOL WINAPI GetWindowRect(HWND hwnd, LPRECT rc) { return GetClientRect(hwnd, rc); }
LONG WINAPI GetWindowLongA(HWND /*hwnd*/, int /*idx*/) { return 0; }
LONG WINAPI SetWindowLongA(HWND /*hwnd*/, int /*idx*/, LONG /*val*/) { return 0; }
BOOL WINAPI SetWindowPos(HWND hwnd, HWND /*after*/, int /*x*/, int /*y*/, int cx, int cy, UINT /*flags*/) {
  if (g_primary_window && hwnd == reinterpret_cast<HWND>(g_primary_window) && cx > 0 && cy > 0) {
    g_primary_window->width = static_cast<uint32_t>(cx);
    g_primary_window->height = static_cast<uint32_t>(cy);
#if defined(__linux__)
    if (g_primary_window->connection && g_xcb.configure_window) {
      uint32_t vals[2] = {g_primary_window->width, g_primary_window->height};
      g_xcb.configure_window(static_cast<xcb_connection_t *>(g_primary_window->connection), g_primary_window->window,
                             XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT, vals);
      g_xcb.flush(static_cast<xcb_connection_t *>(g_primary_window->connection));
    }
#endif
  }
  return TRUE;
}
BOOL WINAPI AdjustWindowRect(LPRECT /*rc*/, DWORD /*style*/, BOOL /*menu*/) { return TRUE; }
BOOL WINAPI MoveWindow(HWND hwnd, int x, int y, int w, int h, BOOL /*repaint*/) {
  return SetWindowPos(hwnd, nullptr, x, y, w, h, 0);
}
int WINAPI GetSystemMetrics(int idx) {
  if (idx == 0) return 1280;
  if (idx == 1) return 720;
  return 0;
}
BOOL WINAPI SystemParametersInfoA(UINT /*action*/, UINT /*param*/, LPVOID /*data*/, UINT /*flags*/) { return TRUE; }
DWORD WINAPI SetThreadExecutionState(DWORD flags) { return flags; }
HCURSOR WINAPI SetCursor(HCURSOR cur) { return cur; }
HCURSOR WINAPI LoadCursorA(HINSTANCE /*inst*/, LPCSTR /*name*/) { return reinterpret_cast<HCURSOR>(0x1u); }
HICON WINAPI LoadIconA(HINSTANCE /*inst*/, LPCSTR /*name*/) { return reinterpret_cast<HICON>(0x1u); }
ATOM WINAPI RegisterClassExA(const void * /*wc*/) { return 1u; }
HWND WINAPI CreateWindowExA(DWORD /*ex*/, LPCSTR /*cls*/, LPCSTR title, DWORD /*style*/,
                            int /*x*/, int /*y*/, int w, int h, HWND /*parent*/,
                            void * /*menu*/, HINSTANCE /*inst*/, LPVOID /*param*/) {
  const uint32_t width = (w > 0 && w < 8192) ? static_cast<uint32_t>(w) : 800u;
  const uint32_t height = (h > 0 && h < 8192) ? static_cast<uint32_t>(h) : 600u;
  auto *win = new DxvkXcbWindow{};
  win->width = width;
  win->height = height;
#if defined(__linux__)
  const char *disp = std::getenv("DISPLAY");
  if (disp && *disp && g_xcb.Load()) {
    int screen_num = 0;
    xcb_connection_t *conn = g_xcb.connect(nullptr, &screen_num);
    if (conn && (!g_xcb.connection_has_error || g_xcb.connection_has_error(conn) == 0)) {
      const xcb_setup_t *setup = g_xcb.get_setup(conn);
      xcb_screen_iterator_t it = g_xcb.setup_roots_iterator(setup);
      xcb_screen_t *screen = it.data;
      uint32_t xwin = g_xcb.generate_id(conn);
      uint32_t mask = XCB_CW_EVENT_MASK;
      uint32_t vals[1] = {XCB_EVENT_MASK_EXPOSURE | XCB_EVENT_MASK_STRUCTURE_NOTIFY |
                          XCB_EVENT_MASK_KEY_PRESS | XCB_EVENT_MASK_KEY_RELEASE |
                          XCB_EVENT_MASK_BUTTON_PRESS | XCB_EVENT_MASK_BUTTON_RELEASE |
                          XCB_EVENT_MASK_POINTER_MOTION | XCB_EVENT_MASK_FOCUS_CHANGE};
      g_xcb.create_window(conn, XCB_COPY_FROM_PARENT, xwin, screen->root, 0, 0,
                          static_cast<uint16_t>(width), static_cast<uint16_t>(height), 0,
                          XCB_WINDOW_CLASS_INPUT_OUTPUT, screen->root_visual, mask, vals);
      if (title && g_xcb.change_property) {
        g_xcb.change_property(conn, XCB_PROP_MODE_REPLACE, xwin, XCB_ATOM_WM_NAME, XCB_ATOM_STRING, 8,
                              static_cast<uint32_t>(std::strlen(title)), title);
      }
      g_xcb.map_window(conn, xwin);
      g_xcb.flush(conn);
      win->connection = conn;
      win->window = xwin;
      std::fprintf(stderr, "[bat-bricks:win32] Created XCB window 0x%x (%ux%u, title='%s')\n",
                   xwin, width, height, title ? title : "");
    } else if (conn && g_xcb.disconnect) {
      g_xcb.disconnect(conn);
    }
  }
#endif
  if (!g_primary_window) g_primary_window = win;
  return reinterpret_cast<HWND>(win);
}
BOOL WINAPI SetCursorPos(int /*x*/, int /*y*/) { return TRUE; }
int WINAPI ShowCursor(BOOL show) { return show ? 0 : -1; }
BOOL WINAPI IsIconic(HWND /*hwnd*/) { return FALSE; }
HWND WINAPI GetForegroundWindow(void) {
  return g_primary_window ? reinterpret_cast<HWND>(g_primary_window) : reinterpret_cast<HWND>(0x1u);
}
BOOL WINAPI DeleteObject(HGDIOBJ /*obj*/) { return TRUE; }
HDC WINAPI CreateDCA(LPCSTR /*drv*/, LPCSTR /*dev*/, LPCSTR /*out*/, const void * /*dm*/) { return nullptr; }
BOOL WINAPI DeleteDC(HDC /*dc*/) { return TRUE; }
int WINAPI ExtEscape(HDC /*dc*/, int /*esc*/, int /*cb_in*/, LPCSTR /*in*/, int /*cb_out*/, LPSTR /*out*/) { return 0; }
HKL WINAPI GetKeyboardLayout(DWORD /*tid*/) { return reinterpret_cast<HKL>(0x04090409u); }
HKL WINAPI LoadKeyboardLayoutA(LPCSTR /*name*/, UINT /*flags*/) { return reinterpret_cast<HKL>(0x04090409u); }
UINT WINAPI MapVirtualKeyExA(UINT code, UINT /*map_type*/, HKL /*hkl*/) { return code; }
LANGID WINAPI GetUserDefaultLangID(void) { return 0x0409u; } /* en-US */
LONG WINAPI GetUserGeoID(GEOCLASS /*geo_class*/) { return 244; } /* US */
DWORDLONG WINAPI VerSetConditionMask(DWORDLONG cm, DWORD /*tm*/, BYTE /*c*/) { return cm; }
BOOL WINAPI VerifyVersionInfoA(LPOSVERSIONINFOEXA /*vi*/, DWORD /*tm*/, DWORDLONG /*cm*/) { return TRUE; }
BOOL WINAPI GetVersionExA(LPOSVERSIONINFOEXA vi) {
  if (vi == nullptr) return FALSE;
  vi->dwMajorVersion = 6;
  vi->dwMinorVersion = 1;
  vi->dwPlatformId = 2;
  return TRUE;
}

LONG WINAPI RegOpenKeyExA(HKEY /*key*/, LPCSTR /*subkey*/, DWORD /*opts*/, DWORD /*sam*/, HKEY *out) {
  if (out) *out = nullptr;
  return ERROR_FILE_NOT_FOUND;
}
LONG WINAPI RegQueryValueExA(HKEY /*key*/, LPCSTR /*name*/, LPDWORD /*res*/, LPDWORD /*type*/, LPBYTE /*data*/, LPDWORD /*cb*/) {
  return ERROR_FILE_NOT_FOUND;
}
LONG WINAPI RegSetValueExA(HKEY /*key*/, LPCSTR /*name*/, DWORD /*res*/, DWORD /*type*/, const BYTE * /*data*/, DWORD /*cb*/) {
  return ERROR_SUCCESS;
}
LONG WINAPI RegCloseKey(HKEY /*key*/) { return ERROR_SUCCESS; }

HRESULT WINAPI CoInitialize(LPVOID /*reserved*/) { return S_OK; }
HRESULT WINAPI CoInitializeEx(LPVOID /*reserved*/, DWORD /*coinit*/) { return S_OK; }
void WINAPI CoUninitialize(void) {}
HRESULT WINAPI CoCreateInstance(REFCLSID /*rclsid*/, void * /*outer*/, DWORD /*ctx*/, REFIID /*riid*/, LPVOID *ppv) {
  if (ppv) *ppv = nullptr;
  return E_NOINTERFACE;
}
HRESULT WINAPI CoSetProxyBlanket(void * /*p*/, DWORD, DWORD, OLECHAR *, DWORD, DWORD, void *, DWORD) { return S_OK; }
BSTR WINAPI SysAllocString(const OLECHAR *str) {
  if (!str) return nullptr;
  const size_t n = std::wcslen(str);
  auto *out = static_cast<WCHAR *>(std::malloc((n + 1) * sizeof(WCHAR)));
  if (out) std::memcpy(out, str, (n + 1) * sizeof(WCHAR));
  return out;
}
void WINAPI SysFreeString(BSTR bstr) { std::free(bstr); }
void WINAPI VariantInit(LPVARIANT var) {
  if (var) std::memset(var, 0, sizeof(*var));
}
HRESULT WINAPI VariantClear(LPVARIANT var) {
  if (var) std::memset(var, 0, sizeof(*var));
  return S_OK;
}

HINSTANCE WINAPI ShellExecuteA(HWND /*hwnd*/, LPCSTR /*op*/, LPCSTR /*file*/, LPCSTR /*params*/, LPCSTR /*dir*/, INT /*show*/) {
  LogStubCall("ShellExecuteA");
  return reinterpret_cast<HINSTANCE>(33);
}
HRESULT WINAPI SHGetFolderPathA(HWND /*hwnd*/, int /*folder*/, HANDLE /*tok*/, DWORD /*flags*/, LPSTR out) {
  if (out == nullptr) return E_INVALIDARG;
  const std::string dir = (!g_cfg.save_dir.empty() ? g_cfg.save_dir : std::filesystem::path("saves")).string();
  std::strncpy(out, dir.c_str(), MAX_PATH - 1);
  out[MAX_PATH - 1] = '\0';
  return S_OK;
}
int WINAPI SHCreateDirectoryExA(HWND /*hwnd*/, LPCSTR path, void * /*sa*/) {
  if (path == nullptr) return ERROR_INVALID_PARAMETER;
  std::error_code ec;
  std::filesystem::create_directories(ResolvePath(path, true), ec);
  return ec ? ERROR_INVALID_PARAMETER : ERROR_SUCCESS;
}

/* Direct3D9 -> dxvk-native Vulkan 1.1 bridge! */
IDirect3D9 *WINAPI Direct3DCreate9(UINT sdk_ver) {
  using Create9Fn = IDirect3D9 *(*)(UINT);
  if (!std::getenv("DXVK_WSI_DRIVER")) {
    setenv("DXVK_WSI_DRIVER", "XCB", 0);
  }
  if (!g_dxvk_d3d9_lib) {
    const char *env_so = std::getenv("BAT_BRICKS_DXVK_D3D9");
    const char *candidates[] = {
        env_so,
        (sizeof(void *) == 4u) ? "build/dxvk-native-x86/src/d3d9/libdxvk_d3d9.so"
                               : "build/dxvk-native-x86_64/src/d3d9/libdxvk_d3d9.so",
        "libdxvk_d3d9.so",
    };
    for (const char *path : candidates) {
      if (!path || !*path) continue;
      g_dxvk_d3d9_lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
      if (g_dxvk_d3d9_lib) {
        std::fprintf(stderr, "[bat-bricks:d3d9] Loaded dxvk-native: %s (WSI=%s)\n",
                     path, std::getenv("DXVK_WSI_DRIVER"));
        break;
      } else {
        std::fprintf(stderr, "[bat-bricks:d3d9] dlopen(%s) failed: %s\n", path, dlerror());
      }
    }
  }
  if (!g_dxvk_d3d9_lib) {
    LogStubCall("Direct3DCreate9(no_dxvk_native)");
    return nullptr;
  }
  auto fn = reinterpret_cast<Create9Fn>(dlsym(g_dxvk_d3d9_lib, "Direct3DCreate9"));
  if (!fn) {
    std::fprintf(stderr, "[bat-bricks:d3d9] dlsym(Direct3DCreate9) failed\n");
    return nullptr;
  }
  IDirect3D9 *d3d = fn(sdk_ver);
  std::fprintf(stderr, "[bat-bricks:d3d9] dxvk-native Direct3DCreate9(%u) -> %p\n", sdk_ver, static_cast<void *>(d3d));
  return d3d ? new batbricks::win32::DxvkD3D9Proxy(d3d) : nullptr;
}
const char *WINAPI DXGetErrorString9A(HRESULT /*hr*/) { return "D3D_OK"; }
const char *WINAPI DXGetErrorDescription9A(HRESULT /*hr*/) { return "bat-bricks D3D9 shim"; }

D3DMATRIX *WINAPI D3DXMatrixMultiply(D3DMATRIX *out, const D3DMATRIX *a, const D3DMATRIX *b) {
  D3DMATRIX tmp{};
  for (int r = 0; r < 4; ++r) {
    for (int c = 0; c < 4; ++c) {
      tmp.m[r][c] = a->m[r][0] * b->m[0][c] + a->m[r][1] * b->m[1][c] +
                    a->m[r][2] * b->m[2][c] + a->m[r][3] * b->m[3][c];
    }
  }
  *out = tmp;
  return out;
}

D3DMATRIX *WINAPI D3DXMatrixLookAtLH(D3DMATRIX *out, const D3DVECTOR *eye,
                                     const D3DVECTOR *at, const D3DVECTOR *up) {
  float zx = at->x - eye->x, zy = at->y - eye->y, zz = at->z - eye->z;
  float zl = std::sqrt(zx * zx + zy * zy + zz * zz);
  if (zl > 0.0f) { zx /= zl; zy /= zl; zz /= zl; }
  float xx = up->y * zz - up->z * zy;
  float xy = up->z * zx - up->x * zz;
  float xz = up->x * zy - up->y * zx;
  float xl = std::sqrt(xx * xx + xy * xy + xz * xz);
  if (xl > 0.0f) { xx /= xl; xy /= xl; xz /= xl; }
  float yx = zy * xz - zz * xy;
  float yy = zz * xx - zx * xz;
  float yz = zx * xy - zy * xx;
  out->m[0][0] = xx; out->m[0][1] = yx; out->m[0][2] = zx; out->m[0][3] = 0.0f;
  out->m[1][0] = xy; out->m[1][1] = yy; out->m[1][2] = zy; out->m[1][3] = 0.0f;
  out->m[2][0] = xz; out->m[2][1] = yz; out->m[2][2] = zz; out->m[2][3] = 0.0f;
  out->m[3][0] = -(xx * eye->x + xy * eye->y + xz * eye->z);
  out->m[3][1] = -(yx * eye->x + yy * eye->y + yz * eye->z);
  out->m[3][2] = -(zx * eye->x + zy * eye->y + zz * eye->z);
  out->m[3][3] = 1.0f;
  return out;
}

namespace {

struct D3dxShaderMacro {
  const char *Name;
  const char *Definition;
};

struct D3dxConstantDescAbi {
  const char *name;
  int32_t register_set;
  uint32_t register_index;
  uint32_t register_count;
  int32_t class_kind;
  int32_t type_kind;
  uint32_t rows;
  uint32_t columns;
  uint32_t elements;
  uint32_t struct_members;
  uint32_t bytes;
  const void *default_value;
};

struct D3dxConstantTableDescAbi {
  const char *creator;
  uint32_t version;
  uint32_t constants;
};

class D3dxBufferImpl {
public:
  explicit D3dxBufferImpl(std::vector<uint8_t> data) : data_(std::move(data)) {}

  virtual HRESULT WINAPI QueryInterface(const void * /*iid*/, void **obj) {
    if (!obj) return E_POINTER;
    *obj = this;
    AddRef();
    return S_OK;
  }
  virtual ULONG WINAPI AddRef() { return ++refs_; }
  virtual ULONG WINAPI Release() {
    ULONG r = --refs_;
    if (r == 0) delete this;
    return r;
  }
  virtual void *WINAPI GetBufferPointer() { return data_.empty() ? nullptr : data_.data(); }
  virtual DWORD WINAPI GetBufferSize() { return static_cast<DWORD>(data_.size()); }

private:
  std::atomic<uint32_t> refs_{1};
  std::vector<uint8_t> data_;
};

class D3dxConstantTableImpl {
public:
  D3dxConstantTableImpl(std::vector<uint8_t> raw, std::vector<batbricks::graphics::HlslConstantDesc> constants)
      : raw_(std::move(raw)), constants_(std::move(constants)) {}

  virtual HRESULT WINAPI QueryInterface(const void * /*iid*/, void **obj) {
    if (!obj) return E_POINTER;
    *obj = this;
    AddRef();
    return S_OK;
  }
  virtual ULONG WINAPI AddRef() { return ++refs_; }
  virtual ULONG WINAPI Release() {
    ULONG r = --refs_;
    if (r == 0) delete this;
    return r;
  }
  virtual void *WINAPI GetBufferPointer() { return raw_.empty() ? nullptr : raw_.data(); }
  virtual DWORD WINAPI GetBufferSize() { return static_cast<DWORD>(raw_.size()); }
  virtual HRESULT WINAPI GetDesc(D3dxConstantTableDescAbi *desc) {
    if (!desc) return E_POINTER;
    desc->creator = "bat-bricks vkd3d-shader";
    desc->version = 0;
    desc->constants = static_cast<uint32_t>(constants_.size());
    return S_OK;
  }
  virtual HRESULT WINAPI GetConstantDesc(const char *handle, D3dxConstantDescAbi *desc, uint32_t *count) {
    if (!handle || !desc) return E_INVALIDARG;
    const auto *entry = FindByHandle(handle);
    if (!entry) return D3DERR_INVALIDCALL;
    if (count && *count == 0) return S_OK;
    desc->name = entry->name.c_str();
    desc->register_set = entry->register_set;
    desc->register_index = entry->register_index;
    desc->register_count = entry->register_count;
    desc->class_kind = entry->class_kind;
    desc->type_kind = entry->type_kind;
    desc->rows = entry->rows;
    desc->columns = entry->columns;
    desc->elements = entry->elements;
    desc->struct_members = entry->struct_members;
    desc->bytes = entry->bytes;
    desc->default_value = entry->default_value.empty() ? nullptr : entry->default_value.data();
    if (count) *count = 1;
    return S_OK;
  }
  virtual uint32_t WINAPI GetSamplerIndex(const char *handle) {
    const auto *entry = FindByHandle(handle);
    return entry ? entry->register_index : 0xffffffffu;
  }
  virtual const char *WINAPI GetConstant(const char * /*parent*/, uint32_t index) {
    if (index >= constants_.size()) return nullptr;
    return constants_[index].name.c_str();
  }
  virtual const char *WINAPI GetConstantByName(const char * /*parent*/, const char *name) {
    if (!name) return nullptr;
    for (const auto &c : constants_) {
      if (c.name == name) {
        return c.name.c_str();
      }
    }
    return nullptr;
  }

private:
  const batbricks::graphics::HlslConstantDesc *FindByHandle(const char *handle) const {
    if (!handle) return nullptr;
    for (const auto &c : constants_) {
      if (c.name.c_str() == handle || c.name == handle) {
        return &c;
      }
    }
    return nullptr;
  }

  std::atomic<uint32_t> refs_{1};
  std::vector<uint8_t> raw_;
  std::vector<batbricks::graphics::HlslConstantDesc> constants_;
};

} // namespace

HRESULT WINAPI D3DXCompileShader(const char *src, uint32_t len, const void *defs, void * /*inc*/,
                                 const char *fn, const char *prof, uint32_t flags,
                                 void **shader, void **errors, void **constants) {
  if (shader) *shader = nullptr;
  if (errors) *errors = nullptr;
  if (constants) *constants = nullptr;
  if (!src || len == 0 || !prof) return E_INVALIDARG;

  std::vector<batbricks::graphics::HlslDefine> defines;
  if (defs != nullptr) {
    const auto *m = static_cast<const D3dxShaderMacro *>(defs);
    while (m->Name != nullptr) {
      defines.push_back({m->Name, m->Definition ? m->Definition : ""});
      ++m;
    }
  }

  auto res = batbricks::graphics::CompileHlslToD3d9Bytecode(
      std::string_view(src, len), fn ? std::string_view(fn) : std::string_view("main"),
      std::string_view(prof), flags, defines);

  if (errors && !res.messages.empty()) {
    std::vector<uint8_t> msg(res.messages.begin(), res.messages.end());
    msg.push_back('\0');
    *errors = new D3dxBufferImpl(std::move(msg));
  }
  static std::atomic<uint32_t> s_ok{0};
  static std::atomic<uint32_t> s_fail{0};
  if (!res.ok) {
    const uint32_t f = ++s_fail;
    if (f <= 8u) {
      std::fprintf(stderr, "[bat-bricks:hlsl] FAIL #%u entry=%s prof=%s len=%u err=%.240s\n",
                   f, fn ? fn : "main", prof, len, res.messages.c_str());
    }
    if (errors && *errors == nullptr) {
      const char fallback[] = "D3DXCompileShader: vkd3d-shader compilation failed";
      std::vector<uint8_t> msg(fallback, fallback + sizeof(fallback));
      *errors = new D3dxBufferImpl(std::move(msg));
    }
    return E_FAIL;
  }
  const uint32_t ok = ++s_ok;
  static const bool log_hlsl = (std::getenv("BAT_BRICKS_LOG_HLSL") != nullptr);
  if (log_hlsl && (ok <= 5u || (ok % 25u) == 0u)) {
    std::fprintf(stderr, "[bat-bricks:hlsl] OK #%u entry=%s prof=%s len=%u bytecode=%zu consts=%zu\n",
                 ok, fn ? fn : "main", prof, len, res.bytecode.size(), res.constants.size());
  }

  if (constants) {
    *constants = new D3dxConstantTableImpl(res.bytecode, std::move(res.constants));
  }
  if (shader) {
    *shader = new D3dxBufferImpl(std::move(res.bytecode));
  }
  return S_OK;
}
namespace {

uint32_t ReadDdsU32(const uint8_t *p, size_t off) {
  return static_cast<uint32_t>(p[off]) | (static_cast<uint32_t>(p[off + 1]) << 8u) |
         (static_cast<uint32_t>(p[off + 2]) << 16u) | (static_cast<uint32_t>(p[off + 3]) << 24u);
}

struct D3dxImageInfoAbi {
  uint32_t Width;
  uint32_t Height;
  uint32_t Depth;
  uint32_t MipLevels;
  int32_t Format;
  int32_t ResourceType;
  int32_t ImageFileFormat;
};

HRESULT CreateDdsTextureFromMemoryImpl(IDirect3DDevice9 *dev, const void *src_data, uint32_t src_size,
                                       uint32_t req_levels, uint32_t usage, int32_t pool_in,
                                       void *info_out, void **tex_out) {
  if (tex_out) *tex_out = nullptr;
  if (!dev || !src_data || src_size < 128u || !tex_out) return E_INVALIDARG;
  const auto *bytes = static_cast<const uint8_t *>(src_data);
  if (ReadDdsU32(bytes, 0) != 0x20534444u /* "DDS " */) {
    std::fprintf(stderr, "[bat-bricks:d3dx] Non-DDS texture magic=0x%08x size=%u\n", ReadDdsU32(bytes, 0), src_size);
    return E_FAIL;
  }
  const uint32_t height = ReadDdsU32(bytes, 12);
  const uint32_t width = ReadDdsU32(bytes, 16);
  uint32_t mips = ReadDdsU32(bytes, 28);
  if (mips == 0u) mips = 1u;
  if (req_levels != 0u && req_levels != 0xffffffffu && req_levels < mips) mips = req_levels;

  const uint32_t pf_flags = ReadDdsU32(bytes, 80);
  const uint32_t fourcc = ReadDdsU32(bytes, 84);
  const uint32_t rgb_bits = ReadDdsU32(bytes, 88);
  const uint32_t r_mask = ReadDdsU32(bytes, 92);
  const uint32_t a_mask = ReadDdsU32(bytes, 104);

  D3DFORMAT fmt = D3DFMT_A8R8G8B8;
  bool is_bc = false;
  uint32_t block_bytes = 0;
  uint32_t src_bpp = 4;
  bool swap_rb = false;
  bool expand_24 = false;

  if ((pf_flags & 0x4u) != 0u) { // DDPF_FOURCC
    fmt = static_cast<D3DFORMAT>(fourcc);
    if (fourcc == D3DFMT_DXT1) { is_bc = true; block_bytes = 8; }
    else if (fourcc == D3DFMT_DXT2 || fourcc == D3DFMT_DXT3 || fourcc == D3DFMT_DXT4 || fourcc == D3DFMT_DXT5) {
      is_bc = true; block_bytes = 16;
    } else if (fourcc == 113u) { src_bpp = 8; } // A16B16G16R16F
    else if (fourcc == 114u) { src_bpp = 4; }   // R32F
    else if (fourcc == 116u) { src_bpp = 16; }  // A32B32G32R32F
  } else if (rgb_bits == 32u) {
    fmt = (a_mask != 0u) ? D3DFMT_A8R8G8B8 : D3DFMT_X8R8G8B8;
    src_bpp = 4;
    swap_rb = (r_mask == 0x000000ffu);
  } else if (rgb_bits == 24u) {
    fmt = D3DFMT_X8R8G8B8;
    src_bpp = 3;
    expand_24 = true;
    swap_rb = (r_mask == 0x000000ffu);
  } else if (rgb_bits == 16u) {
    src_bpp = 2;
    if (a_mask == 0xf000u) fmt = static_cast<D3DFORMAT>(26);       // A4R4G4B4
    else if (a_mask == 0x8000u) fmt = static_cast<D3DFORMAT>(25);  // A1R5G5B5
    else if (a_mask == 0xff00u) fmt = static_cast<D3DFORMAT>(51);  // A8L8
    else fmt = static_cast<D3DFORMAT>(23);                         // R5G6B5
  } else if (rgb_bits == 8u) {
    src_bpp = 1;
    fmt = (a_mask == 0xffu) ? static_cast<D3DFORMAT>(28) : static_cast<D3DFORMAT>(50); // A8 / L8
  }

  if (info_out) {
    auto *ii = static_cast<D3dxImageInfoAbi *>(info_out);
    ii->Width = width;
    ii->Height = height;
    ii->Depth = 1;
    ii->MipLevels = mips;
    ii->Format = static_cast<int32_t>(fmt);
    ii->ResourceType = static_cast<int32_t>(D3DRTYPE_TEXTURE);
    ii->ImageFileFormat = 4; // D3DXIFF_DDS
  }

  const D3DPOOL pool = (pool_in >= 0 && pool_in <= 3) ? static_cast<D3DPOOL>(pool_in) : D3DPOOL_MANAGED;
  IDirect3DTexture9 *tex = nullptr;
  HRESULT hr = dev->CreateTexture(width, height, mips, usage, fmt, pool, &tex, nullptr);
  if (hr != D3D_OK || !tex) {
    std::fprintf(stderr, "[bat-bricks:d3dx] CreateTexture(%ux%u mips=%u fmt=0x%x) failed hr=0x%08lx\n",
                 width, height, mips, static_cast<unsigned>(fmt), static_cast<unsigned long>(hr));
    return hr != D3D_OK ? hr : E_FAIL;
  }

  size_t off = 128u;
  uint32_t mw = width, mh = height;
  for (uint32_t lvl = 0; lvl < mips && off < src_size; ++lvl) {
    const uint32_t rows = is_bc ? std::max(1u, (mh + 3u) / 4u) : mh;
    const uint32_t src_pitch = is_bc ? (std::max(1u, (mw + 3u) / 4u) * block_bytes) : (mw * src_bpp);
    const size_t level_bytes = static_cast<size_t>(rows) * static_cast<size_t>(src_pitch);
    if (off + level_bytes > src_size) break;

    D3DLOCKED_RECT lr{};
    if (tex->LockRect(lvl, &lr, nullptr, 0) == D3D_OK && lr.pBits) {
      for (uint32_t y = 0; y < rows; ++y) {
        const uint8_t *srow = bytes + off + static_cast<size_t>(y) * src_pitch;
        auto *drow = static_cast<uint8_t *>(lr.pBits) + static_cast<size_t>(y) * static_cast<size_t>(lr.Pitch);
        if (expand_24) {
          for (uint32_t x = 0; x < mw; ++x) {
            drow[x * 4 + 0] = swap_rb ? srow[x * 3 + 2] : srow[x * 3 + 0];
            drow[x * 4 + 1] = srow[x * 3 + 1];
            drow[x * 4 + 2] = swap_rb ? srow[x * 3 + 0] : srow[x * 3 + 2];
            drow[x * 4 + 3] = 0xffu;
          }
        } else if (swap_rb && src_bpp == 4u) {
          for (uint32_t x = 0; x < mw; ++x) {
            drow[x * 4 + 0] = srow[x * 4 + 2];
            drow[x * 4 + 1] = srow[x * 4 + 1];
            drow[x * 4 + 2] = srow[x * 4 + 0];
            drow[x * 4 + 3] = srow[x * 4 + 3];
          }
        } else {
          std::memcpy(drow, srow, src_pitch);
        }
      }
      tex->UnlockRect(lvl);
    }
    off += level_bytes;
    mw = std::max(1u, mw >> 1u);
    mh = std::max(1u, mh >> 1u);
  }

  *tex_out = tex;
  return D3D_OK;
}

} // namespace

HRESULT WINAPI D3DXCreateTextureFromFileInMemory(void *dev, const void *src, uint32_t src_sz, void **res) {
  return CreateDdsTextureFromMemoryImpl(static_cast<IDirect3DDevice9 *>(dev), src, src_sz, 0, 0, D3DPOOL_MANAGED,
                                        nullptr, res);
}

HRESULT WINAPI D3DXCreateTextureFromFileInMemoryEx(void *dev, const void *src, uint32_t src_sz, uint32_t /*w*/,
                                                   uint32_t /*h*/, uint32_t levels, uint32_t usage, int32_t /*fmt*/,
                                                   int32_t pool, uint32_t /*flt*/, uint32_t /*mflt*/, uint32_t /*ck*/,
                                                   void *info, void * /*pal*/, void **res) {
  return CreateDdsTextureFromMemoryImpl(static_cast<IDirect3DDevice9 *>(dev), src, src_sz, levels, usage, pool,
                                        info, res);
}
HRESULT WINAPI D3DXCreateCubeTextureFromFileInMemory(void *dev, const void *src, uint32_t src_sz, void **res) {
  if (res) *res = nullptr;
  auto *device = static_cast<IDirect3DDevice9 *>(dev);
  if (!device || !src || src_sz < 128u || !res) return D3DERR_INVALIDCALL;
  const auto *bytes = static_cast<const uint8_t *>(src);
  if (ReadDdsU32(bytes, 0) != 0x20534444u || ReadDdsU32(bytes, 4) != 124u) return D3DERR_INVALIDCALL;
  const uint32_t height = ReadDdsU32(bytes, 12);
  const uint32_t width = ReadDdsU32(bytes, 16);
  const uint32_t edge = std::max(width, height);
  uint32_t mip_count = ReadDdsU32(bytes, 28);
  if (mip_count == 0u) mip_count = 1u;
  const uint32_t pf_flags = ReadDdsU32(bytes, 80);
  const uint32_t fourcc = ReadDdsU32(bytes, 84);
  const uint32_t rgb_bits = ReadDdsU32(bytes, 88);
  D3DFORMAT fmt = D3DFMT_A8R8G8B8;
  bool block_compressed = false;
  uint32_t block_bytes = 0;
  uint32_t bpp = 4;
  if ((pf_flags & 0x4u) != 0u) {
    block_compressed = true;
    if (fourcc == 0x31545844u) { fmt = D3DFMT_DXT1; block_bytes = 8u; }
    else if (fourcc == 0x33545844u) { fmt = D3DFMT_DXT3; block_bytes = 16u; }
    else if (fourcc == 0x35545844u) { fmt = D3DFMT_DXT5; block_bytes = 16u; }
    else return D3DERR_INVALIDCALL;
  } else {
    bpp = std::max<uint32_t>(1u, rgb_bits / 8u);
    if (rgb_bits == 32u) fmt = D3DFMT_A8R8G8B8;
    else if (rgb_bits == 16u) fmt = D3DFMT_R5G6B5;
    else if (rgb_bits == 8u) fmt = D3DFMT_L8;
  }
  IDirect3DCubeTexture9 *cube = nullptr;
  HRESULT hr = device->CreateCubeTexture(edge, mip_count, 0, fmt, D3DPOOL_MANAGED, &cube, nullptr);
  if (hr != D3D_OK || !cube) return hr;
  size_t off = 128u;
  for (uint32_t face = 0; face < 6u; ++face) {
    uint32_t me = edge;
    for (uint32_t lvl = 0; lvl < mip_count && off < src_sz; ++lvl) {
      const uint32_t row_bytes = block_compressed ? (((me + 3u) / 4u) * block_bytes) : (me * bpp);
      const uint32_t rows = block_compressed ? ((me + 3u) / 4u) : me;
      const size_t level_bytes = static_cast<size_t>(row_bytes) * static_cast<size_t>(rows);
      if (off + level_bytes > src_sz) break;
      D3DLOCKED_RECT lr{};
      if (cube->LockRect(static_cast<D3DCUBEMAP_FACES>(face), lvl, &lr, nullptr, 0) == D3D_OK && lr.pBits) {
        for (uint32_t r = 0; r < rows; ++r) {
          std::memcpy(static_cast<uint8_t *>(lr.pBits) + static_cast<size_t>(r) * static_cast<size_t>(lr.Pitch),
                      bytes + off + static_cast<size_t>(r) * static_cast<size_t>(row_bytes), row_bytes);
        }
        cube->UnlockRect(static_cast<D3DCUBEMAP_FACES>(face), lvl);
      }
      off += level_bytes;
      me = std::max(1u, me >> 1u);
    }
  }
  *res = cube;
  return D3D_OK;
}

HRESULT WINAPI D3DXCreateRenderToSurface(void *, uint32_t, uint32_t, int32_t, int32_t, int32_t, void **r) {
  LogStubCall("D3DXCreateRenderToSurface");
  if (r) *r = nullptr;
  return E_FAIL;
}
HRESULT WINAPI D3DXCreateFontA(void *, int32_t, uint32_t, uint32_t, uint32_t, int32_t, uint32_t, uint32_t,
                               uint32_t, uint32_t, const char *, void **f) {
  LogStubCall("D3DXCreateFontA");
  if (f) *f = nullptr;
  return E_FAIL;
}
HRESULT WINAPI D3DXCreateEffectFromFileA(void *, const char *, const void *, void *, uint32_t, void *, void **e, void **err) {
  LogStubCall("D3DXCreateEffectFromFileA");
  if (e) *e = nullptr;
  if (err) *err = nullptr;
  return E_FAIL;
}
HRESULT WINAPI D3DXCreateEffect(void *, const void *, uint32_t, const void *, void *, uint32_t, void *, void **e, void **err) {
  LogStubCall("D3DXCreateEffect");
  if (e) *e = nullptr;
  if (err) *err = nullptr;
  return E_FAIL;
}
HRESULT WINAPI D3DXSaveSurfaceToFileInMemory(void **buf, int32_t, void *, const PALETTEENTRY *, const RECT *) {
  LogStubCall("D3DXSaveSurfaceToFileInMemory");
  if (buf) *buf = nullptr;
  return E_FAIL;
}

namespace {

class DirectSound3DListenerImpl {
public:
  virtual HRESULT WINAPI QueryInterface(const void *, void **ppv) {
    if (!ppv) return E_POINTER;
    *ppv = this;
    AddRef();
    return S_OK;
  }
  virtual ULONG WINAPI AddRef() { return ++refs_; }
  virtual ULONG WINAPI Release() {
    ULONG r = --refs_;
    if (r == 0) delete this;
    return r;
  }
  virtual HRESULT WINAPI GetAllParameters(void *) { return S_OK; }                                      // 3
  virtual HRESULT WINAPI GetDistanceFactor(float *v) { if (v) *v = 1.0f; return S_OK; }                 // 4
  virtual HRESULT WINAPI GetDopplerFactor(float *v) { if (v) *v = 1.0f; return S_OK; }                  // 5
  virtual HRESULT WINAPI GetOrientation(void *, void *) { return S_OK; }                                // 6
  virtual HRESULT WINAPI GetPosition(void *) { return S_OK; }                                           // 7
  virtual HRESULT WINAPI GetRolloffFactor(float *v) { if (v) *v = 1.0f; return S_OK; }                  // 8
  virtual HRESULT WINAPI GetVelocity(void *) { return S_OK; }                                           // 9
  virtual HRESULT WINAPI SetAllParameters(const void *, DWORD) { return S_OK; }                         // 10
  virtual HRESULT WINAPI SetDistanceFactor(float, DWORD) { return S_OK; }                               // 11
  virtual HRESULT WINAPI SetDopplerFactor(float, DWORD) { return S_OK; }                                // 12
  virtual HRESULT WINAPI SetOrientation(float, float, float, float, float, float, DWORD) { return S_OK; } // 13
  virtual HRESULT WINAPI SetPosition(float, float, float, DWORD) { return S_OK; }                       // 14
  virtual HRESULT WINAPI SetRolloffFactor(float, DWORD) { return S_OK; }                                // 15
  virtual HRESULT WINAPI SetVelocity(float, float, float, DWORD) { return S_OK; }                       // 16
  virtual HRESULT WINAPI CommitDeferredSettings() { return S_OK; }                                      // 17

private:
  std::atomic<uint32_t> refs_{1};
};

class DirectSoundBufferImpl {
public:
  explicit DirectSoundBufferImpl(uint32_t bytes) : pcm_(bytes ? bytes : 65536u, 0) {}

  virtual HRESULT WINAPI QueryInterface(const void *, void **ppv) {
    if (!ppv) return E_POINTER;
    *ppv = new DirectSound3DListenerImpl();
    return S_OK;
  }
  virtual ULONG WINAPI AddRef() { return ++refs_; }
  virtual ULONG WINAPI Release() {
    ULONG r = --refs_;
    if (r == 0) delete this;
    return r;
  }
  virtual HRESULT WINAPI GetCaps(void *caps) {
    if (caps) {
      auto *u = static_cast<uint32_t *>(caps);
      u[2] = static_cast<uint32_t>(pcm_.size());
    }
    return S_OK;
  }                                                                                                     // 3
  virtual HRESULT WINAPI GetCurrentPosition(DWORD *play, DWORD *write) {
    if (play) *play = play_pos_;
    if (write) *write = (play_pos_ + 1024u) % static_cast<DWORD>(pcm_.size());
    return S_OK;
  }                                                                                                     // 4
  virtual HRESULT WINAPI GetFormat(void *, DWORD, DWORD *w) { if (w) *w = 0; return S_OK; }             // 5
  virtual HRESULT WINAPI GetVolume(LONG *v) { if (v) *v = volume_; return S_OK; }                       // 6
  virtual HRESULT WINAPI GetPan(LONG *p) { if (p) *p = pan_; return S_OK; }                             // 7
  virtual HRESULT WINAPI GetFrequency(DWORD *f) { if (f) *f = freq_; return S_OK; }                     // 8
  virtual HRESULT WINAPI GetStatus(DWORD *s) { if (s) *s = status_; return S_OK; }                      // 9
  virtual HRESULT WINAPI Initialize(void *, const void *) { return S_OK; }                              // 10
  virtual HRESULT WINAPI Lock(DWORD off, DWORD bytes, void **p1, DWORD *b1, void **p2, DWORD *b2, DWORD) {
    const DWORD sz = static_cast<DWORD>(pcm_.size());
    if (sz == 0) return E_FAIL;
    off %= sz;
    if (bytes == 0 || bytes > sz) bytes = sz;
    const DWORD first = std::min(bytes, sz - off);
    const DWORD second = bytes - first;
    if (p1) *p1 = pcm_.data() + off;
    if (b1) *b1 = first;
    if (p2) *p2 = second ? pcm_.data() : nullptr;
    if (b2) *b2 = second;
    return S_OK;
  }                                                                                                     // 11
  virtual HRESULT WINAPI Play(DWORD, DWORD, DWORD flags) { status_ = 1u | ((flags & 1u) ? 4u : 0u); return S_OK; } // 12
  virtual HRESULT WINAPI SetCurrentPosition(DWORD p) { play_pos_ = pcm_.empty() ? 0u : (p % static_cast<DWORD>(pcm_.size())); return S_OK; } // 13
  virtual HRESULT WINAPI SetFormat(const void *) { return S_OK; }                                       // 14
  virtual HRESULT WINAPI SetVolume(LONG v) { volume_ = v; return S_OK; }                                // 15
  virtual HRESULT WINAPI SetPan(LONG p) { pan_ = p; return S_OK; }                                      // 16
  virtual HRESULT WINAPI SetFrequency(DWORD f) { freq_ = f ? f : 44100u; return S_OK; }                 // 17
  virtual HRESULT WINAPI Stop() { status_ = 0; return S_OK; }                                           // 18
  virtual HRESULT WINAPI Unlock(void *, DWORD, void *, DWORD) { return S_OK; }                          // 19
  virtual HRESULT WINAPI Restore() { return S_OK; }                                                     // 20

private:
  std::atomic<uint32_t> refs_{1};
  std::vector<uint8_t> pcm_;
  DWORD play_pos_ = 0;
  DWORD freq_ = 44100;
  DWORD status_ = 0;
  LONG volume_ = 0;
  LONG pan_ = 0;
};

class DirectSoundImpl {
public:
  virtual HRESULT WINAPI QueryInterface(const void *, void **ppv) {
    if (!ppv) return E_POINTER;
    *ppv = this;
    AddRef();
    return S_OK;
  }
  virtual ULONG WINAPI AddRef() { return ++refs_; }
  virtual ULONG WINAPI Release() {
    ULONG r = --refs_;
    if (r == 0) delete this;
    return r;
  }
  virtual HRESULT WINAPI CreateSoundBuffer(const void *desc, void **out, void *) {                      // 3
    if (!out) return E_POINTER;
    uint32_t bytes = 65536u;
    if (desc) {
      const auto *u = static_cast<const uint32_t *>(desc);
      if (u[2] > 0u) bytes = u[2];
    }
    *out = new DirectSoundBufferImpl(bytes);
    return S_OK;
  }
  virtual HRESULT WINAPI GetCaps(void *caps) {
    if (caps) {
      auto *u = static_cast<uint32_t *>(caps);
      const uint32_t sz = u[0];
      if (sz >= 16u && sz <= 256u) {
        std::memset(u + 1, 0, sz - 4u);
        u[1] = 0x00000101u;
      }
    }
    return S_OK;
  }                                                                                                     // 4
  virtual HRESULT WINAPI DuplicateSoundBuffer(void *orig, void **out) {
    if (!out) return E_POINTER;
    (void)orig;
    *out = new DirectSoundBufferImpl(65536u);
    return S_OK;
  }                                                                                                     // 5
  virtual HRESULT WINAPI SetCooperativeLevel(HWND, DWORD) { return S_OK; }                              // 6
  virtual HRESULT WINAPI Compact() { return S_OK; }                                                     // 7
  virtual HRESULT WINAPI GetSpeakerConfig(DWORD *cfg) { if (cfg) *cfg = 2u; return S_OK; }              // 8
  virtual HRESULT WINAPI SetSpeakerConfig(DWORD) { return S_OK; }                                       // 9
  virtual HRESULT WINAPI Initialize(const void *) { return S_OK; }                                      // 10

private:
  std::atomic<uint32_t> refs_{1};
};

} // namespace

HRESULT WINAPI DirectSoundCreate(void * /*guid*/, void **ds, void * /*outer*/) {
  if (!ds) return E_POINTER;
  *ds = new DirectSoundImpl();
  std::fprintf(stderr, "[bat-bricks:audio] DirectSoundCreate -> %p\n", *ds);
  return S_OK;
}
namespace {

class DirectInputDevice8Impl {
public:
  enum class Kind { Keyboard, Mouse, Gamepad };

  explicit DirectInputDevice8Impl(Kind kind, uint32_t gamepad_idx = 0) : kind_(kind) {
    if (kind_ == Kind::Gamepad) {
      joystick_.Open(gamepad_idx);
    }
  }

  virtual HRESULT WINAPI QueryInterface(const void *, void **ppv) {
    if (!ppv) return E_POINTER;
    *ppv = this;
    AddRef();
    return S_OK;
  }
  virtual ULONG WINAPI AddRef() { return ++refs_; }
  virtual ULONG WINAPI Release() {
    ULONG r = --refs_;
    if (r == 0) delete this;
    return r;
  }
  // slot 3: GetCapabilities
  virtual HRESULT WINAPI GetCapabilities(void *caps) {
    if (caps) {
      auto *u = static_cast<uint32_t *>(caps);
      u[1] = 1u; // DIDC_ATTACHED
      if (kind_ == Kind::Keyboard) {
        u[2] = 0x00000413u; // DI8DEVTYPE_KEYBOARD
        u[3] = 0u;          // axes
        u[4] = 256u;        // buttons (DIK_* keys)
        u[5] = 0u;          // povs
      } else if (kind_ == Kind::Mouse) {
        u[2] = 0x00000112u; // DI8DEVTYPE_MOUSE
        u[3] = 3u;          // axes (X, Y, Z)
        u[4] = 4u;          // buttons
        u[5] = 0u;          // povs
      } else {
        u[2] = 0x00000115u; // DI8DEVTYPE_GAMEPAD
        u[3] = joystick_.NumAxes();
        u[4] = joystick_.NumButtons();
        u[5] = joystick_.NumPovs();
      }
    }
    return S_OK;
  }
  virtual HRESULT WINAPI EnumObjects(void *, void *, DWORD) { return S_OK; }              // slot 4
  virtual HRESULT WINAPI GetProperty(const void *, void *) { return S_OK; }               // slot 5
  virtual HRESULT WINAPI SetProperty(const void *, const void *) { return S_OK; }         // slot 6
  virtual HRESULT WINAPI Acquire() { return S_OK; }                                       // slot 7
  virtual HRESULT WINAPI Unacquire() { return S_OK; }                                     // slot 8
  virtual HRESULT WINAPI GetDeviceState(DWORD cb, void *data) {                           // slot 9
    if (!data || cb == 0) return E_INVALIDARG;
    std::memset(data, 0, cb);
    if (kind_ == Kind::Keyboard) {
      uint8_t keys[256]{};
      g_input_state.SnapshotKeyboard(keys, g_presented_frame_count.load(std::memory_order_relaxed));
      const DWORD n = cb < 256u ? cb : 256u;
      std::memcpy(data, keys, n);
      return S_OK;
    }
    if (kind_ == Kind::Mouse) {
      int32_t axes[3]{};
      uint8_t btns[8]{};
      g_input_state.SnapshotMouse(axes, btns);
      if (cb >= 12u) std::memcpy(data, axes, 12u);
      if (cb > 12u) {
        const DWORD bn = (cb - 12u) < 8u ? (cb - 12u) : 8u;
        std::memcpy(static_cast<uint8_t *>(data) + 12, btns, bn);
      }
      return S_OK;
    }
    joystick_.Poll();
    const auto &st = joystick_.State();
    const DWORD n = cb < sizeof(st) ? cb : sizeof(st);
    std::memcpy(data, &st, n);
    return S_OK;
  }
  virtual HRESULT WINAPI GetDeviceData(DWORD, void *, DWORD *inout, DWORD) {              // slot 10
    if (inout) *inout = 0;
    return S_OK;
  }
  virtual HRESULT WINAPI SetDataFormat(const void *) { return S_OK; }                     // slot 11
  virtual HRESULT WINAPI SetEventNotification(HANDLE) { return S_OK; }                    // slot 12
  virtual HRESULT WINAPI SetCooperativeLevel(HWND, DWORD) { return S_OK; }                // slot 13
  virtual HRESULT WINAPI GetObjectInfo(void *, DWORD, DWORD) { return E_FAIL; }           // slot 14
  virtual HRESULT WINAPI GetDeviceInfo(void *) { return E_FAIL; }                         // slot 15
  virtual HRESULT WINAPI RunControlPanel(HWND, DWORD) { return S_OK; }                    // slot 16
  virtual HRESULT WINAPI Initialize(HINSTANCE, DWORD, const void *) { return S_OK; }      // slot 17
  virtual HRESULT WINAPI CreateEffect(const void *, const void *, void **, void *) { return E_FAIL; } // 18
  virtual HRESULT WINAPI EnumEffects(void *, void *, DWORD) { return S_OK; }              // 19
  virtual HRESULT WINAPI GetEffectInfo(void *, const void *) { return E_FAIL; }           // 20
  virtual HRESULT WINAPI GetForceFeedbackState(DWORD *s) { if (s) *s = 0; return S_OK; }  // 21
  virtual HRESULT WINAPI SendForceFeedbackCommand(DWORD) { return S_OK; }                 // 22
  virtual HRESULT WINAPI EnumCreatedEffectObjects(void *, void *, DWORD) { return S_OK; } // 23
  virtual HRESULT WINAPI Escape(void *) { return E_FAIL; }                                // 24
  virtual HRESULT WINAPI Poll() {                                                         // 25
    if (kind_ == Kind::Gamepad) {
      joystick_.Poll();
    } else {
      PumpNativeWindowEvents();
    }
    return S_OK;
  }
  virtual HRESULT WINAPI SendDeviceData(DWORD, const void *, DWORD *n, DWORD) { if (n) *n = 0; return S_OK; } // 26
  virtual HRESULT WINAPI EnumEffectsInFile(const char *, void *, void *, DWORD) { return S_OK; } // 27
  virtual HRESULT WINAPI WriteEffectToFile(const char *, DWORD, void *, DWORD) { return S_OK; }  // 28
  virtual HRESULT WINAPI BuildActionMap(void *, const char *, DWORD) { return S_OK; }     // 29
  virtual HRESULT WINAPI SetActionMap(void *, const char *, DWORD) { return S_OK; }       // 30
  virtual HRESULT WINAPI GetImageInfo(void *) { return E_FAIL; }                          // 31

private:
  Kind kind_;
  LinuxJoystickReader joystick_;
  std::atomic<uint32_t> refs_{1};
};

class DirectInput8Impl {
public:
  virtual HRESULT WINAPI QueryInterface(const void *, void **ppv) {
    if (!ppv) return E_POINTER;
    *ppv = this;
    AddRef();
    return S_OK;
  }
  virtual ULONG WINAPI AddRef() { return ++refs_; }
  virtual ULONG WINAPI Release() {
    ULONG r = --refs_;
    if (r == 0) delete this;
    return r;
  }
  virtual HRESULT WINAPI CreateDevice(const void *guid_ptr, void **out_dev, void *) {     // slot 3
    if (!out_dev) return E_POINTER;
    DirectInputDevice8Impl::Kind kind = DirectInputDevice8Impl::Kind::Mouse;
    uint32_t gamepad_idx = 0;
    if (guid_ptr != nullptr) {
      const auto *g = static_cast<const DiGuidRaw *>(guid_ptr);
      if (g->data1 == kGuidSysKeyboard.data1) {
        kind = DirectInputDevice8Impl::Kind::Keyboard;
      } else if (g->data1 == kGuidSysMouse.data1) {
        kind = DirectInputDevice8Impl::Kind::Mouse;
      } else if ((g->data1 & 0xFFFFFF00u) == kGuidGamepadBase) {
        kind = DirectInputDevice8Impl::Kind::Gamepad;
        gamepad_idx = g->data1 & 0xFFu;
      }
    }
    *out_dev = new DirectInputDevice8Impl(kind, gamepad_idx);
    return S_OK;
  }
  virtual HRESULT WINAPI EnumDevices(DWORD dev_class, void *cb_ptr, void *ctx, DWORD) {   // slot 4
    using EnumCb = int32_t(WINAPI *)(const DiDeviceInstanceA *, void *);
    if (!cb_ptr) return S_OK;
    auto *cb = reinterpret_cast<EnumCb>(cb_ptr);
    if (dev_class == 0u || dev_class == 3u) { // DI8DEVCLASS_ALL / DI8DEVCLASS_KEYBOARD
      DiDeviceInstanceA inst{};
      inst.size = sizeof(inst);
      inst.instance = kGuidSysKeyboard;
      inst.product = kGuidSysKeyboard;
      inst.device_type = 0x00000413u; // DI8DEVTYPE_KEYBOARD (low byte 19)
      std::strncpy(inst.instance_name, "Keyboard", sizeof(inst.instance_name) - 1);
      std::strncpy(inst.product_name, "Keyboard", sizeof(inst.product_name) - 1);
      cb(&inst, ctx);
    }
    if (dev_class == 0u || dev_class == 4u) { // DI8DEVCLASS_ALL / DI8DEVCLASS_GAMECTRL
#if defined(__linux__) && !defined(__ANDROID__)
      for (uint32_t idx = 0; idx < 4u; ++idx) {
        LinuxJoystickReader probe;
        if (!probe.Open(idx)) continue;
        DiDeviceInstanceA inst{};
        inst.size = sizeof(inst);
        inst.instance = {kGuidGamepadBase + idx, 0x1337u, 0x4242u, {1, 2, 3, 4, 5, 6, 7, 8}};
        inst.product = inst.instance;
        inst.device_type = 0x00000115u; // DI8DEVTYPE_GAMEPAD (low byte 21)
        const std::string label = probe.Name().empty() ? ("Linux Gamepad " + std::to_string(idx)) : probe.Name();
        std::strncpy(inst.instance_name, label.c_str(), sizeof(inst.instance_name) - 1);
        std::strncpy(inst.product_name, label.c_str(), sizeof(inst.product_name) - 1);
        if (cb(&inst, ctx) == 0) break;
      }
#endif
    }
    return S_OK;
  }
  virtual HRESULT WINAPI GetDeviceStatus(const void *) { return S_OK; }                   // slot 5
  virtual HRESULT WINAPI RunControlPanel(HWND, DWORD) { return S_OK; }                    // slot 6
  virtual HRESULT WINAPI Initialize(HINSTANCE, DWORD) { return S_OK; }                    // slot 7
  virtual HRESULT WINAPI FindDevice(const void *, const char *, void *) { return E_FAIL; }// slot 8
  virtual HRESULT WINAPI EnumDevicesBySemantics(const char *, void *, void *, void *, DWORD) { return S_OK; } // 9
  virtual HRESULT WINAPI ConfigureDevices(void *, void *, DWORD, void *) { return S_OK; } // 10

private:
  std::atomic<uint32_t> refs_{1};
};

} // namespace

HRESULT WINAPI DirectInput8Create(void *, uint32_t, const void *, void **out, void *) {
  if (!out) return E_POINTER;
  *out = new DirectInput8Impl();
  std::fprintf(stderr, "[bat-bricks:input] DirectInput8Create -> %p\n", *out);
  return S_OK;
}
int32_t WINAPI XInputGetState(uint32_t /*port*/, void * /*state*/) { return 1167; /* ERROR_DEVICE_NOT_CONNECTED */ }
uint32_t WINAPI XInputSetState(uint32_t /*port*/, void * /*vib*/) { return 1167u; }
int32_t WINAPI XInputGetCapabilities(uint32_t /*port*/, uint32_t /*flags*/, void * /*caps*/) { return 1167; }

/* Bink video shims (M2 link-up; routes to FFmpeg BinkPlayer in src/port/video/). */
void *WINAPI BinkOpen(const char *name, uint32_t /*flags*/) { LogStubCall(name ? name : "BinkOpen"); return nullptr; }
void WINAPI BinkClose(void * /*bink*/) {}
void WINAPI BinkSetVolume(void * /*bink*/, uint32_t /*track*/, int32_t /*vol*/) {}
void WINAPI BinkGetFrameBuffersInfo(void * /*bink*/, void * /*bufs*/) {}
void WINAPI BinkRegisterFrameBuffers(void * /*bink*/, void * /*bufs*/) {}
void WINAPI BinkPause(void * /*bink*/, int32_t /*pause*/) {}
void WINAPI BinkGoto(void * /*bink*/, uint32_t /*frame*/, int32_t /*flags*/) {}
int32_t WINAPI BinkDoFrame(void * /*bink*/) { return 0; }
int32_t WINAPI BinkShouldSkip(void * /*bink*/) { return 0; }
void WINAPI BinkNextFrame(void * /*bink*/) {}
int32_t WINAPI BinkWait(void * /*bink*/) { return 0; }
uint32_t WINAPI BinkGetRects(void * /*bink*/, uint32_t /*flags*/) { return 0; }
int32_t WINAPI BinkCopyToBuffer(void *, void *, int32_t, uint32_t, uint32_t, uint32_t, uint32_t) { return 0; }
int32_t WINAPI BinkCopyToBufferRect(void *, void *, int32_t, uint32_t, uint32_t, uint32_t,
                                    uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) { return 0; }
int32_t WINAPI BinkSetSoundSystem(void * /*open*/, uint32_t /*param*/) { return 1; }
void *WINAPI BinkOpenDirectSound(uint32_t /*param*/) { return nullptr; }
void WINAPI BinkSetSoundTrack(uint32_t /*total*/, uint32_t * /*tracks*/) {}

void batbricks_vector_constructor_iterator(void *p, uint32_t size, int32_t count, void *ctor) {
  if (!p || !ctor || count <= 0) return;
  auto *fn = reinterpret_cast<void (*)(void *)>(ctor);
  auto *cur = static_cast<uint8_t *>(p);
  for (int32_t i = 0; i < count; ++i) {
    fn(cur);
    cur += size;
  }
}

FILE *batbricks_fopen(const char *path, const char *mode) {
  if (!path || !mode) return nullptr;
  std::string norm(path);
  for (char &ch : norm) {
    if (ch == '\\') ch = '/';
  }
  const bool write_mode = (std::strchr(mode, 'w') != nullptr || std::strchr(mode, 'a') != nullptr ||
                           std::strchr(mode, '+') != nullptr);
  std::filesystem::path resolved(norm);
  if (resolved.is_relative() && norm.rfind("saves/", 0) != 0) {
    resolved = ResolvePath(norm.c_str(), write_mode);
  }
  if (write_mode && !resolved.parent_path().empty()) {
    std::error_code ec;
    std::filesystem::create_directories(resolved.parent_path(), ec);
  }
  return ::fopen(resolved.c_str(), mode);
}

} // extern "C"
