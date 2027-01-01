import argparse
import json
import math
import os
import pathlib
import statistics
import subprocess
import sys

BENCHMARKS = {"fast_minify_twitter": "twitter.json", "fast_minify_gsoc": "gsoc-2018.json"}
TREES = ("baseline", "candidate")


def find_program(build):
    name = "bench_parse_call.exe" if sys.platform == "win32" else "bench_parse_call"
    return (build / "benchmark" / name).resolve(strict=True)


def steady_process():
    if sys.platform != "win32":
        return 0
    import ctypes
    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel32.GetCurrentProcess.restype = ctypes.c_void_p
    kernel32.SetProcessAffinityMask.argtypes = [ctypes.c_void_p, ctypes.c_size_t]
    if not kernel32.SetProcessAffinityMask(kernel32.GetCurrentProcess(), 1 << 2):
        sys.exit("cannot pin the process")
    return subprocess.HIGH_PRIORITY_CLASS


def run(program, kernel, flags):
    environment = dict(os.environ, SIMDJSON_FORCE_IMPLEMENTATION=kernel)
    command = [str(program), "--benchmark_filter=^fast_minify_(twitter|gsoc)", "--benchmark_format=json"]
    finished = subprocess.run(command, env=environment, creationflags=flags, stdout=subprocess.PIPE, check=True)
    speeds = {row["run_name"].split("/")[0]: row["Gigabytes"] / 1e9 for row in json.loads(finished.stdout)["benchmarks"]
              if row.get("aggregate_name") == "max"}
    if speeds.keys() != BENCHMARKS.keys():
        sys.exit(f"unexpected benchmarks: {sorted(speeds)}")
    return speeds


def verdict(before, after):
    change = (statistics.median(after) / statistics.median(before) - 1) * 100
    spread = statistics.variance(before) / len(before) + statistics.variance(after) / len(after)
    t = (statistics.mean(after) - statistics.mean(before)) / math.sqrt(spread) if spread else 0
    if abs(t) <= 2 or abs(change) < 1:
        return change, "tie"
    return change, "win" if t > 0 else "loss"


def main():
    options = argparse.ArgumentParser()
    options.add_argument("--baseline", type=pathlib.Path, required=True)
    options.add_argument("--candidate", type=pathlib.Path, required=True)
    options.add_argument("--results", type=pathlib.Path, required=True)
    options.add_argument("--leg", required=True)
    options.add_argument("--kernel", required=True)
    options.add_argument("--rounds", type=int, default=6)
    args = options.parse_args()
    if args.rounds < 2:
        sys.exit("at least two rounds are needed")

    programs = {"baseline": find_program(args.baseline), "candidate": find_program(args.candidate)}
    flags = steady_process()
    speeds = {name: {tree: [] for tree in TREES} for name in BENCHMARKS}
    for number in range(args.rounds):
        for tree in TREES if number % 2 == 0 else reversed(TREES):
            for name, speed in run(programs[tree], args.kernel, flags).items():
                speeds[name][tree].append(speed)
        print(f"round {number + 1} of {args.rounds} done", flush=True)

    lines = [f"## simdjson bench_parse_call on {args.leg}, {args.kernel} kernel", "",
             f"Median of {args.rounds} alternating rounds, max of 10 repetitions each.", "",
             "| Benchmark | Document | master GB/s | new GB/s | Change | Verdict |", "| :--- | :--- | ---: | ---: | ---: | :--- |"]
    for name, document in BENCHMARKS.items():
        before, after = (speeds[name][tree] for tree in TREES)
        change, result = verdict(before, after)
        lines.append(f"| {name} | {document} | {statistics.median(before):.2f} | {statistics.median(after):.2f} | {change:+.1f}% | {result} |")
    summary = "\n".join(lines) + "\n\n"
    args.results.mkdir(parents=True, exist_ok=True)
    (args.results / "simdjson_bench.json").write_text(json.dumps(speeds, indent=1), encoding="utf-8")
    (args.results / "summary.md").write_text(summary, encoding="utf-8")
    if "GITHUB_STEP_SUMMARY" in os.environ:
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as file:
            file.write(summary)
    print(summary)


if __name__ == "__main__":
    main()
