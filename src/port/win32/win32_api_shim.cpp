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
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <filesystem>
#include <memory>
#include <mutex>
#include <pthread.h>
#include <string>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <thread>
#include <time.h>
#include <unistd.h>
#include <unordered_map>
#include <vector>
#include <signal.h>
#include <spawn.h>

#ifdef BAT_BRICKS_WITH_SDL3
#include <SDL3/SDL.h>
#endif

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
  xcb_generic_event_t *(*poll_for_queued_event)(xcb_connection_t *) = nullptr;
  xcb_query_keymap_cookie_t (*query_keymap)(xcb_connection_t *) = nullptr;
  xcb_query_keymap_reply_t *(*query_keymap_reply)(xcb_connection_t *, xcb_query_keymap_cookie_t,
                                                  xcb_generic_error_t **) = nullptr;

  // Optional libxcb-xkb.so.1 for DetectableAutoRepeat (prevents synthetic X11/XWayland KeyRelease on hold).
  struct XkbUseExtReply {
    uint8_t response_type;
    uint8_t supported;
    uint16_t sequence;
    uint32_t length;
    uint16_t server_major;
    uint16_t server_minor;
    uint8_t pad0[20];
  };
  struct XkbPerClientFlagsReply {
    uint8_t response_type;
    uint8_t device_id;
    uint16_t sequence;
    uint32_t length;
    uint32_t supported;
    uint32_t value;
    uint32_t auto_ctrls;
    uint32_t auto_ctrls_values;
    uint8_t pad0[8];
  };
  struct XkbCookie {
    unsigned int sequence;
  };
  void *xkb_lib = nullptr;
  XkbCookie (*xkb_use_extension)(xcb_connection_t *, uint16_t, uint16_t) = nullptr;
  XkbUseExtReply *(*xkb_use_extension_reply)(xcb_connection_t *, XkbCookie, xcb_generic_error_t **) = nullptr;
  XkbCookie (*xkb_per_client_flags)(xcb_connection_t *, uint16_t, uint32_t, uint32_t, uint32_t, uint32_t,
                                    uint32_t) = nullptr;
  XkbPerClientFlagsReply *(*xkb_per_client_flags_reply)(xcb_connection_t *, XkbCookie,
                                                        xcb_generic_error_t **) = nullptr;
  bool detectable_autorepeat = false;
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
    poll_for_queued_event = reinterpret_cast<decltype(poll_for_queued_event)>(dlsym(lib, "xcb_poll_for_queued_event"));
    query_keymap = reinterpret_cast<decltype(query_keymap)>(dlsym(lib, "xcb_query_keymap"));
    query_keymap_reply = reinterpret_cast<decltype(query_keymap_reply)>(dlsym(lib, "xcb_query_keymap_reply"));
    if (!connect || !get_setup || !setup_roots_iterator || !generate_id || !create_window || !map_window || !flush) {
      dlclose(lib);
      lib = nullptr;
      return false;
    }
    xkb_lib = dlopen("libxcb-xkb.so.1", RTLD_LAZY | RTLD_LOCAL);
    if (xkb_lib) {
      xkb_use_extension = reinterpret_cast<decltype(xkb_use_extension)>(dlsym(xkb_lib, "xcb_xkb_use_extension"));
      xkb_use_extension_reply =
          reinterpret_cast<decltype(xkb_use_extension_reply)>(dlsym(xkb_lib, "xcb_xkb_use_extension_reply"));
      xkb_per_client_flags =
          reinterpret_cast<decltype(xkb_per_client_flags)>(dlsym(xkb_lib, "xcb_xkb_per_client_flags"));
      xkb_per_client_flags_reply =
          reinterpret_cast<decltype(xkb_per_client_flags_reply)>(dlsym(xkb_lib, "xcb_xkb_per_client_flags_reply"));
    }
    return true;
  }

  void EnableDetectableAutoRepeat(xcb_connection_t *conn) {
    detectable_autorepeat = false;
    if (!conn || !xkb_use_extension || !xkb_use_extension_reply || !xkb_per_client_flags ||
        !xkb_per_client_flags_reply) {
      return;
    }
    const XkbCookie ext_cookie = xkb_use_extension(conn, 1u, 0u);
    XkbUseExtReply *ext_rep = xkb_use_extension_reply(conn, ext_cookie, nullptr);
    const bool supported = ext_rep && ext_rep->supported != 0u;
    std::free(ext_rep);
    if (!supported) return;
    // XCB_XKB_ID_USE_CORE_KBD = 0x0100, XCB_XKB_PER_CLIENT_FLAG_DETECTABLE_AUTO_REPEAT = 1
    const XkbCookie flag_cookie = xkb_per_client_flags(conn, 0x0100u, 1u, 1u, 0u, 0u, 0u);
    XkbPerClientFlagsReply *flag_rep = xkb_per_client_flags_reply(conn, flag_cookie, nullptr);
    if (flag_rep) {
      detectable_autorepeat = (flag_rep->value & 1u) != 0u;
      std::free(flag_rep);
    }
    std::fprintf(stderr, "[bat-bricks:input] XCB XKB DetectableAutoRepeat=%u\n", detectable_autorepeat ? 1u : 0u);
  }
};
XcbApi g_xcb;
#endif

DxvkXcbWindow *g_primary_window = nullptr;
using GuestWndProcFn = LRESULT(WINAPI *)(HWND, UINT, WPARAM, LPARAM);
GuestWndProcFn g_registered_wndproc = nullptr;
HWND g_registered_hwnd = nullptr;
uint32_t g_last_gamepad_gen = 0;
uint64_t g_last_gamepad_poll_ns = 0;
void *g_dxvk_d3d9_lib = nullptr;
InputSharedState g_input_state;
std::atomic<uint32_t> g_xinput_packet[4]{};

uint64_t MonotonicNs();
uint32_t HandleToId(HANDLE h);

void PumpNativeWindowEvents() {
  // Poll SDL3 gamepad hot-plug at ~5 Hz so controllers powered on during the menu,
  // cutscenes, or gameplay trigger lb1's WM_DEVICECHANGE (0x219) -> RescanDevices().
  const uint64_t now_ns = MonotonicNs();
  if (g_last_gamepad_poll_ns == 0 || now_ns - g_last_gamepad_poll_ns >= 200000000ULL) {
    const bool first_poll = (g_last_gamepad_poll_ns == 0);
    g_last_gamepad_poll_ns = now_ns;
    batbricks::platform::SharedGamepads().Pump();
    const uint32_t gen = batbricks::platform::SharedGamepads().DeviceChangeGeneration();
    if (first_poll) {
      g_last_gamepad_gen = gen;
    } else if (gen != g_last_gamepad_gen) {
      g_last_gamepad_gen = gen;
      if (g_registered_hwnd != nullptr) {
        GuestMsg gm{};
        gm.hwnd = HandleToId(g_registered_hwnd);
        gm.message = 0x0219u; // WM_DEVICECHANGE
        gm.wparam = 0x8000u;  // DBT_DEVICEARRIVAL
        gm.lparam = 0;
        g_msg_queue.Post(gm);
        std::fprintf(stderr, "[bat-bricks:input] Posted WM_DEVICECHANGE (gen=%u) for gamepad hot-plug\n", gen);
      }
    }
  }
#if defined(__linux__)
  if (!g_primary_window || !g_primary_window->connection || !g_xcb.poll_for_event) return;
  auto *conn = static_cast<xcb_connection_t *>(g_primary_window->connection);
  xcb_generic_event_t *queued = nullptr;
  for (;;) {
    xcb_generic_event_t *ev = queued != nullptr ? queued : g_xcb.poll_for_event(conn);
    queued = nullptr;
    if (ev == nullptr) break;
    uint8_t type = ev->response_type & 0x7fu;
    if (type == XCB_KEY_RELEASE) {
      auto *release = reinterpret_cast<xcb_key_release_event_t *>(ev);
      if (g_xcb.poll_for_queued_event != nullptr) {
        xcb_generic_event_t *next = g_xcb.poll_for_queued_event(conn);
        if (next != nullptr) {
          const uint8_t next_type = next->response_type & 0x7fu;
          if (next_type == XCB_KEY_PRESS) {
            auto *press = reinterpret_cast<xcb_key_press_event_t *>(next);
            const uint32_t dt = press->time >= release->time ? (press->time - release->time) : 9999u;
            if (press->detail == release->detail && dt <= 5u) {
              // X11/XWayland synthetic autorepeat release/press pair: stay held.
              std::free(ev);
              ev = next;
              type = XCB_KEY_PRESS;
            } else {
              queued = next;
            }
          } else {
            queued = next;
          }
        }
      }
      if (type == XCB_KEY_RELEASE && !g_xcb.detectable_autorepeat &&
          g_xcb.query_keymap != nullptr && g_xcb.query_keymap_reply != nullptr) {
        xcb_query_keymap_reply_t *km = g_xcb.query_keymap_reply(conn, g_xcb.query_keymap(conn), nullptr);
        if (km != nullptr) {
          const uint8_t kc = release->detail;
          const bool still_down = (km->keys[kc >> 3] & (1u << (kc & 7u))) != 0u;
          std::free(km);
          if (still_down) {
            std::free(ev);
            continue;
          }
        }
      }
    }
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

pthread_mutex_t g_sync_mu = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t g_sync_cv = PTHREAD_COND_INITIALIZER;

struct SyncHandle {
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
  bool handle_closed = false;
};

struct MmTimerEntry {
  std::mutex mu;
  std::condition_variable cv;
  bool cancelled = false;
  std::thread worker;
};
std::mutex g_mm_timers_mu;
std::unordered_map<UINT, std::shared_ptr<MmTimerEntry>> g_mm_timers;
std::atomic<UINT> g_mm_timer_next_id{1};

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
  if (!for_write && !norm.empty() && norm.front() == '/') {
    std::error_code ec;
    std::filesystem::path abs_path(norm);
    if (std::filesystem::exists(abs_path, ec)) {
      return abs_path;
    }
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
    const DWORD rc = th->fn(th->param);
    pthread_mutex_lock(&g_sync_mu);
    th->exit_code = rc;
    th->finished = true;
    const bool destroy_now = th->handle_closed;
    pthread_cond_broadcast(&g_sync_cv);
    pthread_mutex_unlock(&g_sync_mu);
    if (destroy_now) {
      delete th;
    }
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
    if (name && (std::strstr(name, ".ogg") || std::strstr(name, ".OGG") ||
                 std::strstr(name, ".wav") || std::strstr(name, ".WAV"))) {
      static std::atomic<uint32_t> audio_open_fails{0};
      const uint32_t fail_no = audio_open_fails.fetch_add(1, std::memory_order_relaxed);
      if (fail_no < 8u) {
        std::fprintf(stderr, "[bat-bricks:audio] CreateFileA FAIL #%u raw='%s' resolved='%s' errno=%d\n",
                     fail_no + 1u, name, resolved.c_str(), errno);
      }
    }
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
    pthread_mutex_lock(&g_sync_mu);
    const bool ok = g_handles.Release(id, kTagEvent);
    pthread_cond_broadcast(&g_sync_cv);
    pthread_mutex_unlock(&g_sync_mu);
    if (ok) delete sh;
    return ok ? TRUE : FALSE;
  }
  if (auto *sh = g_handles.Get<SyncHandle>(id, kTagMutex)) {
    pthread_mutex_lock(&g_sync_mu);
    const bool ok = g_handles.Release(id, kTagMutex);
    pthread_mutex_unlock(&g_sync_mu);
    if (ok) delete sh;
    return ok ? TRUE : FALSE;
  }
  if (auto *sh = g_handles.Get<SyncHandle>(id, kTagSemaphore)) {
    pthread_mutex_lock(&g_sync_mu);
    const bool ok = g_handles.Release(id, kTagSemaphore);
    pthread_cond_broadcast(&g_sync_cv);
    pthread_mutex_unlock(&g_sync_mu);
    if (ok) delete sh;
    return ok ? TRUE : FALSE;
  }
  if (auto *th = g_handles.Get<ThreadHandle>(id, kTagThread)) {
    pthread_mutex_lock(&g_sync_mu);
    const bool ok = g_handles.Release(id, kTagThread);
    bool destroy_now = false;
    if (ok) {
      th->handle_closed = true;
      destroy_now = !th->started || th->finished;
    }
    pthread_mutex_unlock(&g_sync_mu);
    if (destroy_now) delete th;
    return ok ? TRUE : FALSE;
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
  pthread_mutex_lock(&g_sync_mu);
  auto *sh = g_handles.Get<SyncHandle>(HandleToId(h), kTagEvent);
  if (sh == nullptr) {
    pthread_mutex_unlock(&g_sync_mu);
    return FALSE;
  }
  sh->signaled = true;
  pthread_cond_broadcast(&g_sync_cv);
  pthread_mutex_unlock(&g_sync_mu);
  return TRUE;
}

BOOL WINAPI ResetEvent(HANDLE h) {
  pthread_mutex_lock(&g_sync_mu);
  auto *sh = g_handles.Get<SyncHandle>(HandleToId(h), kTagEvent);
  if (sh == nullptr) {
    pthread_mutex_unlock(&g_sync_mu);
    return FALSE;
  }
  sh->signaled = false;
  pthread_mutex_unlock(&g_sync_mu);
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
  pthread_mutex_lock(&g_sync_mu);
  auto *sh = g_handles.Get<SyncHandle>(HandleToId(h), kTagSemaphore);
  if (sh == nullptr) {
    pthread_mutex_unlock(&g_sync_mu);
    return FALSE;
  }
  if (prev_cnt != nullptr) *prev_cnt = sh->count;
  sh->count += static_cast<int>(rel_cnt);
  pthread_cond_broadcast(&g_sync_cv);
  pthread_mutex_unlock(&g_sync_mu);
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

namespace {
bool IsHandleSignaledLocked(HANDLE h) {
  const uint32_t id = HandleToId(h);
  if (auto *ev = g_handles.Get<SyncHandle>(id, kTagEvent)) {
    return ev->signaled;
  }
  if (auto *sem = g_handles.Get<SyncHandle>(id, kTagSemaphore)) {
    return sem->count > 0;
  }
  if (auto *th = g_handles.Get<ThreadHandle>(id, kTagThread)) {
    return th->finished;
  }
  return true; // Mutex / unknown handles are immediately signaled
}

void ConsumeHandleSignaledLocked(HANDLE h) {
  const uint32_t id = HandleToId(h);
  if (auto *ev = g_handles.Get<SyncHandle>(id, kTagEvent)) {
    if (!ev->manual_reset) ev->signaled = false;
    return;
  }
  if (auto *sem = g_handles.Get<SyncHandle>(id, kTagSemaphore)) {
    if (sem->count > 0) --sem->count;
    return;
  }
}
} // namespace

DWORD WINAPI WaitForMultipleObjects(DWORD count, const HANDLE *handles, BOOL wait_all, DWORD ms) {
  if (count == 0 || handles == nullptr) return WAIT_FAILED;
  struct timespec deadline {};
  if (ms != INFINITE && ms != 0) {
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += ms / 1000u;
    deadline.tv_nsec += static_cast<long>((ms % 1000u) * 1000000u);
    if (deadline.tv_nsec >= 1000000000L) {
      deadline.tv_sec += 1;
      deadline.tv_nsec -= 1000000000L;
    }
  }

  pthread_mutex_lock(&g_sync_mu);
  for (;;) {
    if (wait_all) {
      bool all_ready = true;
      for (DWORD i = 0; i < count; ++i) {
        if (!IsHandleSignaledLocked(handles[i])) {
          all_ready = false;
          break;
        }
      }
      if (all_ready) {
        for (DWORD i = 0; i < count; ++i) ConsumeHandleSignaledLocked(handles[i]);
        pthread_mutex_unlock(&g_sync_mu);
        return WAIT_OBJECT_0;
      }
    } else {
      for (DWORD i = 0; i < count; ++i) {
        if (IsHandleSignaledLocked(handles[i])) {
          ConsumeHandleSignaledLocked(handles[i]);
          pthread_mutex_unlock(&g_sync_mu);
          return WAIT_OBJECT_0 + i;
        }
      }
    }

    if (ms == 0) {
      pthread_mutex_unlock(&g_sync_mu);
      return WAIT_TIMEOUT;
    }
    if (ms == INFINITE) {
      pthread_cond_wait(&g_sync_cv, &g_sync_mu);
    } else {
      if (pthread_cond_timedwait(&g_sync_cv, &g_sync_mu, &deadline) == ETIMEDOUT) {
        pthread_mutex_unlock(&g_sync_mu);
        return WAIT_TIMEOUT;
      }
    }
  }
}

DWORD WINAPI WaitForSingleObject(HANDLE h, DWORD ms) {
  return WaitForMultipleObjects(1u, &h, FALSE, ms);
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
UINT WINAPI timeSetEvent(UINT delay, UINT /*res*/, LPTIMECALLBACK cb, DWORD_PTR user, UINT fu) {
  if (delay == 0u || cb == nullptr) return 0u;
  const UINT id = g_mm_timer_next_id.fetch_add(1u, std::memory_order_relaxed);
  auto entry = std::make_shared<MmTimerEntry>();
  const bool periodic = (fu & 0x01u) != 0u;
  const UINT cb_type = fu & 0x30u; // 0x00=FUNCTION, 0x20=EVENT_SET, 0x30=EVENT_PULSE
  {
    std::lock_guard<std::mutex> lk(g_mm_timers_mu);
    g_mm_timers[id] = entry;
  }
  entry->worker = std::thread([entry, id, delay, cb, user, periodic, cb_type]() {
    std::unique_lock<std::mutex> lk(entry->mu);
    for (;;) {
      if (entry->cv.wait_for(lk, std::chrono::milliseconds(delay), [&] { return entry->cancelled; })) {
        break;
      }
      lk.unlock();
      if (cb_type == 0x20u || cb_type == 0x30u) {
        SetEvent(reinterpret_cast<HANDLE>(cb));
      } else if (cb_type == 0x00u) {
        cb(id, 0u, user, 0u, 0u);
      }
      if (!periodic) break;
      lk.lock();
    }
  });
  return id;
}

UINT WINAPI timeKillEvent(UINT id) {
  std::shared_ptr<MmTimerEntry> entry;
  {
    std::lock_guard<std::mutex> lk(g_mm_timers_mu);
    auto it = g_mm_timers.find(id);
    if (it == g_mm_timers.end()) return 165u; // TIMERR_NOCANDO
    entry = std::move(it->second);
    g_mm_timers.erase(it);
  }
  {
    std::lock_guard<std::mutex> lk(entry->mu);
    entry->cancelled = true;
  }
  entry->cv.notify_all();
  if (entry->worker.joinable() && entry->worker.get_id() != std::this_thread::get_id()) {
    entry->worker.join();
  }
  return 0u;
}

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
ATOM WINAPI RegisterClassExA(const void *wc) {
  if (wc != nullptr) {
    struct GuestWndClassExA {
      UINT cbSize;
      UINT style;
      GuestWndProcFn lpfnWndProc;
    };
    const auto *cls = static_cast<const GuestWndClassExA *>(wc);
    if (cls->lpfnWndProc != nullptr) {
      g_registered_wndproc = cls->lpfnWndProc;
    }
  }
  return 1u;
}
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
      g_xcb.EnableDetectableAutoRepeat(conn);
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
  if (!g_primary_window) {
    g_primary_window = win;
    g_registered_hwnd = reinterpret_cast<HWND>(win);
    if (g_registered_wndproc != nullptr) {
      const uint32_t hwnd_id = HandleToId(g_registered_hwnd);
      g_msg_queue.RegisterWndProc(hwnd_id, [](uint32_t /*hwnd*/, uint32_t msg, uint32_t wp, int32_t lp) -> int32_t {
        if (g_registered_wndproc != nullptr) {
          return static_cast<int32_t>(g_registered_wndproc(g_registered_hwnd, msg, wp, lp));
        }
        return 0;
      });
    }
  }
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

namespace {
// Minimal WMI COM bridge for lb1's IsXInputProduct() (unk_0051e910.cpp:6865).
// Exact vtable slot layouts verified against third_party/lb1/src/batman/unk_0051e910.cpp:6809-6860.
class WbemClassObjectImpl {
public:
  explicit WbemClassObjectImpl(std::wstring device_id) : device_id_(std::move(device_id)) {}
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
  virtual HRESULT WINAPI GetQualifierSet() { return E_FAIL; }                                           // slot 3
  virtual HRESULT WINAPI Get(const WCHAR *name, LONG /*flags*/, VARIANT *value, LONG *, LONG *) {       // slot 4
    if (!value) return E_POINTER;
    std::memset(value, 0, sizeof(*value));
    if (name && std::wcscmp(name, L"DeviceID") == 0) {
      value->vt = VT_BSTR;
      value->bstrVal = const_cast<BSTR>(device_id_.c_str());
      return S_OK;
    }
    return E_FAIL;
  }

private:
  std::wstring device_id_;
  std::atomic<uint32_t> refs_{1};
};

class EnumWbemClassObjectImpl {
public:
  explicit EnumWbemClassObjectImpl(std::vector<std::wstring> ids) : ids_(std::move(ids)) {}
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
  virtual HRESULT WINAPI Reset() { index_ = 0; return S_OK; }                                           // slot 3
  virtual HRESULT WINAPI Next(LONG /*timeout*/, ULONG count, void **objects, ULONG *returned) {         // slot 4
    if (returned) *returned = 0;
    if (!objects || count == 0) return S_OK;
    ULONG out = 0;
    while (out < count && index_ < ids_.size()) {
      objects[out++] = new WbemClassObjectImpl(ids_[index_++]);
    }
    if (returned) *returned = out;
    return out > 0 ? S_OK : 1 /* WBEM_S_FALSE */;
  }

private:
  std::vector<std::wstring> ids_;
  size_t index_ = 0;
  std::atomic<uint32_t> refs_{1};
};

class WbemServicesImpl {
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
  virtual HRESULT WINAPI v3() { return E_FAIL; }
  virtual HRESULT WINAPI v4() { return E_FAIL; }
  virtual HRESULT WINAPI v5() { return E_FAIL; }
  virtual HRESULT WINAPI v6() { return E_FAIL; }
  virtual HRESULT WINAPI v7() { return E_FAIL; }
  virtual HRESULT WINAPI v8() { return E_FAIL; }
  virtual HRESULT WINAPI v9() { return E_FAIL; }
  virtual HRESULT WINAPI v10() { return E_FAIL; }
  virtual HRESULT WINAPI v11() { return E_FAIL; }
  virtual HRESULT WINAPI v12() { return E_FAIL; }
  virtual HRESULT WINAPI v13() { return E_FAIL; }
  virtual HRESULT WINAPI v14() { return E_FAIL; }
  virtual HRESULT WINAPI v15() { return E_FAIL; }
  virtual HRESULT WINAPI v16() { return E_FAIL; }
  virtual HRESULT WINAPI v17() { return E_FAIL; }
  virtual HRESULT WINAPI CreateInstanceEnum(BSTR /*cls*/, LONG /*flags*/, void * /*ctx*/, void **out) { // slot 18
    if (!out) return E_POINTER;
    std::vector<std::wstring> ids;
    const uint32_t count = std::min(4u, batbricks::platform::SharedGamepads().ConnectedCount());
    for (uint32_t i = 0; i < count; ++i) {
      ids.push_back(L"HID\\VID_045E&PID_028E&IG_0" + std::to_wstring(i));
    }
    *out = new EnumWbemClassObjectImpl(std::move(ids));
    return S_OK;
  }

private:
  std::atomic<uint32_t> refs_{1};
};

class WbemLocatorImpl {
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
  virtual HRESULT WINAPI ConnectServer(BSTR, BSTR, BSTR, BSTR, LONG, BSTR, void *, void **out) {        // slot 3
    if (!out) return E_POINTER;
    *out = new WbemServicesImpl();
    return S_OK;
  }

private:
  std::atomic<uint32_t> refs_{1};
};
} // namespace

HRESULT WINAPI CoInitialize(LPVOID /*reserved*/) { return S_OK; }
HRESULT WINAPI CoInitializeEx(LPVOID /*reserved*/, DWORD /*coinit*/) { return S_OK; }
void WINAPI CoUninitialize(void) {}
HRESULT WINAPI CoCreateInstance(REFCLSID rclsid, void * /*outer*/, DWORD /*ctx*/, REFIID /*riid*/, LPVOID *ppv) {
  if (!ppv) return E_POINTER;
  *ppv = nullptr;
  // Standard CLSID_WbemLocator {4590f811-1d3a-11d0-891f-00aa004b2e24} (verified in retail EXE @ 0x464e88).
  static constexpr uint8_t kClsidWbemLocator[16] = {
      0x11, 0xf8, 0x90, 0x45, 0x3a, 0x1d, 0xd0, 0x11,
      0x89, 0x1f, 0x00, 0xaa, 0x00, 0x4b, 0x2e, 0x24};
  if (std::memcmp(&rclsid, kClsidWbemLocator, sizeof(kClsidWbemLocator)) == 0) {
    *ppv = new WbemLocatorImpl();
    return S_OK;
  }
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

HRESULT CreateTgaTextureFromMemoryImpl(IDirect3DDevice9 *dev, const uint8_t *bytes, uint32_t src_size,
                                       uint32_t usage, int32_t pool_in, void *info_out, void **tex_out) {
  if (src_size < 18u) return E_FAIL;
  const uint8_t id_len = bytes[0];
  const uint8_t cmap_type = bytes[1];
  const uint8_t img_type = bytes[2];
  const uint16_t width = static_cast<uint16_t>(bytes[12] | (bytes[13] << 8u));
  const uint16_t height = static_cast<uint16_t>(bytes[14] | (bytes[15] << 8u));
  const uint8_t bpp = bytes[16];
  const uint8_t desc = bytes[17];
  if (cmap_type != 0u || img_type != 2u || width == 0u || height == 0u || (bpp != 24u && bpp != 32u)) {
    return E_FAIL;
  }
  const uint32_t src_bpp = bpp / 8u;
  const size_t data_off = 18u + static_cast<size_t>(id_len);
  const size_t pixel_bytes = static_cast<size_t>(width) * static_cast<size_t>(height) * src_bpp;
  if (data_off + pixel_bytes > src_size) return E_FAIL;

  const D3DFORMAT fmt = (bpp == 32u) ? D3DFMT_A8R8G8B8 : D3DFMT_X8R8G8B8;
  if (info_out) {
    auto *ii = static_cast<D3dxImageInfoAbi *>(info_out);
    ii->Width = width;
    ii->Height = height;
    ii->Depth = 1;
    ii->MipLevels = 1;
    ii->Format = static_cast<int32_t>(fmt);
    ii->ResourceType = static_cast<int32_t>(D3DRTYPE_TEXTURE);
    ii->ImageFileFormat = 2; // D3DXIFF_TGA
  }
  const D3DPOOL pool = (pool_in >= 0 && pool_in <= 3) ? static_cast<D3DPOOL>(pool_in) : D3DPOOL_MANAGED;
  IDirect3DTexture9 *tex = nullptr;
  HRESULT hr = dev->CreateTexture(width, height, 1, usage, fmt, pool, &tex, nullptr);
  if (hr != D3D_OK || !tex) return hr != D3D_OK ? hr : E_FAIL;

  D3DLOCKED_RECT lr{};
  if (tex->LockRect(0, &lr, nullptr, 0) == D3D_OK && lr.pBits) {
    const bool top_down = (desc & 0x20u) != 0u;
    for (uint32_t y = 0; y < height; ++y) {
      const uint32_t sy = top_down ? y : (height - 1u - y);
      const uint8_t *srow = bytes + data_off + static_cast<size_t>(sy) * width * src_bpp;
      auto *drow = static_cast<uint8_t *>(lr.pBits) + static_cast<size_t>(y) * static_cast<size_t>(lr.Pitch);
      if (src_bpp == 4u) {
        std::memcpy(drow, srow, static_cast<size_t>(width) * 4u);
      } else {
        for (uint32_t x = 0; x < width; ++x) {
          drow[x * 4 + 0] = srow[x * 3 + 0];
          drow[x * 4 + 1] = srow[x * 3 + 1];
          drow[x * 4 + 2] = srow[x * 3 + 2];
          drow[x * 4 + 3] = 0xffu;
        }
      }
    }
    tex->UnlockRect(0);
  }
  *tex_out = tex;
  return D3D_OK;
}

HRESULT CreateDdsTextureFromMemoryImpl(IDirect3DDevice9 *dev, const void *src_data, uint32_t src_size,
                                       uint32_t req_levels, uint32_t usage, int32_t pool_in,
                                       void *info_out, void **tex_out) {
  if (tex_out) *tex_out = nullptr;
  if (!dev || !src_data || src_size < 18u || !tex_out) return E_INVALIDARG;
  const auto *bytes = static_cast<const uint8_t *>(src_data);
  if (src_size < 128u || ReadDdsU32(bytes, 0) != 0x20534444u /* "DDS " */) {
    if (CreateTgaTextureFromMemoryImpl(dev, bytes, src_size, usage, pool_in, info_out, tex_out) == D3D_OK) {
      return D3D_OK;
    }
    std::fprintf(stderr, "[bat-bricks:d3dx] Non-DDS texture magic=0x%08x size=%u\n",
                 src_size >= 4u ? ReadDdsU32(bytes, 0) : 0u, src_size);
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
    if (fourcc == D3DFMT_DXT1 || fourcc == 0x31495441u /* ATI1 */) { is_bc = true; block_bytes = 8; }
    else if (fourcc == D3DFMT_DXT2 || fourcc == D3DFMT_DXT3 || fourcc == D3DFMT_DXT4 ||
             fourcc == D3DFMT_DXT5 || fourcc == 0x32495441u /* ATI2 */) {
      is_bc = true; block_bytes = 16;
    } else if (fourcc == 111u) { src_bpp = 2; } // R16F
    else if (fourcc == 112u) { src_bpp = 4; }   // G16R16F
    else if (fourcc == 113u) { src_bpp = 8; }   // A16B16G16R16F
    else if (fourcc == 114u) { src_bpp = 4; }   // R32F
    else if (fourcc == 115u) { src_bpp = 8; }   // G32R32F
    else if (fourcc == 116u) { src_bpp = 16; }  // A32B32G32R32F
  } else if ((pf_flags & 0x80000u) != 0u) { // DDPF_BUMPDUDV
    if (rgb_bits == 16u) { fmt = static_cast<D3DFORMAT>(60); src_bpp = 2; }      // D3DFMT_V8U8
    else if (rgb_bits == 32u) { fmt = static_cast<D3DFORMAT>(63); src_bpp = 4; } // D3DFMT_Q8W8V8U8
  } else if (rgb_bits == 32u) {
    if (r_mask == 0x3ff00000u) {
      fmt = static_cast<D3DFORMAT>(35); // A2R10G10B10
    } else if (r_mask == 0x000003ffu) {
      fmt = static_cast<D3DFORMAT>(31); // A2B10G10R10
    } else {
      fmt = (a_mask != 0u) ? D3DFMT_A8R8G8B8 : D3DFMT_X8R8G8B8;
      swap_rb = (r_mask == 0x000000ffu);
    }
    src_bpp = 4;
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
    else if (r_mask == 0xffffu) fmt = static_cast<D3DFORMAT>(81);  // L16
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
  const uint32_t dds_flags = ReadDdsU32(bytes, 8);
  const uint32_t height = ReadDdsU32(bytes, 12);
  const uint32_t width = ReadDdsU32(bytes, 16);
  const uint32_t edge = std::max(width, height);
  uint32_t mip_count = ((dds_flags & 0x20000u) != 0u) ? ReadDdsU32(bytes, 28) : 1u;
  if (mip_count == 0u) mip_count = 1u;
  const uint32_t pf_flags = ReadDdsU32(bytes, 80);
  const uint32_t fourcc = ReadDdsU32(bytes, 84);
  const uint32_t rgb_bits = ReadDdsU32(bytes, 88);
  const uint32_t r_mask = ReadDdsU32(bytes, 92);
  const uint32_t a_mask = ReadDdsU32(bytes, 104);
  D3DFORMAT fmt = D3DFMT_A8R8G8B8;
  bool block_compressed = false;
  uint32_t block_bytes = 0;
  uint32_t bpp = 4;
  bool swap_rb = false;
  bool expand_24 = false;
  if ((pf_flags & 0x4u) != 0u) {
    fmt = static_cast<D3DFORMAT>(fourcc);
    if (fourcc == D3DFMT_DXT1) { block_compressed = true; block_bytes = 8u; }
    else if (fourcc == D3DFMT_DXT2 || fourcc == D3DFMT_DXT3 || fourcc == D3DFMT_DXT4 || fourcc == D3DFMT_DXT5) {
      block_compressed = true; block_bytes = 16u;
    } else if (fourcc == 111u) { bpp = 2u; }  // R16F
    else if (fourcc == 112u) { bpp = 4u; }    // G16R16F
    else if (fourcc == 113u) { bpp = 8u; }    // A16B16G16R16F
    else if (fourcc == 114u) { bpp = 4u; }    // R32F
    else if (fourcc == 115u) { bpp = 8u; }    // G32R32F
    else if (fourcc == 116u) { bpp = 16u; }   // A32B32G32R32F
    else {
      std::fprintf(stderr, "[bat-bricks:d3dx] Unsupported cubemap fourcc=0x%08x\n", fourcc);
      return D3DERR_INVALIDCALL;
    }
  } else if (rgb_bits == 32u) {
    fmt = (a_mask != 0u) ? D3DFMT_A8R8G8B8 : D3DFMT_X8R8G8B8;
    bpp = 4u;
    swap_rb = (r_mask == 0x000000ffu);
  } else if (rgb_bits == 24u) {
    fmt = D3DFMT_X8R8G8B8;
    bpp = 3u;
    expand_24 = true;
    swap_rb = (r_mask == 0x000000ffu);
  } else if (rgb_bits == 16u) {
    bpp = 2u;
    if (a_mask == 0xf000u) fmt = static_cast<D3DFORMAT>(26);
    else if (a_mask == 0x8000u) fmt = static_cast<D3DFORMAT>(25);
    else fmt = D3DFMT_R5G6B5;
  } else if (rgb_bits == 8u) {
    bpp = 1u;
    fmt = (a_mask == 0xffu) ? static_cast<D3DFORMAT>(28) : D3DFMT_L8;
  }

  IDirect3DCubeTexture9 *cube = nullptr;
  HRESULT hr = device->CreateCubeTexture(edge, mip_count, 0, fmt, D3DPOOL_MANAGED, &cube, nullptr);
  if (hr != D3D_OK || !cube) {
    std::fprintf(stderr, "[bat-bricks:d3dx] CreateCubeTexture(%u mips=%u fmt=0x%x) failed hr=0x%08lx\n",
                 edge, mip_count, static_cast<unsigned>(fmt), static_cast<unsigned long>(hr));
    return hr;
  }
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
          const uint8_t *srow = bytes + off + static_cast<size_t>(r) * static_cast<size_t>(row_bytes);
          auto *drow = static_cast<uint8_t *>(lr.pBits) + static_cast<size_t>(r) * static_cast<size_t>(lr.Pitch);
          if (expand_24) {
            for (uint32_t x = 0; x < me; ++x) {
              drow[x * 4 + 0] = swap_rb ? srow[x * 3 + 2] : srow[x * 3 + 0];
              drow[x * 4 + 1] = srow[x * 3 + 1];
              drow[x * 4 + 2] = swap_rb ? srow[x * 3 + 0] : srow[x * 3 + 2];
              drow[x * 4 + 3] = 0xffu;
            }
          } else if (swap_rb && bpp == 4u) {
            for (uint32_t x = 0; x < me; ++x) {
              drow[x * 4 + 0] = srow[x * 4 + 2];
              drow[x * 4 + 1] = srow[x * 4 + 1];
              drow[x * 4 + 2] = srow[x * 4 + 0];
              drow[x * 4 + 3] = srow[x * 4 + 3];
            }
          } else {
            std::memcpy(drow, srow, row_bytes);
          }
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
HRESULT WINAPI D3DXCreateBuffer(uint32_t size, void **out) {
  if (!out) return E_POINTER;
  *out = new D3dxBufferImpl(std::vector<uint8_t>(size, 0u));
  return S_OK;
}
HRESULT WINAPI D3DXCreateEffectCompiler(const char *, uint32_t, const void *, void *, uint32_t, void **compiler,
                                        void **errors) {
  LogStubCall("D3DXCreateEffectCompiler");
  if (compiler) *compiler = nullptr;
  if (errors) *errors = nullptr;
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

class DirectSound3DBufferImpl {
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
  virtual HRESULT WINAPI GetConeAngles(DWORD *, DWORD *) { return S_OK; }                               // 4
  virtual HRESULT WINAPI GetConeOrientation(void *) { return S_OK; }                                    // 5
  virtual HRESULT WINAPI GetConeOutsideVolume(LONG *) { return S_OK; }                                  // 6
  virtual HRESULT WINAPI GetMaxDistance(float *v) { if (v) *v = 1e9f; return S_OK; }                    // 7
  virtual HRESULT WINAPI GetMinDistance(float *v) { if (v) *v = 1.0f; return S_OK; }                    // 8
  virtual HRESULT WINAPI GetMode(DWORD *m) { if (m) *m = 0u; return S_OK; }                             // 9
  virtual HRESULT WINAPI GetPosition(void *) { return S_OK; }                                           // 10
  virtual HRESULT WINAPI GetVelocity(void *) { return S_OK; }                                           // 11
  virtual HRESULT WINAPI SetAllParameters(const void *, DWORD) { return S_OK; }                         // 12
  virtual HRESULT WINAPI SetConeAngles(DWORD, DWORD, DWORD) { return S_OK; }                            // 13
  virtual HRESULT WINAPI SetConeOrientation(float, float, float, DWORD) { return S_OK; }                // 14
  virtual HRESULT WINAPI SetConeOutsideVolume(LONG, DWORD) { return S_OK; }                             // 15
  virtual HRESULT WINAPI SetMaxDistance(float, DWORD) { return S_OK; }                                  // 16
  virtual HRESULT WINAPI SetMinDistance(float, DWORD) { return S_OK; }                                  // 17
  virtual HRESULT WINAPI SetMode(DWORD, DWORD) { return S_OK; }                                         // 18
  virtual HRESULT WINAPI SetPosition(float, float, float, DWORD) { return S_OK; }                       // 19
  virtual HRESULT WINAPI SetVelocity(float, float, float, DWORD) { return S_OK; }                       // 20

private:
  std::atomic<uint32_t> refs_{1};
};

#ifdef BAT_BRICKS_WITH_SDL3
SDL_AudioDeviceID EnsureSharedAudioDevice() {
  static std::mutex dev_mu;
  static SDL_AudioDeviceID dev_id = 0;
  std::lock_guard<std::mutex> lk(dev_mu);
  if (dev_id != 0) return dev_id;
  if ((SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) == 0 && !SDL_InitSubSystem(SDL_INIT_AUDIO)) {
    std::fprintf(stderr, "[bat-bricks:audio] SDL3 audio init failed: %s\n", SDL_GetError());
    return 0;
  }
  SDL_AudioSpec desired{};
  desired.format = SDL_AUDIO_S16LE;
  desired.channels = 2;
  desired.freq = 44100;
  dev_id = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &desired);
  if (dev_id == 0) {
    std::fprintf(stderr, "[bat-bricks:audio] SDL_OpenAudioDevice failed: %s\n", SDL_GetError());
  } else {
    SDL_ResumeAudioDevice(dev_id);
  }
  return dev_id;
}
#endif

class DirectSoundBufferImpl {
public:
  explicit DirectSoundBufferImpl(uint32_t bytes) : pcm_(bytes ? bytes : 65536u, 0) {}
  ~DirectSoundBufferImpl() { StopAndJoin(); }

  DirectSoundBufferImpl *Clone() {
    std::lock_guard<std::mutex> lock(pcm_mutex_);
    auto *copy = new DirectSoundBufferImpl(static_cast<uint32_t>(pcm_.size()));
    copy->pcm_ = pcm_;
    copy->sample_rate_ = sample_rate_;
    copy->channels_ = channels_;
    copy->bits_per_sample_ = bits_per_sample_;
    copy->freq_ = freq_;
    copy->volume_.store(volume_.load(std::memory_order_relaxed), std::memory_order_relaxed);
    copy->pan_ = pan_;
    return copy;
  }

  virtual HRESULT WINAPI QueryInterface(const void *iid, void **ppv) {
    if (!ppv) return E_POINTER;
    // Verified IIDs from retail GOG EXE @ 0x8a6454 / 0x8a6464 / 0x8a6484:
    //   IID_IDirectSound3DBuffer   = {279afa86-4981-11ce-a521-0020af0be560}
    //   IID_IDirectSound3DListener = {279afa84-4981-11ce-a521-0020af0be560}
    //   IID_IDirectSoundBuffer8    = {6825a449-7524-4d82-920f-50e36ab3ab1e}
    static constexpr uint8_t kNuSound3DBufferIid[16] = {
        0x86, 0xfa, 0x9a, 0x27, 0x81, 0x49, 0xce, 0x11,
        0xa5, 0x21, 0x00, 0x20, 0xaf, 0x0b, 0xe5, 0x60};
    static constexpr uint8_t kNuSoundListenerIid[16] = {
        0x84, 0xfa, 0x9a, 0x27, 0x81, 0x49, 0xce, 0x11,
        0xa5, 0x21, 0x00, 0x20, 0xaf, 0x0b, 0xe5, 0x60};
    static constexpr uint8_t kStreamBufferIid[16] = {
        0x49, 0xa4, 0x25, 0x68, 0x24, 0x75, 0x82, 0x4d,
        0x92, 0x0f, 0x50, 0xe3, 0x6a, 0xb3, 0xab, 0x1e};
    static std::atomic<uint32_t> qi_logs{0};
    const uint32_t qi_no = qi_logs.fetch_add(1, std::memory_order_relaxed);
    const bool is_3d_buffer =
        iid && std::memcmp(iid, kNuSound3DBufferIid, sizeof(kNuSound3DBufferIid)) == 0;
    const bool is_listener =
        iid && std::memcmp(iid, kNuSoundListenerIid, sizeof(kNuSoundListenerIid)) == 0;
    const bool is_stream_buffer =
        iid && std::memcmp(iid, kStreamBufferIid, sizeof(kStreamBufferIid)) == 0;
    if (qi_no < 8u) {
      std::fprintf(stderr, "[bat-bricks:audio] DirectSound QueryInterface #%u kind=%s iid=%p\n",
                   qi_no + 1u,
                   is_3d_buffer ? "3d-buffer" : (is_listener ? "listener" : (is_stream_buffer ? "stream-buffer" : "buffer")),
                   iid);
    }
    if (is_3d_buffer) {
      *ppv = new DirectSound3DBufferImpl();
    } else if (is_listener) {
      *ppv = new DirectSound3DListenerImpl();
    } else {
      *ppv = this;
      AddRef();
    }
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
    const DWORD position = play_pos_.load(std::memory_order_relaxed);
    if (play) *play = position;
    if (write) *write = (position + 1024u) % static_cast<DWORD>(pcm_.size());
    static std::atomic<uint32_t> cursor_logs{0};
    const uint32_t cursor_no = cursor_logs.fetch_add(1, std::memory_order_relaxed);
    if (cursor_no < 8u) {
      std::fprintf(stderr, "[bat-bricks:audio] DirectSound GetCurrentPosition #%u position=%u buffer=%zu\n",
                   cursor_no + 1u, static_cast<unsigned int>(position), pcm_.size());
    }
    return S_OK;
  }                                                                                                     // 4
  virtual HRESULT WINAPI GetFormat(void *, DWORD, DWORD *w) { if (w) *w = 0; return S_OK; }             // 5
  virtual HRESULT WINAPI GetVolume(LONG *v) { if (v) *v = volume_; return S_OK; }                       // 6
  virtual HRESULT WINAPI GetPan(LONG *p) { if (p) *p = pan_; return S_OK; }                             // 7
  virtual HRESULT WINAPI GetFrequency(DWORD *f) { if (f) *f = freq_; return S_OK; }                     // 8
  virtual HRESULT WINAPI GetStatus(DWORD *s) {
    DWORD st = status_.load(std::memory_order_acquire);
#ifdef BAT_BRICKS_WITH_SDL3
    if ((st & 1u) != 0u && !looping_) {
      std::lock_guard<std::mutex> lock(stream_mutex_);
      if (active_stream_ == nullptr || SDL_GetAudioStreamQueued(active_stream_) <= 0) {
        st = 0u;
        status_.store(0u, std::memory_order_release);
      }
    }
#endif
    if (s) *s = st;
    return S_OK;
  }                                                                                                     // 9
  virtual HRESULT WINAPI Initialize(void *, const void *) { return S_OK; }                              // 10
  virtual HRESULT WINAPI Lock(DWORD off, DWORD bytes, void **p1, DWORD *b1, void **p2, DWORD *b2, DWORD) {
    const DWORD sz = static_cast<DWORD>(pcm_.size());
    if (sz == 0) return E_FAIL;
    off %= sz;
    if (bytes == 0 || bytes > sz) bytes = sz;
    const DWORD first = std::min(bytes, sz - off);
    const DWORD second = bytes - first;
    static std::atomic<uint32_t> lock_logs{0};
    const uint32_t lock_no = lock_logs.fetch_add(1, std::memory_order_relaxed);
    if (lock_no < 4u) {
      std::fprintf(stderr, "[bat-bricks:audio] DirectSound Lock #%u offset=%lu bytes=%lu buffer=%lu\n",
                   lock_no + 1u, static_cast<unsigned long>(off), static_cast<unsigned long>(bytes),
                   static_cast<unsigned long>(sz));
    }
    pcm_mutex_.lock();
    if (p1) *p1 = pcm_.data() + off;
    if (b1) *b1 = first;
    if (p2) *p2 = second ? pcm_.data() : nullptr;
    if (b2) *b2 = second;
    return S_OK;
  }                                                                                                     // 11
  virtual HRESULT WINAPI Play(DWORD, DWORD, DWORD flags) {
    StopAndJoin();
    looping_ = (flags & 1u) != 0;
    status_.store(1u | (looping_ ? 4u : 0u), std::memory_order_release);
#ifdef BAT_BRICKS_WITH_SDL3
    static std::atomic_flag first_play = ATOMIC_FLAG_INIT;
    if (!first_play.test_and_set()) {
      std::fprintf(stderr, "[bat-bricks:audio] DirectSound Play: %u Hz, %u ch, %u-bit, loop=%u, buffer=%zu bytes\n",
                   sample_rate_, channels_, bits_per_sample_, looping_ ? 1u : 0u, pcm_.size());
    }
    if (!looping_) {
      // Zero-thread one-shot SFX bound directly to the shared SDL3 playback device
      // (avoids per-SFX PipeWire device open/close and main-thread join stutters).
      const SDL_AudioDeviceID dev = EnsureSharedAudioDevice();
      if (dev == 0) {
        status_.store(0, std::memory_order_release);
        return S_OK;
      }
      SDL_AudioSpec spec{};
      spec.format = bits_per_sample_ == 8u ? SDL_AUDIO_U8 : SDL_AUDIO_S16LE;
      spec.channels = channels_;
      spec.freq = static_cast<int>(sample_rate_);
      SDL_AudioStream *stream = SDL_CreateAudioStream(&spec, nullptr);
      if (stream == nullptr || !SDL_BindAudioStream(dev, stream)) {
        if (stream != nullptr) SDL_DestroyAudioStream(stream);
        status_.store(0, std::memory_order_release);
        return S_OK;
      }
      SDL_SetAudioStreamGain(
          stream, std::pow(10.0f, static_cast<float>(volume_.load(std::memory_order_relaxed)) / 2000.0f));
      if (sample_rate_ > 0u && freq_ != sample_rate_) {
        const float ratio = std::clamp(static_cast<float>(freq_) / static_cast<float>(sample_rate_), 0.1f, 8.0f);
        SDL_SetAudioStreamFrequencyRatio(stream, ratio);
      }
      {
        std::lock_guard<std::mutex> pcm_lock(pcm_mutex_);
        const size_t pos = pcm_.empty() ? 0u : (play_pos_.load(std::memory_order_relaxed) % pcm_.size());
        const size_t remaining = pcm_.size() - pos;
        if (remaining > 0u) {
          SDL_PutAudioStreamData(stream, pcm_.data() + pos, static_cast<int>(remaining));
          SDL_FlushAudioStream(stream);
        }
      }
      {
        std::lock_guard<std::mutex> lock(stream_mutex_);
        active_stream_ = stream;
      }
    } else {
      audio_thread_ = std::thread([this] { PlayToSdl(); });
    }
#else
    status_.store(0, std::memory_order_release);
    std::fprintf(stderr, "[bat-bricks:audio] DirectSound Play requires the SDL3 audio backend\n");
#endif
    return S_OK;
  } // 12
  virtual HRESULT WINAPI SetCurrentPosition(DWORD p) {
    play_pos_.store(pcm_.empty() ? 0u : (p % static_cast<DWORD>(pcm_.size())), std::memory_order_relaxed);
    return S_OK;
  } // 13
  virtual HRESULT WINAPI SetFormat(const void *format) {
    if (!format) return E_POINTER;
    uint16_t channels = 0, bits = 0;
    uint32_t rate = 0;
    const auto *bytes = static_cast<const uint8_t *>(format);
    std::memcpy(&channels, bytes + 2, sizeof(channels));
    std::memcpy(&rate, bytes + 4, sizeof(rate));
    std::memcpy(&bits, bytes + 14, sizeof(bits));
    if ((channels != 1u && channels != 2u) || rate < 8000u || rate > 192000u || (bits != 8u && bits != 16u)) {
      return E_INVALIDARG;
    }
    channels_ = channels;
    sample_rate_ = rate;
    bits_per_sample_ = bits;
    freq_ = rate;
    static std::atomic<uint32_t> format_logs{0};
    if (format_logs.fetch_add(1, std::memory_order_relaxed) < 8u) {
      std::fprintf(stderr, "[bat-bricks:audio] DirectSound format: %u Hz, %u ch, %u-bit\n",
                   sample_rate_, channels_, bits_per_sample_);
    }
    return S_OK;
  } // 14
  virtual HRESULT WINAPI SetVolume(LONG v) {
    volume_.store(std::clamp<LONG>(v, -10000, 0), std::memory_order_relaxed);
#ifdef BAT_BRICKS_WITH_SDL3
    std::lock_guard<std::mutex> lock(stream_mutex_);
    if (active_stream_ != nullptr) {
      const float gain = std::pow(10.0f, static_cast<float>(volume_.load(std::memory_order_relaxed)) / 2000.0f);
      SDL_SetAudioStreamGain(active_stream_, gain);
    }
#endif
    return S_OK;
  } // 15
  virtual HRESULT WINAPI SetPan(LONG p) { pan_ = p; return S_OK; }                                      // 16
  virtual HRESULT WINAPI SetFrequency(DWORD f) {
    freq_ = f ? f : sample_rate_;
#ifdef BAT_BRICKS_WITH_SDL3
    std::lock_guard<std::mutex> lock(stream_mutex_);
    if (active_stream_ != nullptr && sample_rate_ > 0u) {
      const float ratio = std::clamp(static_cast<float>(freq_) / static_cast<float>(sample_rate_), 0.1f, 8.0f);
      SDL_SetAudioStreamFrequencyRatio(active_stream_, ratio);
    }
#endif
    return S_OK;
  } // 17
  virtual HRESULT WINAPI Stop() { StopAndJoin(); return S_OK; }                                          // 18
  virtual HRESULT WINAPI Unlock(void *, DWORD, void *, DWORD) { pcm_mutex_.unlock(); return S_OK; }      // 19
  virtual HRESULT WINAPI Restore() { return S_OK; }                                                     // 20

private:
#ifdef BAT_BRICKS_WITH_SDL3
  void PlayToSdl() {
    const SDL_AudioDeviceID dev = EnsureSharedAudioDevice();
    if (dev == 0) {
      status_.store(0, std::memory_order_release);
      return;
    }
    SDL_AudioSpec spec{};
    spec.format = bits_per_sample_ == 8u ? SDL_AUDIO_U8 : SDL_AUDIO_S16LE;
    spec.channels = channels_;
    spec.freq = static_cast<int>(sample_rate_);
    SDL_AudioStream *stream = SDL_CreateAudioStream(&spec, nullptr);
    if (stream == nullptr || !SDL_BindAudioStream(dev, stream)) {
      static std::atomic_flag reported = ATOMIC_FLAG_INIT;
      if (!reported.test_and_set()) {
        std::fprintf(stderr, "[bat-bricks:audio] SDL3 playback stream failed: %s\n", SDL_GetError());
      }
      if (stream != nullptr) SDL_DestroyAudioStream(stream);
      status_.store(0, std::memory_order_release);
      return;
    }
    {
      std::lock_guard<std::mutex> lock(stream_mutex_);
      active_stream_ = stream;
      SDL_SetAudioStreamGain(stream, std::pow(10.0f, static_cast<float>(volume_.load(std::memory_order_relaxed)) / 2000.0f));
      if (sample_rate_ > 0u && freq_ != sample_rate_) {
        const float ratio = std::clamp(static_cast<float>(freq_) / static_cast<float>(sample_rate_), 0.1f, 8.0f);
        SDL_SetAudioStreamFrequencyRatio(stream, ratio);
      }
    }
    const size_t frame_bytes = static_cast<size_t>(bits_per_sample_ / 8u) * channels_;
    std::vector<uint8_t> chunk(1024u * frame_bytes);
    while ((status_.load(std::memory_order_acquire) & 1u) != 0u) {
      if (SDL_GetAudioStreamQueued(stream) > static_cast<int>(chunk.size() * 2u)) {
        std::unique_lock<std::mutex> stop_lk(stop_mutex_);
        stop_cv_.wait_for(stop_lk, std::chrono::milliseconds(5),
                          [this] { return (status_.load(std::memory_order_acquire) & 1u) == 0u; });
        continue;
      }
      size_t bytes = 0;
      {
        std::lock_guard<std::mutex> lock(pcm_mutex_);
        size_t position = play_pos_.load(std::memory_order_relaxed) % pcm_.size();
        bytes = std::min(chunk.size(), pcm_.size() - position);
        bytes -= bytes % frame_bytes;
        if (bytes == 0u) {
          if (!looping_) { status_.store(0, std::memory_order_release); break; }
          play_pos_.store(0, std::memory_order_relaxed);
          continue;
        }
        std::memcpy(chunk.data(), pcm_.data() + position, bytes);
        position += bytes;
        if (position >= pcm_.size()) {
          if (looping_) position = 0;
          else status_.store(0, std::memory_order_release);
        }
        play_pos_.store(static_cast<DWORD>(position), std::memory_order_relaxed);
      }
      if (!SDL_PutAudioStreamData(stream, chunk.data(), static_cast<int>(bytes))) {
        std::fprintf(stderr, "[bat-bricks:audio] SDL3 rejected DirectSound PCM: %s\n", SDL_GetError());
        status_.store(0, std::memory_order_release);
        break;
      }
    }
    SDL_ClearAudioStream(stream);
    {
      std::lock_guard<std::mutex> lock(stream_mutex_);
      if (active_stream_ == stream) active_stream_ = nullptr;
    }
    SDL_DestroyAudioStream(stream);
  }
#endif

  void StopAndJoin() {
    status_.store(0, std::memory_order_release);
#ifdef BAT_BRICKS_WITH_SDL3
    stop_cv_.notify_all();
    if (audio_thread_.joinable() && audio_thread_.get_id() != std::this_thread::get_id()) {
      audio_thread_.join();
    }
    SDL_AudioStream *leftover = nullptr;
    {
      std::lock_guard<std::mutex> lock(stream_mutex_);
      leftover = active_stream_;
      active_stream_ = nullptr;
    }
    if (leftover != nullptr) {
      SDL_DestroyAudioStream(leftover);
    }
#endif
  }

  std::atomic<uint32_t> refs_{1};
  std::vector<uint8_t> pcm_;
  std::mutex pcm_mutex_;
#ifdef BAT_BRICKS_WITH_SDL3
  std::mutex stream_mutex_;
  std::mutex stop_mutex_;
  std::condition_variable stop_cv_;
  SDL_AudioStream *active_stream_ = nullptr;
  std::thread audio_thread_;
#endif
  std::atomic<DWORD> play_pos_{0};
  DWORD freq_ = 44100;
  std::atomic<DWORD> status_{0};
  std::atomic<LONG> volume_{0};
  LONG pan_ = 0;
  uint32_t sample_rate_ = 44100;
  uint16_t channels_ = 2;
  uint16_t bits_per_sample_ = 16;
  bool looping_ = false;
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
    struct GuestDsBufferDesc {
      DWORD dwSize;
      DWORD dwFlags;
      DWORD dwBufferBytes;
      DWORD dwReserved;
      const void *lpwfxFormat;
    };
    uint32_t bytes = 65536u;
    const void *wfx = nullptr;
    if (desc) {
      const auto *d = static_cast<const GuestDsBufferDesc *>(desc);
      if (d->dwBufferBytes > 0u) bytes = d->dwBufferBytes;
      if (d->dwSize >= sizeof(GuestDsBufferDesc)) wfx = d->lpwfxFormat;
    }
    static std::atomic<uint32_t> creates{0};
    const uint32_t create_no = creates.fetch_add(1, std::memory_order_relaxed);
    if (create_no < 8u) {
      std::fprintf(stderr, "[bat-bricks:audio] DirectSound CreateSoundBuffer #%u bytes=%u wfx=%p\n",
                   create_no + 1u, bytes, wfx);
    }
    auto *buf = new DirectSoundBufferImpl(bytes);
    if (wfx != nullptr) {
      buf->SetFormat(wfx);
    }
    *out = buf;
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
    if (orig != nullptr) {
      *out = static_cast<DirectSoundBufferImpl *>(orig)->Clone();
    } else {
      *out = new DirectSoundBufferImpl(65536u);
    }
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
#ifdef BAT_BRICKS_WITH_SDL3
  if ((SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) == 0 && !SDL_InitSubSystem(SDL_INIT_AUDIO)) {
    std::fprintf(stderr, "[bat-bricks:audio] SDL3 audio init failed during DirectSoundCreate: %s\n", SDL_GetError());
  }
#endif
  *ds = new DirectSoundImpl();
  std::fprintf(stderr, "[bat-bricks:audio] DirectSoundCreate -> %p\n", *ds);
  return S_OK;
}
namespace {

class DirectInputDevice8Impl {
public:
  enum class Kind { Keyboard, Mouse, Gamepad };

  explicit DirectInputDevice8Impl(Kind kind, uint32_t gamepad_idx = 0) : kind_(kind), gamepad_idx_(gamepad_idx) {}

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
        batbricks::platform::GamepadSnapshot snapshot{};
        const bool connected = batbricks::platform::SharedGamepads().GetState(gamepad_idx_, snapshot);
        u[2] = 0x00000115u; // DI8DEVTYPE_GAMEPAD
        u[3] = connected ? snapshot.axis_count : 0u;
        u[4] = connected ? snapshot.button_count : 0u;
        u[5] = connected ? snapshot.pov_count : 0u;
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
      static std::atomic<uint32_t> keyboard_sample_logs{0};
      uint32_t pressed_dik = 0;
      for (uint32_t i = 1; i < 256u; ++i) {
        if ((keys[i] & 0x80u) != 0u) {
          pressed_dik = i;
          break;
        }
      }
      const uint32_t arrow_mask = ((keys[0xc8] & 0x80u) ? 1u : 0u) |
                                  ((keys[0xd0] & 0x80u) ? 2u : 0u) |
                                  ((keys[0xcb] & 0x80u) ? 4u : 0u) |
                                  ((keys[0xcd] & 0x80u) ? 8u : 0u);
      const uint32_t keyboard_log_no = keyboard_sample_logs.fetch_add(1, std::memory_order_relaxed);
      static std::atomic<uint32_t> keyboard_active_logs{0};
      const uint32_t active_log_no = pressed_dik != 0u
          ? keyboard_active_logs.fetch_add(1, std::memory_order_relaxed)
          : UINT32_MAX;
      if (keyboard_log_no < 4u || active_log_no < 8u) {
        std::fprintf(stderr, "[bat-bricks:input] keyboard GetDeviceState #%u pressed_dik=%u arrows=%u frame=%llu\n",
                     keyboard_log_no + 1u, pressed_dik, arrow_mask,
                     static_cast<unsigned long long>(g_presented_frame_count.load(std::memory_order_relaxed)));
      }
      const DWORD n = cb < 256u ? cb : 256u;
      std::memcpy(data, keys, n);
      return S_OK;
    }
    if (kind_ == Kind::Mouse) {
      int32_t axes[3]{};
      uint8_t btns[8]{};
      g_input_state.SnapshotMouse(axes, btns);
      static std::atomic<uint32_t> mouse_sample_logs{0};
      bool mouse_active = axes[0] != 0 || axes[1] != 0 || axes[2] != 0;
      for (uint8_t button : btns) mouse_active = mouse_active || (button & 0x80u) != 0u;
      const uint32_t mouse_log_no = mouse_sample_logs.fetch_add(1, std::memory_order_relaxed);
      static std::atomic<uint32_t> mouse_active_logs{0};
      const uint32_t active_log_no = mouse_active
          ? mouse_active_logs.fetch_add(1, std::memory_order_relaxed)
          : UINT32_MAX;
      if (mouse_log_no < 4u || active_log_no < 8u) {
        std::fprintf(stderr, "[bat-bricks:input] mouse GetDeviceState #%u active=%u axes=%d,%d,%d buttons=%02x%02x frame=%llu\n",
                     mouse_log_no + 1u, mouse_active ? 1u : 0u, axes[0], axes[1], axes[2],
                     btns[0], btns[1],
                     static_cast<unsigned long long>(g_presented_frame_count.load(std::memory_order_relaxed)));
      }
      if (cb >= 12u) std::memcpy(data, axes, 12u);
      if (cb > 12u) {
        const DWORD bn = (cb - 12u) < 8u ? (cb - 12u) : 8u;
        std::memcpy(static_cast<uint8_t *>(data) + 12, btns, bn);
      }
      return S_OK;
    }
    DiJoyState2Raw st{};
    st.pov[0] = st.pov[1] = st.pov[2] = st.pov[3] = 0xFFFFFFFFu;
    batbricks::platform::GamepadSnapshot snapshot{};
    if (batbricks::platform::SharedGamepads().GetState(gamepad_idx_, snapshot)) {
      std::memcpy(st.axes, snapshot.axes.data(), sizeof(st.axes));
      std::memcpy(st.pov, snapshot.pov.data(), sizeof(st.pov));
      std::memcpy(st.buttons, snapshot.buttons.data(), sizeof(st.buttons));
    }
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
      batbricks::platform::SharedGamepads().Pump();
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
  uint32_t gamepad_idx_ = 0;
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
      const uint32_t count = std::min(4u, batbricks::platform::SharedGamepads().ConnectedCount());
      for (uint32_t idx = 0; idx < count; ++idx) {
        batbricks::platform::GamepadSnapshot snapshot{};
        if (!batbricks::platform::SharedGamepads().GetState(idx, snapshot)) continue;
        DiDeviceInstanceA inst{};
        inst.size = sizeof(inst);
        inst.instance = {kGuidGamepadBase + idx, 0x1337u, 0x4242u, {1, 2, 3, 4, 5, 6, 7, 8}};
        // Xbox 360 Controller VID_045E & PID_028E so IsXInputProduct() + FindConfig() bind all controls.
        inst.product = {0x028e045eu, 0x0000u, 0x0000u, {0, 0, 0x50, 0x49, 0x44, 0x56, 0x49, 0x44}};
        inst.device_type = 0x00000115u; // DI8DEVTYPE_GAMEPAD (low byte 21)
        const std::string label = snapshot.name.empty() ? "XBOX 360 For Windows (Controller)" : snapshot.name;
        std::strncpy(inst.instance_name, label.c_str(), sizeof(inst.instance_name) - 1);
        std::strncpy(inst.product_name, "XBOX 360 For Windows (Controller)", sizeof(inst.product_name) - 1);
        if (cb(&inst, ctx) == 0) break;
      }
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
struct GuestXInputVibration { uint16_t left_motor; uint16_t right_motor; };
struct GuestXInputCapabilities {
  uint8_t type;
  uint8_t subtype;
  uint16_t flags;
  batbricks::win32::GuestXInputGamepad gamepad;
  GuestXInputVibration vibration;
};
int32_t WINAPI XInputGetState(uint32_t port, void *out_state) {
  if (port >= 4u) return 1167;
  if (!out_state) return 87;
  batbricks::platform::GamepadSnapshot snapshot{};
  if (!batbricks::platform::SharedGamepads().GetState(port, snapshot)) return 1167;
  auto *state = static_cast<batbricks::win32::GuestXInputState *>(out_state);
  state->packet_number = g_xinput_packet[port].fetch_add(1, std::memory_order_relaxed) + 1u;
  state->gamepad = snapshot.xinput;
  return 0;
}
uint32_t WINAPI XInputSetState(uint32_t port, void *vibration) {
  if (port >= 4u) return 1167u;
  if (!vibration) return 87u;
  const auto *vib = static_cast<const GuestXInputVibration *>(vibration);
  return batbricks::platform::SharedGamepads().Rumble(port, vib->left_motor, vib->right_motor, 500u) ? 0u : 50u;
}
int32_t WINAPI XInputGetCapabilities(uint32_t port, uint32_t /*flags*/, void *out_caps) {
  if (port >= 4u) return 1167;
  if (!out_caps) return 87;
  batbricks::platform::GamepadSnapshot snapshot{};
  if (!batbricks::platform::SharedGamepads().GetState(port, snapshot)) return 1167;
  GuestXInputCapabilities caps{};
  caps.type = 1u;     // XINPUT_DEVTYPE_GAMEPAD
  caps.subtype = 1u;  // XINPUT_DEVSUBTYPE_GAMEPAD
  caps.flags = 0u;
  // Standard Xbox 360 capability bitmasks (NOT live input state!):
  // 0xF3FF = 4 D-pad bits + 10 face/shoulder/start/back/thumb buttons -> InitXInputCaps yields 10 buttons + 1 POV.
  caps.gamepad.buttons = 0xF3FFu;
  caps.gamepad.left_trigger = 0xFFu;
  caps.gamepad.right_trigger = 0xFFu;
  caps.gamepad.thumb_lx = static_cast<int16_t>(-1);
  caps.gamepad.thumb_ly = static_cast<int16_t>(-1);
  caps.gamepad.thumb_rx = static_cast<int16_t>(-1);
  caps.gamepad.thumb_ry = static_cast<int16_t>(-1);
  caps.vibration.left_motor = 0xFFFFu;
  caps.vibration.right_motor = 0xFFFFu;
  *static_cast<GuestXInputCapabilities *>(out_caps) = caps;
  return 0;
}

/* Bink 1.x HLE. The game reads Width/Height/Frames/FrameNum directly and its
 * FMVBINK view also reads FrameRects, num_tracks and track_ids at fixed 32-bit
 * offsets, so keep this guest-visible prefix identical to LB1's declaration. */
namespace {
struct BinkRect { int32_t x, y, w, h; };
struct BinkPlane {
  int32_t allocate;
  void *buffer;
  uint32_t pitch;
};
struct BinkFrameSet {
  BinkPlane y;
  BinkPlane cr;
  BinkPlane cb;
  BinkPlane alpha;
};
struct BinkFrameBuffers {
  int32_t total_frames;
  uint32_t ya_width;
  uint32_t ya_height;
  uint32_t crcb_width;
  uint32_t crcb_height;
  int32_t frame_num;
  BinkFrameSet frames[2];
};
struct BinkHandle {
  uint32_t width, height, frames, frame, last_frame, frame_rate, frame_rate_div;
  uint32_t read_error, open_flags, bink_type, size, frame_size, sound_size;
  BinkRect rects[8];
  uint8_t pad0b4[0x1c];
  uint32_t num_tracks;
  uint8_t pad0d4[0x17c];
  uint32_t *track_ids;
  std::vector<uint32_t> track_storage;
  std::vector<uint8_t> rgba;
  BinkFrameBuffers *frame_buffers = nullptr;
  std::string path;
  pid_t video_pid = -1;
  int video_fd = -1;
  uint32_t decoded_frame = 0;
  bool decode_failed = false;
  bool paused = false;
  bool started = false;
  bool wrapped = false;
  uint64_t start_ns = 0;
  uint64_t paused_ns = 0;
  std::atomic<int32_t> volume{32768};
  std::mutex audio_mutex;
#ifdef BAT_BRICKS_WITH_SDL3
  SDL_AudioStream *audio_stream = nullptr;
  std::thread audio_thread;
#endif
  pid_t audio_pid = -1;
  int audio_fd = -1;
};
static_assert(offsetof(BinkHandle, rects) == 0x34);
static_assert(offsetof(BinkHandle, num_tracks) == 0xd0);
static_assert(offsetof(BinkHandle, track_ids) == 0x250);

constexpr uint32_t kBinkFileHandle = 0x00800000u;
uint32_t g_bink_selected_track = 0;
uint32_t g_bink_selected_track_count = 0;
std::atomic_flag g_bink_no_ffmpeg_reported = ATOMIC_FLAG_INIT;

uint32_t BinkReadU32(const uint8_t *p) {
  uint32_t value = 0;
  std::memcpy(&value, p, sizeof(value));
  return value;
}

uint64_t BinkNowNs() {
  return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count());
}

pid_t BinkSpawnFfmpeg(const std::string &path, bool audio, int *read_fd) {
  int pipes[2]{};
  if (pipe2(pipes, O_CLOEXEC) != 0) return -1;
  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  posix_spawn_file_actions_adddup2(&actions, pipes[1], STDOUT_FILENO);
  posix_spawn_file_actions_addclose(&actions, pipes[0]);
  posix_spawn_file_actions_addclose(&actions, pipes[1]);
  char *video_argv[] = {const_cast<char *>("ffmpeg"), const_cast<char *>("-nostdin"),
      const_cast<char *>("-v"), const_cast<char *>("error"), const_cast<char *>("-i"),
      const_cast<char *>(path.c_str()), const_cast<char *>("-map"), const_cast<char *>("0:v:0"),
      const_cast<char *>("-an"), const_cast<char *>("-fps_mode"), const_cast<char *>("passthrough"),
      const_cast<char *>("-f"), const_cast<char *>("rawvideo"), const_cast<char *>("-pix_fmt"),
      const_cast<char *>("rgba"), const_cast<char *>("pipe:1"), nullptr};
  char *audio_argv[] = {const_cast<char *>("ffmpeg"), const_cast<char *>("-nostdin"),
      const_cast<char *>("-v"), const_cast<char *>("error"), const_cast<char *>("-i"),
      const_cast<char *>(path.c_str()), const_cast<char *>("-map"), const_cast<char *>("0:a:0?"),
      const_cast<char *>("-vn"), const_cast<char *>("-ac"), const_cast<char *>("2"),
      const_cast<char *>("-ar"), const_cast<char *>("44100"), const_cast<char *>("-f"),
      const_cast<char *>("s16le"), const_cast<char *>("pipe:1"), nullptr};
  pid_t pid = -1;
  extern char **environ;
  const int rc = posix_spawnp(&pid, "ffmpeg", &actions, nullptr, audio ? audio_argv : video_argv, environ);
  posix_spawn_file_actions_destroy(&actions);
  close(pipes[1]);
  if (rc != 0) {
    close(pipes[0]);
    errno = rc;
    return -1;
  }
  *read_fd = pipes[0];
  return pid;
}

void BinkStopChild(pid_t &pid, int &fd) {
  if (fd >= 0) { close(fd); fd = -1; }
  if (pid > 0) {
    kill(pid, SIGTERM);
    while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {}
    pid = -1;
  }
}

bool BinkReadFrame(BinkHandle *b) {
  if (b->video_fd < 0 || b->rgba.empty()) return false;
  size_t done = 0;
  while (done < b->rgba.size()) {
    const ssize_t n = read(b->video_fd, b->rgba.data() + done, b->rgba.size() - done);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return false;
    done += static_cast<size_t>(n);
  }
  return true;
}

#ifdef BAT_BRICKS_WITH_SDL3
void BinkAudioPump(BinkHandle *b) {
  const SDL_AudioDeviceID dev = EnsureSharedAudioDevice();
  if (dev == 0) return;
  SDL_AudioSpec spec{};
  spec.format = SDL_AUDIO_S16LE;
  spec.channels = 2;
  spec.freq = 44100;
  SDL_AudioStream *stream = SDL_CreateAudioStream(&spec, nullptr);
  if (stream == nullptr || !SDL_BindAudioStream(dev, stream)) {
    std::fprintf(stderr, "[bat-bricks:bink] SDL3 Bink audio stream failed: %s\n", SDL_GetError());
    if (stream != nullptr) SDL_DestroyAudioStream(stream);
    return;
  }
  {
    std::lock_guard<std::mutex> lock(b->audio_mutex);
    b->audio_stream = stream;
    SDL_SetAudioStreamGain(stream, static_cast<float>(b->volume.load(std::memory_order_relaxed)) / 32768.0f);
  }
  uint8_t chunk[16384];
  for (;;) {
    const ssize_t n = read(b->audio_fd, chunk, sizeof(chunk));
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) break;
    if (!SDL_PutAudioStreamData(stream, chunk, static_cast<int>(n))) {
      std::fprintf(stderr, "[bat-bricks:bink] SDL3 rejected Bink PCM: %s\n", SDL_GetError());
      break;
    }
    const int queued = SDL_GetAudioStreamQueued(stream);
    if (queued > 32768) SDL_Delay(static_cast<uint32_t>(queued * 1000 / (44100 * 4)));
  }
  SDL_FlushAudioStream(stream);
  const uint64_t drain_deadline = SDL_GetTicksNS() + 2000000000ull;
  while (SDL_GetAudioStreamQueued(stream) > 0 && SDL_GetTicksNS() < drain_deadline) SDL_Delay(2);
  {
    std::lock_guard<std::mutex> lock(b->audio_mutex);
    b->audio_stream = nullptr;
  }
  SDL_DestroyAudioStream(stream);
}
#endif

void BinkCloseHandle(BinkHandle *b) {
  if (b == nullptr) return;
#ifdef BAT_BRICKS_WITH_SDL3
  if (b->audio_pid > 0) kill(b->audio_pid, SIGTERM);
  if (b->audio_thread.joinable()) b->audio_thread.join();
#endif
  BinkStopChild(b->audio_pid, b->audio_fd);
  BinkStopChild(b->video_pid, b->video_fd);
  delete b;
}

bool BinkRestartVideo(BinkHandle *b, uint32_t target_frame) {
  BinkStopChild(b->video_pid, b->video_fd);
  b->video_pid = BinkSpawnFfmpeg(b->path, false, &b->video_fd);
  if (b->video_pid <= 0) return false;
  b->decoded_frame = 0;
  b->decode_failed = false;
  while (b->decoded_frame < target_frame) {
    if (!BinkReadFrame(b)) { b->decode_failed = true; return false; }
    ++b->decoded_frame;
  }
  return true;
}
} // namespace

void *WINAPI BinkOpen(const char *name, uint32_t flags) {
#if defined(__linux__)
  if (name == nullptr || (flags & kBinkFileHandle) != 0u) {
    std::fprintf(stderr, "[bat-bricks:bink] BinkOpen unsupported source (name=%p flags=0x%x)\n", name, flags);
    return nullptr;
  }
  const auto resolved_path = ResolvePath(name, false);
  std::string host_name = resolved_path.empty() ? std::string(name) : resolved_path.string();
  std::replace(host_name.begin(), host_name.end(), '\\', '/');
  FILE *file = std::fopen(host_name.c_str(), "rb");
  if (file == nullptr) {
    std::fprintf(stderr, "[bat-bricks:bink] cannot open '%s': %s\n", host_name.c_str(), std::strerror(errno));
    return nullptr;
  }
  uint8_t header[44]{};
  const size_t got = std::fread(header, 1, sizeof(header), file);
  std::fclose(file);
  if (got != sizeof(header) || std::memcmp(header, "BIK", 3) != 0) {
    std::fprintf(stderr, "[bat-bricks:bink] '%s' is not a supported Bink file\n", name);
    return nullptr;
  }
  auto *b = new BinkHandle{};
  b->size = BinkReadU32(header + 4);
  b->frames = BinkReadU32(header + 8);
  b->frame_size = BinkReadU32(header + 12);
  b->width = BinkReadU32(header + 20);
  b->height = BinkReadU32(header + 24);
  b->frame_rate = BinkReadU32(header + 28);
  b->frame_rate_div = BinkReadU32(header + 32);
  if (b->frame_rate == 0) b->frame_rate = 15;
  if (b->frame_rate_div == 0) b->frame_rate_div = 1;
  if (b->width == 0 || b->height == 0 || b->width > 8192 || b->height > 8192 || b->frames == 0) {
    delete b;
    std::fprintf(stderr, "[bat-bricks:bink] invalid Bink dimensions/frame count in '%s'\n", name);
    return nullptr;
  }
  b->frame = 1;
  b->open_flags = flags;
  b->path = host_name;
  if (g_bink_selected_track_count != 0) b->track_storage.push_back(g_bink_selected_track);
  b->num_tracks = static_cast<uint32_t>(b->track_storage.size());
  b->track_ids = b->track_storage.data();
  b->rects[0] = {0, 0, static_cast<int32_t>(b->width), static_cast<int32_t>(b->height)};
  b->rgba.resize(static_cast<size_t>(b->width) * b->height * 4u);
  b->video_pid = BinkSpawnFfmpeg(b->path, false, &b->video_fd);
  if (b->video_pid <= 0) {
    if (!g_bink_no_ffmpeg_reported.test_and_set()) {
      std::fprintf(stderr, "[bat-bricks:bink] FFmpeg CLI not found; install ffmpeg to play Bink movies\n");
    }
    BinkCloseHandle(b);
    return nullptr;
  }
#ifdef BAT_BRICKS_WITH_SDL3
  if (b->num_tracks != 0) {
    b->audio_pid = BinkSpawnFfmpeg(b->path, true, &b->audio_fd);
    if (b->audio_pid > 0) b->audio_thread = std::thread(BinkAudioPump, b);
  }
#endif
  return b;
#else
  (void)name;
  (void)flags;
  LogStubCall("BinkOpen is only enabled on Linux hosts");
  return nullptr;
#endif
}

void WINAPI BinkClose(void *handle) { BinkCloseHandle(static_cast<BinkHandle *>(handle)); }
void WINAPI BinkSetVolume(void *handle, uint32_t /*track*/, int32_t volume) {
  auto *b = static_cast<BinkHandle *>(handle);
  if (b == nullptr) return;
  b->volume.store(std::clamp(volume, 0, 32768), std::memory_order_relaxed);
#ifdef BAT_BRICKS_WITH_SDL3
  std::lock_guard<std::mutex> lock(b->audio_mutex);
  if (b->audio_stream != nullptr) {
    SDL_SetAudioStreamGain(b->audio_stream, static_cast<float>(b->volume.load(std::memory_order_relaxed)) / 32768.0f);
  }
#endif
}
void WINAPI BinkGetFrameBuffersInfo(void *handle, void *buffers) {
  auto *b = static_cast<BinkHandle *>(handle);
  if (b == nullptr || buffers == nullptr) return;
  auto *fb = static_cast<BinkFrameBuffers *>(buffers);
  std::memset(fb, 0, sizeof(*fb));
  fb->total_frames = 2;
  fb->ya_width = b->width;
  fb->ya_height = b->height;
  fb->crcb_width = (b->width + 1u) / 2u;
  fb->crcb_height = (b->height + 1u) / 2u;
  fb->frame_num = 0;
  for (int i = 0; i < 2; ++i) {
    fb->frames[i].y.allocate = 1;
    fb->frames[i].cr.allocate = 1;
    fb->frames[i].cb.allocate = 1;
    fb->frames[i].alpha.allocate = 0;
  }
}
void WINAPI BinkRegisterFrameBuffers(void *handle, void *buffers) {
  auto *b = static_cast<BinkHandle *>(handle);
  if (b == nullptr) return;
  b->frame_buffers = static_cast<BinkFrameBuffers *>(buffers);
}
void WINAPI BinkPause(void *handle, int32_t pause) {
  auto *b = static_cast<BinkHandle *>(handle);
  if (b == nullptr) return;
  const bool now_paused = pause != 0;
  if (now_paused && !b->paused) b->paused_ns = BinkNowNs();
  if (!now_paused && b->paused && b->started) b->start_ns += BinkNowNs() - b->paused_ns;
  b->paused = now_paused;
}
void WINAPI BinkGoto(void *handle, uint32_t frame, int32_t /*flags*/) {
  auto *b = static_cast<BinkHandle *>(handle);
  if (b == nullptr) return;
  const uint32_t target = frame == 0 ? 1u : std::min(frame, b->frames);
  if (!BinkRestartVideo(b, target)) b->decode_failed = true;
  b->frame = target;
  b->last_frame = 0;
  b->wrapped = false;
  const uint64_t frame_ns = 1000000000ull * b->frame_rate_div / b->frame_rate;
  const uint64_t offset_ns = static_cast<uint64_t>(target - 1u) * frame_ns;
  const uint64_t now_ns = BinkNowNs();
  b->started = true;
  b->start_ns = now_ns > offset_ns ? now_ns - offset_ns : 0;
}
int32_t WINAPI BinkDoFrame(void *handle) {
  auto *b = static_cast<BinkHandle *>(handle);
  if (b == nullptr || b->decode_failed || b->frame == 0 || b->frame > b->frames) return 1;
  if (!b->started) { b->started = true; b->start_ns = BinkNowNs(); }
  const bool need_decode = b->decoded_frame < b->frame;
  while (b->decoded_frame < b->frame) {
    if (!BinkReadFrame(b)) { b->decode_failed = true; return 1; }
    ++b->decoded_frame;
  }
  if (b->frame_buffers != nullptr && b->decoded_frame > 0) {
    auto *fb = b->frame_buffers;
    if (need_decode && fb->total_frames > 1) {
      fb->frame_num = (fb->frame_num + 1) % std::min(fb->total_frames, 2);
    }
    const int idx = (fb->frame_num >= 0 && fb->frame_num < 2) ? fb->frame_num : 0;
    const auto &fs = fb->frames[idx];
    const uint32_t w = b->width;
    const uint32_t h = b->height;
    if (fs.y.buffer != nullptr && fs.y.pitch >= w) {
      auto *y_dst = static_cast<uint8_t *>(fs.y.buffer);
      for (uint32_t y = 0; y < h; ++y) {
        const uint8_t *src = b->rgba.data() + static_cast<size_t>(y) * w * 4u;
        uint8_t *row = y_dst + static_cast<size_t>(y) * fs.y.pitch;
        for (uint32_t x = 0; x < w; ++x, src += 4u) {
          const int32_t r = src[0], g = src[1], bl = src[2];
          row[x] = static_cast<uint8_t>(std::clamp(((66 * r + 129 * g + 25 * bl + 128) >> 8) + 16, 0, 255));
        }
      }
    }
    const uint32_t cw = (w + 1u) / 2u;
    const uint32_t ch = (h + 1u) / 2u;
    if (fs.cr.buffer != nullptr && fs.cb.buffer != nullptr && fs.cr.pitch >= cw && fs.cb.pitch >= cw) {
      auto *cr_dst = static_cast<uint8_t *>(fs.cr.buffer);
      auto *cb_dst = static_cast<uint8_t *>(fs.cb.buffer);
      for (uint32_t cy = 0; cy < ch; ++cy) {
        const uint32_t sy = std::min(cy * 2u, h - 1u);
        const uint8_t *src_row = b->rgba.data() + static_cast<size_t>(sy) * w * 4u;
        uint8_t *cr_row = cr_dst + static_cast<size_t>(cy) * fs.cr.pitch;
        uint8_t *cb_row = cb_dst + static_cast<size_t>(cy) * fs.cb.pitch;
        for (uint32_t cx = 0; cx < cw; ++cx) {
          const uint32_t sx = std::min(cx * 2u, w - 1u);
          const uint8_t *p = src_row + static_cast<size_t>(sx) * 4u;
          const int32_t r = p[0], g = p[1], bl = p[2];
          cr_row[cx] = static_cast<uint8_t>(std::clamp(((112 * r - 94 * g - 18 * bl + 128) >> 8) + 128, 0, 255));
          cb_row[cx] = static_cast<uint8_t>(std::clamp(((-38 * r - 74 * g + 112 * bl + 128) >> 8) + 128, 0, 255));
        }
      }
    }
  }
  b->last_frame = b->frame;
  return 0;
}
int32_t WINAPI BinkShouldSkip(void *) { return 0; }
void WINAPI BinkNextFrame(void *handle) {
  auto *b = static_cast<BinkHandle *>(handle);
  if (b == nullptr) return;
  if (b->frame >= b->frames) { b->frame = 1; b->wrapped = true; }
  else ++b->frame;
}
int32_t WINAPI BinkWait(void *handle) {
  auto *b = static_cast<BinkHandle *>(handle);
  if (b == nullptr || b->decode_failed) return 0;
  if (b->paused || b->wrapped) return 1;
  if (!b->started) return 0;
  const uint64_t frame_ns = 1000000000ull * b->frame_rate_div / b->frame_rate;
  const uint64_t due_ns = b->start_ns + static_cast<uint64_t>(b->frame - 1u) * frame_ns;
  return BinkNowNs() < due_ns ? 1 : 0;
}
uint32_t WINAPI BinkGetRects(void *handle, uint32_t /*flags*/) {
  auto *b = static_cast<BinkHandle *>(handle);
  return b != nullptr ? 1u : 0u;
}
int32_t WINAPI BinkCopyToBufferRect(void *handle, void *dest, int32_t pitch, uint32_t height,
                                    uint32_t x, uint32_t y, uint32_t src_x, uint32_t src_y,
                                    uint32_t src_w, uint32_t src_h, uint32_t flags);
int32_t WINAPI BinkCopyToBuffer(void *handle, void *dest, int32_t pitch, uint32_t height,
                                uint32_t x, uint32_t y, uint32_t flags) {
  auto *b = static_cast<BinkHandle *>(handle);
  if (b == nullptr) return 1;
  return BinkCopyToBufferRect(b, dest, pitch, height, x, y, 0, 0, b->width, b->height, flags);
}
int32_t WINAPI BinkCopyToBufferRect(void *handle, void *dest, int32_t pitch, uint32_t height,
                                    uint32_t x, uint32_t y, uint32_t src_x, uint32_t src_y,
                                    uint32_t src_w, uint32_t src_h, uint32_t flags) {
  auto *b = static_cast<BinkHandle *>(handle);
  if (b == nullptr || dest == nullptr || b->decoded_frame == 0 || pitch <= 0) return 1;
  const uint32_t format = flags & 0x0fu;
  const uint32_t bytes_per_pixel = (format == 10u || format == 9u) ? 2u : (format == 1u ? 3u : 4u);
  auto *out = static_cast<uint8_t *>(dest);
  const uint32_t right = std::min(b->width, src_x + src_w);
  const uint32_t bottom = std::min(b->height, src_y + src_h);
  for (uint32_t sy = src_y; sy < bottom && y + sy - src_y < height; ++sy) {
    const uint8_t *src = b->rgba.data() + (static_cast<size_t>(sy) * b->width + src_x) * 4u;
    uint8_t *row = out + static_cast<size_t>(y + sy - src_y) * static_cast<size_t>(pitch) +
                   static_cast<size_t>(x) * bytes_per_pixel;
    for (uint32_t sx = src_x; sx < right; ++sx, src += 4u, row += bytes_per_pixel) {
      const uint32_t r = src[0], g = src[1], blue = src[2];
      if (format == 10u) {
        const uint16_t pixel = static_cast<uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (blue >> 3));
        std::memcpy(row, &pixel, sizeof(pixel));
      } else if (format == 9u) {
        const uint16_t pixel = static_cast<uint16_t>(((r >> 3) << 10) | ((g >> 3) << 5) | (blue >> 3));
        std::memcpy(row, &pixel, sizeof(pixel));
      } else if (format == 1u) {
        row[0] = static_cast<uint8_t>(blue); row[1] = static_cast<uint8_t>(g); row[2] = static_cast<uint8_t>(r);
      } else if (format == 3u || format == 5u) {
        const uint32_t pixel = 0xff000000u | (r << 16) | (g << 8) | blue;
        std::memcpy(row, &pixel, sizeof(pixel));
      } else {
        return 1;
      }
    }
  }
  return 0;
}
int32_t WINAPI BinkSetSoundSystem(void * /*open*/, uint32_t /*param*/) { return 1; }
void *WINAPI BinkOpenDirectSound(uint32_t /*param*/) { return nullptr; }
void WINAPI BinkSetSoundTrack(uint32_t total, uint32_t *tracks) {
  g_bink_selected_track_count = total != 0 && tracks != nullptr ? 1u : 0u;
  if (g_bink_selected_track_count != 0) g_bink_selected_track = tracks[0];
}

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
