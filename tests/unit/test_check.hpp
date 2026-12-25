#pragma once

#include <cstdio>
#include <cstdlib>

#define BAT_CHECK(expr)                                                                                                \
  do {                                                                                                                 \
    if (!(expr)) {                                                                                                     \
      std::fprintf(stderr, "FAIL: %s:%d: check failed: %s\n", __FILE__, __LINE__, #expr);                              \
      std::abort();                                                                                                    \
    }                                                                                                                  \
  } while (0)
