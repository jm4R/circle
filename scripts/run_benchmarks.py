#!/usr/bin/env python3
"""Run headless performance baselines and compare p95 with investigation budgets."""

import argparse
import json
import math
import os
from pathlib import Path
import platform
import subprocess
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("--budgets", type=Path,
                        default=Path(__file__).resolve().parents[1] / "benchmarks/budgets.json")
    parser.add_argument("--check", action="store_true", help="fail when a p95 budget is exceeded")
    parser.add_argument("--output", type=Path, help="write a machine-readable report")
    args = parser.parse_args()
    budgets = json.loads(args.budgets.read_text())
    environment = dict(os.environ, CIRCLE_RENDERER="raster", SDL_VIDEO_DRIVER="dummy",
                       SDL_VIDEODRIVER="dummy")
    completed = subprocess.run([str(args.binary.resolve())], env=environment,
                               check=True, capture_output=True, text=True, timeout=180)
    if completed.stderr:
        print(completed.stderr, file=sys.stderr, end="")
    results = [json.loads(line) for line in completed.stdout.splitlines() if line.strip()]
    names = [result["name"] for result in results]
    if len(set(names)) != len(names) or set(names) != set(budgets):
        raise ValueError("benchmark cases differ from the budget inventory")
    if args.check and any(result.get("configuration") != "Release" for result in results):
        raise ValueError("budget enforcement requires a Release benchmark build")
    exceeded = False
    for result in results:
        for field in ("median_ms", "p95_ms"):
            if not math.isfinite(result[field]) or result[field] < 0:
                raise ValueError(f"invalid {field} in {result['name']}")
        budget = budgets[result["name"]]
        if not math.isfinite(budget) or budget <= 0:
            raise ValueError(f"invalid budget for {result['name']}")
        result["budget_ms"] = budget
        result["exceeded"] = result["p95_ms"] > budget
        exceeded = exceeded or result["exceeded"]
        print(f"{result['name']}: median={result['median_ms']:.3f} ms "
              f"p95={result['p95_ms']:.3f} ms budget={budget:.3f} ms"
              + (" EXCEEDED" if result["exceeded"] else ""))
    cpu = platform.processor()
    if sys.platform.startswith("linux"):
        try:
            cpu = next(line.split(":", 1)[1].strip()
                       for line in Path("/proc/cpuinfo").read_text().splitlines()
                       if line.startswith("model name"))
        except (OSError, StopIteration):
            pass
    report = {"platform": platform.platform(), "machine": platform.machine(), "cpu": cpu,
              "python": platform.python_version(), "binary": str(args.binary.resolve()),
              "results": results}
    if args.output:
        args.output.write_text(json.dumps(report, indent=2) + "\n")
    return 1 if args.check and exceeded else 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        print(f"Performance run failed: {error}", file=sys.stderr)
        sys.exit(1)
