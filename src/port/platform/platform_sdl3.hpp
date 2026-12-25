#pragma once

#include "port/config/port_options.hpp"
#include "port/memory/handle_table.hpp"
#include "port/win32/win32_queue.hpp"

#include <cstdint>
#include <string_view>

namespace batbricks::platform {

struct PlatformInitConfig {
  std::string_view title = "bat-bricks (LEGO Batman)";
  int width = 1280;
  int height = 720;
  bool headless = false;
  bool enable_vulkan = true;
};

/// Host OS abstraction backed by SDL3 on Linux (Wayland/X11) and Android (SDLActivity).
/// All host pointers remain behind HandleTable; zero platform macros leak to callers.
class PlatformHost {
public:
  PlatformHost() = default;
  ~PlatformHost();

  PlatformHost(const PlatformHost &) = delete;
  PlatformHost &operator=(const PlatformHost &) = delete;

  bool Initialize(const PlatformInitConfig &cfg);
  void Shutdown();

  /// Polls host events and translates them into guest Win32 messages & XInput gamepad state.
  /// Returns false when the user or OS requests application termination.
  bool PumpEvents(win32::MessageQueue &queue, const config::PortOptions &options);

  [[nodiscard]] uint64_t MonotonicTicksNs() const;
  [[nodiscard]] uint32_t PrimaryWindowHandle() const { return primary_hwnd_; }
  [[nodiscard]] win32::GuestXInputState GamepadState(uint32_t index) const;
  [[nodiscard]] bool IsInitialized() const { return initialized_; }

  memory::HandleTable &Handles() { return handles_; }

private:
  bool initialized_ = false;
  bool headless_ = false;
  uint32_t primary_hwnd_ = memory::HandleTable::kInvalidHandle;
#ifdef BAT_BRICKS_WITH_SDL3
  void *sdl_window_ = nullptr;
#endif
  memory::HandleTable handles_;
  win32::GuestXInputState pads_[4]{};
};

} // namespace batbricks::platform
