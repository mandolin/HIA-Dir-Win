# <lang>
# <zh-CN>统一性能基准入口：一次性运行 B1/B2/B3/B4 基准，记录硬件与样本，
# 输出结构化结果。不宣称未实测的性能达成（ADR-0004、C-hid-P4 非目标）。
# </zh-CN>
# <en>Unified performance benchmark entry with hardware and sample records.</en>
# </lang>
"""Unified performance benchmark runner for HIA-Dir."""

import argparse
import json
import platform
import re
import subprocess
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
BUILD = REPO / "build"
EVIDENCE = REPO.parent.parent / "dev" / "evidence" / "performance"


def hardware() -> dict:
    """Collect hardware facts without third-party dependencies."""
    info = {
        "cpu": platform.processor() or "unknown",
        "machine": platform.machine(),
        "os": platform.platform(),
        "python": platform.python_version(),
    }
    try:
        out = subprocess.run(["wmic", "cpu", "get", "name"],
                             capture_output=True, text=True, timeout=10).stdout
        names = [line.strip() for line in out.splitlines() if line.strip()]
        if len(names) > 1:
            info["cpu"] = names[1]
    except (FileNotFoundError, subprocess.TimeoutExpired):
        pass
    try:
        out = subprocess.run(["wmic", "computersystem", "get", "totalphysicalmemory"],
                             capture_output=True, text=True, timeout=10).stdout
        vals = re.findall(r"\d+", out)
        if vals:
            info["ram_bytes"] = int(vals[0])
    except (FileNotFoundError, subprocess.TimeoutExpired):
        pass
    return info


def run(tool: str, args: list, timeout: int = 120) -> dict:
    exe = BUILD / tool
    if not exe.exists():
        return {"tool": tool, "error": f"missing executable: {exe}"}
    t0 = time.perf_counter()
    try:
        result = subprocess.run([str(exe), *args], cwd=str(REPO),
                                capture_output=True, text=True,
                                timeout=timeout)
        elapsed = time.perf_counter() - t0
        return {
            "tool": tool,
            "args": args,
            "returncode": result.returncode,
            "stdout": result.stdout.strip(),
            "stderr": result.stderr.strip(),
            "wall_seconds": round(elapsed, 3),
        }
    except subprocess.TimeoutExpired:
        return {"tool": tool, "error": f"timeout after {timeout}s"}


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--sample-dir", help="directory for B1/B2 enumeration corpus")
    parser.add_argument("--quick", action="store_true",
                        help="run only tools that need no corpus")
    ns = parser.parse_args()

    results = {
        "timestamp_utc": datetime.now(timezone.utc).isoformat(),
        "hardware": hardware(),
        "sample_dir": ns.sample_dir,
        "benchmarks": [],
    }

    # B4: UI 消息延迟（无需样本目录）。
    for mode in ("light", "heavy"):
        results["benchmarks"].append(
            run("ui_msg_perf.exe", ["5000", mode], timeout=60))

    # B1/B2: 枚举与搜索（需要样本目录）。
    if ns.sample_dir and Path(ns.sample_dir).is_dir():
        results["benchmarks"].append(
            run("enum_perf.exe", [ns.sample_dir]))
        results["benchmarks"].append(
            run("search_perf.exe", [ns.sample_dir]))
    elif not ns.quick:
        results["note"] = "no sample dir: B1/B2/B3 enumeration benchmarks skipped"

    EVIDENCE.mkdir(parents=True, exist_ok=True)
    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    out = EVIDENCE / f"run-{stamp}.json"
    out.write_text(json.dumps(results, ensure_ascii=False, indent=2) + "\n",
                   encoding="utf-8")

    for b in results["benchmarks"]:
        status = "ERROR" if "error" in b else f"rc={b['returncode']}"
        print(f"{b['tool']}: {status}")
        if "stdout" in b and b["stdout"]:
            print("  " + b["stdout"].replace("\n", "\n  "))
    print(f"evidence={out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
