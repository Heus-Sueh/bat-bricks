#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace batbricks::audio {

/// Circular PCM secondary buffer emulating DirectSound 8 Lock/Unlock semantics,
/// backed by SDL3 SDL_AudioStream when host audio is enabled.
class DirectSoundBufferShim {
public:
  DirectSoundBufferShim(uint32_t sample_rate, uint16_t channels, uint16_t bits_per_sample, size_t buffer_bytes);

  bool Lock(size_t offset, size_t bytes, uint8_t **ptr1, size_t *bytes1, uint8_t **ptr2, size_t *bytes2);
  bool Unlock(const uint8_t *ptr1, size_t bytes1, const uint8_t *ptr2, size_t bytes2);

  void SetVolumeDb(int32_t hundredths_db);
  void Play(bool looping);
  void Stop();

  [[nodiscard]] uint32_t SampleRate() const { return sample_rate_; }
  [[nodiscard]] uint16_t Channels() const { return channels_; }
  [[nodiscard]] uint16_t BitsPerSample() const { return bits_per_sample_; }
  [[nodiscard]] float LinearGain() const { return linear_gain_; }
  [[nodiscard]] bool IsPlaying() const { return playing_; }
  [[nodiscard]] bool IsLooping() const { return looping_; }
  [[nodiscard]] size_t BufferBytes() const { return ring_.size(); }
  [[nodiscard]] const std::vector<uint8_t> &RawBuffer() const { return ring_; }

private:
  uint32_t sample_rate_ = 44100;
  uint16_t channels_ = 2;
  uint16_t bits_per_sample_ = 16;
  std::vector<uint8_t> ring_;
  float linear_gain_ = 1.0f;
  bool playing_ = false;
  bool looping_ = false;
  bool locked_ = false;
};

} // namespace batbricks::audio
