# <lang>
# <zh-CN>生成皮肤候选主题包：从内置主题派生 3 套扩展皮肤，
# 输出完整 primitive + metric 的 theme.json，不含 semantic（ADR-0008）。
# 设计依据：W-hid-P16。</zh-CN>
# <en>Generate skin candidate theme packs from built-in palettes.</en>
# </lang>
"""Generate three extended skin theme packs from built-in palettes."""

import json
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
OUT = REPO / "theme-packs"
OUT.mkdir(exist_ok=True)

BASE_PRIMITIVES = {
    "slate.50": "#f8fafc", "slate.100": "#f1f5f9", "slate.200": "#e2e8f0",
    "slate.300": "#cbd5e1", "slate.400": "#94a3b8", "slate.500": "#64748b",
    "slate.600": "#475569", "slate.700": "#334155", "slate.800": "#1e293b",
    "slate.900": "#0f172a", "blue.400": "#60a5fa", "blue.500": "#3b82f6",
    "blue.600": "#2563eb", "red.500": "#ef4444", "amber.500": "#f59e0b",
    "green.500": "#22c55e",
}

DARK_BASE = dict(BASE_PRIMITIVES)

VARIANTS = [
    {
        "id": "hid-high-contrast-light",
        "name": "高对比浅色",
        "dark": False,
        "primitive": {
            **BASE_PRIMITIVES,
            "slate.200": "#cbd5e1",
            "slate.400": "#64748b",
            "slate.600": "#334155",
            "blue.500": "#1d4ed8",
            "blue.400": "#2563eb",
            "blue.600": "#1e3a8a",
        },
        "metric": {"rowHeight": 22, "iconSize": 18},
    },
    {
        "id": "hid-warm-dark",
        "name": "暖灰深色",
        "dark": True,
        "primitive": {
            **DARK_BASE,
            "slate.900": "#1c1917",
            "slate.800": "#292524",
            "slate.700": "#44403c",
            "slate.600": "#57534e",
            "slate.500": "#78716c",
            "slate.50": "#fafaf9",
            "slate.300": "#d6d3d1",
            "blue.500": "#ea580c",
            "blue.400": "#f97316",
            "blue.600": "#c2410c",
        },
        "metric": {"rowHeight": 20, "iconSize": 16},
    },
    {
        "id": "hid-cyan-high-contrast",
        "name": "青蓝高对比",
        "dark": True,
        "primitive": {
            **DARK_BASE,
            "slate.900": "#050f14",
            "slate.800": "#0b1a22",
            "slate.700": "#1e3a44",
            "slate.500": "#67e8f9",
            "slate.50": "#ecfeff",
            "slate.300": "#a5f3fc",
            "blue.500": "#22d3ee",
            "blue.400": "#67e8f9",
            "blue.600": "#06b6d4",
        },
        "metric": {"rowHeight": 21, "iconSize": 17},
    },
]


def main() -> int:
    for variant in VARIANTS:
        path = OUT / f"{variant['id']}.json"
        path.write_text(
            json.dumps(variant, ensure_ascii=False, indent=2) + "\n",
            encoding="utf-8",
        )
        print(f"generated {path.name}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
