#include "port/memory/handle_table.hpp"
#include "test_check.hpp"

#include <cstdint>
#include <cstdio>

using batbricks::memory::HandleTable;
namespace Tag = batbricks::memory::HandleTag;

int main() {
  HandleTable table;

  int dummy_window = 42;
  int dummy_file = 99;

  // Null pointer or zero tag must be rejected.
  BAT_CHECK(table.Register(nullptr, Tag::kWindow) == HandleTable::kInvalidHandle);
  BAT_CHECK(table.Register(&dummy_window, 0) == HandleTable::kInvalidHandle);

  // Register and look up a host pointer safely via 32-bit guest handle.
  const uint32_t h_win = table.Register(&dummy_window, Tag::kWindow);
  const uint32_t h_file = table.Register(&dummy_file, Tag::kFile);
  BAT_CHECK(h_win != HandleTable::kInvalidHandle);
  BAT_CHECK(h_file != HandleTable::kInvalidHandle);
  BAT_CHECK(h_win != h_file);
  BAT_CHECK(table.ActiveCount() == 2);

  // Type tag enforcement prevents cross-type handle confusion.
  BAT_CHECK(table.Get<int>(h_win, Tag::kWindow) == &dummy_window);
  BAT_CHECK(table.Get<int>(h_win, Tag::kFile) == nullptr);
  BAT_CHECK(table.Get<int>(h_file, Tag::kFile) == &dummy_file);

  // Release invalidates stale handles via generation bump even when slot is reused.
  BAT_CHECK(!table.Release(h_win, Tag::kFile));
  BAT_CHECK(table.Release(h_win, Tag::kWindow));
  BAT_CHECK(table.ActiveCount() == 1);
  BAT_CHECK(table.Get<int>(h_win, Tag::kWindow) == nullptr);

  int dummy_window2 = 77;
  const uint32_t h_win2 = table.Register(&dummy_window2, Tag::kWindow);
  BAT_CHECK(h_win2 != h_win); // Same slot index, bumped generation
  BAT_CHECK(table.Get<int>(h_win, Tag::kWindow) == nullptr);
  BAT_CHECK(table.Get<int>(h_win2, Tag::kWindow) == &dummy_window2);

  BAT_CHECK(table.Release(h_win2, Tag::kWindow));
  BAT_CHECK(table.Release(h_file, Tag::kFile));
  BAT_CHECK(table.ActiveCount() == 0);

  std::printf("PASS: test_handle_table (%zu-bit host)\n", sizeof(void *) * 8u);
  return 0;
}
