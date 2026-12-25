#pragma once

#include "port/win32/win32_types.hpp"

#include <deque>
#include <functional>
#include <mutex>

namespace batbricks::win32 {

using GuestWndProc = std::function<int32_t(uint32_t hwnd, uint32_t msg, uint32_t wparam, int32_t lparam)>;

/// Thread-safe Win32 message queue preserving FIFO ordering, hwnd/range filtering, PM_REMOVE,
/// and genuine WndProc dispatch (never silently dropping messages).
class MessageQueue {
public:
  void RegisterWndProc(uint32_t hwnd, GuestWndProc proc);
  void UnregisterWndProc(uint32_t hwnd);

  void Post(const GuestMsg &msg);

  bool Peek(GuestMsg &out_msg, uint32_t hwnd_filter, uint32_t msg_filter_min, uint32_t msg_filter_max,
            uint32_t remove_flags);

  /// Dispatches `msg` to the registered WndProc for `msg.hwnd`. Returns 0 if no proc is registered.
  int32_t Dispatch(const GuestMsg &msg) const;

  [[nodiscard]] size_t PendingCount() const;

private:
  mutable std::mutex mutex_;
  std::deque<GuestMsg> queue_;
  std::vector<std::pair<uint32_t, GuestWndProc>> procs_;
};

/// Applies original XInput radial/axial deadzone and optional Nintendo A/B + X/Y button swap.
struct GamepadInputMapper {
  static constexpr int16_t kLeftThumbDeadzone = 7849;
  static constexpr int16_t kRightThumbDeadzone = 8689;
  static constexpr uint8_t kTriggerThreshold = 30;

  static int16_t ApplyDeadzone(int16_t raw, int16_t deadzone);
  static uint8_t ApplyTriggerDeadzone(uint8_t raw, uint8_t threshold = kTriggerThreshold);
  static uint16_t RemapButtons(uint16_t raw_buttons, bool nintendo_layout);
};

} // namespace batbricks::win32
