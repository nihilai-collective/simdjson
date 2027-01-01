#include "simdjson.h"

#include "minify_timer.h"

#include <vector>

struct simdjson_contender {
  explicit simdjson_contender(const std::string &json) : input(json), output(json.size() + simdjson::SIMDJSON_PADDING) {}

  static bool select(const char *name) {
    const simdjson::implementation *kernel = simdjson::get_available_implementations()[name];
    if (kernel == nullptr || !kernel->supported_by_runtime_system()) {
      return false;
    }
    simdjson::get_active_implementation() = kernel;
    return true;
  }

  bool minify(size_t &size) {
    return !simdjson::minify(input.data(), input.size(), output.data(), size);
  }

  const char *data() const { return output.data(); }

  simdjson::padded_string input;
  std::vector<char> output;
};

int main(int argc, char *argv[]) { return run<simdjson_contender>(argc, argv); }
