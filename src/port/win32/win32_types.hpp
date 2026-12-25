#pragma once

#include <cstdint>

namespace batbricks::win32 {

/// Exact 32-bit guest Win32 POINT layout.
struct GuestPoint {
  int32_t x = 0;
  int32_t y = 0;
};
static_assert(sizeof(GuestPoint) == 8);

/// Exact 32-bit guest Win32 RECT layout.
struct GuestRect {
  int32_t left = 0;
  int32_t top = 0;
  int32_t right = 0;
  int32_t bottom = 0;
};
static_assert(sizeof(GuestRect) == 16);

/// Exact 32-bit guest Win32 MSG layout (28 bytes on x86-32, preserved on 64-bit hosts).
struct GuestMsg {
  uint32_t hwnd = 0;    // 32-bit HandleTable handle
  uint32_t message = 0; // WM_*
  uint32_t wparam = 0;
  int32_t lparam = 0;
  uint32_t time = 0;
  GuestPoint pt{};
};
static_assert(sizeof(GuestMsg) == 28);

/// Exact XINPUT_GAMEPAD layout (12 bytes).
struct GuestXInputGamepad {
  uint16_t buttons = 0;
  uint8_t left_trigger = 0;
  uint8_t right_trigger = 0;
  int16_t thumb_lx = 0;
  int16_t thumb_ly = 0;
  int16_t thumb_rx = 0;
  int16_t thumb_ry = 0;
};
static_assert(sizeof(GuestXInputGamepad) == 12);

/// Exact XINPUT_STATE layout (16 bytes).
struct GuestXInputState {
  uint32_t packet_number = 0;
  GuestXInputGamepad gamepad{};
};
static_assert(sizeof(GuestXInputState) == 16);

namespace wm {
constexpr uint32_t kNull = 0x0000;
constexpr uint32_t kDestroy = 0x0002;
constexpr uint32_t kActivate = 0x0006;
constexpr uint32_t kClose = 0x0010;
constexpr uint32_t kQuit = 0x0012;
constexpr uint32_t kKeyDown = 0x0100;
constexpr uint32_t kKeyUp = 0x0101;
constexpr uint32_t kMouseMove = 0x0200;
constexpr uint32_t kLButtonDown = 0x0201;
constexpr uint32_t kLButtonUp = 0x0202;
} // namespace wm

namespace pm {
constexpr uint32_t kNoRemove = 0x0000;
constexpr uint32_t kRemove = 0x0001;
} // namespace pm

namespace xinput_btn {
constexpr uint16_t kDpadUp = 0x0001;
constexpr uint16_t kDpadDown = 0x0002;
constexpr uint16_t kDpadLeft = 0x0004;
constexpr uint16_t kDpadRight = 0x0008;
constexpr uint16_t kStart = 0x0010;
constexpr uint16_t kBack = 0x0020;
constexpr uint16_t kLeftThumb = 0x0040;
constexpr uint16_t kRightThumb = 0x0080;
constexpr uint16_t kLeftShoulder = 0x0100;
constexpr uint16_t kRightShoulder = 0x0200;
constexpr uint16_t kA = 0x1000;
constexpr uint16_t kB = 0x2000;
constexpr uint16_t kX = 0x4000;
constexpr uint16_t kY = 0x8000;
} // namespace xinput_btn

} // namespace batbricks::win32
