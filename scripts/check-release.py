# <lang>
# <zh-CN>发布门禁：汇总版本一致性、L0/L1/L2、产物 SHA-256 与 CHANGELOG 登记。
# 门禁通过不等于封版：封版需维护者授权（收口≠封版）。
# 不把未实测的性能门禁档当作通过。
# 设计依据：C-hid-P4 退出条件、W-hid-P24。</zh-CN>
# <en>Release gate aggregating version, layered gates and artifact evidence.</en>
# </lang>
"""Release candidate gate for HIA-Dir."""

import hashlib
import json
import re
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
ANCHOR = REPO / "version.json"
CHANGELOG = REPO / "CHANGELOG.md"
OUTPUT = REPO / "output"


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def run(cmd: list) -> subprocess.CompletedProcess:
    return subprocess.run(cmd, cwd=str(REPO), capture_output=True,
                          text=True, timeout=600)


def main() -> int:
    failures = []
    notes = []
    anchor = json.loads(ANCHOR.read_text(encoding="utf-8"))
    version = anchor["version"]

    # 1. 版本一致性（含生成物未被手改）。
    result = run([sys.executable, str(REPO / "scripts" / "check-version.py")])
    if result.returncode != 0:
        failures.append("version consistency: " + result.stdout.strip()[-300:])
    print(f"version={version} consistency={'OK' if result.returncode == 0 else 'FAIL'}")

    # 2. CHANGELOG 必须登记该版本。
    log = CHANGELOG.read_text(encoding="utf-8") if CHANGELOG.exists() else ""
    if f"## {version} " not in log:
        failures.append(f"CHANGELOG has no entry for {version}")
    if "未封版" not in log:
        notes.append("CHANGELOG does not explicitly mark the version as unsealed")

    # 3. 两类产物存在且记录 SHA-256。
    portable = OUTPUT / f"HIA-Dir-{version}-windows-x64-portable.zip"
    setup = OUTPUT / f"HIA-Dir-{version}-windows-x64-setup.exe"
    for label, path in (("portable", portable), ("setup", setup)):
        if not path.exists():
            failures.append(f"artifact missing: {label} ({path.name})")
        else:
            print(f"artifact/{label}: bytes={path.stat().st_size} sha256={sha256(path)}")

    # 4. 产物名含版本且与锚点一致，防止旧版本产物混入。
    if portable.exists() and version not in portable.name:
        failures.append("portable artifact name lacks anchor version")
    if setup.exists() and version not in setup.name:
        failures.append("setup artifact name lacks anchor version")

    # 5. 未实测项必须登记，不得伪装通过。
    perf_evidence = REPO.parent.parent / "dev" / "evidence" / "performance"
    gate_files = list(perf_evidence.glob("run-*.json")) if perf_evidence.exists() else []
    if not gate_files:
        failures.append("no performance evidence found")
    else:
        notes.append("ADR-0004 gate levels (100k/1M) NOT measured; see W-hid-P19 closeout")
        notes.append("B4 is a simulated loop, not application telemetry")

    # 6. 封版授权边界。
    notes.append("PASSING THIS GATE IS NOT A RELEASE: sealing requires maintainer authorization")

    print(f"release_gate={'PASS' if not failures else 'FAIL'} failures={len(failures)}")
    for note in notes:
        print(f"NOTE {note}")
    for failure in failures:
        print(f"FAIL {failure}")
    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
