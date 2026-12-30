#ifndef __JSONIFIER_STAGE1_H
#define __JSONIFIER_STAGE1_H

#include <cstddef>
#include <cstdint>
#include <memory>

// Jsonifier is compiled in its own translation unit: it needs C++23 and flags
// for the host processor, which must not reach the simdjson side.
class jsonifier_stage1 {
public:
  jsonifier_stage1();
  ~jsonifier_stage1();
  jsonifier_stage1(const jsonifier_stage1 &) = delete;
  jsonifier_stage1 &operator=(const jsonifier_stage1 &) = delete;

  // Number of 64-byte blocks that Jsonifier was compiled to scan per step.
  static size_t blocks_per_step();

  // Number of indexes that Jsonifier was compiled to write at once, or 0 with
  // AVX-512, which does not use a tape step.
  static size_t tape_step();

  // Returns the structural indexes, followed by the length of the document.
  const uint32_t *index(const char *json, size_t length, bool minified);

private:
  struct implementation;
  std::unique_ptr<implementation> impl;
};

#endif
