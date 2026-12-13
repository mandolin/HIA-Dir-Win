# <lang>
# <zh-CN>从 commands.json 生成命令帮助页，确保可发现性与注册表同源。
# 设计依据：W-hid-P25、ADR-0006（中文优先双语）。</zh-CN>
# <en>Generate the command help page from the registry.</en>
# </lang>
"""Generate the bilingual command help page from commands.json."""

import json
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
REGISTRY = REPO / "commands.json"
OUTPUT = REPO / "docs" / "commands.md"


def main() -> int:
    data = json.loads(REGISTRY.read_text(encoding="utf-8"))
    commands = data["commands"]
    lines = [
        "# 命令与快捷键",
        "",
        "本页由 `commands.json` 生成，请勿手改（W-hid-P25）。中文优先，附英文。",
        "",
        "| 快捷键 | 命令 | Command |",
        "| --- | --- | --- |",
    ]
    for c in commands:
        lines.append(f"| `{c['key']}` | {c['zh']} | {c['en']} |")
    lines += [
        "",
        "## 说明",
        "",
        "- 焦点在窗格内时快捷键生效；鼠标点击窗格可切换焦点。",
        "- `Ctrl+Shift+Tab` 返回上一窗格，`Ctrl+Tab` 前进。",
        "- `Esc` 退出即时过滤与搜索/比较结果视图。",
        "",
    ]
    OUTPUT.write_text("\n".join(lines), encoding="utf-8")
    print(f"commands={len(commands)} generated={OUTPUT.relative_to(REPO)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
