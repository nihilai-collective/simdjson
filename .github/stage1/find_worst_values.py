import argparse
import itertools
import json
import math
import os
import re
import statistics
import subprocess
import sys
from pathlib import Path

BLOCKS = [1, 2, 4, 8]
TAPE_STEPS = [1, 2, 4, 8, 16, 32, 64]
UNUSED = [0]

CONFIGS = {
    "clang-avx512": ("#elif JSONIFIER_AVX512 && JSONIFIER_COMPILER_CLANG", BLOCKS, UNUSED),
    "gcc-avx512": ("#if JSONIFIER_AVX512 && JSONIFIER_COMPILER_GCC", BLOCKS, UNUSED),
    "msvc-avx512": ("#elif JSONIFIER_AVX512 && JSONIFIER_COMPILER_MSVC", BLOCKS, UNUSED),
    "gcc-neon": ("#elif JSONIFIER_NEON && JSONIFIER_COMPILER_GCC", BLOCKS, TAPE_STEPS),
    "clang-neon": ("#else", [4, 8], TAPE_STEPS),
    "avx2": ("#else", BLOCKS, TAPE_STEPS),
}


class simd_config:
    def __init__(self, build, config):
        self.path = build / "_deps" / "jsonifier-src" / "include" / "jsonifier-incl" / "simd" / "simd_config.hpp"
        self.original = self.path.read_text(encoding="utf-8")
        condition, self.blocks, self.tape_steps = CONFIGS[config]
        self.start = self.original.find(condition + "\n")
        if self.start < 0:
            sys.exit(f"{condition} not found in {self.path}")
        self.start += len(condition)
        self.end = self.original.index("\n#", self.start)
        self.normal = self.read("simdBlocksPerStep"), self.read("simdTapeStep") if self.tape_steps != UNUSED else 0

    def pattern(self, name):
        return re.compile(rf"(\b{name}\{{ )(\d+)( \}};)")

    def read(self, name):
        match = self.pattern(name).search(self.original, self.start, self.end)
        if not match:
            sys.exit(f"{name} not found in {self.path}")
        return int(match.group(2))

    def write(self, blocks, tape):
        branch = self.pattern("simdBlocksPerStep").sub(rf"\g<1>{blocks}\g<3>", self.original[self.start:self.end])
        if tape:
            branch = self.pattern("simdTapeStep").sub(rf"\g<1>{tape}\g<3>", branch)
        self.save(self.original[:self.start] + branch + self.original[self.end:])

    def save(self, text):
        with self.path.open("w", encoding="utf-8", newline="\n") as file:
            file.write(text)

    def candidates(self):
        return [values for values in itertools.product(self.blocks, self.tape_steps) if values != self.normal]


def label(values):
    blocks, tape = values
    return f"{blocks} blocks, tape step {tape}" if tape else f"{blocks} blocks"


def geomean_lead(rows):
    logs = [math.log(statistics.median(row["jsonifier"]) / statistics.median(row["simdjson"])) for row in rows]
    return math.exp(statistics.mean(logs))


def main():
    options = argparse.ArgumentParser()
    options.add_argument("--build", type=Path, required=True)
    options.add_argument("--results", type=Path, required=True)
    options.add_argument("--leg", required=True)
    options.add_argument("--kernel", required=True)
    options.add_argument("--config", choices=CONFIGS, required=True)
    options.add_argument("--rounds", type=int, default=10)
    options.add_argument("--search-rounds", type=int, default=3)
    options.add_argument("--iterations", type=int, default=200)
    args = options.parse_args()
    config = simd_config(args.build, args.config)

    def rebuild():
        subprocess.run(["cmake", "--build", str(args.build), "--target", "parse"], check=True)

    def run(name, values, rounds, extra=()):
        results = args.results / name
        subprocess.run([sys.executable, str(Path(__file__).with_name("run_stage1.py")), "--build", str(args.build), "--results", str(results),
                        "--leg", args.leg, "--kernel", args.kernel, "--name", name, "--blocks", str(values[0]), "--tape-step", str(values[1]),
                        "--rounds", str(rounds), "--iterations", str(args.iterations), *extra], check=True)
        return json.loads((results / "rounds.json").read_text(encoding="utf-8"))

    try:
        leads = {config.normal: geomean_lead(run("normal", config.normal, args.rounds))}
        for values in config.candidates():
            config.write(*values)
            rebuild()
            leads[values] = geomean_lead(run(f"search-{values[0]}-{values[1]}", values, args.search_rounds, ["--no-step-summary"]))

        ranking = sorted(leads, key=leads.get)
        lines = [f"### Every value on {args.leg}, slowest first", "",
                 f"{args.search_rounds} rounds for each value, {args.rounds} for the normal one.", "",
                 "| Values | Lead over simdjson | Against the normal lead |", "| :--- | ---: | ---: |"]
        for values in ranking:
            name = label(values) + (" (normal)" if values == config.normal else "")
            lines.append(f"| {name} | {(leads[values] - 1) * 100:+.1f}% | {(leads[values] / leads[config.normal] - 1) * 100:+.1f}% |")
        summary = "\n".join(lines) + "\n\n"
        print(summary, flush=True)
        (args.results / "ranking.md").write_text(summary, encoding="utf-8")
        if "GITHUB_STEP_SUMMARY" in os.environ:
            with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as step_summary:
                step_summary.write(summary)

        worst = next(values for values in ranking if values != config.normal)
        config.write(*worst)
        rebuild()
        run("worst", worst, args.rounds, ["--compare", str(args.results / "normal")])
    finally:
        config.save(config.original)


if __name__ == "__main__":
    main()
