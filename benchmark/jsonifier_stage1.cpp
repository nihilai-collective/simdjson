#include "jsonifier_stage1.h"

#include <jsonifier>

#include <string_view>

struct jsonifier_stage1::implementation {
  jsonifier::jsonifier_core<> parser{};
};

jsonifier_stage1::jsonifier_stage1() : impl(std::make_unique<implementation>()) {}

jsonifier_stage1::~jsonifier_stage1() = default;

size_t jsonifier_stage1::blocks_per_step() { return jsonifier::internal::simdBlocksPerStep; }

size_t jsonifier_stage1::tape_step() {
#if JSONIFIER_AVX512
  return 0;
#else
  return jsonifier::internal::simdTapeStep;
#endif
}

const uint32_t *jsonifier_stage1::index(const char *json, size_t length, bool minified) {
  const std::string_view document(json, length);
  if (minified) {
    return impl->parser.collectStructurals<jsonifier::parse_options{.minified = true}>(document);
  }
  return impl->parser.collectStructurals<jsonifier::parse_options{.minified = false}>(document);
}
