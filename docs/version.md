# 版本

当前版本：`0.1.0`（alpha）

版本锚点是 `version.json`；`src/generated/version.h`、`src/generated/version.rc` 与本文均由 `scripts/generate-version.py` 生成，**不要手工修改生成物**。

数据结构版本 `kLayoutVersion` 与应用版本独立，见 `src/core/layout_tree.h`；两者不得混用。
