import argparse
import re
import sys
from pathlib import Path

CONFIGS = {
    "clang-avx512": ("#elif JSONIFIER_AVX512 && JSONIFIER_COMPILER_CLANG", {"simdBlocksPerStep": 1}),
    "gcc-avx512": ("#if JSONIFIER_AVX512 && JSONIFIER_COMPILER_GCC", {"simdBlocksPerStep": 1}),
    "msvc-avx512": ("#elif JSONIFIER_AVX512 && JSONIFIER_COMPILER_MSVC", {"simdBlocksPerStep": 8}),
    "gcc-neon": ("#elif JSONIFIER_NEON && JSONIFIER_COMPILER_GCC", {"simdBlocksPerStep": 1, "simdTapeStep": 1}),
    "clang-neon": ("#else", {"simdBlocksPerStep": 8, "simdTapeStep": 16}),
}


def main():
    options = argparse.ArgumentParser()
    options.add_argument("--build", type=Path, required=True)
    options.add_argument("--config", choices=CONFIGS, required=True)
    options.add_argument("--blocks", type=int, choices=[1, 2, 4, 8])
    args = options.parse_args()

    path = args.build / "_deps" / "jsonifier-src" / "include" / "jsonifier-incl" / "simd" / "simd_config.hpp"
    text = path.read_text(encoding="utf-8")
    condition, values = CONFIGS[args.config]
    if args.blocks:
        values = {"simdBlocksPerStep": args.blocks}
    start = text.find(condition + "\n")
    if start < 0:
        sys.exit(f"{condition} not found in {path}")
    start += len(condition)
    end = text.index("\n#", start)
    block = text[start:end]
    for name, value in values.items():
        pattern = re.compile(rf"(\b{name}\{{ )(\d+)( \}};)")
        match = pattern.search(block)
        if not match or int(match.group(2)) == value:
            sys.exit(f"cannot change {name} to {value} under {condition}")
        print(f"{args.config}: {name} {match.group(2)} -> {value}")
        block = pattern.sub(rf"\g<1>{value}\g<3>", block)
    with path.open("w", encoding="utf-8", newline="\n") as config:
        config.write(text[:start] + block + text[end:])


if __name__ == "__main__":
    main()
