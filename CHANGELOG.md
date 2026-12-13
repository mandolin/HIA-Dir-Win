# CHANGELOG

所有版本从 `version.json` 单一锚点派生。 Semantic Versioning `MAJOR.MINOR.PATCH`；已发布基线的本地修正用 `-fix.N`。0.x 为 alpha，不承诺向后兼容。

## 0.1.0 — 2026-12-05（已发布）

当前工作线，累计完成：

- 核心骨架：四窗格布局、批量枚举、快照与搜索/比较（`W-hid-P1`–`W-hid-P7`）
- 文档与站点：双语文档体系、生成站点与链接检查（`W-hid-P8`–`W-hid-P13`）
- 主题体系：三层 token、18 套 HIA HugeRTE 皮肤、受控作用域、品牌与自定义边界（`W-hid-P14`–`W-hid-P18`）
- 质量治理：性能基准链、L0/L1/L2 门禁与 CI、文件操作回归矩阵（`W-hid-P19`–`W-hid-P21`）
- 版本治理：单一版本锚点与一致性门禁（`W-hid-P22`）

发布产物：便携 ZIP 与安装 EXE 已在公开仓 Release 发布，SHA-256 见发布说明。发布门禁、独立环境冒烟、回滚手册均已完成（`W-hid-P24`、`W-hid-P33`）。

## 版本线与数据结构版本

应用版本在此文件与 `version.json` 维护。`kLayoutVersion`（`src/core/layout_tree.h`）是持久化数据格式版本，独立演进，不随应用版本递增。两者不得混用。
