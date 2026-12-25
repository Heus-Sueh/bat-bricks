#include "port/config/port_options.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace batbricks::config {

void PortOptions::ClampAndValidate() {
  resolution_scale = std::clamp(resolution_scale, 0.25f, 2.0f);
}

PortOptions PortOptions::LoadFromFile(const std::filesystem::path &path) {
  PortOptions opts;
  std::ifstream in(path);
  if (!in.is_open()) {
    return opts;
  }

  std::string line;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#' || line[0] == ';') {
      continue;
    }
    const auto eq = line.find('=');
    if (eq == std::string::npos) {
      continue;
    }
    const std::string key = line.substr(0, eq);
    const std::string val = line.substr(eq + 1);
    const bool bval = (val == "1" || val == "true" || val == "yes");

    if (key == "resolution_scale") {
      try {
        opts.resolution_scale = std::stof(val);
      } catch (...) {
        opts.resolution_scale = 1.0f;
      }
    } else if (key == "widescreen_hor_plus") {
      opts.widescreen_hor_plus = bval;
    } else if (key == "touch_controls") {
      opts.touch_controls = bval;
    } else if (key == "gyro_aiming") {
      opts.gyro_aiming = bval;
    } else if (key == "nintendo_button_layout") {
      opts.nintendo_button_layout = bval;
    } else if (key == "fps_counter") {
      opts.fps_counter = bval;
    } else if (key == "skip_cutscenes") {
      opts.skip_cutscenes = bval;
    }
  }

  opts.ClampAndValidate();
  return opts;
}

bool PortOptions::SaveToFile(const std::filesystem::path &path) const {
  PortOptions copy = *this;
  copy.ClampAndValidate();

  std::ofstream out(path, std::ios::trunc);
  if (!out.is_open()) {
    return false;
  }
  out << "# bat-bricks opt-in port options (all defaults preserve 1:1 original parity)\n";
  out << "resolution_scale=" << copy.resolution_scale << "\n";
  out << "widescreen_hor_plus=" << (copy.widescreen_hor_plus ? 1 : 0) << "\n";
  out << "touch_controls=" << (copy.touch_controls ? 1 : 0) << "\n";
  out << "gyro_aiming=" << (copy.gyro_aiming ? 1 : 0) << "\n";
  out << "nintendo_button_layout=" << (copy.nintendo_button_layout ? 1 : 0) << "\n";
  out << "fps_counter=" << (copy.fps_counter ? 1 : 0) << "\n";
  out << "skip_cutscenes=" << (copy.skip_cutscenes ? 1 : 0) << "\n";
  return out.good();
}

} // namespace batbricks::config
