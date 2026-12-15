# CHANGELOG

所有版本从 `version.json` 单一锚点派生。 Semantic Versioning `MAJOR.MINOR.PATCH`；已发布基线的本地修正用 `-fix.N`。0.x 为测试版，不承诺向后兼容。

## 0.1.1 — 2026-12-06（测试版候选）

`C-hid-P6-S1` 打磨周期的首个试用候选。在 `0.1.0` 基础上累计：

- 命令注册表单一来源（20 条），门禁覆盖从 15 扩到 20
- 通配符搜索与比较差异导航
- 插件宿主首证（manifest / 权限 / 隔离 / 审计），ADR-0010 已通过
- 18 套 HugeRTE 主题包随产物分发
- 试用检查清单：`design/software/trial-checklist.md`

本版用于用户实机试用与打磨反馈；主题 UI 选择器与多语言运行时切换在后续打磨中完成。

### 0.1.1 修正（用户实机反馈）

修复 `Ctrl+1/2/4/8/6` 连续切换窗格布局后停止响应并闪退（`0xC0000409` fastfail）：

- **根因 1**：`DirectoryWatcher::Watch` 路径变化时直接覆盖 `unique_ptr<WatchEntry>`，销毁了仍 `joinable` 的 `std::thread`，触发 `std::terminate`。改为先 `stop + CancelIo + join` 旧线程再替换（`StopEntryLocked`）。
- **根因 2**：视图过滤缓存按快照裸指针判断失效；布局切换时快照释放后堆地址被复用，旧索引访问新快照越界。改为按快照 `revision` 判断失效；同时清理结果模式的悬空快照指针。
- 新增 `watcher_lifecycle_test.exe`（40 次快速换路径 + 析构）与 33 项快照 revision 回归测试。
- 进程级实测：30 次连续布局切换 + 25 次叠加筛选，进程存活。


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
