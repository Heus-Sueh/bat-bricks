#include "port/audio/dsound_sdl3.hpp"
#include "port/config/port_options.hpp"
#include "port/win32/compat_include/windows.h"
#include "port/win32/dinput8_shim.hpp"
#include "port/win32/win32_queue.hpp"
#include "test_check.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <thread>

extern "C" HRESULT WINAPI DirectSoundCreate(void *guid, void **ds, void *outer);
extern "C" int32_t WINAPI XInputGetCapabilities(uint32_t port, uint32_t flags, void *out_caps);

using namespace batbricks::win32;
using batbricks::audio::DirectSoundBufferShim;
using batbricks::config::PortOptions;

int main() {
  // 1. Win32 MessageQueue FIFO, filter, PM_REMOVE, and genuine WndProc delivery.
  MessageQueue q;
  uint32_t observed_wparam = 0;
  int dispatch_calls = 0;
  q.RegisterWndProc(10, [&](uint32_t hwnd, uint32_t msg, uint32_t wparam, int32_t) -> int32_t {
    BAT_CHECK(hwnd == 10);
    BAT_CHECK(msg == wm::kKeyDown);
    observed_wparam = wparam;
    ++dispatch_calls;
    return 123;
  });

  q.Post(GuestMsg{10, wm::kMouseMove, 0, 0, 1, {5, 6}});
  q.Post(GuestMsg{10, wm::kKeyDown, 0x41, 0, 2, {}});
  BAT_CHECK(q.PendingCount() == 2);

  GuestMsg out{};
  // Range filter picks WM_KEYDOWN without removing when PM_NOREMOVE is used.
  BAT_CHECK(q.Peek(out, 10, wm::kKeyDown, wm::kKeyUp, pm::kNoRemove));
  BAT_CHECK(out.message == wm::kKeyDown && out.wparam == 0x41);
  BAT_CHECK(q.PendingCount() == 2);

  // PM_REMOVE pops it and Dispatch invokes registered guest callback.
  BAT_CHECK(q.Peek(out, 10, wm::kKeyDown, wm::kKeyUp, pm::kRemove));
  BAT_CHECK(q.PendingCount() == 1);
  BAT_CHECK(q.Dispatch(out) == 123);
  BAT_CHECK(dispatch_calls == 1 && observed_wparam == 0x41);

  // 2. Gamepad deadzone & Nintendo button swap.
  BAT_CHECK(GamepadInputMapper::ApplyDeadzone(5000, GamepadInputMapper::kLeftThumbDeadzone) == 0);
  BAT_CHECK(GamepadInputMapper::ApplyDeadzone(32767, GamepadInputMapper::kLeftThumbDeadzone) == 32767);
  BAT_CHECK(GamepadInputMapper::ApplyDeadzone(-32767, GamepadInputMapper::kLeftThumbDeadzone) == -32767);
  BAT_CHECK(GamepadInputMapper::ApplyTriggerDeadzone(10) == 0);
  BAT_CHECK(GamepadInputMapper::ApplyTriggerDeadzone(255) == 255);
  BAT_CHECK(GamepadInputMapper::RemapButtons(xinput_btn::kA | xinput_btn::kX, false) ==
            (xinput_btn::kA | xinput_btn::kX));
  BAT_CHECK(GamepadInputMapper::RemapButtons(xinput_btn::kA | xinput_btn::kX, true) ==
            (xinput_btn::kB | xinput_btn::kY));

  // 3. DirectSound circular buffer wraparound Lock/Unlock & volume curve.
  DirectSoundBufferShim ds(44100, 2, 16, 128);
  BAT_CHECK(ds.SampleRate() == 44100 && ds.Channels() == 2 && ds.BitsPerSample() == 16);
  uint8_t *p1 = nullptr, *p2 = nullptr;
  size_t b1 = 0, b2 = 0;
  BAT_CHECK(ds.Lock(100, 48, &p1, &b1, &p2, &b2));
  BAT_CHECK(b1 == 28 && b2 == 20 && p1 != nullptr && p2 != nullptr);
  std::memset(p1, 0xAA, b1);
  std::memset(p2, 0x55, b2);
  BAT_CHECK(ds.Unlock(p1, b1, p2, b2));
  BAT_CHECK(ds.RawBuffer()[100] == 0xAA && ds.RawBuffer()[0] == 0x55);

  ds.SetVolumeDb(-10000);
  BAT_CHECK(ds.LinearGain() == 0.0f);
  ds.SetVolumeDb(0);
  BAT_CHECK(std::fabs(ds.LinearGain() - 1.0f) < 1e-5f);

  // 4. PortOptions strict 1:1 parity defaults & persistence round-trip.
  PortOptions defaults;
  BAT_CHECK(defaults.IsStrictParityMode());

  const auto cfg_path = std::filesystem::temp_directory_path() / "bat_bricks_test_opts.cfg";
  PortOptions custom;
  custom.resolution_scale = 5.0f; // should clamp to 2.0f
  custom.widescreen_hor_plus = true;
  custom.nintendo_button_layout = true;
  BAT_CHECK(custom.SaveToFile(cfg_path));
  const PortOptions loaded = PortOptions::LoadFromFile(cfg_path);
  BAT_CHECK(std::fabs(loaded.resolution_scale - 2.0f) < 1e-5f);
  BAT_CHECK(loaded.widescreen_hor_plus && loaded.nintendo_button_layout);
  BAT_CHECK(!loaded.IsStrictParityMode());
  std::filesystem::remove(cfg_path);

  // 5. DirectInput8 XCB evdev -> DIK_* scancode mapping & input state snapshot.
  BAT_CHECK(XcbEvdevKeycodeToDik(9u) == 0x01u);   // KEY_ESC -> DIK_ESCAPE
  BAT_CHECK(XcbEvdevKeycodeToDik(25u) == 0x11u);  // KEY_W -> DIK_W
  BAT_CHECK(XcbEvdevKeycodeToDik(36u) == 0x1Cu);  // KEY_ENTER -> DIK_RETURN
  BAT_CHECK(XcbEvdevKeycodeToDik(65u) == 0x39u);  // KEY_SPACE -> DIK_SPACE
  BAT_CHECK(XcbEvdevKeycodeToDik(111u) == 0xC8u); // KEY_UP -> DIK_UP
  BAT_CHECK(XcbEvdevKeycodeToDik(113u) == 0xCBu); // KEY_LEFT -> DIK_LEFT
  BAT_CHECK(XcbEvdevKeycodeToDik(114u) == 0xCDu); // KEY_RIGHT -> DIK_RIGHT
  BAT_CHECK(XcbEvdevKeycodeToDik(116u) == 0xD0u); // KEY_DOWN -> DIK_DOWN

  InputSharedState input;
  input.SetXcbKey(36u, true);  // Enter down
  input.SetXcbKey(111u, true); // Up down
  // Same-frame keydown+keyup tap should be latched for one poll frame.
  input.SetXcbKey(65u, true);  // Space down
  input.SetXcbKey(65u, false); // Space up immediately
  input.SetMousePosition(320, 240);
  input.SetMousePosition(335, 220);
  input.SetXcbMouseButton(1u, true);
  uint8_t kbd_snap[256]{};
  input.SnapshotKeyboard(kbd_snap, 0);
  BAT_CHECK(kbd_snap[0x1Cu] == 0x80u && kbd_snap[0xC8u] == 0x80u && kbd_snap[0x39u] == 0x80u &&
            kbd_snap[0x01u] == 0x00u);
  // Next poll: Space latch consumed -> 0x00, held keys remain 0x80.
  input.SnapshotKeyboard(kbd_snap, 1);
  BAT_CHECK(kbd_snap[0x1Cu] == 0x80u && kbd_snap[0x39u] == 0x00u);
  int32_t m_axes[3]{};
  uint8_t m_btns[8]{};
  input.SnapshotMouse(m_axes, m_btns);
  BAT_CHECK(m_axes[0] == 15 && m_axes[1] == -20 && m_btns[0] == 0x80u && m_btns[1] == 0x00u);
  // DIPROPAXISMODE_ABS: second poll with no motion must keep cumulative counters (not snap back to 0).
  input.SetXcbMouseButton(5u, true); // Wheel down (-120)
  input.SnapshotMouse(m_axes, m_btns);
  BAT_CHECK(m_axes[0] == 15 && m_axes[1] == -20 && m_axes[2] == -120);
  input.SnapshotMouse(m_axes, m_btns);
  BAT_CHECK(m_axes[0] == 15 && m_axes[1] == -20 && m_axes[2] == -120);
  input.ClearAllKeys();
  input.SnapshotKeyboard(kbd_snap, 0);
  BAT_CHECK(kbd_snap[0x1Cu] == 0x00u);

  // 6. WaitForMultipleObjects (multi-handle wakeup on handle[1]) + timeSetEvent/timeKillEvent.
  {
    HANDLE ev0 = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    HANDLE ev1 = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    HANDLE handles[2] = {ev0, ev1};
    BAT_CHECK(WaitForMultipleObjects(2, handles, FALSE, 0) == WAIT_TIMEOUT);
    std::thread waker([ev1]() {
      Sleep(15);
      SetEvent(ev1);
    });
    BAT_CHECK(WaitForMultipleObjects(2, handles, FALSE, 1000) == WAIT_OBJECT_0 + 1);
    waker.join();

    // Periodic multimedia timer setting ev0 (TIME_PERIODIC=0x01 | TIME_CALLBACK_EVENT_SET=0x20).
    UINT tid = timeSetEvent(20, 5, reinterpret_cast<LPTIMECALLBACK>(ev0), 0, 0x21u);
    BAT_CHECK(tid != 0u);
    BAT_CHECK(WaitForMultipleObjects(2, handles, FALSE, 500) == WAIT_OBJECT_0);
    BAT_CHECK(timeKillEvent(tid) == 0u);
    CloseHandle(ev0);
    CloseHandle(ev1);
  }

  // 7. DirectSound CreateSoundBuffer format, DuplicateSoundBuffer PCM clone, and 3D buffer QI.
  {
    struct DsCom {
      void **vtbl;
    };
    struct TestWaveFormatEx {
      uint16_t format_tag;
      uint16_t channels;
      uint32_t samples_per_sec;
      uint32_t avg_bytes_per_sec;
      uint16_t block_align;
      uint16_t bits_per_sample;
      uint16_t cb_size;
    } wfx{1, 1, 22050, 44100, 2, 16, 0};
    struct TestDsDesc {
      DWORD size;
      DWORD flags;
      DWORD bytes;
      DWORD reserved;
      const void *format;
    } desc{sizeof(TestDsDesc), 0, 256, 0, &wfx};

    void *ds_raw = nullptr;
    BAT_CHECK(DirectSoundCreate(nullptr, &ds_raw, nullptr) == S_OK && ds_raw != nullptr);
    auto *ds_com = static_cast<DsCom *>(ds_raw);
    using CreateBufFn = HRESULT(WINAPI *)(void *, const void *, void **, void *);
    using DupBufFn = HRESULT(WINAPI *)(void *, void *, void **);
    using ReleaseFn = ULONG(WINAPI *)(void *);
    using QiFn = HRESULT(WINAPI *)(void *, const void *, void **);
    using LockFn = HRESULT(WINAPI *)(void *, DWORD, DWORD, void **, DWORD *, void **, DWORD *, DWORD);
    using UnlockFn = HRESULT(WINAPI *)(void *, void *, DWORD, void *, DWORD);

    void *buf_raw = nullptr;
    BAT_CHECK(reinterpret_cast<CreateBufFn>(ds_com->vtbl[3])(ds_raw, &desc, &buf_raw, nullptr) == S_OK);
    auto *buf_com = static_cast<DsCom *>(buf_raw);
    void *p1_raw = nullptr, *p2_raw = nullptr;
    DWORD b1_raw = 0, b2_raw = 0;
    BAT_CHECK(reinterpret_cast<LockFn>(buf_com->vtbl[11])(buf_raw, 0, 16, &p1_raw, &b1_raw, &p2_raw, &b2_raw, 0) ==
              S_OK);
    std::memset(p1_raw, 0x5A, b1_raw);
    BAT_CHECK(reinterpret_cast<UnlockFn>(buf_com->vtbl[19])(buf_raw, p1_raw, b1_raw, p2_raw, b2_raw) == S_OK);

    void *dup_raw = nullptr;
    BAT_CHECK(reinterpret_cast<DupBufFn>(ds_com->vtbl[5])(ds_raw, buf_raw, &dup_raw) == S_OK && dup_raw != nullptr);
    auto *dup_com = static_cast<DsCom *>(dup_raw);
    void *dp1 = nullptr, *dp2 = nullptr;
    DWORD db1 = 0, db2 = 0;
    BAT_CHECK(reinterpret_cast<LockFn>(dup_com->vtbl[11])(dup_raw, 0, 16, &dp1, &db1, &dp2, &db2, 0) == S_OK);
    BAT_CHECK(db1 == 16 && static_cast<const uint8_t *>(dp1)[0] == 0x5Au);
    BAT_CHECK(reinterpret_cast<UnlockFn>(dup_com->vtbl[19])(dup_raw, dp1, db1, dp2, db2) == S_OK);

    // QueryInterface for IID_IDirectSound3DBuffer must return a distinct 3D buffer interface.
    static constexpr uint8_t kIid3DBuf[16] = {0x86, 0xfa, 0x9a, 0x27, 0x81, 0x49, 0xce, 0x11,
                                              0xa5, 0x21, 0x00, 0x20, 0xaf, 0x0b, 0xe5, 0x60};
    void *buf3d = nullptr;
    BAT_CHECK(reinterpret_cast<QiFn>(dup_com->vtbl[0])(dup_raw, kIid3DBuf, &buf3d) == S_OK);
    BAT_CHECK(buf3d != nullptr && buf3d != dup_raw);
    reinterpret_cast<ReleaseFn>(static_cast<DsCom *>(buf3d)->vtbl[2])(buf3d);
    reinterpret_cast<ReleaseFn>(dup_com->vtbl[2])(dup_raw);
    reinterpret_cast<ReleaseFn>(buf_com->vtbl[2])(buf_raw);
    reinterpret_cast<ReleaseFn>(ds_com->vtbl[2])(ds_raw);
  }

  // 8. COM CLSID_WbemLocator full chain + XInputGetCapabilities contract.
  {
    const GUID clsid_wbem = {0x4590f811u, 0x1d3au, 0x11d0u, {0x89, 0x1f, 0x00, 0xaa, 0x00, 0x4b, 0x2e, 0x24}};
    const GUID iid_wbem = {0xdc12a687u, 0x737fu, 0x11cfu, {0x88, 0x4d, 0x00, 0xaa, 0x00, 0x4b, 0x2e, 0x24}};
    void *locator = nullptr;
    BAT_CHECK(CoCreateInstance(clsid_wbem, nullptr, 1u, iid_wbem, &locator) == S_OK && locator != nullptr);
    struct ComObj {
      void **vtbl;
    };
    using ReleaseFn = ULONG(WINAPI *)(void *);
    using ConnectServerFn = HRESULT(WINAPI *)(void *, BSTR, BSTR, BSTR, BSTR, LONG, BSTR, void *, void **);
    using CreateEnumFn = HRESULT(WINAPI *)(void *, BSTR, LONG, void *, void **);
    using NextFn = HRESULT(WINAPI *)(void *, LONG, ULONG, void **, ULONG *);
    void *services = nullptr;
    BAT_CHECK(reinterpret_cast<ConnectServerFn>(static_cast<ComObj *>(locator)->vtbl[3])(
                  locator, nullptr, nullptr, nullptr, nullptr, 0, nullptr, nullptr, &services) == S_OK &&
              services != nullptr);
    void *enumerator = nullptr;
    BAT_CHECK(reinterpret_cast<CreateEnumFn>(static_cast<ComObj *>(services)->vtbl[18])(
                  services, nullptr, 0, nullptr, &enumerator) == S_OK &&
              enumerator != nullptr);
    void *objs[4]{};
    ULONG got = 0;
    const HRESULT next_hr =
        reinterpret_cast<NextFn>(static_cast<ComObj *>(enumerator)->vtbl[4])(enumerator, 1000, 4, objs, &got);
    BAT_CHECK(next_hr == S_OK || next_hr == 1 /* WBEM_S_FALSE */);
    for (ULONG i = 0; i < got; ++i) {
      reinterpret_cast<ReleaseFn>(static_cast<ComObj *>(objs[i])->vtbl[2])(objs[i]);
    }
    reinterpret_cast<ReleaseFn>(static_cast<ComObj *>(enumerator)->vtbl[2])(enumerator);
    reinterpret_cast<ReleaseFn>(static_cast<ComObj *>(services)->vtbl[2])(services);
    reinterpret_cast<ReleaseFn>(static_cast<ComObj *>(locator)->vtbl[2])(locator);

    // Invalid XInput port must fail cleanly with ERROR_DEVICE_NOT_CONNECTED (1167).
    uint8_t caps_buf[20]{};
    BAT_CHECK(XInputGetCapabilities(99u, 0u, caps_buf) == 1167);
  }

  // 9. RegisterClassExA + CreateWindowExA WndProc delivery of WM_DEVICECHANGE (0x0219).
  {
    static uint32_t s_dev_change_count = 0;
    static WPARAM s_dev_change_wparam = 0;
    struct TestWndClassExA {
      UINT cbSize;
      UINT style;
      LRESULT(WINAPI *lpfnWndProc)(HWND, UINT, WPARAM, LPARAM);
    };
    auto wndproc = +[](HWND, UINT msg, WPARAM wp, LPARAM) -> LRESULT {
      if (msg == 0x0219u) {
        ++s_dev_change_count;
        s_dev_change_wparam = wp;
        return 1;
      }
      return 0;
    };
    TestWndClassExA wc{sizeof(TestWndClassExA), 0, wndproc};
    BAT_CHECK(RegisterClassExA(&wc) != 0);
    HWND hwnd = CreateWindowExA(0, "TestCls", "TestWin", 0, 0, 0, 320, 240, nullptr, nullptr, nullptr, nullptr);
    BAT_CHECK(hwnd != nullptr);
    BAT_CHECK(PostMessageA(hwnd, 0x0219u, 0x8000u, 0) != FALSE);
    MSG msg{};
    bool dispatched = false;
    while (PeekMessageA(&msg, nullptr, 0, 0, 1 /* PM_REMOVE */)) {
      DispatchMessageA(&msg);
      if (msg.message == 0x0219u) dispatched = true;
    }
    BAT_CHECK(dispatched);
    BAT_CHECK(s_dev_change_count == 1u && s_dev_change_wparam == 0x8000u);
    DestroyWindow(hwnd);
  }

  std::printf("PASS: test_win32_and_audio\n");
  return 0;
}
