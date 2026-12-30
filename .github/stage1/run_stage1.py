import argparse
import json
import math
import os
import re
import statistics
import subprocess
import sys
from pathlib import Path

MODE = re.compile(r"\(Jsonifier, ([^,]+), no UTF-8 validation; simdjson does not either\)")


def run_parse(command):
    result = subprocess.run(command, capture_output=True, text=True)
    if result.returncode != 0:
        sys.exit(f"{command} exited with {result.returncode}\n{result.stdout}\n{result.stderr}")
    return result.stdout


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


def main():
    options = argparse.ArgumentParser()
    options.add_argument("--build", type=Path, required=True)
    options.add_argument("--results", type=Path, required=True)
    options.add_argument("--leg", required=True)
    options.add_argument("--kernel", required=True)
    options.add_argument("--rounds", type=int, default=10)
    options.add_argument("--iterations", type=int, default=200)
    args = options.parse_args()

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
        rows.append({"file": file.name, "bytes": file.stat().st_size, "minified": mode.group(1) == "minified", "simdjson": [], "jsonifier": []})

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
    summary = "\n".join([f"## Stage 1 on {args.leg}: {counts['Win']} wins, {counts['Tie']} ties, {counts['Loss']} losses, geomean {geomean:+.1f}%", "",
                         f"Median of {args.rounds} rounds, best of {args.iterations} iterations each, UTF-8 validation off on both sides.", ""] + lines) + "\n"
    print(summary)
    (args.results / "summary.md").write_text(summary, encoding="utf-8")
    (args.results / "rounds.json").write_text(json.dumps(rows, indent=1), encoding="utf-8")
    if "GITHUB_STEP_SUMMARY" in os.environ:
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as step_summary:
            step_summary.write(summary)


main()
