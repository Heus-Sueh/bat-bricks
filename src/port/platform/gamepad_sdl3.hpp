#pragma once

#include "port/win32/win32_types.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

namespace batbricks::platform {

struct GamepadSnapshot {
  win32::GuestXInputGamepad xinput{};
  std::array<int32_t, 8> axes{};
  std::array<uint8_t, 128> buttons{};
  std::array<uint32_t, 4> pov{0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu};
  uint32_t axis_count = 0;
  uint32_t button_count = 0;
  uint32_t pov_count = 0;
  std::string name;
};

/// Shared SDL3 gamepad registry used by the guest DirectInput and XInput shims.
class SdlGamepadRegistry {
public:
  SdlGamepadRegistry() = default;
  ~SdlGamepadRegistry();
  SdlGamepadRegistry(const SdlGamepadRegistry &) = delete;
  SdlGamepadRegistry &operator=(const SdlGamepadRegistry &) = delete;

  bool Initialize();
  void Shutdown();
  void Pump();
  [[nodiscard]] uint32_t ConnectedCount();
  [[nodiscard]] uint32_t DeviceChangeGeneration() const {
    return device_generation_.load(std::memory_order_relaxed);
  }
  [[nodiscard]] bool GetState(uint32_t index, GamepadSnapshot &out);
  [[nodiscard]] bool Rumble(uint32_t index, uint16_t left, uint16_t right, uint32_t duration_ms);

private:
  bool RefreshLocked();
  mutable std::mutex mutex_;
  void *handles_[4]{};
  uint32_t instance_ids_[4]{};
  bool initialized_ = false;
  bool owns_subsystem_ = false;
  int last_reported_count_ = -1;
  std::atomic<uint32_t> device_generation_{0};
};

SdlGamepadRegistry &SharedGamepads();

} // namespace batbricks::platform
