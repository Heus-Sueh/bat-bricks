#pragma once

#include "port/platform/gamepad_sdl3.hpp"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace batbricks::win32 {

// Maps X11/XCB evdev keycodes (evdev_code + 8) to DirectInput DIK_* scancodes (0x01..0xEF).
// Standard Linux Xorg/XWayland evdev keycodes 9..96 map almost 1:1 to AT Set-1 DIK scancodes.
inline uint8_t XcbEvdevKeycodeToDik(uint8_t xcb_keycode) {
  if (xcb_keycode < 8u) return 0u;
  const uint32_t ev = static_cast<uint32_t>(xcb_keycode) - 8u;
  // Direct 1:1 AT Set-1 range: KEY_ESC(1)..KEY_F10(68), KEY_NUMLOCK(69)..KEY_KPDOT(83)
  if (ev >= 1u && ev <= 83u) {
    return static_cast<uint8_t>(ev);
  }
  switch (ev) {
    case 86u: return 0x56u; // KEY_102ND -> DIK_OEM_102
    case 87u: return 0x57u; // KEY_F11 -> DIK_F11
    case 88u: return 0x58u; // KEY_F12 -> DIK_F12
    case 96u: return 0x9Cu; // KEY_KPENTER -> DIK_NUMPADENTER
    case 97u: return 0x9Du; // KEY_RIGHTCTRL -> DIK_RCONTROL
    case 98u: return 0xB5u; // KEY_KPSLASH -> DIK_DIVIDE
    case 99u: return 0xB7u; // KEY_SYSRQ -> DIK_SYSRQ
    case 100u: return 0xB8u; // KEY_RIGHTALT -> DIK_RMENU
    case 102u: return 0xC7u; // KEY_HOME -> DIK_HOME
    case 103u: return 0xC8u; // KEY_UP -> DIK_UP
    case 104u: return 0xC9u; // KEY_PAGEUP -> DIK_PRIOR
    case 105u: return 0xCBu; // KEY_LEFT -> DIK_LEFT
    case 106u: return 0xCDu; // KEY_RIGHT -> DIK_RIGHT
    case 107u: return 0xCFu; // KEY_END -> DIK_END
    case 108u: return 0xD0u; // KEY_DOWN -> DIK_DOWN
    case 109u: return 0xD1u; // KEY_PAGEDOWN -> DIK_NEXT
    case 110u: return 0xD2u; // KEY_INSERT -> DIK_INSERT
    case 111u: return 0xD3u; // KEY_DELETE -> DIK_DELETE
    case 119u: return 0xC5u; // KEY_PAUSE -> DIK_PAUSE
    case 125u: return 0xDBu; // KEY_LEFTMETA -> DIK_LWIN
    case 126u: return 0xDCu; // KEY_RIGHTMETA -> DIK_RWIN
    case 127u: return 0xDDu; // KEY_COMPOSE -> DIK_APPS
    default: return 0u;
  }
}

struct AutoKeyEvent {
  uint64_t start_frame = 0;
  uint64_t end_frame = 0;
  uint8_t dik = 0;
};

struct InputSharedState {
  std::mutex mu;
  uint8_t dik_keys[256]{};
  // 1-frame press latch so a quick keydown+keyup pair within one frame is still
  // observed by the game's DirectInput GetDeviceState() poll.
  uint8_t dik_latched[256]{};
  // DirectInput's mouse is configured with DIPROPAXISMODE_ABS (0) by lb1
  // (unk_0051e910.cpp:10990), so axes report cumulative motion counters and
  // UpdateMouse() computes `current - previous` itself.
  int32_t mouse_x = 0;
  int32_t mouse_y = 0;
  int32_t mouse_z = 0;
  int32_t mouse_pos_x = 0;
  int32_t mouse_pos_y = 0;
  bool mouse_pos_valid = false;
  uint8_t mouse_buttons[8]{};
  std::vector<AutoKeyEvent> auto_keys;
  bool auto_keys_loaded = false;

  void LoadAutoKeysFromEnvLocked() {
    if (auto_keys_loaded) return;
    auto_keys_loaded = true;
    const char *env = std::getenv("BAT_BRICKS_AUTO_KEYS");
    if (!env || !*env) return;
    // Format: "start:dik:dur,start:dik:dur,..." (decimal or 0x hex for dik)
    const char *p = env;
    while (*p) {
      while (*p == ',' || *p == ' ' || *p == ';') ++p;
      if (!*p) break;
      char *end1 = nullptr;
      const unsigned long long start = std::strtoull(p, &end1, 0);
      if (!end1 || *end1 != ':') break;
      char *end2 = nullptr;
      const unsigned long dik = std::strtoul(end1 + 1, &end2, 0);
      if (!end2 || *end2 != ':') break;
      char *end3 = nullptr;
      const unsigned long long dur = std::strtoull(end2 + 1, &end3, 0);
      if (dik > 0 && dik < 256 && dur > 0) {
        auto_keys.push_back(AutoKeyEvent{start, start + dur, static_cast<uint8_t>(dik)});
      }
      p = end3 ? end3 : "";
    }
    if (!auto_keys.empty()) {
      std::fprintf(stderr, "[bat-bricks:input] Loaded %zu scripted BAT_BRICKS_AUTO_KEYS event(s)\n",
                   auto_keys.size());
    }
  }

  void SetDikKey(uint8_t dik, bool pressed) {
    if (dik == 0u) return;
    bool changed = false;
    {
      std::lock_guard<std::mutex> lock(mu);
      const uint8_t value = pressed ? 0x80u : 0x00u;
      changed = dik_keys[dik] != value;
      dik_keys[dik] = value;
      if (pressed) {
        dik_latched[dik] = 0x80u;
      }
    }
    if (changed && (dik == 0x39u || dik == 0xc8u || dik == 0xd0u || dik == 0xcbu || dik == 0xcdu)) {
      static std::atomic<uint32_t> key_transition_logs{0};
      const uint32_t log_no = key_transition_logs.fetch_add(1, std::memory_order_relaxed);
      if (log_no < 32u) {
        std::fprintf(stderr, "[bat-bricks:input] key transition dik=%u down=%u\n", dik, pressed ? 1u : 0u);
      }
    }
  }

  void SetXcbKey(uint8_t xcb_keycode, bool pressed) {
    const uint8_t dik = XcbEvdevKeycodeToDik(xcb_keycode);
    if (dik != 0u) SetDikKey(dik, pressed);
  }

  void ClearAllKeys() {
    std::lock_guard<std::mutex> lock(mu);
    std::memset(dik_keys, 0, sizeof(dik_keys));
    std::memset(dik_latched, 0, sizeof(dik_latched));
    std::memset(mouse_buttons, 0, sizeof(mouse_buttons));
    mouse_x = mouse_y = mouse_z = 0;
    mouse_pos_valid = false;
  }

  void SetMousePosition(int32_t x, int32_t y) {
    int32_t dx = 0;
    int32_t dy = 0;
    {
      std::lock_guard<std::mutex> lock(mu);
      if (mouse_pos_valid) {
        dx = x - mouse_pos_x;
        dy = y - mouse_pos_y;
        mouse_x += dx;
        mouse_y += dy;
      }
      mouse_pos_x = x;
      mouse_pos_y = y;
      mouse_pos_valid = true;
    }
    if (dx != 0 || dy != 0) {
      static std::atomic<uint32_t> mouse_motion_logs{0};
      const uint32_t log_no = mouse_motion_logs.fetch_add(1, std::memory_order_relaxed);
      if (log_no < 32u) {
        std::fprintf(stderr, "[bat-bricks:input] mouse motion dx=%d dy=%d\n", dx, dy);
      }
    }
  }

  void SetXcbMouseButton(uint8_t xcb_button, bool pressed) {
    std::lock_guard<std::mutex> lock(mu);
    switch (xcb_button) {
      case 1u: mouse_buttons[0] = pressed ? 0x80u : 0x00u; break; // LMB
      case 3u: mouse_buttons[1] = pressed ? 0x80u : 0x00u; break; // RMB
      case 2u: mouse_buttons[2] = pressed ? 0x80u : 0x00u; break; // MMB
      case 4u: if (pressed) mouse_z += 120; break;                // Wheel Up
      case 5u: if (pressed) mouse_z -= 120; break;                // Wheel Down
      case 8u: mouse_buttons[3] = pressed ? 0x80u : 0x00u; break; // Back
      case 9u: mouse_buttons[4] = pressed ? 0x80u : 0x00u; break; // Forward
      default: break;
    }
  }

  void SnapshotKeyboard(uint8_t out_keys[256], uint64_t current_frame) {
    std::lock_guard<std::mutex> lock(mu);
    LoadAutoKeysFromEnvLocked();
    for (size_t i = 0; i < 256; ++i) {
      out_keys[i] = static_cast<uint8_t>(dik_keys[i] | dik_latched[i]);
      dik_latched[i] = 0u;
    }
    for (const auto &ev : auto_keys) {
      if (current_frame >= ev.start_frame && current_frame < ev.end_frame) {
        out_keys[ev.dik] = 0x80u;
      }
    }
  }

  void SnapshotMouse(int32_t out_axes[3], uint8_t out_buttons[8]) {
    std::lock_guard<std::mutex> lock(mu);
    out_axes[0] = mouse_x;
    out_axes[1] = mouse_y;
    out_axes[2] = mouse_z;
    std::memcpy(out_buttons, mouse_buttons, 8);
  }
};

// DirectInput8 GUID binary layout (16 bytes, matching lb1's GUID / DiInstance).
struct DiGuidRaw {
  uint32_t data1;
  uint16_t data2;
  uint16_t data3;
  uint8_t data4[8];
};

// Standard DIDEVICEINSTANCEA layout (580 bytes, verified against lb1 unk_0051e910.cpp:4970).
struct DiDeviceInstanceA {
  uint32_t size;
  DiGuidRaw instance;
  DiGuidRaw product;
  uint32_t device_type;
  char instance_name[260];
  char product_name[260];
  DiGuidRaw ff_driver;
  uint16_t usage_page;
  uint16_t usage;
};
static_assert(sizeof(DiDeviceInstanceA) == 580, "DIDEVICEINSTANCEA must match 580-byte Win32 layout");

// Standard DIJOYSTATE2 layout (0x110 = 272 bytes, verified against lb1 unk_0051e910.cpp:4183).
struct DiJoyState2Raw {
  int32_t axes[8];       // lX, lY, lZ, lRx, lRy, lRz, rglSlider[0..1]
  uint32_t pov[4];       // rgdwPOV[0..3] (0xFFFFFFFF = centered)
  uint8_t buttons[128];  // rgbButtons[0..127] (0x80 = pressed)
  int32_t extra[24];     // velocities, accelerations, forces
};
static_assert(sizeof(DiJoyState2Raw) == 0x110, "DIJOYSTATE2 must match 0x110-byte Win32 layout");

inline constexpr DiGuidRaw kGuidSysMouse = {
    0x6F1D2B60u, 0xD5A0u, 0x11CFu, {0xBFu, 0xC7u, 0x44u, 0x45u, 0x53u, 0x54u, 0x00u, 0x00u}};
inline constexpr DiGuidRaw kGuidSysKeyboard = {
    0x6F1D2B61u, 0xD5A0u, 0x11CFu, {0xBFu, 0xC7u, 0x44u, 0x45u, 0x53u, 0x54u, 0x00u, 0x00u}};
inline constexpr uint32_t kGuidGamepadBase = 0x42415400u; // 'BAT\0' + js index

} // namespace batbricks::win32
