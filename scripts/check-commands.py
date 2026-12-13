# <lang>
# <zh-CN>命令注册表一致性检查：核对 commands.json 的 ID/快捷键唯一性，
# 以及 docs/usage.md 与 src/main.cpp 是否覆盖注册表。只读，失败非零退出。
# 设计依据：W-hid-P25、C-hid-P5 共同目标 §1。</zh-CN>
# <en>Consistency check for the command registry.</en>
# </lang>
"""Check command registry uniqueness and doc/code coverage."""

import json
import sys
from collections import Counter
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
REGISTRY = REPO / "commands.json"
USAGE = REPO / "docs" / "usage.md"
MAIN = REPO / "src" / "main.cpp"


def main() -> int:
    failures = []
    data = json.loads(REGISTRY.read_text(encoding="utf-8"))
    commands = data.get("commands", [])
    if not commands:
        print("FAIL no commands in registry")
        return 1

    ids = [c["id"] for c in commands]
    keys = [c["key"] for c in commands]
    for label, values in (("id", ids), ("key", keys)):
        dupes = [v for v, n in Counter(values).items() if n > 1]
        if dupes:
            failures.append(f"duplicate {label}: {dupes}")

    usage = USAGE.read_text(encoding="utf-8") if USAGE.exists() else ""
    main_cpp = MAIN.read_text(encoding="utf-8") if MAIN.exists() else ""
    missing_doc = [c["key"] for c in commands if f"`{c['key']}`" not in usage]
    if missing_doc:
        failures.append(f"missing in docs/usage.md: {missing_doc}")

    # code_marker 重复是允许的（如 Ctrl+F 与 Ctrl+Shift+F 都含 'F'），
    # 只检查每个命令的标记确实存在于实现中。
    missing_code = [f"{c['id']}:{c['code_marker']}" for c in commands
                    if c["code_marker"] not in main_cpp]
    if missing_code:
        failures.append(f"missing binding marker in main.cpp: {missing_code}")

    print(f"commands={len(commands)} unique_ids={len(set(ids))} unique_keys={len(set(keys))}")
    if failures:
        for f in failures:
            print(f"FAIL {f}")
        print(f"failures={len(failures)}")
        return 1
    print("command registry OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
