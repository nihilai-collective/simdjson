#ifndef SIMDJSON_SRC_GENERIC_STAGE1_JSON_MINIFIER_H

#ifndef SIMDJSON_CONDITIONAL_INCLUDE
#define SIMDJSON_SRC_GENERIC_STAGE1_JSON_MINIFIER_H
#include <generic/stage1/base.h>
#include <generic/json_character_block.h>
#include <generic/stage1/json_escape_scanner.h>
#include <generic/stage1/buf_block_reader.h>
#endif // SIMDJSON_CONDITIONAL_INCLUDE

// This file contains the common code every implementation uses in stage1
// It is intended to be included multiple times and compiled multiple times
// We assume the file in which it is included already includes
// "simdjson/stage1.h" (this simplifies amalgation)

namespace simdjson {
namespace SIMDJSON_IMPLEMENTATION {
namespace {
namespace stage1 {

class json_minifier {
public:
  /**
   * STEP_SIZE is 64 or 256 bytes. With GATE_QUOTES, the blocks without quotes skip prefix_xor.
   */
  template<size_t STEP_SIZE, bool GATE_QUOTES = false>
  static error_code minify(const uint8_t *buf, size_t len, uint8_t *dst, size_t &dst_len) noexcept;

private:
  simdjson_inline json_minifier(uint8_t *_dst)
  : dst{_dst}
  {}
  template<bool GATE_QUOTES>
  simdjson_inline uint64_t whitespace(const simd::simd8x64<uint8_t>& in) noexcept;
  simdjson_inline void write(const simd::simd8x64<uint8_t>& in, uint64_t whitespace) noexcept;
  template<bool GATE_QUOTES>
  simdjson_inline void step_64(const uint8_t *block_buf) noexcept;
  template<bool GATE_QUOTES>
  simdjson_inline void step_256(const uint8_t *block_buf) noexcept;
  // GCC may otherwise keep a mask in a mask register, or split it, and move it back and forth.
  static simdjson_inline uint64_t in_general_register(uint64_t mask) noexcept;

  json_escape_scanner escape_scanner{};
  // Whether the last block ended outside a string (all 1's = true, all 0's = false).
  uint64_t prev_outside_string = ~0ULL;
  uint8_t *dst;
};

simdjson_inline uint64_t json_minifier::in_general_register(uint64_t mask) noexcept {
#if defined(__GNUC__) && !defined(__clang__) && (defined(__x86_64__))
  __asm__("" : "+r"(mask));
#endif
  return mask;
}

// The whitespace that is not in a string.
template<bool GATE_QUOTES>
simdjson_inline uint64_t json_minifier::whitespace(const simd::simd8x64<uint8_t>& in) noexcept {
  const uint64_t escaped = escape_scanner.next(in.eq('\\')).escaped;
  const uint64_t quote = in_general_register(in.eq('"')) & ~escaped;
  const uint64_t whitespace = in_general_register(json_character_block::classify(in).whitespace());
  SIMDJSON_IF_CONSTEXPR (GATE_QUOTES) {
    if (!quote) { return whitespace & prev_outside_string; }
  }
  const uint64_t outside_string = prefix_xor(quote) ^ prev_outside_string;
  prev_outside_string = uint64_t(static_cast<int64_t>(outside_string) >> 63);
  return whitespace & outside_string;
}

simdjson_inline void json_minifier::write(const simd::simd8x64<uint8_t>& in, uint64_t whitespace) noexcept {
  if (whitespace == 0) {
    in.store(dst);
    dst += 64;
  } else {
    dst += in.compress(whitespace, dst);
  }
}

template<bool GATE_QUOTES>
simdjson_inline void json_minifier::step_64(const uint8_t *block_buf) noexcept {
  const simd::simd8x64<uint8_t> in(block_buf);
  write(in, whitespace<GATE_QUOTES>(in));
}

template<bool GATE_QUOTES>
simdjson_inline void json_minifier::step_256(const uint8_t *block_buf) noexcept {
  const simd::simd8x64<uint8_t> in_1(block_buf);
  const simd::simd8x64<uint8_t> in_2(block_buf + 64);
  const simd::simd8x64<uint8_t> in_3(block_buf + 128);
  const simd::simd8x64<uint8_t> in_4(block_buf + 192);
  const uint64_t whitespace_1 = whitespace<GATE_QUOTES>(in_1);
  const uint64_t whitespace_2 = whitespace<GATE_QUOTES>(in_2);
  const uint64_t whitespace_3 = whitespace<GATE_QUOTES>(in_3);
  const uint64_t whitespace_4 = whitespace<GATE_QUOTES>(in_4);
  if ((whitespace_1 | whitespace_2 | whitespace_3 | whitespace_4) == 0) {
    in_1.store(dst);
    in_2.store(dst + 64);
    in_3.store(dst + 128);
    in_4.store(dst + 192);
    dst += 256;
  } else {
    write(in_1, whitespace_1);
    write(in_2, whitespace_2);
    write(in_3, whitespace_3);
    write(in_4, whitespace_4);
  }
}

template<size_t STEP_SIZE, bool GATE_QUOTES>
error_code json_minifier::minify(const uint8_t *buf, size_t len, uint8_t *dst, size_t &dst_len) noexcept {
  static_assert(STEP_SIZE == 64 || STEP_SIZE == 256, "the step must be 64 or 256 bytes");
  buf_block_reader<64> reader(buf, len);
  json_minifier minifier(dst);

  if (STEP_SIZE == 256) {
    while (len - reader.block_index() > 256) {
      minifier.step_256<GATE_QUOTES>(reader.full_block());
      for (size_t i = 0; i < 4; i++) { reader.advance(); }
    }
  }

  // Minify the first n-1 blocks
  while (reader.has_full_block()) {
    minifier.step_64<GATE_QUOTES>(reader.full_block());
    reader.advance();
  }

  // Minify the last (remainder) block, padded with spaces
  simdjson_indeterminate uint8_t block[64];
  size_t remaining_bytes = reader.get_remainder_unpadded(block);
  if (remaining_bytes > 0) {
    // We do not want to write directly to the output stream. Rather, we write
    // to a local buffer (for safety).
    simdjson_indeterminate uint8_t out_block[64];
    uint8_t * const guarded_dst{minifier.dst};
    minifier.dst = out_block;
    minifier.step_64<GATE_QUOTES>(block);
    size_t to_write = minifier.dst - out_block;
    // In some cases, we could be enticed to consider the padded spaces
    // as part of the string. This is fine as long as we do not write more
    // than we consumed.
    if(to_write > remaining_bytes) { to_write = remaining_bytes; }
    memcpy(guarded_dst, out_block, to_write);
    minifier.dst = guarded_dst + to_write;
  }
  if (~minifier.prev_outside_string) { dst_len = 0; return UNCLOSED_STRING; }
  dst_len = minifier.dst - dst;
  return SUCCESS;
}

} // namespace stage1
} // unnamed namespace
} // namespace SIMDJSON_IMPLEMENTATION
} // namespace simdjson

#endif // SIMDJSON_SRC_GENERIC_STAGE1_JSON_MINIFIER_H