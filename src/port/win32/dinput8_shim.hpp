#pragma once

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#if defined(__linux__) && !defined(__ANDROID__)
#include <fcntl.h>
#include <linux/joystick.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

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
  int32_t mouse_x = 0;
  int32_t mouse_y = 0;
  int32_t mouse_z = 0;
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
    std::lock_guard<std::mutex> lock(mu);
    dik_keys[dik] = pressed ? 0x80u : 0x00u;
  }

  void SetXcbKey(uint8_t xcb_keycode, bool pressed) {
    const uint8_t dik = XcbEvdevKeycodeToDik(xcb_keycode);
    if (dik != 0u) SetDikKey(dik, pressed);
  }

  void ClearAllKeys() {
    std::lock_guard<std::mutex> lock(mu);
    std::memset(dik_keys, 0, sizeof(dik_keys));
    std::memset(mouse_buttons, 0, sizeof(mouse_buttons));
  }

  void SetMousePosition(int32_t x, int32_t y) {
    std::lock_guard<std::mutex> lock(mu);
    mouse_x = x;
    mouse_y = y;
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
    std::memcpy(out_keys, dik_keys, 256);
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

class LinuxJoystickReader {
public:
  LinuxJoystickReader() = default;
  ~LinuxJoystickReader() { Close(); }

  bool Open(uint32_t js_index) {
    Close();
    js_index_ = js_index;
#if defined(__linux__) && !defined(__ANDROID__)
    char dev_path[64];
    std::snprintf(dev_path, sizeof(dev_path), "/dev/input/js%u", js_index);
    fd_ = ::open(dev_path, O_RDONLY | O_NONBLOCK);
    if (fd_ < 0) return false;
    uint8_t naxes = 0, nbtns = 0;
    if (::ioctl(fd_, JSIOCGAXES, &naxes) >= 0) num_axes_ = naxes;
    if (::ioctl(fd_, JSIOCGBUTTONS, &nbtns) >= 0) num_buttons_ = nbtns;
    char namebuf[128]{};
    if (::ioctl(fd_, JSIOCGNAME(sizeof(namebuf)), namebuf) >= 0) name_ = namebuf;
    for (uint32_t &p : state_.pov) p = 0xFFFFFFFFu;
    Poll();
    return true;
#else
    return false;
#endif
  }

  void Close() {
#if defined(__linux__) && !defined(__ANDROID__)
    if (fd_ >= 0) {
      ::close(fd_);
      fd_ = -1;
    }
#endif
  }

  void Poll() {
#if defined(__linux__) && !defined(__ANDROID__)
    if (fd_ < 0) return;
    struct js_event ev {};
    while (::read(fd_, &ev, sizeof(ev)) == static_cast<ssize_t>(sizeof(ev))) {
      const uint8_t type = ev.type & ~JS_EVENT_INIT;
      if (type == JS_EVENT_BUTTON) {
        if (ev.number < 128u) {
          state_.buttons[ev.number] = ev.value ? 0x80u : 0x00u;
        }
      } else if (type == JS_EVENT_AXIS) {
        if (ev.number < 6u) {
          state_.axes[ev.number] = static_cast<int32_t>(ev.value);
        } else if (ev.number == 6u) {
          hat_x_ = (ev.value < -16000) ? -1 : ((ev.value > 16000) ? 1 : 0);
          UpdatePov();
        } else if (ev.number == 7u) {
          hat_y_ = (ev.value < -16000) ? -1 : ((ev.value > 16000) ? 1 : 0);
          UpdatePov();
        }
      }
    }
#endif
  }

  uint32_t NumAxes() const { return num_axes_ > 6u ? 6u : num_axes_; }
  uint32_t NumButtons() const { return num_buttons_; }
  uint32_t NumPovs() const { return num_axes_ >= 8u ? 1u : 0u; }
  const std::string &Name() const { return name_; }
  const DiJoyState2Raw &State() const { return state_; }

private:
  void UpdatePov() {
    if (hat_x_ == 0 && hat_y_ == 0) state_.pov[0] = 0xFFFFFFFFu;
    else if (hat_x_ == 0 && hat_y_ < 0) state_.pov[0] = 0u;
    else if (hat_x_ > 0 && hat_y_ < 0) state_.pov[0] = 4500u;
    else if (hat_x_ > 0 && hat_y_ == 0) state_.pov[0] = 9000u;
    else if (hat_x_ > 0 && hat_y_ > 0) state_.pov[0] = 13500u;
    else if (hat_x_ == 0 && hat_y_ > 0) state_.pov[0] = 18000u;
    else if (hat_x_ < 0 && hat_y_ > 0) state_.pov[0] = 22500u;
    else if (hat_x_ < 0 && hat_y_ == 0) state_.pov[0] = 27000u;
    else if (hat_x_ < 0 && hat_y_ < 0) state_.pov[0] = 31500u;
  }

  int fd_ = -1;
  uint32_t js_index_ = 0;
  uint32_t num_axes_ = 0;
  uint32_t num_buttons_ = 0;
  int hat_x_ = 0;
  int hat_y_ = 0;
  std::string name_;
  DiJoyState2Raw state_{};
};

} // namespace batbricks::win32
