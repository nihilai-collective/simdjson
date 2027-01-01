#ifndef SIMDJSON_INTERNAL_SIMDPRUNE_TABLES_H
#define SIMDJSON_INTERNAL_SIMDPRUNE_TABLES_H

#include "simdjson/base.h"

#include <cstdint>

namespace simdjson { // table modified and copied from
namespace internal { // http://graphics.stanford.edu/~seander/bithacks.html#CountBitsSetTable

extern SIMDJSON_DLLIMPORTEXPORT const unsigned char BitsSetTable256mul2[256];

extern SIMDJSON_DLLIMPORTEXPORT const uint8_t pshufb_combine_table[272];

// 256 * 8 bytes = 2kB, easily fits in cache.
extern SIMDJSON_DLLIMPORTEXPORT const uint64_t thintable_epi8[256];

// The tables that compress 16 bytes, given a mask of the bytes to keep. They
// share one struct so that a single base register reaches all of them.
struct alignas(64) compress_tables {
  // merge[low mask]: closes the gap between the two compressed halves.
  uint8_t merge[256][16];
  // high[high mask]: compresses bytes 8 to 15.
  uint64_t high[256];
  // low[low mask]: compresses bytes 0 to 7.
  uint64_t low[256];
};

extern SIMDJSON_DLLIMPORTEXPORT const compress_tables compress_epi8;

} // namespace internal
} // namespace simdjson

#endif // SIMDJSON_INTERNAL_SIMDPRUNE_TABLES_H
