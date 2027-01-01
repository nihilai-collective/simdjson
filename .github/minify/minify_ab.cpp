#include "simdjson.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

constexpr size_t MIN_BYTES_PER_SAMPLE = size_t(1) << 20;

static bool measure(const std::filesystem::path &path, size_t samples, const std::string &output_folder) {
  simdjson::padded_string json;
  auto error = simdjson::padded_string::load(path.string()).get(json);
  if (error) {
    std::cerr << path << ": " << error << "\n";
    return false;
  }

  std::vector<char> output(json.size() + simdjson::SIMDJSON_PADDING);
  size_t minified_size{};
  error = simdjson::minify(json.data(), json.size(), output.data(), minified_size);
  if (error) {
    std::cerr << path << ": " << error << "\n";
    return false;
  }

  if (output_folder != "-") {
    std::ofstream file(std::filesystem::path(output_folder) / path.filename(), std::ios::binary);
    file.write(output.data(), std::streamsize(minified_size));
    file.close();
    if (!file) {
      std::cerr << "cannot write the output of " << path << "\n";
      return false;
    }
  }

  const size_t repeats = MIN_BYTES_PER_SAMPLE / (json.size() + 1) + 1;
  double best_seconds = (std::numeric_limits<double>::max)();
  for (size_t sample = 0; sample < samples; sample++) {
    const auto start = std::chrono::steady_clock::now();
    for (size_t repeat = 0; repeat < repeats; repeat++) {
      size_t size{};
      error = simdjson::minify(json.data(), json.size(), output.data(), size);
      if (error || size != minified_size) {
        std::cerr << path << ": the output changed between calls\n";
        return false;
      }
    }
    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
    best_seconds = (std::min)(best_seconds, elapsed.count());
  }

  const double gigabytes_per_second = double(json.size()) * double(repeats) / best_seconds / 1e9;
  std::cout << path.filename().string() << "\t" << json.size() << "\t" << minified_size << "\t" << gigabytes_per_second << "\n";
  return true;
}

int main(int argc, char *argv[]) {
  if (argc < 5) {
    std::cerr << "usage: minify_ab <kernel> <samples> <output folder or -> <json file>...\n";
    return EXIT_FAILURE;
  }
  const simdjson::implementation *kernel = simdjson::get_available_implementations()[argv[1]];
  if (kernel == nullptr || !kernel->supported_by_runtime_system()) {
    std::cerr << "the " << argv[1] << " kernel is not available\n";
    return EXIT_FAILURE;
  }
  simdjson::get_active_implementation() = kernel;

  const size_t samples = std::strtoull(argv[2], nullptr, 10);
  if (samples == 0) {
    std::cerr << "the number of samples must be positive\n";
    return EXIT_FAILURE;
  }
  for (int i = 4; i < argc; i++) {
    if (!measure(argv[i], samples, argv[3])) {
      return EXIT_FAILURE;
    }
  }
  return EXIT_SUCCESS;
}
