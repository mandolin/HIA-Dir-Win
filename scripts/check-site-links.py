# <lang>
# <zh-CN>站点链接检查：验证 manifest 单一来源生成的页面内部链接
# 在目标语言目录均存在，避免 Portal 曾出现的 404。只读，不修改产物。
# 设计依据：C-hid-P2 风险与开放问题、W-hid-P11 测试与复核。</zh-CN>
# <en>Static site link checker. Read-only, verifies internal links exist.</en>
# </lang>
"""Check that all internal links in generated pages resolve."""

import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
DIST = REPO / "site" / "dist"


def main() -> int:
    pages = sorted(p for p in DIST.rglob("*.html") if p.parent != DIST)
    missing = []
    checked = 0

    for page in pages:
        text = page.read_text(encoding="utf-8")
        for href in re.findall(r'href="([^"]+)"', text):
            if href.startswith(("http://", "https://", "mailto:")):
                continue
            if href.startswith("#"):
                continue
            target = (page.parent / href).resolve()
            checked += 1
            if not target.exists():
                missing.append(f"{page.relative_to(DIST)} -> {href}")

    print(f"pages={len(pages)} links_checked={checked} missing={len(missing)}")
    for item in missing:
        print(f"MISSING {item}")

    if missing:
        return 1
    print("all internal links resolve")
    return 0


if __name__ == "__main__":
    sys.exit(main())
