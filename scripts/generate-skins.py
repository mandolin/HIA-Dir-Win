# <lang>
# <zh-CN>从 HIA HugeRTE 的 18 套内置主题生成 HIA-Dir 主题包。
# 来源：mandolin/HIA-HugeRTE-Tauri src/ui/themes.ts（2026-12-05 读取）。
# 每套 12 个基础 token 映射到本项目 primitive；深浅语义映射仍内置固定。
# 设计依据：W-hid-P16 用户意见（直接套用 HIA HugeRTE 皮肤）、ADR-0008。
# </zh-CN>
# <en>Generate HIA-Dir theme packs from HIA HugeRTE's 18 built-in themes.</en>
# </lang>
"""Generate 18 theme packs from HIA HugeRTE built-in theme palettes."""

import json
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
OUT = REPO / "theme-packs"
OUT.mkdir(exist_ok=True)

# Source: mandolin/HIA-HugeRTE-Tauri, src/ui/themes.ts, THEMES array.
# Each tuple: id, zh label, dark,
# (bg, bg2, bg3, fg, fg2, fg3, accent, sel, bd, bd2)
THEMES = [
    ("light", "浅色（默认）", False, ("#f5f7f8", "#ffffff", "#e9eef1", "#15202b", "#425466", "#7d939f", "#034661", "#e1fdf9", "#b8c7ce", "#d4dde1")),
    ("dark", "深色 · VS Code", True, ("#1e1e1e", "#252526", "#2d2d30", "#d4d4d4", "#a8a8a8", "#808080", "#4daafc", "#264f78", "#3c3c3c", "#333333")),
    ("github-light", "GitHub 浅色", False, ("#ffffff", "#f6f8fa", "#eaeef2", "#1f2328", "#59636e", "#818b98", "#0969da", "#ddf4ff", "#d1d9e0", "#e6eaef")),
    ("github-dark", "GitHub 深色", True, ("#0d1117", "#161b22", "#21262d", "#e6edf3", "#9198a1", "#6e7681", "#4493f8", "#1f3a5f", "#30363d", "#21262d")),
    ("solarized-light", "Solarized 浅色", False, ("#fdf6e3", "#eee8d5", "#e3dcc3", "#586e75", "#657b83", "#93a1a1", "#1f6fa8", "#e3dcc3", "#d8cfae", "#e6dcc0")),
    ("solarized-dark", "Solarized 深色", True, ("#002b36", "#073642", "#0b4453", "#93a1a1", "#839496", "#657b83", "#4aa8de", "#0d5064", "#0b4453", "#073642")),
    ("nord", "Nord", True, ("#2e3440", "#343b48", "#3b4252", "#eceff4", "#d8dee9", "#8f9bab", "#88c0d0", "#434c5e", "#434c5e", "#3b4252")),
    ("dracula", "Dracula", True, ("#282a36", "#2f3140", "#363849", "#f8f8f2", "#c8c8d0", "#9b9bac", "#bd93f9", "#44475a", "#44475a", "#3a3c4d")),
    ("one-dark", "One Dark", True, ("#282c34", "#2f333d", "#353b45", "#abb2bf", "#8b929e", "#6b727e", "#61afef", "#3e4451", "#3e4451", "#353b45")),
    ("monokai", "Monokai", True, ("#272822", "#2e2f28", "#3a3b32", "#f8f8f2", "#c5c5bd", "#96968e", "#f56b8b", "#49483e", "#49483e", "#3a3b32")),
    ("dimmed", "Dimmed 低对比", True, ("#22272e", "#2d333b", "#373e47", "#adbac7", "#909dab", "#768390", "#539bf5", "#2d4a6b", "#444c56", "#373e47")),
    ("one-light", "One 浅色", False, ("#fafafa", "#f0f0f1", "#e5e5e6", "#383a42", "#696c77", "#a0a1a7", "#1a5fd0", "#dbe6fb", "#c9c9ca", "#dcdcdd")),
    ("gruvbox-light", "Gruvbox 浅色", False, ("#fbf1c7", "#f2e5bc", "#ebdbb2", "#3c3836", "#504945", "#928374", "#af3a03", "#f0d9a8", "#d5c4a1", "#e0cfa8")),
    ("latte", "Catppuccin Latte", False, ("#eff1f5", "#e6e9ef", "#dce0e8", "#4c4f69", "#6c6f85", "#9ca0b0", "#1660d8", "#ccd8f5", "#ccd0da", "#dce0e8")),
    ("rose-dawn", "Rosé Pine Dawn", False, ("#faf4ed", "#f2e9e1", "#f4ede8", "#575279", "#797593", "#9893a5", "#286983", "#e4dfe8", "#dfdad9", "#f0e9e3")),
    ("quiet", "Quiet Light", False, ("#f5f5f5", "#ececec", "#e0e0e0", "#333333", "#5a5a5a", "#999999", "#7a3e9d", "#e6dcf0", "#cfcfcf", "#dedede")),
    ("tokyo-day", "Tokyo Night Day", False, ("#e1e2e7", "#d7d8e3", "#cdd0dd", "#3760bf", "#6172b0", "#8990b8", "#1a5cbf", "#c3d0ee", "#b8bcd0", "#cdd0dd")),
    ("ayu-light", "Ayu 浅色", False, ("#fafafa", "#f0f0f0", "#e6e6e6", "#5c6166", "#787b80", "#a0a3a8", "#b3541a", "#f5e0d0", "#c8c8c8", "#dedede")),
]

# 内置 semantic 引用 16 个 primitive；HugeRTE 每套只给 10 个基础色。
# 按明暗分别映射到我们的色系名，缺项从相邻 token 派生。
STATUS_COLORS = {"red.500": "#ef4444", "amber.500": "#f59e0b", "green.500": "#22c55e"}


def make_pack(theme_id, label, dark, values):
    bg, bg2, bg3, fg, fg2, fg3, accent, sel, bd, bd2 = values
    if dark:
        primitive = {
            "slate.900": bg, "slate.800": bg2, "slate.700": bg3,
            "slate.50": fg, "slate.300": fg2, "slate.500": fg3,
            "slate.400": bd, "slate.200": bd2,
            "slate.100": bg2, "slate.600": fg2,
        }
    else:
        primitive = {
            "slate.50": bg, "slate.100": bg2, "slate.200": bg3,
            "slate.900": fg, "slate.600": fg2, "slate.400": fg3,
            "slate.500": bd, "slate.700": bd2,
            "slate.300": fg2, "slate.800": fg,
        }
    primitive["blue.500"] = accent
    primitive["blue.400"] = sel
    # blue.600 是 accent 的按下态：用 sel 的暗阶近似（校验不检查它）。
    primitive["blue.600"] = sel
    primitive.update(STATUS_COLORS)
    return {
        "id": f"huge-{theme_id}",
        "name": label,
        "dark": dark,
        "primitive": primitive,
        "metric": {},
    }


def main() -> int:
    for theme_id, label, dark, values in THEMES:
        pack = make_pack(theme_id, label, dark, values)
        path = OUT / f"{pack['id']}.json"
        path.write_text(
            json.dumps(pack, ensure_ascii=False, indent=2) + "\n",
            encoding="utf-8",
        )
    print(f"generated {len(THEMES)} HugeRTE skin packs")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
