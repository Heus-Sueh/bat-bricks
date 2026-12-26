#include "port/graphics/d3dx_shader_compiler.hpp"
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
#include <fcntl.h>
#include <filesystem>
#include <mutex>
#include <pthread.h>
#include <string>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <unordered_map>
#include <vector>

namespace batbricks::win32 {
namespace {

ShimRuntimeConfig g_cfg{};
memory::HandleTable g_handles;
MessageQueue g_msg_queue;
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
BOOL WINAPI DestroyWindow(HWND /*hwnd*/) { return TRUE; }
BOOL WINAPI ShowWindow(HWND /*hwnd*/, int /*cmd*/) { return TRUE; }
BOOL WINAPI UpdateWindow(HWND /*hwnd*/) { return TRUE; }
BOOL WINAPI SetForegroundWindow(HWND /*hwnd*/) { return TRUE; }
BOOL WINAPI GetClientRect(HWND /*hwnd*/, LPRECT rc) {
  if (rc) { rc->left = 0; rc->top = 0; rc->right = 800; rc->bottom = 600; }
  return TRUE;
}
BOOL WINAPI GetWindowRect(HWND hwnd, LPRECT rc) { return GetClientRect(hwnd, rc); }
LONG WINAPI GetWindowLongA(HWND /*hwnd*/, int /*idx*/) { return 0; }
LONG WINAPI SetWindowLongA(HWND /*hwnd*/, int /*idx*/, LONG /*val*/) { return 0; }
BOOL WINAPI SetWindowPos(HWND /*hwnd*/, HWND /*after*/, int /*x*/, int /*y*/, int /*cx*/, int /*cy*/, UINT /*flags*/) { return TRUE; }
BOOL WINAPI AdjustWindowRect(LPRECT /*rc*/, DWORD /*style*/, BOOL /*menu*/) { return TRUE; }
BOOL WINAPI MoveWindow(HWND /*hwnd*/, int /*x*/, int /*y*/, int /*w*/, int /*h*/, BOOL /*repaint*/) { return TRUE; }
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
                            int /*x*/, int /*y*/, int /*w*/, int /*h*/, HWND /*parent*/,
                            void * /*menu*/, HINSTANCE /*inst*/, LPVOID /*param*/) {
  LogStubCall(title ? title : "CreateWindowExA");
  static int g_dummy_hwnd_tag = 0;
  return static_cast<HWND>(IdToHandle(g_handles.Register(&g_dummy_hwnd_tag, batbricks::memory::HandleTag::kWindow)));
}
BOOL WINAPI SetCursorPos(int /*x*/, int /*y*/) { return TRUE; }
int WINAPI ShowCursor(BOOL show) { return show ? 0 : -1; }
BOOL WINAPI IsIconic(HWND /*hwnd*/) { return FALSE; }
HWND WINAPI GetForegroundWindow(void) { return reinterpret_cast<HWND>(0x1u); }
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

/* Direct3D9 / D3DX9 / DirectSound / DirectInput / XInput / Bink shims (M2 link-up -> M3 dxvk-native). */
IDirect3D9 *WINAPI Direct3DCreate9(UINT /*sdk_ver*/) {
  LogStubCall("Direct3DCreate9");
  return nullptr;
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
  if (!res.ok) {
    if (errors && *errors == nullptr) {
      const char fallback[] = "D3DXCompileShader: vkd3d-shader compilation failed";
      std::vector<uint8_t> msg(fallback, fallback + sizeof(fallback));
      *errors = new D3dxBufferImpl(std::move(msg));
    }
    return E_FAIL;
  }

  if (constants) {
    *constants = new D3dxConstantTableImpl(res.bytecode, std::move(res.constants));
  }
  if (shader) {
    *shader = new D3dxBufferImpl(std::move(res.bytecode));
  }
  return S_OK;
}
HRESULT WINAPI D3DXCreateTextureFromFileInMemoryEx(void *, const void *, uint32_t, uint32_t, uint32_t, uint32_t,
                                                   uint32_t, int32_t, int32_t, uint32_t, uint32_t, uint32_t,
                                                   void *, void *, void **res) {
  LogStubCall("D3DXCreateTextureFromFileInMemoryEx");
  if (res) *res = nullptr;
  return E_FAIL;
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

HRESULT WINAPI DirectSoundCreate(void * /*guid*/, void **ds, void * /*outer*/) {
  LogStubCall("DirectSoundCreate");
  if (ds) *ds = nullptr;
  return E_FAIL;
}
HRESULT WINAPI DirectInput8Create(void *, uint32_t, const void *, void **out, void *) {
  LogStubCall("DirectInput8Create");
  if (out) *out = nullptr;
  return E_FAIL;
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

} // extern "C"
