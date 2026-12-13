# <lang>
# <zh-CN>版本一致性门禁：核对 version.json 单一锚点与生成头、文档、
# CHANGELOG 是否一致，并检查生成物未被手工修改。只读，失败返回非零。
# 设计依据：C-hid-P4 共同目标 §4、W-hid-P22。</zh-CN>
# <en>Version consistency gate across anchor, generated header, docs and changelog.</en>
# </lang>
"""Check version consistency across the single source and its consumers."""

import json
import re
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
ANCHOR = REPO / "version.json"
HEADER = REPO / "src" / "generated" / "version.h"
DOC = REPO / "docs" / "version.md"
CHANGELOG = REPO / "CHANGELOG.md"
GENERATOR = REPO / "scripts" / "generate-version.py"
VERSION_RC = REPO / "src" / "generated" / "version.rc"


def main() -> int:
    failures = []
    if not ANCHOR.exists():
        print("FAIL version anchor missing")
        return 1
    anchor = json.loads(ANCHOR.read_text(encoding="utf-8"))
    version = anchor.get("version", "")
    if not re.match(r"^\d+\.\d+\.\d+(?:-fix\.\d+)?$", version):
        print(f"FAIL invalid version in anchor: {version!r}")
        return 1

    # 生成物是否由锚点重新生成后保持一致（检测手改）。
    before_header = HEADER.read_bytes() if HEADER.exists() else b""
    before_doc = DOC.read_bytes() if DOC.exists() else b""
    before_rc = VERSION_RC.read_bytes() if VERSION_RC.exists() else b""
    result = subprocess.run([sys.executable, str(GENERATOR)],
                            capture_output=True, text=True, timeout=30)
    if result.returncode != 0:
        print(f"FAIL generator: {result.stderr.strip()}")
        return 1
    if not HEADER.exists() or not DOC.exists() or not VERSION_RC.exists():
        print("FAIL generator did not produce artifacts")
        return 1
    if HEADER.read_bytes() != before_header:
        failures.append("version.h differs from generated output (hand-edited?)")
    if DOC.read_bytes() != before_doc:
        failures.append("docs/version.md differs from generated output (hand-edited?)")
    if VERSION_RC.read_bytes() != before_rc:
        failures.append("version.rc differs from generated output (hand-edited?)")

    header_text = HEADER.read_text(encoding="utf-8")
    expected = f'#define HID_VERSION_STRING L"{version}"\n'
    if expected not in header_text:
        failures.append(f"header version mismatch: expected {expected.strip()}")

    doc_text = DOC.read_text(encoding="utf-8")
    if f"`{version}`" not in doc_text:
        failures.append("docs/version.md does not mention anchor version")

    if not CHANGELOG.exists():
        failures.append("CHANGELOG.md missing")
    else:
        log = CHANGELOG.read_text(encoding="utf-8")
        if f"## {version} " not in log:
            failures.append(f"CHANGELOG.md has no entry for {version}")

    # 数据结构版本不得作为锚点字段混入（说明文字中出现不算）。
    if "kLayoutVersion" in anchor:
        failures.append("anchor must not define kLayoutVersion (separate concern)")

    print(f"anchor_version={version}")
    if failures:
        for failure in failures:
            print(f"FAIL {failure}")
        print(f"failures={len(failures)}")
        return 1
    print("version consistency OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
