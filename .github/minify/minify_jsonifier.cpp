#include <jsonifier>

#include "minify_timer.h"

#include <string_view>

struct jsonifier_contender {
  explicit jsonifier_contender(const std::string &json) : input(json) {}

  static bool select(const char *name) {
    const std::string_view wanted = std::string_view(name) == "icelake" ? "AVX512" : "AVX2";
    return wanted == jsonifier::internal::cpuArchName;
  }

  bool minify(size_t &size) {
    const bool success = core.minifyJson(input, output);
    size = output.size();
    return success;
  }

  const char *data() const { return output.data(); }

  jsonifier::jsonifier_core<> core{};
  std::string input;
  std::string output{};
};

int main(int argc, char *argv[]) { return run<jsonifier_contender>(argc, argv); }
