#pragma once

#include <filesystem>
#include <string>

namespace batbricks::config {

/// Opt-in M5 modernizations gated behind A/B switches.
/// Default values MUST preserve strict 1:1 original parity (`IsStrictParityMode() == true`).
struct PortOptions {
  float resolution_scale = 1.0f;      // Clamped to [0.25f, 2.0f]; 1.0f == native 1x
  bool widescreen_hor_plus = false;   // OFF == original projection matrix
  bool touch_controls = false;        // Optional on-screen overlay on Android
  bool gyro_aiming = false;           // Optional Android gyroscope aim for Batarang
  bool nintendo_button_layout = false; // Swap A/B and X/Y on physical gamepads
  bool fps_counter = false;           // Overlay FPS counter
  bool skip_cutscenes = false;        // Auto-skip Bink movies after load

  [[nodiscard]] bool IsStrictParityMode() const {
    return resolution_scale == 1.0f && !widescreen_hor_plus && !gyro_aiming && !skip_cutscenes;
  }

  void ClampAndValidate();

  static PortOptions LoadFromFile(const std::filesystem::path &path);
  bool SaveToFile(const std::filesystem::path &path) const;
};

} // namespace batbricks::config
