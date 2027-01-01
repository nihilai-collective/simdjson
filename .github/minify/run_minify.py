import argparse
import json
import math
import os
import statistics
import subprocess
import sys
import tempfile
from pathlib import Path

CONTENDERS = ["baseline", "candidate", "jsonifier"]
NAMES = {"baseline": "master", "candidate": "port", "jsonifier": "Jsonifier"}
PAIRS = [("baseline", "candidate"), ("baseline", "jsonifier"), ("jsonifier", "candidate")]


def run(command):
    result = subprocess.run(command, capture_output=True, text=True)
    if result.returncode != 0:
        sys.exit(f"{command} exited with {result.returncode}\n{result.stdout}\n{result.stderr}")
    return [line.split("\t") for line in result.stdout.splitlines()]


def check_outputs(programs, kernel, files):
    with tempfile.TemporaryDirectory() as root:
        for name in CONTENDERS:
            folder = Path(root) / name
            folder.mkdir()
            run(programs[name] + [kernel, "1", str(folder)] + files)
        for file in files:
            outputs = [(Path(root) / name / Path(file).name).read_bytes() for name in CONTENDERS]
            if outputs.count(outputs[0]) != len(outputs):
                sys.exit(f"{Path(file).name}: the outputs differ")
    print(f"all contenders minify all {len(files)} documents to the same bytes", flush=True)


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
    options.add_argument("--jsonifier", type=Path, required=True)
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

    program = "minify_ab.exe" if sys.platform == "win32" else "minify_ab"
    pin = ["taskset", "-c", "1"] if sys.platform == "linux" else []
    programs = {name: pin + [str((getattr(args, name) / program).resolve())] for name in CONTENDERS}
    files = [str(file) for file in sorted(args.data.resolve().glob("*.json"))]
    if not files:
        sys.exit("no test documents found")
    check_outputs(programs, args.kernel, files)

    rows = {}
    for number in range(args.rounds):
        shift = number % len(CONTENDERS)
        order = CONTENDERS[shift:] + CONTENDERS[:shift]
        for name in order if number % 2 == 0 else reversed(order):
            for file, size, minified, speed in run(programs[name] + [args.kernel, str(args.samples), "-"] + files):
                row = rows.setdefault(file, {"bytes": int(size), "minified_bytes": int(minified), **{contender: [] for contender in CONTENDERS}})
                row[name].append(float(speed))
        print(f"round {number + 1} of {args.rounds} done", flush=True)

    headlines = []
    cells = {file: [] for file in rows}
    for before, after in PAIRS:
        counts = {"Win": 0, "Tie": 0, "Loss": 0}
        logs = []
        for file, row in rows.items():
            ratio = statistics.median(row[after]) / statistics.median(row[before])
            result = verdict(welch_t(row[before], row[after]), (ratio - 1) * 100, args.floor)
            counts[result] += 1
            logs.append(math.log(ratio))
            cells[file].append(f"{(ratio - 1) * 100:+.1f}% {result}")
        geomean = (math.exp(statistics.mean(logs)) - 1) * 100
        headlines.append(f"- {NAMES[after]} against {NAMES[before]}: {counts['Win']} wins, {counts['Tie']} ties, {counts['Loss']} losses, geomean {geomean:+.1f}%")

    lines = ["| Document | Bytes | Kept | " + " | ".join(f"{NAMES[name]} GB/s" for name in CONTENDERS) + " | "
             + " | ".join(f"{NAMES[after]} vs {NAMES[before]}" for before, after in PAIRS) + " |",
             "| :--- |" + " ---: |" * (2 + len(CONTENDERS) + len(PAIRS))]
    for file, row in rows.items():
        speeds = " | ".join(f"{statistics.median(row[name]):.2f}" for name in CONTENDERS)
        lines.append(f"| {file} | {row['bytes']} | {row['minified_bytes'] / row['bytes'] * 100:.0f}% | {speeds} | " + " | ".join(cells[file]) + " |")
    summary = "\n".join([f"## Minify on {args.leg}, {args.kernel} kernel", ""] + headlines + ["",
                         f"Median of {args.rounds} rotating rounds, best of {args.samples} samples each. Changes below {args.floor:g}% count as ties.", ""] + lines) + "\n\n"
    print(summary)
    (args.results / "summary.md").write_text(summary, encoding="utf-8")
    (args.results / "rounds.json").write_text(json.dumps(rows, indent=1), encoding="utf-8")
    if "GITHUB_STEP_SUMMARY" in os.environ:
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as step_summary:
            step_summary.write(summary)


if __name__ == "__main__":
    main()
