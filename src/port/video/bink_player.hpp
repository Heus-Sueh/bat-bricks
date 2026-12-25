#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace batbricks::video {

struct BinkVideoInfo {
  uint32_t width = 0;
  uint32_t height = 0;
  uint32_t frame_count = 0;
  double fps = 30.0;
};

/// Open-source Bink (.BIK) cutscene decoder replacing proprietary binkw32.dll (NuFmvStreamPCBink).
/// Backed by FFmpeg libavformat/libavcodec when BAT_BRICKS_WITH_FFMPEG is enabled.
class BinkPlayer {
public:
  BinkPlayer() = default;
  ~BinkPlayer();

  BinkPlayer(const BinkPlayer &) = delete;
  BinkPlayer &operator=(const BinkPlayer &) = delete;

  bool Open(const std::filesystem::path &bik_path);
  void Close();

  /// Decodes the next frame into an RGBA8888 buffer. Returns false on EOF or error.
  bool DecodeNextFrameRGBA(std::vector<uint8_t> &out_rgba);

  [[nodiscard]] bool IsOpen() const { return open_; }
  [[nodiscard]] const BinkVideoInfo &Info() const { return info_; }
  [[nodiscard]] const std::string &LastError() const { return last_error_; }

private:
  bool open_ = false;
  BinkVideoInfo info_{};
  std::string last_error_;
#ifdef BAT_BRICKS_WITH_FFMPEG
  void *fmt_ctx_ = nullptr;
  void *codec_ctx_ = nullptr;
  void *sws_ctx_ = nullptr;
#endif
  int video_stream_idx_ = -1;
};

} // namespace batbricks::video
