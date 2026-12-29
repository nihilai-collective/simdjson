#ifndef SIMDJSON_SRC_ICELAKE_CPP
#define SIMDJSON_SRC_ICELAKE_CPP

#ifndef SIMDJSON_CONDITIONAL_INCLUDE
#include <base.h>
#endif // SIMDJSON_CONDITIONAL_INCLUDE

#include <simdjson/icelake.h>
#include <simdjson/icelake/implementation.h>

// defining SIMDJSON_GENERIC_JSON_STRUCTURAL_INDEXER_CUSTOM_BIT_INDEXER allows us to provide our own bit_indexer::write
#define SIMDJSON_GENERIC_JSON_STRUCTURAL_INDEXER_CUSTOM_BIT_INDEXER
#define SIMDJSON_GENERIC_STAGE1_CUSTOM_UTF8_CHECKER
#define SIMDJSON_GENERIC_STAGE1_CUSTOM_STEP_128

#include <simdjson/icelake/begin.h>
#include <generic/amalgamated.h>

/*
 * Adapted from ffutf by Peter Fors (MIT licensed):
 * https://github.com/vtlmks/ffutf
 */
namespace simdjson {
namespace icelake {
namespace {
namespace utf8_validation {

alignas(64) static constexpr uint8_t second_bounds[64] = {
    0xc0, 0xc0, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
    0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
    0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0xa0,
    0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
    0x80, 0x20, 0x80, 0x80, 0x90, 0x80, 0x80, 0x80, 0x10, 0xc0, 0xc0,
    0xc0, 0xc0, 0xc0, 0xc0, 0xc0, 0xc0, 0xc0, 0xc0, 0xc0};

alignas(64) static constexpr uint8_t incomplete_bounds[64] = {
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x70, 0x60, 0x40};

struct utf8_checker {
  __m512i error;
  __m512i prev_input_block;
  __m512i prev_incomplete;

  simdjson_inline utf8_checker()
      : error(_mm512_setzero_si512()),
        prev_input_block(_mm512_setzero_si512()),
        prev_incomplete(_mm512_setzero_si512()) {}

  simdjson_inline void check_ascii_input() {
    this->error = _mm512_or_si512(this->error, this->prev_incomplete);
  }

  simdjson_inline void check_next_input(const simd::simd8x64<uint8_t>& input) {
    if (simdjson_likely(_mm512_movepi8_mask(input.chunks[0]) == 0)) {
      this->check_ascii_input();
      return;
    }
    this->check_non_ascii_input(input);
  }

  // Same result as check_next_input() on each input, with a single test when both are ASCII.
  simdjson_inline void check_next_inputs(const simd::simd8x64<uint8_t>& first, const simd::simd8x64<uint8_t>& second) {
    if (simdjson_likely((_mm512_movepi8_mask(first.chunks[0]) | _mm512_movepi8_mask(second.chunks[0])) == 0)) {
      this->check_ascii_input();
      return;
    }
    this->check_next_input(first);
    this->check_next_input(second);
  }

  simdjson_inline void check_non_ascii_input(const simd::simd8x64<uint8_t>& input) {
    const __m512i bytes = input.chunks[0];
    const simd::simd8<uint8_t> in(bytes);
    const __m512i prev1 = in.prev<1>(this->prev_input_block);
    const __m512i prev2 = in.prev<2>(this->prev_input_block);
    const __m512i prev3 = in.prev<3>(this->prev_input_block);
    const __m512i lead = _mm512_subs_epu8(prev1, _mm512_set1_epi8(0x40));
    const __m512i expected = _mm512_ternarylogic_epi32(
        lead, _mm512_subs_epu8(prev2, _mm512_set1_epi8(0x60)),
        _mm512_subs_epu8(prev3, _mm512_set1_epi8(0x70)), 0xfe);
    const __m512i mismatch = _mm512_ternarylogic_epi32(
        bytes, _mm512_add_epi8(bytes, _mm512_set1_epi8(0x40)), expected, 0x6a);
    const __m512i delta = _mm512_sub_epi8(
        bytes, _mm512_permutexvar_epi8(
                   prev1, _mm512_load_si512(reinterpret_cast<const __m512i *>(second_bounds))));
    this->error = _mm512_or_si512(
        this->error, _mm512_ternarylogic_epi32(delta, lead, mismatch, 0xea));
    this->prev_incomplete = _mm512_subs_epu8(
        bytes, _mm512_load_si512(reinterpret_cast<const __m512i *>(incomplete_bounds)));
    this->prev_input_block = bytes;
  }

  simdjson_inline void check_eof() {
    this->error = _mm512_or_si512(this->error, this->prev_incomplete);
  }

  simdjson_warn_unused simdjson_inline error_code errors() {
    return _mm512_movepi8_mask(this->error) != 0 ? error_code::UTF8_ERROR : error_code::SUCCESS;
  }
};

} // namespace utf8_validation
} // unnamed namespace
} // namespace icelake
} // namespace simdjson

#include <generic/stage1/amalgamated.h>
#include <generic/stage2/amalgamated.h>

#undef SIMDJSON_GENERIC_JSON_STRUCTURAL_INDEXER_CUSTOM_BIT_INDEXER
#undef SIMDJSON_GENERIC_STAGE1_CUSTOM_UTF8_CHECKER
#undef SIMDJSON_GENERIC_STAGE1_CUSTOM_STEP_128

//
// Stage 1
//

namespace simdjson {
namespace icelake {

simdjson_warn_unused error_code implementation::create_dom_parser_implementation(
  size_t capacity,
  size_t max_depth,
  std::unique_ptr<internal::dom_parser_implementation>& dst
) const noexcept {
  dst.reset( new (std::nothrow) dom_parser_implementation() );
  if (!dst) { return MEMALLOC; }
  if (auto err = dst->set_capacity(capacity))
    return err;
  if (auto err = dst->set_max_depth(max_depth))
    return err;
  return SUCCESS;
}

namespace {

using namespace simd;

// Same result as ~in.lteq(0x1F). The rounded average (x + 0xDF + 1) / 2 has its high bit set exactly
// when x is at least 0x20. On Intel, a comparison into a mask only runs on port 5, while the average
// and reading the high bits run on port 0. Compilers turn a saturated addition, or an inverted
// result, back into a comparison.
simdjson_inline uint64_t not_control(const simd::simd8x64<uint8_t>& in) {
  return _mm512_movepi8_mask(_mm512_avg_epu8(in.chunks[0], _mm512_set1_epi8(char(0xDF))));
}

// This identifies structural characters (comma, colon, braces, brackets),
// and ASCII white-space ('\r','\n','\t',' ').
simdjson_inline json_character_block classify_any(const simd::simd8x64<uint8_t>& in) {
  // These lookups rely on the fact that anything < 127 will match the lower 4 bits, which is why
  // we can't use the generic lookup_16.
  const auto whitespace_table = simd8<uint8_t>::repeat_16(' ', 100, 100, 100, 17, 100, 113, 2, 100, '\t', '\n', 112, 100, '\r', 100, 100);

  // The 6 operators (:,[]{}) have these values:
  //
  // , 2C
  // : 3A
  // [ 5B
  // { 7B
  // ] 5D
  // } 7D
  //
  // If you use | 0x20 to turn [ and ] into { and }, the lower 4 bits of each character is unique.
  // We exploit this, using a simd 4-bit lookup to tell us which character match against, and then
  // match it (against | 0x20).
  //
  // To prevent recognizing other characters, everything else gets compared with 0, which cannot
  // match due to the | 0x20.
  //
  // NOTE: Due to the | 0x20, this ALSO treats <FF> and <SUB> (control characters 0C and 1A) like ,
  // and :. This gets caught in stage 2, which checks the actual character to ensure the right
  // operators are in the right places.
  const auto op_table = simd8<uint8_t>::repeat_16(
    0, 0, 0, 0,
    0, 0, 0, 0,
    0, 0, ':', '{', // : = 3A, [ = 5B, { = 7B
    ',', '}', 0, 0  // , = 2C, ] = 5D, } = 7D
  );

  // We compute whitespace and op separately. If later code only uses one or the
  // other, given the fact that all functions are aggressively inlined, we can
  // hope that useless computations will be omitted. This is namely case when
  // minifying (we only need whitespace).

  const uint64_t whitespace = in.eq({
    _mm512_shuffle_epi8(whitespace_table, in.chunks[0])
  });
  // Turn [ and ] into { and }
  const simd8x64<uint8_t> curlified{
    in.chunks[0] | 0x20
  };
  const uint64_t op = curlified.eq({
    _mm512_shuffle_epi8(op_table, in.chunks[0])
  });

  return { whitespace, op };
}

// Same result as classify_any() with one lookup and one comparison, which compete for port 5 on
// Intel processors, instead of two of each.
//
// The four white-space characters and the six operators differ in their low 6 bits. The table maps
// these bits to the character that has them, or to a value with other low bits: a byte is one of the
// ten characters if and only if it is equal to its table entry. The operators are above ' '.
//
// classify_any() also takes <FF> and <SUB> for operators. A block with a control character that is
// not white space goes there, so that invalid documents get the same structural indexes.
simdjson_inline json_character_block json_character_block::classify(const simd::simd8x64<uint8_t>& in) {
  const __m512i table = _mm512_set_epi8(
    char(190), char(191), 125, char(189), 123, 58, char(184), char(185),
    char(182), char(183), char(180), char(181), char(178), char(179), char(176), char(177),
    char(174), char(175), char(172), 44, char(170), char(171), char(168), char(169),
    char(166), char(167), char(164), char(165), char(162), char(163), char(160), 32,
    char(158), char(159), 93, char(157), 91, char(155), char(152), char(153),
    char(150), char(151), char(148), char(149), char(146), char(147), char(144), char(145),
    char(142), char(143), 13, char(141), char(138), 10, 9, char(137),
    char(134), char(135), char(132), char(133), char(130), char(131), char(128), char(129)
  );
  const uint64_t found = _mm512_cmpeq_epi8_mask(_mm512_permutexvar_epi8(in.chunks[0], table), in.chunks[0]);
  if (simdjson_unlikely(~(not_control(in) | found))) { return classify_any(in); }
  // The rounded average with 0xDE has its high bit set for the bytes above ' '.
  const uint64_t above_space = _mm512_movepi8_mask(_mm512_avg_epu8(in.chunks[0], _mm512_set1_epi8(char(0xDE))));
  return { found & ~above_space, found & above_space };
}

simdjson_inline bool is_ascii(const simd8x64<uint8_t>& input) {
  return input.reduce_or().is_ascii();
}

simdjson_inline bool is_ascii(const simd8x64<uint8_t>& a, const simd8x64<uint8_t>& b) {
  return (a.reduce_or() | b.reduce_or()).is_ascii();
}

simdjson_inline simd8<uint8_t> must_be_2_3_continuation(const simd8<uint8_t> prev2, const simd8<uint8_t> prev3) {
  simd8<uint8_t> is_third_byte  = prev2.saturating_sub(0xe0u-0x80); // Only 111_____ will be >= 0x80
  simd8<uint8_t> is_fourth_byte = prev3.saturating_sub(0xf0u-0x80); // Only 1111____ will be >= 0x80
  return is_third_byte | is_fourth_byte;
}

} // unnamed namespace
} // namespace icelake
} // namespace simdjson

/**
 * We provide a custom version of bit_indexer::write using
 * naked intrinsics.
 * TODO: make this code more elegant.
 */
// Under GCC 12, the intrinsic _mm512_extracti32x4_epi32 may generate 'maybe uninitialized'.
// as a workaround, we disable warnings within the following function.
SIMDJSON_PUSH_DISABLE_ALL_WARNINGS
namespace simdjson { namespace icelake { namespace { namespace stage1 {
// Writes start_index plus each byte of positions whose bit is set in bits. Returns the new tail.
simdjson_inline uint32_t *write_positions(uint32_t *dst, uint64_t bits, __m512i positions, __m512i start_index) {
    // In some instances, the next branch is expensive because it is mispredicted.
    // Unfortunately, in other cases,
    // it helps tremendously.
    if (bits == 0) { return dst; }

    const __m512i indexes = _mm512_maskz_compress_epi8(bits, positions);

    const auto count = count_ones(bits);
    __m512i t0 = _mm512_cvtepu8_epi32(_mm512_castsi512_si128(indexes));
    _mm512_storeu_si512(dst, _mm512_add_epi32(t0, start_index));

    if(count > 16) {
      const __m512i t1 = _mm512_cvtepu8_epi32(_mm512_extracti32x4_epi32(indexes, 1));
      _mm512_storeu_si512(dst + 16, _mm512_add_epi32(t1, start_index));
      if(count > 32) {
        const __m512i t2 = _mm512_cvtepu8_epi32(_mm512_extracti32x4_epi32(indexes, 2));
        _mm512_storeu_si512(dst + 32, _mm512_add_epi32(t2, start_index));
        if(count > 48) {
          const __m512i t3 = _mm512_cvtepu8_epi32(_mm512_extracti32x4_epi32(indexes, 3));
          _mm512_storeu_si512(dst + 48, _mm512_add_epi32(t3, start_index));
        }
      }
    }
    return dst + count;
}

simdjson_inline __m512i positions_0_to_63() {
  return _mm512_set_epi32(
    0x3f3e3d3c, 0x3b3a3938, 0x37363534, 0x33323130,
    0x2f2e2d2c, 0x2b2a2928, 0x27262524, 0x23222120,
    0x1f1e1d1c, 0x1b1a1918, 0x17161514, 0x13121110,
    0x0f0e0d0c, 0x0b0a0908, 0x07060504, 0x03020100
  );
}

simdjson_inline __m512i positions_64_to_127() {
  return _mm512_set_epi32(
    0x7f7e7d7c, 0x7b7a7978, 0x77767574, 0x73727170,
    0x6f6e6d6c, 0x6b6a6968, 0x67666564, 0x63626160,
    0x5f5e5d5c, 0x5b5a5958, 0x57565554, 0x53525150,
    0x4f4e4d4c, 0x4b4a4948, 0x47464544, 0x43424140
  );
}

simdjson_inline void bit_indexer::write(uint32_t idx, uint64_t bits) {
  this->tail = write_positions(this->tail, bits, positions_0_to_63(), _mm512_set1_epi32(idx));
}

// Same result as calling next() on both blocks. The two blocks share one UTF-8 test when they are
// ASCII, and one broadcast of the index: on Intel, port 5 is the bottleneck of this loop, and a
// broadcast from a general-purpose register runs there.
template<>
simdjson_inline void json_structural_indexer::step<128>(const uint8_t *block, buf_block_reader<128> &reader) noexcept {
  const simd::simd8x64<uint8_t> in_1(block);
  const simd::simd8x64<uint8_t> in_2(block+64);
  const json_block block_1 = scanner.next(in_1);
  const json_block block_2 = scanner.next(in_2);
#if SIMDJSON_UTF8VALIDATION
  checker.check_next_inputs(in_1, in_2);
#endif
  // The structurals of the last block of the previous step are still to be written.
  const uint64_t structurals_1 = block_1.structural_start();
  const __m512i start_index = _mm512_set1_epi32(uint32_t(reader.block_index()-64));
  uint32_t *dst = write_positions(indexer.tail, prev_structurals, positions_0_to_63(), start_index);
  indexer.tail = write_positions(dst, structurals_1, positions_64_to_127(), start_index);
  prev_structurals = block_2.structural_start();
  // Only control characters are bad inside a string: the other bytes, and all bytes outside, are fine.
  const uint64_t fine_1 = not_control(in_1) | ~block_1.non_quote_inside_string(~uint64_t(0));
  const uint64_t fine_2 = not_control(in_2) | ~block_2.non_quote_inside_string(~uint64_t(0));
  unescaped_chars_error |= ~(fine_1 & fine_2);
  reader.advance();
}
}}}}
SIMDJSON_POP_DISABLE_WARNINGS

//
// Stage 2
//

//
// Implementation-specific overrides
//
namespace simdjson {
namespace icelake {

simdjson_warn_unused error_code implementation::minify(const uint8_t *buf, size_t len, uint8_t *dst, size_t &dst_len) const noexcept {
  return icelake::stage1::json_minifier::minify<128>(buf, len, dst, dst_len);
}

simdjson_warn_unused error_code implementation::strip_comments(const uint8_t *src, uint8_t *dst, size_t len) const noexcept {
  return icelake::stage1::json_comment_stripper::strip(src, dst, len);
}

simdjson_warn_unused error_code dom_parser_implementation::stage1(const uint8_t *_buf, size_t _len, stage1_mode streaming) noexcept {
  this->buf = _buf;
  this->len = _len;
  return icelake::stage1::json_structural_indexer::index<128>(_buf, _len, *this, streaming);
}

simdjson_warn_unused bool implementation::validate_utf8(const char *buf, size_t len) const noexcept {
  return icelake::stage1::generic_validate_utf8(buf,len);
}

simdjson_warn_unused error_code dom_parser_implementation::stage2(dom::document &_doc) noexcept {
  return stage2::tape_builder::parse_document<false>(*this, _doc);
}

simdjson_warn_unused error_code dom_parser_implementation::stage2_next(dom::document &_doc) noexcept {
  return stage2::tape_builder::parse_next_document(*this, _doc);
}

internal::dom_parser_implementation::stage2_next_function_t dom_parser_implementation::stage2_next_function(bool bounded) const noexcept {
  return bounded ? stage2::tape_builder::parse_next_bounded_document : stage2::tape_builder::parse_next_document;
}

SIMDJSON_NO_SANITIZE_MEMORY
simdjson_warn_unused uint8_t *dom_parser_implementation::parse_string(const uint8_t *src, uint8_t *dst, bool replacement_char) const noexcept {
  return icelake::stringparsing::parse_string(src, dst, replacement_char);
}

simdjson_warn_unused uint8_t *dom_parser_implementation::parse_wobbly_string(const uint8_t *src, uint8_t *dst) const noexcept {
  return icelake::stringparsing::parse_wobbly_string(src, dst);
}

simdjson_warn_unused error_code dom_parser_implementation::parse(const uint8_t *_buf, size_t _len, dom::document &_doc) noexcept {
  auto error = stage1(_buf, _len, stage1_mode::regular);
  if (error) { return error; }
  return stage2(_doc);
}

} // namespace icelake
} // namespace simdjson

#include <simdjson/icelake/end.h>

#endif // SIMDJSON_SRC_ICELAKE_CPP
