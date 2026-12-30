import argparse
import json
import math
import os
import re
import statistics
import subprocess
import sys
from pathlib import Path

from detune_simd_config import CONFIGS

MODE = re.compile(r"\(Jsonifier, ([^,]+), (\d+) blocks per step, tape step (\d+), no UTF-8 validation; simdjson does not either\)")


def run_parse(command):
    result = subprocess.run(command, capture_output=True, text=True)
    if result.returncode != 0:
        sys.exit(f"{command} exited with {result.returncode}\n{result.stdout}\n{result.stderr}")
    return result.stdout


def check_compiled_values(compiled, changed_values, config):
    for name, changed_value in changed_values.items():
        value = compiled[name]
        if config != "normal" and value != changed_value:
            sys.exit(f"{name} was not changed: the program was compiled with {value} instead of {changed_value}")
        if config == "normal" and value == changed_value:
            sys.exit(f"{name} already has the changed value {changed_value} in the normal run")
    print(f"{config} config, compiled with {compiled}", flush=True)


def welch_t(simdjson, jsonifier):
    difference = statistics.mean(jsonifier) - statistics.mean(simdjson)
    variance = statistics.variance(simdjson) / len(simdjson) + statistics.variance(jsonifier) / len(jsonifier)
    if variance == 0:
        return math.copysign(math.inf, difference) if difference else 0.0
    return difference / math.sqrt(variance)


def verdict(t):
    if abs(t) <= 2:
        return "Tie"
    return "Win" if t > 0 else "Loss"


def compare(normal, rows, config):
    counts = {"Win": 0, "Tie": 0, "Loss": 0}
    logs = {"jsonifier": [], "simdjson": []}
    lines = ["", f"### Jsonifier, {config} config against normal config", "",
             "simdjson is the same binary code in both runs, so its change is noise.", "",
             f"| Document | normal GB/s | {config} GB/s | Delta | Welch t | Verdict | simdjson change |", "| :--- | ---: | ---: | ---: | ---: | :--- | ---: |"]
    for before, after in zip(normal, rows):
        medians = {name: (statistics.median(before[name]), statistics.median(after[name])) for name in logs}
        for name, (old, new) in medians.items():
            logs[name].append(math.log(new / old))
        t = welch_t(before["jsonifier"], after["jsonifier"])
        counts[verdict(t)] += 1
        old, new = medians["jsonifier"]
        lines.append(f"| {after['file']} | {old:.2f} | {new:.2f} | {(new / old - 1) * 100:+.1f}% | {t:+.1f} | {verdict(t)} "
                     f"| {(medians['simdjson'][1] / medians['simdjson'][0] - 1) * 100:+.1f}% |")
    geomeans = {name: (math.exp(statistics.mean(values)) - 1) * 100 for name, values in logs.items()}
    lines += ["", f"{config} config: {counts['Win']} faster, {counts['Tie']} ties, {counts['Loss']} slower, "
              f"geomean {geomeans['jsonifier']:+.1f}% (simdjson {geomeans['simdjson']:+.1f}%)."]
    return "\n".join(lines) + "\n"


def main():
    options = argparse.ArgumentParser()
    options.add_argument("--build", type=Path, required=True)
    options.add_argument("--results", type=Path, required=True)
    options.add_argument("--leg", required=True)
    options.add_argument("--kernel", required=True)
    options.add_argument("--config", choices=["normal", "bad"], required=True)
    options.add_argument("--bad-values", choices=CONFIGS, required=True)
    options.add_argument("--blocks", type=int, choices=[1, 2, 4, 8])
    options.add_argument("--compare", type=Path)
    options.add_argument("--rounds", type=int, default=10)
    options.add_argument("--iterations", type=int, default=200)
    args = options.parse_args()
    changed_values = {"simdBlocksPerStep": args.blocks} if args.blocks else CONFIGS[args.bad_values][1]
    if args.blocks:
        args.config = f"{args.blocks}-block"
    normal = json.loads((args.compare / "rounds.json").read_text(encoding="utf-8")) if args.compare else None

    name = "parse.exe" if sys.platform == "win32" else "parse"
    parse = [str((args.build / "benchmark" / "dom" / name).resolve()), "-s", "stage1"]
    if sys.platform == "linux":
        parse = ["taskset", "-c", "1"] + parse
    files = sorted((args.build / "_deps" / "simdjson-data-src" / "jsonexamples").resolve().glob("*.json"))
    if not files:
        sys.exit("no test documents found")

    args.results.mkdir(parents=True, exist_ok=True)
    rows = []
    for file in files:
        details = run_parse(parse + ["-v", "-n", "20", str(file)])
        if f"Implementation: {args.kernel}\n" not in details:
            sys.exit(f"simdjson did not use the {args.kernel} kernel")
        mode = MODE.search(details)
        if not mode:
            sys.exit("parse printed no Jsonifier section without UTF-8 validation: check the CMake configuration")
        compiled = {"simdBlocksPerStep": int(mode.group(2)), "simdTapeStep": int(mode.group(3))}
        if not rows:
            check_compiled_values(compiled, changed_values, args.config)
        rows.append({"file": file.name, "bytes": file.stat().st_size, "minified": mode.group(1) == "minified", **compiled, "simdjson": [], "jsonifier": []})

    for number in range(args.rounds):
        for file, row in zip(files, rows):
            columns = run_parse(parse + ["-t", "-n", str(args.iterations), str(file)]).rstrip("\r\n").split("\t")
            row["simdjson"].append(float(columns[6]))
            row["jsonifier"].append(float(columns[8]))
        print(f"round {number + 1} of {args.rounds} done", flush=True)

    counts = {"Win": 0, "Tie": 0, "Loss": 0}
    lines = ["| Document | NTTP | simdjson GB/s | Jsonifier GB/s | Delta | Welch t | Verdict |", "| :--- | :--- | ---: | ---: | ---: | ---: | :--- |"]
    logs = []
    for row in rows:
        before, after = statistics.median(row["simdjson"]), statistics.median(row["jsonifier"])
        row["t"] = welch_t(row["simdjson"], row["jsonifier"])
        row["verdict"] = verdict(row["t"])
        counts[row["verdict"]] += 1
        logs.append(math.log(after / before))
        lines.append(f"| {row['file']} | {'minified' if row['minified'] else 'regular'} | {before:.2f} | {after:.2f} "
                     f"| {(after / before - 1) * 100:+.1f}% | {row['t']:+.1f} | {row['verdict']} |")
    geomean = (math.exp(statistics.mean(logs)) - 1) * 100
    summary = "\n".join([f"## Stage 1 on {args.leg}, {args.config} config ({compiled['simdBlocksPerStep']} blocks per step, tape step {compiled['simdTapeStep'] or 'unused'}): {counts['Win']} wins, {counts['Tie']} ties, {counts['Loss']} losses, geomean {geomean:+.1f}%", "",
                         f"Median of {args.rounds} rounds, best of {args.iterations} iterations each, UTF-8 validation off on both sides.", ""] + lines) + "\n"
    if normal:
        summary += compare(normal, rows, args.config)
    print(summary)
    (args.results / "summary.md").write_text(summary, encoding="utf-8")
    (args.results / "rounds.json").write_text(json.dumps(rows, indent=1), encoding="utf-8")
    if "GITHUB_STEP_SUMMARY" in os.environ:
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as step_summary:
            step_summary.write(summary)


main()
