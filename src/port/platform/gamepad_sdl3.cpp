#include "port/platform/gamepad_sdl3.hpp"

#include <algorithm>
#include <cstdio>

#ifdef BAT_BRICKS_WITH_SDL3
#include <SDL3/SDL.h>
#endif

namespace batbricks::platform {

SdlGamepadRegistry::~SdlGamepadRegistry() {
  Shutdown();
}

void SdlGamepadRegistry::Shutdown() {
#ifdef BAT_BRICKS_WITH_SDL3
  std::lock_guard<std::mutex> lock(mutex_);
  for (void *&handle : handles_) {
    if (handle != nullptr) {
      SDL_CloseGamepad(static_cast<SDL_Gamepad *>(handle));
      handle = nullptr;
    }
  }
  if (owns_subsystem_) SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
  initialized_ = false;
  owns_subsystem_ = false;
  last_reported_count_ = -1;
#endif
}

bool SdlGamepadRegistry::Initialize() {
#ifdef BAT_BRICKS_WITH_SDL3
  std::lock_guard<std::mutex> lock(mutex_);
  if (initialized_) return true;
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  if ((SDL_WasInit(SDL_INIT_GAMEPAD) & SDL_INIT_GAMEPAD) == 0) {
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
      std::fprintf(stderr, "[bat-bricks:input] SDL3 gamepad init failed: %s\n", SDL_GetError());
      return false;
    }
    owns_subsystem_ = true;
  }
  initialized_ = true;
  return RefreshLocked();
#else
  return false;
#endif
}

bool SdlGamepadRegistry::RefreshLocked() {
#ifdef BAT_BRICKS_WITH_SDL3
  if (!initialized_) return false;
  SDL_Event ev;
  while (SDL_PollEvent(&ev)) {}
  int count = 0;
  SDL_JoystickID *ids = SDL_GetGamepads(&count);
  if (count < 0) count = 0;
  bool changed = false;
  for (int i = 0; i < 4; ++i) {
    const SDL_JoystickID desired = ids != nullptr && i < count ? ids[i] : 0;
    auto *current = static_cast<SDL_Gamepad *>(handles_[i]);
    if (current != nullptr && (!SDL_GamepadConnected(current) || instance_ids_[i] != desired)) {
      SDL_CloseGamepad(current);
      handles_[i] = nullptr;
      instance_ids_[i] = 0;
      current = nullptr;
      changed = true;
    }
    if (current == nullptr && desired != 0) {
      current = SDL_OpenGamepad(desired);
      handles_[i] = current;
      instance_ids_[i] = current != nullptr ? desired : 0;
      if (current != nullptr) {
        changed = true;
        const char *gp_name = SDL_GetGamepadName(current);
        std::fprintf(stderr, "[bat-bricks:input] Gamepad #%d connected: '%s'\n", i, gp_name ? gp_name : "SDL3 Gamepad");
      }
    }
  }
  if (changed) {
    device_generation_.fetch_add(1, std::memory_order_relaxed);
  }
  int connected = 0;
  for (const void *handle : handles_) connected += handle != nullptr ? 1 : 0;
  if (connected != last_reported_count_) {
    int joystick_count = 0;
    SDL_JoystickID *joysticks = SDL_GetJoysticks(&joystick_count);
    if (joysticks != nullptr) SDL_free(joysticks);
    std::fprintf(stderr, "[bat-bricks:input] SDL3 gamepads=%d joysticks=%d\n", connected, joystick_count);
    last_reported_count_ = connected;
  }
  if (ids != nullptr) SDL_free(ids);
  return true;
#else
  return false;
#endif
}

void SdlGamepadRegistry::Pump() {
#ifdef BAT_BRICKS_WITH_SDL3
  std::lock_guard<std::mutex> lock(mutex_);
  if (!initialized_) {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if ((SDL_WasInit(SDL_INIT_GAMEPAD) & SDL_INIT_GAMEPAD) == 0) {
      if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        std::fprintf(stderr, "[bat-bricks:input] SDL3 gamepad init failed: %s\n", SDL_GetError());
        return;
      }
      owns_subsystem_ = true;
    }
    initialized_ = true;
  }
  SDL_PumpEvents();
  RefreshLocked();
#endif
}

uint32_t SdlGamepadRegistry::ConnectedCount() {
#ifdef BAT_BRICKS_WITH_SDL3
  std::lock_guard<std::mutex> lock(mutex_);
  if (!initialized_) {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if ((SDL_WasInit(SDL_INIT_GAMEPAD) & SDL_INIT_GAMEPAD) == 0) {
      if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        std::fprintf(stderr, "[bat-bricks:input] SDL3 gamepad init failed: %s\n", SDL_GetError());
        return 0;
      }
      owns_subsystem_ = true;
    }
    initialized_ = true;
  }
  SDL_PumpEvents();
  RefreshLocked();
  uint32_t count = 0;
  for (const void *handle : handles_) count += handle != nullptr ? 1u : 0u;
  return count;
#else
  return 0;
#endif
}

bool SdlGamepadRegistry::GetState(uint32_t index, GamepadSnapshot &out) {
#ifdef BAT_BRICKS_WITH_SDL3
  if (index >= 4u) return false;
  std::lock_guard<std::mutex> lock(mutex_);
  if (!initialized_) {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if ((SDL_WasInit(SDL_INIT_GAMEPAD) & SDL_INIT_GAMEPAD) == 0) {
      if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        std::fprintf(stderr, "[bat-bricks:input] SDL3 gamepad init failed: %s\n", SDL_GetError());
        return false;
      }
      owns_subsystem_ = true;
    }
    initialized_ = true;
  }
  SDL_PumpEvents();
  if (!RefreshLocked()) return false;
  auto *gamepad = static_cast<SDL_Gamepad *>(handles_[index]);
  if (gamepad == nullptr) return false;

  const auto axis = [gamepad](SDL_GamepadAxis value) { return static_cast<int32_t>(SDL_GetGamepadAxis(gamepad, value)); };
  const auto invert_i16 = [](int32_t v) -> int16_t {
    return static_cast<int16_t>(std::clamp(-v, -32767, 32767));
  };
  const auto button = [gamepad](SDL_GamepadButton value) { return SDL_GetGamepadButton(gamepad, value); };
  out = {};
  out.pov.fill(0xFFFFFFFFu);
  out.name = SDL_GetGamepadName(gamepad) != nullptr ? SDL_GetGamepadName(gamepad) : "SDL3 Gamepad";
  out.axis_count = 5;
  out.button_count = 10;
  out.pov_count = 1;
  out.xinput.thumb_lx = static_cast<int16_t>(axis(SDL_GAMEPAD_AXIS_LEFTX));
  out.xinput.thumb_ly = invert_i16(axis(SDL_GAMEPAD_AXIS_LEFTY));
  out.xinput.thumb_rx = static_cast<int16_t>(axis(SDL_GAMEPAD_AXIS_RIGHTX));
  out.xinput.thumb_ry = invert_i16(axis(SDL_GAMEPAD_AXIS_RIGHTY));
  const auto trigger = [](int32_t value) {
    return static_cast<uint8_t>(std::clamp(value, 0, 32767) * 255 / 32767);
  };
  out.xinput.left_trigger = trigger(axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER));
  out.xinput.right_trigger = trigger(axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER));

  const SDL_GamepadButton sdl_buttons[] = {
      SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST,
      SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
      SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_LEFT_STICK,
      SDL_GAMEPAD_BUTTON_RIGHT_STICK, SDL_GAMEPAD_BUTTON_GUIDE, SDL_GAMEPAD_BUTTON_DPAD_UP,
      SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_GAMEPAD_BUTTON_DPAD_LEFT,
      SDL_GAMEPAD_BUTTON_MISC1, SDL_GAMEPAD_BUTTON_MISC2};
  for (uint32_t i = 0; i < std::size(sdl_buttons); ++i) {
    out.buttons[i] = button(sdl_buttons[i]) ? 0x80u : 0u;
  }
  if (button(SDL_GAMEPAD_BUTTON_SOUTH)) out.xinput.buttons |= 0x1000u;
  if (button(SDL_GAMEPAD_BUTTON_EAST)) out.xinput.buttons |= 0x2000u;
  if (button(SDL_GAMEPAD_BUTTON_WEST)) out.xinput.buttons |= 0x4000u;
  if (button(SDL_GAMEPAD_BUTTON_NORTH)) out.xinput.buttons |= 0x8000u;
  if (button(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) out.xinput.buttons |= 0x0100u;
  if (button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) out.xinput.buttons |= 0x0200u;
  if (button(SDL_GAMEPAD_BUTTON_BACK)) out.xinput.buttons |= 0x0020u;
  if (button(SDL_GAMEPAD_BUTTON_START)) out.xinput.buttons |= 0x0010u;
  if (button(SDL_GAMEPAD_BUTTON_LEFT_STICK)) out.xinput.buttons |= 0x0040u;
  if (button(SDL_GAMEPAD_BUTTON_RIGHT_STICK)) out.xinput.buttons |= 0x0080u;

  const bool up = button(SDL_GAMEPAD_BUTTON_DPAD_UP);
  const bool right = button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
  const bool down = button(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
  const bool left = button(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
  if (up) out.xinput.buttons |= 0x0001u;
  if (down) out.xinput.buttons |= 0x0002u;
  if (left) out.xinput.buttons |= 0x0004u;
  if (right) out.xinput.buttons |= 0x0008u;
  if (up || right || down || left) {
    out.pov[0] = up ? (right ? 4500u : (left ? 31500u : 0u))
                    : (down ? (right ? 13500u : (left ? 22500u : 18000u)) : (right ? 9000u : 27000u));
  }
  // DirectInput fallback layout matching Xbox 360 Controller:
  // lX=LX, lY=-LY, lZ=(LT-RT)*128 (0 at rest), lRx=RX, lRy=-RY, lRz=0.
  out.axes[0] = axis(SDL_GAMEPAD_AXIS_LEFTX);
  out.axes[1] = static_cast<int32_t>(invert_i16(axis(SDL_GAMEPAD_AXIS_LEFTY)));
  out.axes[2] = (static_cast<int32_t>(out.xinput.left_trigger) - static_cast<int32_t>(out.xinput.right_trigger)) * 128;
  out.axes[3] = axis(SDL_GAMEPAD_AXIS_RIGHTX);
  out.axes[4] = static_cast<int32_t>(invert_i16(axis(SDL_GAMEPAD_AXIS_RIGHTY)));
  out.axes[5] = 0;
  return true;
#else
  (void)index;
  (void)out;
  return false;
#endif
}

bool SdlGamepadRegistry::Rumble(uint32_t index, uint16_t left, uint16_t right, uint32_t duration_ms) {
#ifdef BAT_BRICKS_WITH_SDL3
  if (index >= 4u) return false;
  std::lock_guard<std::mutex> lock(mutex_);
  if (!initialized_ || !RefreshLocked() || handles_[index] == nullptr) return false;
  return SDL_RumbleGamepad(static_cast<SDL_Gamepad *>(handles_[index]), left, right, duration_ms);
#else
  (void)index;
  (void)left;
  (void)right;
  (void)duration_ms;
  return false;
#endif
}

SdlGamepadRegistry &SharedGamepads() {
  static SdlGamepadRegistry registry;
  return registry;
}

} // namespace batbricks::platform
