/* Minimal x86 D3D9 proxy for retail reference-frame capture under Wine/Proton.
 * It forwards Direct3DCreate9 to the selected real D3D9 DLL (normally DXVK),
 * shadows the returned COM vtables, and reads the backbuffer before Present.
 */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef int i32;
typedef unsigned int HRESULT;
typedef void *HANDLE;
typedef void *HWND;
typedef void *HMODULE;
typedef void *FARPROC;
typedef struct D3D9 D3D9;
typedef struct Device Device;
typedef struct Surface Surface;
typedef struct { i32 pitch; void *bits; } LockedRect;
typedef struct {
  u32 format, type, usage, pool, multisample_type, multisample_quality, width, height;
} SurfaceDesc;
typedef HRESULT (__stdcall *CreateDeviceFn)(D3D9 *, u32, u32, HWND, u32, void *, Device **);
typedef HRESULT (__stdcall *PresentFn)(Device *, const void *, const void *, HWND, const void *);

__declspec(dllimport) HMODULE __stdcall LoadLibraryA(const char *);
__declspec(dllimport) FARPROC __stdcall GetProcAddress(HMODULE, const char *);
__declspec(dllimport) u32 __stdcall GetEnvironmentVariableA(const char *, char *, u32);
__declspec(dllimport) u32 __stdcall GetTickCount(void);
__declspec(dllimport) HANDLE __stdcall CreateFileA(const char *, u32, u32, void *, u32, u32, HANDLE);
__declspec(dllimport) int __stdcall WriteFile(HANDLE, const void *, u32, u32 *, void *);
__declspec(dllimport) int __stdcall CloseHandle(HANDLE);

#define INVALID_HANDLE ((HANDLE)(long long)-1)
#define GENERIC_WRITE 0x40000000u
#define CREATE_ALWAYS 2u
#define FILE_ATTRIBUTE_NORMAL 0x80u
#define D3DPOOL_SYSTEMMEM 2u
#define D3DFMT_A8R8G8B8 21u
#define D3DFMT_X8R8G8B8 22u
#define D3D_OK 0u

static void *g_d3d9_shadow[17];
static void *g_device_shadow[4][119];
static u32 g_device_shadow_count;
static CreateDeviceFn g_real_create_device;
static PresentFn g_real_present;
static u32 g_start_ticks;
static int g_started;
static char g_out_dir[1024];
static char g_schedule[1024];
static u32 g_schedule_pos;
static u32 g_scene_index;
static int g_initialized;
static HANDLE g_log;
static const char *g_scene_names[32];
static u32 g_scene_times_ms[32];
static char g_scene_storage[32][32];
static u8 g_row[32768];

static void str_copy(char *d, const char *s, u32 cap);
static int write_all(HANDLE f, const void *data, u32 len);
static u32 str_len(const char *s) { u32 n = 0; while (s[n]) ++n; return n; }
static void log_text(const char *s) {
  if (!g_log && g_out_dir[0]) {
    char path[1200]; u32 n = str_len(g_out_dir); str_copy(path, g_out_dir, sizeof(path));
    if (n && path[n - 1] != '\\' && path[n - 1] != '/') path[n++] = '\\';
    const char tail[] = "d3d9-capture-hook.log"; for (u32 i = 0; i < sizeof(tail); ++i) path[n++] = tail[i];
    g_log = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
  }
  if (g_log && g_log != INVALID_HANDLE) { write_all(g_log, s, str_len(s)); write_all(g_log, "\r\n", 2); }
}
static void str_copy(char *d, const char *s, u32 cap) {
  u32 i = 0; if (!cap) return;
  while (s[i] && i + 1 < cap) { d[i] = s[i]; ++i; }
  d[i] = 0;
}
static int str_eq(const char *a, const char *b) {
  while (*a && *b && *a == *b) { ++a; ++b; }
  return *a == *b;
}
static u32 parse_millis(const char *s, const char **end) {
  u32 whole = 0, frac = 0, scale = 100;
  while (*s >= '0' && *s <= '9') whole = whole * 10u + (u32)(*s++ - '0');
  if (*s == '.') {
    ++s;
    while (*s >= '0' && *s <= '9' && scale) { frac += (u32)(*s++ - '0') * scale; scale /= 10u; }
    while (*s >= '0' && *s <= '9') ++s;
  }
  *end = s; return whole * 1000u + frac;
}
static void init_capture(void) {
  if (g_initialized) return; g_initialized = 1;
  GetEnvironmentVariableA("BAT_BRICKS_CAPTURE_DIR", g_out_dir, sizeof(g_out_dir));
  GetEnvironmentVariableA("BAT_BRICKS_CAPTURE_SCHEDULE", g_schedule, sizeof(g_schedule));
  log_text("proxy initialized");
  const char *p = g_schedule;
  while (*p && g_scene_index < 32) {
    u32 i = 0;
    while (*p && *p != ':' && i + 1 < sizeof(g_scene_storage[0])) g_scene_storage[g_scene_index][i++] = *p++;
    g_scene_storage[g_scene_index][i] = 0;
    if (*p != ':') break;
    ++p; g_scene_names[g_scene_index] = g_scene_storage[g_scene_index];
    g_scene_times_ms[g_scene_index] = parse_millis(p, &p);
    ++g_scene_index;
    if (*p == ',') ++p; else if (*p) break;
  }
}
static int write_all(HANDLE f, const void *data, u32 len) {
  u32 done = 0;
  while (done < len) { u32 n = 0; if (!WriteFile(f, (const u8 *)data + done, len - done, &n, 0) || !n) return 0; done += n; }
  return 1;
}
static void release_surf(Surface *s) {
  if (!s) return;
  u32 (__stdcall *rel)(Surface *) = (void *)(*(void ***)s)[2];
  rel(s);
}
static void capture_surface(Surface *surface, const char *scene) {
  if (!surface || !g_out_dir[0]) return;
  void **sv = *(void ***)surface;
  HRESULT (__stdcall *get_desc)(Surface *, SurfaceDesc *) = (void *)sv[12];
  HRESULT (__stdcall *lock_rect)(Surface *, LockedRect *, const void *, u32) = (void *)sv[13];
  HRESULT (__stdcall *unlock_rect)(Surface *) = (void *)sv[14];
  SurfaceDesc desc; LockedRect lock;
  if (get_desc(surface, &desc) != D3D_OK || (desc.format != D3DFMT_A8R8G8B8 && desc.format != D3DFMT_X8R8G8B8)) { release_surf(surface); return; }
  if (lock_rect(surface, &lock, 0, 0) != D3D_OK || !lock.bits) { release_surf(surface); return; }
  char path[1200], header[64];
  u32 a = str_len(g_out_dir), b = str_len(scene), hlen = 0;
  if (a + b + 24 >= sizeof(path)) { unlock_rect(surface); release_surf(surface); return; }
  str_copy(path, g_out_dir, sizeof(path));
  if (a && path[a - 1] != '\\' && path[a - 1] != '/') path[a++] = '\\';
  for (u32 i = 0; i < b; ++i) path[a++] = scene[i];
  const char suffix[] = ".oracle.ppm"; for (u32 i = 0; i < sizeof(suffix); ++i) path[a++] = suffix[i];
  HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
  if (file == INVALID_HANDLE) { unlock_rect(surface); release_surf(surface); return; }
  /* P6 header; avoid CRT formatting in this tiny injected DLL. */
  const char pre[] = "P6\n"; for (u32 i = 0; i < sizeof(pre) - 1; ++i) header[hlen++] = pre[i];
  char digits[24]; u32 n = 0, v = desc.width; do { digits[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
  while (n) header[hlen++] = digits[--n]; header[hlen++] = ' ';
  n = 0; v = desc.height; do { digits[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
  while (n) header[hlen++] = digits[--n]; header[hlen++] = '\n';
  const char maxval[] = "255\n"; for (u32 i = 0; i < sizeof(maxval) - 1; ++i) header[hlen++] = maxval[i];
  int ok = write_all(file, header, hlen);
  if (desc.width > sizeof(g_row) / 3u) ok = 0;
  for (u32 y = 0; ok && y < desc.height; ++y) {
    const u8 *src = (const u8 *)lock.bits + (i32)y * lock.pitch;
    for (u32 x = 0; x < desc.width; ++x) { g_row[x * 3u] = src[x * 4u + 2u]; g_row[x * 3u + 1u] = src[x * 4u + 1u]; g_row[x * 3u + 2u] = src[x * 4u]; }
    ok = write_all(file, g_row, desc.width * 3u);
  }
  unlock_rect(surface); CloseHandle(file); release_surf(surface);
}
static void maybe_capture(Device *device) {
  init_capture();
  if (!g_scene_index) return;
  if (!g_started) { g_started = 1; g_start_ticks = GetTickCount(); }
  u32 elapsed_ms = GetTickCount() - g_start_ticks;
  if (g_schedule_pos < g_scene_index && elapsed_ms >= g_scene_times_ms[g_schedule_pos]) {
    void **dv = *(void ***)device;
    HRESULT (__stdcall *get_backbuffer)(Device *, u32, u32, u32, Surface **) = (void *)dv[18];
    HRESULT (__stdcall *get_data)(Device *, Surface *, Surface *) = (void *)dv[32];
    HRESULT (__stdcall *create_sysmem)(Device *, u32, u32, u32, u32, Surface **, HANDLE *) = (void *)dv[36];
    HRESULT (__stdcall *create_rt)(Device *, u32, u32, u32, u32, u32, int, Surface **, HANDLE *) = (void *)dv[28];
    HRESULT (__stdcall *stretch)(Device *, Surface *, const void *, Surface *, const void *, u32) = (void *)dv[34];
    Surface *src = 0, *readback = 0, *resolved = 0; SurfaceDesc desc;
    if (get_backbuffer(device, 0, 0, 0, &src) == D3D_OK && src) {
      void **sv = *(void ***)src; HRESULT (__stdcall *get_desc)(Surface *, SurfaceDesc *) = (void *)sv[12];
      if (get_desc(src, &desc) == D3D_OK) {
        if (desc.multisample_type) {
          if (create_rt(device, desc.width, desc.height, desc.format, 0, 0, 0, &resolved, 0) == D3D_OK && resolved &&
              stretch(device, src, 0, resolved, 0, 0) == D3D_OK) { release_surf(src); src = resolved; resolved = 0; }
        }
        if (create_sysmem(device, desc.width, desc.height, desc.format, D3DPOOL_SYSTEMMEM, &readback, 0) == D3D_OK && readback &&
            get_data(device, src, readback) == D3D_OK) capture_surface(readback, g_scene_names[g_schedule_pos]);
        else if (readback) release_surf(readback);
      }
      if (resolved) release_surf(resolved); if (src) release_surf(src);
    }
    ++g_schedule_pos;
  }
}
static HRESULT __stdcall hook_present(Device *device, const void *src, const void *dst, HWND wnd, const void *dirty) {
  maybe_capture(device);
  return g_real_present ? g_real_present(device, src, dst, wnd, dirty) : 0x80004005u;
}
static HRESULT __stdcall hook_create_device(D3D9 *self, u32 adapter, u32 type, HWND wnd, u32 behavior, void *params, Device **out) {
  HRESULT hr = g_real_create_device(self, adapter, type, wnd, behavior, params, out);
  if (hr == D3D_OK && out && *out && g_device_shadow_count < 4) {
    void **old = *(void ***)*out; u32 slot = g_device_shadow_count++;
    for (u32 i = 0; i < 119; ++i) g_device_shadow[slot][i] = old[i];
    g_real_present = (PresentFn)old[17]; g_device_shadow[slot][17] = (void *)hook_present;
    *(void ***)*out = g_device_shadow[slot];
  }
  return hr;
}
__declspec(dllexport) void *__stdcall Direct3DCreate9(u32 sdk) {
  char real_path[2048];
  log_text("Direct3DCreate9 called");
  if (!GetEnvironmentVariableA("BAT_BRICKS_REAL_D3D9", real_path, sizeof(real_path))) { log_text("real DLL env missing"); return 0; }
  log_text(real_path);
  HMODULE module = LoadLibraryA(real_path); if (!module) { log_text("LoadLibrary real DXVK failed"); return 0; }
  log_text("real DXVK loaded");
  void *(__stdcall *real_create)(u32) = (void *)GetProcAddress(module, "Direct3DCreate9");
  if (!real_create) { log_text("Direct3DCreate9 export missing"); return 0; }
  D3D9 *obj = (D3D9 *)real_create(sdk); if (!obj) { log_text("real Direct3DCreate9 returned null"); return 0; }
  log_text("real Direct3DCreate9 returned device factory");
  void **old = *(void ***)obj;
  for (u32 i = 0; i < 17; ++i) g_d3d9_shadow[i] = old[i];
  g_real_create_device = (CreateDeviceFn)old[16]; g_d3d9_shadow[16] = (void *)hook_create_device;
  *(void ***)obj = g_d3d9_shadow;
  return obj;
}
