# <lang>
# <zh-CN>性能样本生成器：在指定目录创建 N 个文件，供 B1/B2 枚举基准使用。
# 默认 10000 文件用于冒烟；P0 基线 10 万、扩展档 100 万需显式指定。
# 设计依据：ADR-0004 分档门禁与 W-hid-P19 样本说明要求。
# </zh-CN>
# <en>Generate a reproducible file corpus for B1/B2 enumeration benchmarks.</en>
# </lang>
"""Generate a reproducible file corpus for performance benchmarks."""

import argparse
import sys
import time
from pathlib import Path


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("directory", help="target directory (created if missing)")
    parser.add_argument("--count", type=int, default=10000,
                        help="number of files (default 10000)")
    parser.add_argument("--subdirs", type=int, default=1,
                        help="split files across N subdirectories")
    ns = parser.parse_args()

    if ns.count <= 0 or ns.subdirs <= 0:
        print("count and subdirs must be positive")
        return 1

    root = Path(ns.directory).resolve()
    root.mkdir(parents=True, exist_ok=True)

    t0 = time.perf_counter()
    created = 0
    for i in range(ns.count):
        # subdirs=1 应平铺到 root，便于只枚举顶层的基准工具使用。
        sub = root if ns.subdirs == 1 else root / f"d{i % ns.subdirs:04d}"
        if sub != root:
            sub.mkdir(exist_ok=True)
        path = sub / f"file_{i:08d}.txt"
        if not path.exists():
            # 空文件即可：枚举成本来自目录项数量，不是文件大小。
            path.touch()
        created += 1

    elapsed = time.perf_counter() - t0
    print(f"root={root}")
    print(f"files={created} subdirs={ns.subdirs}")
    print(f"generate_seconds={elapsed:.2f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
