#include "port/audio/dsound_sdl3.hpp"
#include "port/config/port_options.hpp"
#include "port/win32/dinput8_shim.hpp"
#include "port/win32/win32_queue.hpp"
#include "test_check.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>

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
  input.SetMousePosition(320, 240);
  input.SetXcbMouseButton(1u, true);
  uint8_t kbd_snap[256]{};
  input.SnapshotKeyboard(kbd_snap, 0);
  BAT_CHECK(kbd_snap[0x1Cu] == 0x80u && kbd_snap[0xC8u] == 0x80u && kbd_snap[0x01u] == 0x00u);
  int32_t m_axes[3]{};
  uint8_t m_btns[8]{};
  input.SnapshotMouse(m_axes, m_btns);
  BAT_CHECK(m_axes[0] == 320 && m_axes[1] == 240 && m_btns[0] == 0x80u && m_btns[1] == 0x00u);
  input.ClearAllKeys();
  input.SnapshotKeyboard(kbd_snap, 0);
  BAT_CHECK(kbd_snap[0x1Cu] == 0x00u);

  std::printf("PASS: test_win32_and_audio\n");
  return 0;
}
