#include "port/win32/win32_queue.hpp"

#include <algorithm>
#include <cstdlib>

namespace batbricks::win32 {

void MessageQueue::RegisterWndProc(uint32_t hwnd, GuestWndProc proc) {
  std::lock_guard<std::mutex> lock(mutex_);
  for (auto &entry : procs_) {
    if (entry.first == hwnd) {
      entry.second = std::move(proc);
      return;
    }
  }
  procs_.emplace_back(hwnd, std::move(proc));
}

void MessageQueue::UnregisterWndProc(uint32_t hwnd) {
  std::lock_guard<std::mutex> lock(mutex_);
  procs_.erase(std::remove_if(procs_.begin(), procs_.end(), [hwnd](const auto &e) { return e.first == hwnd; }),
               procs_.end());
}

void MessageQueue::Post(const GuestMsg &msg) {
  std::lock_guard<std::mutex> lock(mutex_);
  queue_.push_back(msg);
}

bool MessageQueue::Peek(GuestMsg &out_msg, uint32_t hwnd_filter, uint32_t msg_filter_min, uint32_t msg_filter_max,
                        uint32_t remove_flags) {
  std::lock_guard<std::mutex> lock(mutex_);
  for (auto it = queue_.begin(); it != queue_.end(); ++it) {
    if (hwnd_filter != 0 && it->hwnd != hwnd_filter) {
      continue;
    }
    const bool has_range = !(msg_filter_min == 0 && msg_filter_max == 0);
    if (has_range && (it->message < msg_filter_min || it->message > msg_filter_max)) {
      continue;
    }
    out_msg = *it;
    if ((remove_flags & pm::kRemove) != 0) {
      queue_.erase(it);
    }
    return true;
  }
  return false;
}

int32_t MessageQueue::Dispatch(const GuestMsg &msg) const {
  GuestWndProc proc;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto &entry : procs_) {
      if (entry.first == msg.hwnd) {
        proc = entry.second;
        break;
      }
    }
  }
  if (!proc) {
    return 0;
  }
  return proc(msg.hwnd, msg.message, msg.wparam, msg.lparam);
}

size_t MessageQueue::PendingCount() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return queue_.size();
}

int16_t GamepadInputMapper::ApplyDeadzone(int16_t raw, int16_t deadzone) {
  const int32_t val = static_cast<int32_t>(raw);
  const int32_t dz = static_cast<int32_t>(deadzone);
  if (std::abs(val) < dz) {
    return 0;
  }
  const int32_t sign = (val < 0) ? -1 : 1;
  const int32_t mag = std::min<int32_t>(32767, std::abs(val));
  const int32_t rescaled = ((mag - dz) * 32767) / (32767 - dz);
  return static_cast<int16_t>(std::clamp(sign * rescaled, -32768, 32767));
}

uint8_t GamepadInputMapper::ApplyTriggerDeadzone(uint8_t raw, uint8_t threshold) {
  if (raw < threshold) {
    return 0;
  }
  return static_cast<uint8_t>(((static_cast<int>(raw) - threshold) * 255) / (255 - threshold));
}

uint16_t GamepadInputMapper::RemapButtons(uint16_t raw_buttons, bool nintendo_layout) {
  if (!nintendo_layout) {
    return raw_buttons;
  }
  uint16_t out = raw_buttons & static_cast<uint16_t>(~(xinput_btn::kA | xinput_btn::kB | xinput_btn::kX | xinput_btn::kY));
  if (raw_buttons & xinput_btn::kA)
    out |= xinput_btn::kB;
  if (raw_buttons & xinput_btn::kB)
    out |= xinput_btn::kA;
  if (raw_buttons & xinput_btn::kX)
    out |= xinput_btn::kY;
  if (raw_buttons & xinput_btn::kY)
    out |= xinput_btn::kX;
  return out;
}

} // namespace batbricks::win32
