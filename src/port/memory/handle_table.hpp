#pragma once

#include <cstdint>
#include <mutex>
#include <vector>

namespace batbricks::memory {

/// Generational 32-bit guest handle table preventing 64-bit host pointer truncation.
/// Lower 20 bits encode slot index (1..1,048,575); upper 12 bits encode generation (1..4095).
/// Guest handle 0 is permanently reserved as invalid/NULL.
class HandleTable {
public:
  static constexpr uint32_t kInvalidHandle = 0;

  HandleTable();

  /// Registers a non-null host pointer with an explicit type tag and returns a 32-bit guest handle.
  /// Returns kInvalidHandle if ptr is nullptr.
  uint32_t Register(void *ptr, uint16_t type_tag);

  /// Looks up a previously registered host pointer, validating slot bounds, generation, and type tag.
  /// Returns nullptr on invalid, stale, or mismatched-type handles.
  [[nodiscard]] void *GetRaw(uint32_t handle, uint16_t expected_type_tag) const;

  template <typename T>
  [[nodiscard]] T *Get(uint32_t handle, uint16_t expected_type_tag) const {
    return static_cast<T *>(GetRaw(handle, expected_type_tag));
  }

  /// Releases a handle, bumping its slot generation so stale lookups fail deterministically.
  /// Returns true if the handle was active and removed.
  bool Release(uint32_t handle, uint16_t expected_type_tag);

  [[nodiscard]] size_t ActiveCount() const;

private:
  struct Slot {
    void *ptr = nullptr;
    uint16_t generation = 1;
    uint16_t type_tag = 0;
    bool occupied = false;
  };

  static constexpr uint32_t kIndexBits = 20;
  static constexpr uint32_t kIndexMask = (1u << kIndexBits) - 1u;
  static constexpr uint32_t kGenMask = 0xFFFu;

  static uint32_t Pack(uint32_t index, uint16_t generation);
  static uint32_t UnpackIndex(uint32_t handle);
  static uint16_t UnpackGeneration(uint32_t handle);

  mutable std::mutex mutex_;
  std::vector<Slot> slots_;
  std::vector<uint32_t> free_list_;
  size_t active_count_ = 0;
};

namespace HandleTag {
constexpr uint16_t kWindow = 1;
constexpr uint16_t kFile = 2;
constexpr uint16_t kThread = 3;
constexpr uint16_t kEvent = 4;
constexpr uint16_t kMutex = 5;
constexpr uint16_t kAudioBuffer = 6;
constexpr uint16_t kD3DDevice = 7;
constexpr uint16_t kFindHandle = 8;
} // namespace HandleTag

} // namespace batbricks::memory
