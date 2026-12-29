#include "simdjson.cpp"
#include "simdjson.h"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <random>
#include <string>
#include <vector>

using parser_ptr = std::unique_ptr<simdjson::internal::dom_parser_implementation>;

static std::string make_document(std::mt19937_64 &rng) {
  static const char *const pieces[] = {"{", "}", "[", "]", ":", ",", "\"", "\\", "\\\"", "\\\\", " ", "\n", "\t", "\r", "1", "true", "null", "-2.5", "abc", "\"key\":", "\"a]}[{,:\"", "\xC3\xA9", "\xE2\x82\xAC", "\xF0\x9F\x98\x80", "                "};
  static const char *const bad[] = {"\x01", "\x1F", "\x0C", "\x1A", "\x7F", "\x80", "\xBF", "\xC0\xAF", "\xE0\x80\x80", "\xED\xA0\x80", "\xF4\x90\x80\x80", "\xF5", "\xFF", "\xC3", "\xE2\x82", "\xF0\x9F\x98"};
  const size_t target = 1 + rng() % (rng() % 4 ? 400 : 3000);
  const unsigned bad_rate = unsigned(rng() % 3);
  const bool long_strings = rng() % 2;
  const bool well_quoted = rng() % 2;
  std::string out;
  while (out.size() < target) {
    if (bad_rate && rng() % (bad_rate == 1 ? 300 : 40) == 0) {
      out += rng() % 9 ? bad[rng() % (sizeof(bad) / sizeof(*bad))] : std::string(1, '\0');
    } else if (long_strings && rng() % 6 == 0) {
      out += "\"" + std::string(rng() % 150, char('a' + rng() % 26)) + "\"";
    } else {
      const size_t piece = rng() % (sizeof(pieces) / sizeof(*pieces));
      if (!well_quoted || piece < 6 || piece > 9) { out += pieces[piece]; }
    }
  }
  return out;
}

int main(int argc, char **argv) {
  const auto *tested = simdjson::get_available_implementations()[argc > 1 ? argv[1] : "icelake"];
  const auto *reference = simdjson::get_available_implementations()["haswell"];
  const size_t count = argc > 2 ? size_t(std::atoll(argv[2])) : 2000000;
  if (!tested || !reference || !tested->supported_by_runtime_system() || !reference->supported_by_runtime_system()) {
    std::puts("kernel not available");
    return 2;
  }
  parser_ptr left, right;
  if (tested->create_dom_parser_implementation(8192, 1024, left) || reference->create_dom_parser_implementation(8192, 1024, right)) { return 2; }
  std::mt19937_64 rng(argc > 3 ? size_t(std::atoll(argv[3])) : 1);
  size_t outcomes[64] = {}, bad = 0, tokens = 0;
  for (size_t i = 0; i < count && bad < 5; i++) {
    const std::string text = make_document(rng);
    std::vector<uint8_t> buffer(text.begin(), text.end());
    for (size_t j = 0; j < simdjson::SIMDJSON_PADDING; j++) { buffer.push_back(uint8_t(i % 3 ? 0 : rng())); }
    const auto mode = i % 4 == 3 ? simdjson::stage1_mode::streaming_partial : simdjson::stage1_mode::regular;
    const auto a = left->stage1(buffer.data(), text.size(), mode);
    const auto b = right->stage1(buffer.data(), text.size(), mode);
    bool same = a == b;
    if (same && !a) {
      same = left->n_structural_indexes == right->n_structural_indexes;
      for (uint32_t k = 0; same && k < left->n_structural_indexes + 3; k++) { same = left->structural_indexes[k] == right->structural_indexes[k]; }
      tokens += left->n_structural_indexes;
    }
    outcomes[size_t(a) % 64]++;
    if (!same) {
      bad++;
      std::printf("document %zu, %zu bytes: error %d against %d, %u tokens against %u\n", i, text.size(), int(a), int(b), left->n_structural_indexes, right->n_structural_indexes);
    }
  }
  std::printf("%s against haswell: %zu documents, %zu tokens, %zu differences\n", tested->name().c_str(), count, tokens, bad);
  for (size_t e = 0; e < 64; e++) { if (outcomes[e]) { std::printf("  outcome %zu: %zu\n", e, outcomes[e]); } }
  return bad != 0;
}
