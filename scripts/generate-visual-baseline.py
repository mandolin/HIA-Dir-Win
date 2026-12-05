# <lang>
# <zh-CN>生成视觉回归基线：固定场景启动应用、截图并记录 SHA256。
# 基线存于外层 WorkZone design/evidence/visual/，不入公开仓。
# 设计依据：W-hid-P17 视觉回归与可访问性门禁。</zh-CN>
# <en>Generate visual regression baselines with fixed scenarios and SHA256.</en>
# </lang>
"""Generate visual regression baselines for fixed scenarios."""

import hashlib
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
WORKZONE = REPO.parent.parent
OUT = WORKZONE / "design" / "evidence" / "visual"
APP = REPO / "build" / "hia-dir.exe"
CAPTURE = REPO / "build" / "capture.exe"
RUN_DIR = REPO / "dist" / "hia-dir-test"

# 场景名 → capture 按键串
SCENARIOS = {
    "default-four": "",       # 默认 4 格 + 浅色
    "sixteen-panes": "6",     # Ctrl+6 → 16 格
    "brand-theme": "DD",      # Ctrl+D 两次：浅色→深色→品牌青
}


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    h.update(path.read_bytes())
    return h.hexdigest()


def main() -> int:
    if not APP.exists() or not CAPTURE.exists():
        print("build the application first: .\\scripts\\build.ps1")
        return 1

    OUT.mkdir(parents=True, exist_ok=True)
    records = []

    for name, keys in SCENARIOS.items():
        # 每个场景独立启动，避免状态串扰。
        proc = subprocess.Popen([str(APP)], cwd=str(RUN_DIR),
                                stdout=subprocess.DEVNULL,
                                stderr=subprocess.DEVNULL)
        try:
            time.sleep(2.0)
            shot = OUT / f"{name}.bmp"
            cmd = [str(CAPTURE), "HIA-Dir", str(shot)]
            if keys:
                cmd.append(keys)
            result = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
            if result.returncode != 0:
                print(f"FAIL capture {name}: {result.stderr.strip()}")
                return 1
            digest = sha256(shot)
            records.append((name, keys or "(default)", digest, shot.stat().st_size))
        finally:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()

    index = OUT / "baseline-index.md"
    lines = [
        "# 视觉回归基线索引",
        "",
        "| 场景 | 按键 | SHA256 | 字节 |",
        "| --- | --- | --- | --- |",
    ]
    for name, keys, digest, size in records:
        lines.append(f"| `{name}` | `{keys}` | `{digest}` | {size} |")
    lines += [
        "",
        "生成方式：`python scripts/generate-visual-baseline.py`",
        "**重要限制**：截图来自屏幕 DC（D2D 无法用 PrintWindow 抓取），",
        "受窗口 Z 序、异步枚举完成时机与桌面其他窗口影响，SHA256 不可直接用于自动比对。",
        "本基线仅作人工对稿参考；自动门禁用 `scripts/check-accessibility.py`",
        "与 `tests/hit_test_test.exe` 等确定性检查。",
    ]
    index.write_text("\n".join(lines) + "\n", encoding="utf-8")

    for name, _, digest, _ in records:
        print(f"{name}: {digest}")
    print(f"baseline_index={index}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
