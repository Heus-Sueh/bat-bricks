#include "port/memory/nu_arena.hpp"
#include "test_check.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>

using batbricks::memory::NuArena;
using batbricks::memory::NuPtr32;
using batbricks::memory::NuVariPtr32;

// Simulated NuCore serialized struct mimicking lb1's fixed 32-bit offsets.
struct SimulatedNuNode {
  uint32_t magic;                // 0x00
  NuPtr32<SimulatedNuNode> next; // 0x04
  NuVariPtr32 payload;           // 0x08
  float weight;                  // 0x0c
};

static_assert(sizeof(SimulatedNuNode) == 16);
static_assert(offsetof(SimulatedNuNode, next) == 4);
static_assert(offsetof(SimulatedNuNode, payload) == 8);
static_assert(offsetof(SimulatedNuNode, weight) == 12);

int main() {
  NuArena arena;
  BAT_CHECK(arena.Initialize(4u * 1024u * 1024u));
  BAT_CHECK(arena.IsInitialized());

  const uint32_t off_a = arena.AllocateOffset(sizeof(SimulatedNuNode), 16);
  const uint32_t off_b = arena.AllocateOffset(sizeof(SimulatedNuNode), 16);
  const uint32_t off_data = arena.AllocateOffset(sizeof(uint32_t) * 4, 16);
  BAT_CHECK(off_a != 0 && off_b != 0 && off_data != 0);
  BAT_CHECK(off_a % 16 == 0 && off_b % 16 == 0);

  auto *node_a = static_cast<SimulatedNuNode *>(arena.ToHost(off_a));
  auto *node_b = static_cast<SimulatedNuNode *>(arena.ToHost(off_b));
  auto *values = static_cast<uint32_t *>(arena.ToHost(off_data));
  BAT_CHECK(node_a != nullptr && node_b != nullptr && values != nullptr);

  values[0] = 0xBA7B41C5u;
  node_a->magic = 0x11112222u;
  node_a->next = NuPtr32<SimulatedNuNode>::FromHost(node_b, arena);
  node_a->payload.u32_ptr = NuPtr32<uint32_t>::FromHost(values, arena);
  node_a->weight = 1.5f;

  node_b->magic = 0x33334444u;
  node_b->next = NuPtr32<SimulatedNuNode>{};

  // Verify round-trip pointer resolution across 32-bit and 64-bit hosts.
  BAT_CHECK(node_a->next.Get(arena) == node_b);
  BAT_CHECK(node_a->next.Get(arena)->magic == 0x33334444u);
  BAT_CHECK(node_a->payload.u32_ptr.Get(arena)[0] == 0xBA7B41C5u);
  BAT_CHECK(node_b->next.IsNull());

  // Out-of-arena stack pointer must safely return offset 0.
  int stack_var = 5;
  BAT_CHECK(arena.ToOffset(&stack_var) == 0);

  arena.Shutdown();
  BAT_CHECK(!arena.IsInitialized());

  std::printf("PASS: test_nu_arena (%zu-bit host, NuPtr32=%zu bytes)\n", sizeof(void *) * 8u,
              sizeof(NuPtr32<void>));
  return 0;
}
