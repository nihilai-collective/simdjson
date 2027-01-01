#ifndef MINIFY_TIMER_H
#define MINIFY_TIMER_H

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

inline bool steady_process() {
#ifdef _WIN32
  const HANDLE process = GetCurrentProcess();
  PROCESS_POWER_THROTTLING_STATE throttling{};
  throttling.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
  throttling.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
  return SetProcessAffinityMask(process, DWORD_PTR(1) << 2) && SetPriorityClass(process, HIGH_PRIORITY_CLASS) &&
         SetProcessInformation(process, ProcessPowerThrottling, &throttling, sizeof(throttling));
#else
  return true;
#endif
}

constexpr size_t MIN_BYTES_PER_SAMPLE = size_t(1) << 20;

template<typename contender>
bool measure(const std::filesystem::path &path, size_t samples, const std::string &output_folder) {
  std::ifstream input(path, std::ios::binary);
  const std::string json{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
  if (!input || json.empty()) {
    std::cerr << "cannot read " << path << "\n";
    return false;
  }

  contender minifier(json);
  size_t minified_size{};
  if (!minifier.minify(minified_size)) {
    std::cerr << "cannot minify " << path << "\n";
    return false;
  }

  if (output_folder != "-") {
    std::ofstream file(std::filesystem::path(output_folder) / path.filename(), std::ios::binary);
    file.write(minifier.data(), std::streamsize(minified_size));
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
      if (!minifier.minify(size) || size != minified_size) {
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

template<typename contender>
int run(int argc, char *argv[]) {
  if (argc < 5) {
    std::cerr << "usage: " << argv[0] << " <kernel> <samples> <output folder or -> <json file>...\n";
    return EXIT_FAILURE;
  }
  if (!steady_process()) {
    std::cerr << "cannot pin the process or turn off its power throttling\n";
    return EXIT_FAILURE;
  }
  if (!contender::select(argv[1])) {
    std::cerr << "the " << argv[1] << " kernel is not available\n";
    return EXIT_FAILURE;
  }
  const size_t samples = std::strtoull(argv[2], nullptr, 10);
  if (samples == 0) {
    std::cerr << "the number of samples must be positive\n";
    return EXIT_FAILURE;
  }
  for (int i = 4; i < argc; i++) {
    if (!measure<contender>(argv[i], samples, argv[3])) {
      return EXIT_FAILURE;
    }
  }
  return EXIT_SUCCESS;
}

#endif
