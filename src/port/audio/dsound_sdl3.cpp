#include "port/audio/dsound_sdl3.hpp"

#include <algorithm>
#include <cmath>

namespace batbricks::audio {

DirectSoundBufferShim::DirectSoundBufferShim(uint32_t sample_rate, uint16_t channels, uint16_t bits_per_sample,
                                             size_t buffer_bytes)
    : sample_rate_(sample_rate), channels_(channels), bits_per_sample_(bits_per_sample),
      ring_(std::max<size_t>(buffer_bytes, 64u), 0) {}

bool DirectSoundBufferShim::Lock(size_t offset, size_t bytes, uint8_t **ptr1, size_t *bytes1, uint8_t **ptr2,
                                 size_t *bytes2) {
  if (locked_ || bytes == 0 || bytes > ring_.size() || ptr1 == nullptr || bytes1 == nullptr) {
    return false;
  }
  const size_t start = offset % ring_.size();
  const size_t first = std::min(bytes, ring_.size() - start);
  const size_t second = bytes - first;

  *ptr1 = ring_.data() + start;
  *bytes1 = first;
  if (ptr2 != nullptr && bytes2 != nullptr) {
    *ptr2 = second > 0 ? ring_.data() : nullptr;
    *bytes2 = second;
  }
  locked_ = true;
  return true;
}

bool DirectSoundBufferShim::Unlock(const uint8_t *ptr1, size_t bytes1, const uint8_t *ptr2, size_t bytes2) {
  (void)ptr1;
  (void)bytes1;
  (void)ptr2;
  (void)bytes2;
  if (!locked_) {
    return false;
  }
  locked_ = false;
  return true;
}

void DirectSoundBufferShim::SetVolumeDb(int32_t hundredths_db) {
  // DirectSound attenuation range: -10000 (-100 dB, silent) to 0 (0 dB, full volume).
  const int32_t clamped = std::clamp(hundredths_db, -10000, 0);
  if (clamped <= -10000) {
    linear_gain_ = 0.0f;
    return;
  }
  linear_gain_ = std::pow(10.0f, static_cast<float>(clamped) / 2000.0f);
}

void DirectSoundBufferShim::Play(bool looping) {
  playing_ = true;
  looping_ = looping;
}

void DirectSoundBufferShim::Stop() { playing_ = false; }

} // namespace batbricks::audio
