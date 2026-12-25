#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string_view>

namespace batbricks::graphics {

/// Graphics backend capability flags for M3 (dxvk-native D3D9 -> Vulkan 1.1 + vkd3d-shader).
struct GraphicsBackendInfo {
  std::string_view api_name = "D3D9-over-Vulkan (dxvk-native)";
  std::string_view shader_compiler = "vkd3d-shader (HLSL SM1-3)";
  bool dxvk_native_linked = false;
  bool vkd3d_shader_linked = false;
};

/// Writes an RGB24 binary PPM (P6) framebuffer dump for Recipe 4 (`tools/oracle/pixel_gate.py`).
inline bool WritePpmP6(const std::filesystem::path &path, uint32_t width, uint32_t height, const uint8_t *rgb24) {
  if (width == 0 || height == 0 || rgb24 == nullptr) {
    return false;
  }
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out.is_open()) {
    return false;
  }
  out << "P6\n" << width << " " << height << "\n255\n";
  const size_t bytes = static_cast<size_t>(width) * static_cast<size_t>(height) * 3u;
  out.write(reinterpret_cast<const char *>(rgb24), static_cast<std::streamsize>(bytes));
  return out.good();
}

} // namespace batbricks::graphics
