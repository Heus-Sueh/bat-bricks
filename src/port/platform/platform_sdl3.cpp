#include "port/platform/platform_sdl3.hpp"
#include "port/platform/gamepad_sdl3.hpp"

#include <chrono>
#include <cstdio>

#ifdef BAT_BRICKS_WITH_SDL3
#include <SDL3/SDL.h>
#endif

namespace batbricks::platform {

PlatformHost::~PlatformHost() { Shutdown(); }

bool PlatformHost::Initialize(const PlatformInitConfig &cfg) {
  if (initialized_) {
    return true;
  }
  headless_ = cfg.headless;

#ifdef BAT_BRICKS_WITH_SDL3
  if (!headless_) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD | SDL_INIT_SENSOR)) {
      std::fprintf(stderr, "[bat-bricks][SDL3] SDL_Init failed: %s\n", SDL_GetError());
      return false;
    }
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE;
    if (cfg.enable_vulkan) {
      flags |= SDL_WINDOW_VULKAN;
    }
    SDL_Window *win = SDL_CreateWindow(std::string(cfg.title).c_str(), cfg.width, cfg.height, flags);
    if (win == nullptr) {
      std::fprintf(stderr, "[bat-bricks][SDL3] SDL_CreateWindow failed: %s\n", SDL_GetError());
      SDL_Quit();
      return false;
    }
    sdl_window_ = win;
    primary_hwnd_ = handles_.Register(sdl_window_, memory::HandleTag::kWindow);
  }
#else
  (void)cfg;
#endif

  initialized_ = true;
  return true;
}

void PlatformHost::Shutdown() {
  if (!initialized_) {
    return;
  }
#ifdef BAT_BRICKS_WITH_SDL3
  if (primary_hwnd_ != memory::HandleTable::kInvalidHandle) {
    handles_.Release(primary_hwnd_, memory::HandleTag::kWindow);
    primary_hwnd_ = memory::HandleTable::kInvalidHandle;
  }
  SharedGamepads().Shutdown();
  if (sdl_window_ != nullptr) {
    SDL_DestroyWindow(static_cast<SDL_Window *>(sdl_window_));
    sdl_window_ = nullptr;
  }
  if (!headless_) {
    SDL_Quit();
  }
#endif
  initialized_ = false;
}

bool PlatformHost::PumpEvents(win32::MessageQueue &queue, const config::PortOptions &options) {
  (void)options;
#ifdef BAT_BRICKS_WITH_SDL3
  if (headless_) {
    return true;
  }
  SDL_Event ev{};
  while (SDL_PollEvent(&ev)) {
    const uint32_t ts_ms = static_cast<uint32_t>(MonotonicTicksNs() / 1000000ull);
    switch (ev.type) {
    case SDL_EVENT_QUIT:
      queue.Post(win32::GuestMsg{primary_hwnd_, win32::wm::kQuit, 0, 0, ts_ms, {}});
      return false;
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
      queue.Post(win32::GuestMsg{primary_hwnd_, win32::wm::kClose, 0, 0, ts_ms, {}});
      return false;
    case SDL_EVENT_KEY_DOWN:
      queue.Post(win32::GuestMsg{primary_hwnd_, win32::wm::kKeyDown, static_cast<uint32_t>(ev.key.key), 0, ts_ms, {}});
      break;
    case SDL_EVENT_KEY_UP:
      queue.Post(win32::GuestMsg{primary_hwnd_, win32::wm::kKeyUp, static_cast<uint32_t>(ev.key.key), 0, ts_ms, {}});
      break;
    case SDL_EVENT_MOUSE_MOTION: {
      const int32_t x = static_cast<int32_t>(ev.motion.x);
      const int32_t y = static_cast<int32_t>(ev.motion.y);
      const int32_t lparam = (y << 16) | (x & 0xFFFF);
      queue.Post(win32::GuestMsg{primary_hwnd_, win32::wm::kMouseMove, 0, lparam, ts_ms, {x, y}});
      break;
    }
    default:
      break;
    }
  }
  SharedGamepads().Pump();
  for (uint32_t i = 0; i < 4u; ++i) {
    GamepadSnapshot snapshot{};
    pads_[i] = SharedGamepads().GetState(i, snapshot) ? win32::GuestXInputState{1u, snapshot.xinput}
                                                      : win32::GuestXInputState{};
  }
#else
  (void)queue;
#endif
  return true;
}

uint64_t PlatformHost::MonotonicTicksNs() const {
#ifdef BAT_BRICKS_WITH_SDL3
  if (!headless_) {
    return SDL_GetTicksNS();
  }
#endif
  using clock = std::chrono::steady_clock;
  return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(clock::now().time_since_epoch()).count());
}

win32::GuestXInputState PlatformHost::GamepadState(uint32_t index) const {
  if (index >= 4) {
    return {};
  }
#ifdef BAT_BRICKS_WITH_SDL3
  GamepadSnapshot snapshot{};
  if (SharedGamepads().GetState(index, snapshot)) return win32::GuestXInputState{1u, snapshot.xinput};
#endif
  return pads_[index];
}

} // namespace batbricks::platform
