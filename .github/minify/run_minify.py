import argparse
import json
import math
import os
import statistics
import subprocess
import sys
import tempfile
from pathlib import Path

TREES = ["baseline", "candidate"]


def run(command):
    result = subprocess.run(command, capture_output=True, text=True)
    if result.returncode != 0:
        sys.exit(f"{command} exited with {result.returncode}\n{result.stdout}\n{result.stderr}")
    return [line.split("\t") for line in result.stdout.splitlines()]


def check_outputs(programs, kernel, files):
    with tempfile.TemporaryDirectory() as root:
        for tree in TREES:
            folder = Path(root) / tree
            folder.mkdir()
            run(programs[tree] + [kernel, "1", str(folder)] + files)
        for file in files:
            name = Path(file).name
            if (Path(root) / "baseline" / name).read_bytes() != (Path(root) / "candidate" / name).read_bytes():
                sys.exit(f"{name}: the candidate's output differs from the baseline's")
    print(f"both trees minify all {len(files)} documents to the same bytes", flush=True)


def welch_t(baseline, candidate):
    difference = statistics.mean(candidate) - statistics.mean(baseline)
    variance = statistics.variance(baseline) / len(baseline) + statistics.variance(candidate) / len(candidate)
    if variance == 0:
        return math.copysign(math.inf, difference) if difference else 0.0
    return difference / math.sqrt(variance)


def verdict(t, change, floor):
    if abs(t) <= 2 or abs(change) < floor:
        return "Tie"
    return "Win" if t > 0 else "Loss"


def main():
    options = argparse.ArgumentParser()
    options.add_argument("--baseline", type=Path, required=True)
    options.add_argument("--candidate", type=Path, required=True)
    options.add_argument("--data", type=Path, required=True)
    options.add_argument("--results", type=Path, required=True)
    options.add_argument("--leg", required=True)
    options.add_argument("--kernel", required=True)
    options.add_argument("--rounds", type=int, default=10)
    options.add_argument("--samples", type=int, default=200)
    options.add_argument("--floor", type=float, default=1.0)
    args = options.parse_args()
    if args.rounds < 2:
        sys.exit("at least two rounds are needed")

    name = "minify_ab.exe" if sys.platform == "win32" else "minify_ab"
    pin = ["taskset", "-c", "1"] if sys.platform == "linux" else []
    programs = {tree: pin + [str((getattr(args, tree) / name).resolve())] for tree in TREES}
    files = [str(file) for file in sorted(args.data.resolve().glob("*.json"))]
    if not files:
        sys.exit("no test documents found")
    check_outputs(programs, args.kernel, files)

    rows = {}
    for number in range(args.rounds):
        for tree in TREES if number % 2 == 0 else reversed(TREES):
            for file, size, minified, speed in run(programs[tree] + [args.kernel, str(args.samples), "-"] + files):
                row = rows.setdefault(file, {"bytes": int(size), "minified_bytes": int(minified), "baseline": [], "candidate": []})
                row[tree].append(float(speed))
        print(f"round {number + 1} of {args.rounds} done", flush=True)

    counts = {"Win": 0, "Tie": 0, "Loss": 0}
    logs = []
    lines = ["| Document | Bytes | Kept | Baseline GB/s | Candidate GB/s | Change | Welch t | Verdict |", "| :--- | ---: | ---: | ---: | ---: | ---: | ---: | :--- |"]
    for file, row in rows.items():
        before, after = statistics.median(row["baseline"]), statistics.median(row["candidate"])
        change = (after / before - 1) * 100
        row["t"] = welch_t(row["baseline"], row["candidate"])
        row["verdict"] = verdict(row["t"], change, args.floor)
        counts[row["verdict"]] += 1
        logs.append(math.log(after / before))
        lines.append(f"| {file} | {row['bytes']} | {row['minified_bytes'] / row['bytes'] * 100:.0f}% | {before:.2f} | {after:.2f} "
                     f"| {change:+.1f}% | {row['t']:+.1f} | {row['verdict']} |")
    geomean = (math.exp(statistics.mean(logs)) - 1) * 100
    summary = "\n".join([f"## Minify on {args.leg}, {args.kernel} kernel: {counts['Win']} wins, {counts['Tie']} ties, {counts['Loss']} losses, geomean {geomean:+.1f}%", "",
                         f"Median of {args.rounds} alternating rounds, best of {args.samples} samples each. Changes below {args.floor:g}% count as ties.", ""] + lines) + "\n\n"
    print(summary)
    (args.results / "summary.md").write_text(summary, encoding="utf-8")
    (args.results / "rounds.json").write_text(json.dumps(rows, indent=1), encoding="utf-8")
    if "GITHUB_STEP_SUMMARY" in os.environ:
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as step_summary:
            step_summary.write(summary)


if __name__ == "__main__":
    main()
