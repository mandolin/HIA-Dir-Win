# <lang>
# <zh-CN>可访问性本地门禁：检查主题对比度证据、快捷键文档与代码绑定一致性。
# 只读检查，输出真实结果，失败即返回非零退出码。
# 设计依据：W-hid-P17、ADR-0008 §4、ADR-0006 键盘可达要求。
# </zh-CN>
# <en>Local accessibility gate: theme contrast evidence and keyboard binding
# consistency between docs and code.</en>
# </lang>
"""Local accessibility gate for HIA-Dir."""

import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent

# 使用说明中承诺的快捷键 → main.cpp 中必须出现的绑定标记。
KEY_BINDINGS = {
    "Ctrl+1": "'1'",
    "Ctrl+2": "'2'",
    "Ctrl+4": "'4'",
    "Ctrl+8": "'8'",
    "Ctrl+6": "'6'",
    "Ctrl+Tab": "VK_TAB",
    "Ctrl+T": "'T'",
    "Ctrl+S": "'S'",
    "Ctrl+D": "'D'",
    "Ctrl+G": "'G'",
    "Ctrl+H": "'H'",
    "Ctrl+F": "'F'",
    "Ctrl+V": "'V'",
    "Delete": "VK_DELETE",
    "Esc": "VK_ESCAPE",
}


def main() -> int:
    failures = []

    # 1. 快捷键文档与代码绑定一致。
    usage = (REPO / "docs" / "usage.md").read_text(encoding="utf-8")
    main_cpp = (REPO / "src" / "main.cpp").read_text(encoding="utf-8")
    for key, marker in KEY_BINDINGS.items():
        if key not in usage:
            failures.append(f"documented shortcut missing: {key}")
        if marker not in main_cpp:
            failures.append(f"binding missing in main.cpp: {key} ({marker})")

    # 2. 主题对比度证据：18 套主题包必须存在且声明 dark。
    packs = sorted((REPO / "theme-packs").glob("huge-*.json"))
    if len(packs) != 18:
        failures.append(f"expected 18 theme packs, found {len(packs)}")
    for pack in packs:
        text = pack.read_text(encoding="utf-8")
        if '"dark"' not in text:
            failures.append(f"theme pack lacks dark flag: {pack.name}")
        if '"semantic"' in text:
            failures.append(f"theme pack must not contain semantic: {pack.name}")

    # 3. 焦点与选中可区分：代码必须同时有描边与背景色。
    renderer = (REPO / "src" / "render" / "renderer.cpp").read_text(encoding="utf-8")
    if "DrawRectangle(row, brush_, metrics.focus_ring_width)" not in renderer:
        failures.append("focus outline rendering not found")
    if "selected_frns.find(record.frn)" not in renderer:
        failures.append("selection background rendering not found")

    # 4. 品牌一致性（W-hid-P18）：
    #    B1 窗口标题固定；B3 皮肤只来自 huge-*；B5/B7 不分发字体/图标。
    if 'L"HIA-Dir-Window"' not in main_cpp:
        failures.append("B1: window class HIA-Dir-Window not found")
    if 'L"HIA-Dir"' not in main_cpp:
        failures.append("B1: window title HIA-Dir not found")

    theme_pack_dir = REPO / "theme-packs"
    unexpected = [p.name for p in theme_pack_dir.glob("*.json")
                  if not p.name.startswith("huge-")]
    if unexpected:
        failures.append(f"B3: non-HugeRTE theme packs: {unexpected}")

    font_like = [p.name for p in (REPO / "assets").glob("*")
                 if p.suffix.lower() in {".ttf", ".otf", ".woff", ".woff2"}] \
        if (REPO / "assets").exists() else []
    if font_like:
        failures.append(f"B5: distributed font files need license record: {font_like}")
    if "CreateFontW" in main_cpp and "Segoe" in main_cpp:
        failures.append("B7: hardcoded third-party font family found")

    print(f"shortcuts_checked={len(KEY_BINDINGS)} theme_packs={len(packs)}")
    if failures:
        for failure in failures:
            print(f"FAIL {failure}")
        print(f"failures={len(failures)}")
        return 1

    print("all accessibility checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
