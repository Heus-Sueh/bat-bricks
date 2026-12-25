#include "port/memory/handle_table.hpp"

#include <cstdio>

namespace batbricks::memory {

HandleTable::HandleTable() {
  // Slot 0 is permanently reserved so valid indices start at 1.
  slots_.emplace_back();
}

uint32_t HandleTable::Pack(uint32_t index, uint16_t generation) {
  return (static_cast<uint32_t>(generation & kGenMask) << kIndexBits) | (index & kIndexMask);
}

uint32_t HandleTable::UnpackIndex(uint32_t handle) { return handle & kIndexMask; }

uint16_t HandleTable::UnpackGeneration(uint32_t handle) {
  return static_cast<uint16_t>((handle >> kIndexBits) & kGenMask);
}

uint32_t HandleTable::Register(void *ptr, uint16_t type_tag) {
  if (ptr == nullptr || type_tag == 0) {
    return kInvalidHandle;
  }

  std::lock_guard<std::mutex> lock(mutex_);
  uint32_t index = 0;
  if (!free_list_.empty()) {
    index = free_list_.back();
    free_list_.pop_back();
  } else {
    if (slots_.size() >= static_cast<size_t>(kIndexMask)) {
      std::fprintf(stderr, "[bat-bricks][HandleTable] ERROR: slot table exhausted\n");
      return kInvalidHandle;
    }
    index = static_cast<uint32_t>(slots_.size());
    slots_.emplace_back();
  }

  Slot &slot = slots_[index];
  slot.ptr = ptr;
  slot.type_tag = type_tag;
  slot.occupied = true;
  ++active_count_;
  return Pack(index, slot.generation);
}

void *HandleTable::GetRaw(uint32_t handle, uint16_t expected_type_tag) const {
  if (handle == kInvalidHandle) {
    return nullptr;
  }

  std::lock_guard<std::mutex> lock(mutex_);
  const uint32_t index = UnpackIndex(handle);
  const uint16_t gen = UnpackGeneration(handle);
  if (index == 0 || index >= slots_.size()) {
    return nullptr;
  }

  const Slot &slot = slots_[index];
  if (!slot.occupied || slot.generation != gen || slot.type_tag != expected_type_tag) {
    return nullptr;
  }
  return slot.ptr;
}

bool HandleTable::Release(uint32_t handle, uint16_t expected_type_tag) {
  if (handle == kInvalidHandle) {
    return false;
  }

  std::lock_guard<std::mutex> lock(mutex_);
  const uint32_t index = UnpackIndex(handle);
  const uint16_t gen = UnpackGeneration(handle);
  if (index == 0 || index >= slots_.size()) {
    return false;
  }

  Slot &slot = slots_[index];
  if (!slot.occupied || slot.generation != gen || slot.type_tag != expected_type_tag) {
    return false;
  }

  slot.ptr = nullptr;
  slot.type_tag = 0;
  slot.occupied = false;
  slot.generation = static_cast<uint16_t>((slot.generation % kGenMask) + 1u);
  free_list_.push_back(index);
  --active_count_;
  return true;
}

size_t HandleTable::ActiveCount() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return active_count_;
}

} // namespace batbricks::memory
