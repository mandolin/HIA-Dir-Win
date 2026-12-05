# 文档走查记录

| 字段 | 内容 |
| --- | --- |
| 日期 | 2026-12-04 |
| 工作项 | `W-hid-P10` |
| 目的 | 验证"按文档逐步执行能走通"，保留真实命令与结果 |
| 环境 | PowerShell 7，Intel N150 / Windows 11 |

## 1. 走查 1：注释 gate 单独运行

**文档入口**：`docs/developer.md` §构建 → `check-comment-profile.ps1`

```powershell
cd C:\Project\HIA-Dir\prjs\HIA-Dir-Win
.\scripts\check-comment-profile.ps1
```

**真实输出**：

```text
checked=25 passed=25 failed=0
all comment profiles passed
```

**结论**：通过。gate 输出真实计数与失败列表，不静默兜底。

## 2. 走查 2：构建（含 gate 与全部单测）

**文档入口**：`docs/developer.md` §构建

```powershell
.\scripts\build.ps1 -TestOnly
```

**真实输出（节选）**：

```text
=== bilingual comment profile gate ===
checked=25 passed=25 failed=0
all comment profiles passed
=== layout engine test ===
failures=0
=== file operation contract tests ===
failures=0
=== operation queue tests ===
failures=0
=== hit test ===
failures=0
=== search and compare tests ===
failures=0
perf_tool=...\build\enum_perf.exe
copy_perf_tool=...\build\copy_perf.exe
search_perf_tool=...\build\search_perf.exe
test-only done
```

**结论**：通过。gate 在编译前运行，所有测试套件 failures=0。

## 3. 走查 3：文档入口齐备

**文档入口**：`docs/developer.md` §文档生成 / 检查入口

```powershell
Get-ChildItem docs -Filter *.md | Select-Object -ExpandProperty Name
```

**真实输出**：

```text
comment-examples.md
developer.md
glossary.md
usage.md
```

**结论**：通过。四个入口齐备，且 `developer.md` 明确登记"无 HTML/PDF 生成器"。

## 4. 走查 4：新维护者按样例写注释

**文档入口**：`docs/comment-examples.md` §2 文件头

**方法**：取 `src/core/layout_tree.h` 的真实头块，对照样例逐项检查：

| 检查项 | 样例要求 | 实际 |
| --- | --- | --- |
| `<lang>` 块 | 文件前 20 行 | 第 1 行 |
| 顺序 | `<zh-CN>` 在 `<en>` 前 | 符合 |
| 设计依据 | 中文段含 `design/...` | `design/software/layout-model.md §2` |
| 工程代号 | 写全称 | 未涉及 |

**结论**：通过。样例与真实源码一致，新维护者可按此复现。

## 5. 走查 5：术语一致性

**文档入口**：`docs/glossary.md`

抽查 `docs/usage.md` 与 `docs/developer.md` 中的术语：

| 概念 | 术语表 | 文档实际 | 一致 |
| --- | --- | --- | --- |
| 窗格 | pane | pane / 窗格 | ✅ |
| 分隔条 | splitter | 分隔条 / splitter | ✅ |
| 即时过滤 | instant filter | 即时过滤 | ✅ |
| 异步枚举器 | async enumerator | `AsyncEnumerator` | ✅ |
| 工程代号 | 全称 | `W-hid-P7` 等全称 | ✅ |

**结论**：通过。

## 6. 未走查项

| 项 | 原因 |
| --- | --- |
| UI 交互走查（Ctrl+F / 比较 / 拖动） | 已在 `W-hid-P4`–`W-hid-P7` 用截图工具验证，证据在各 closeout |
| 真实安装/分发流程 | `W-hid-P5` 非目标，后续周期 |
| 官网构建 | `W-hid-P11` 承接，当前不存在 |

## 7. 结论

按 `docs/usage.md` 与 `docs/developer.md` 的入口逐步执行，5 项走查全部得到预期结果。文档"按步骤能走通"的验收口径成立。
