# 双语 ROP 注释样例

| 字段 | 内容 |
| --- | --- |
| 适用 | `prjs/HIA-Dir-Win` 全部 `.cpp`/`.h` 源码 |
| 规则来源 | `dev/adr/ADR-0007`（外层 WorkZone）、本仓 `AGENTS.md` |
| 检查 gate | `scripts/check-comment-profile.ps1`，已接入 `scripts/build.ps1` |

## 1. 总原则

| 项 | 要求 |
| --- | --- |
| 顺序 | 中文在前，英文紧随 |
| 语言标签 | `<zh-CN>` / `<en>`，与 ADR-0006 的 BCP 47 一致 |
| 设计依据 | 中文段必须含可追溯标记：`design/...`、`ADR-...`、`W-hid-...` 或"契约" |
| 工程代号 | 每次写全称，不写 `P4`、`W-P4` 之类缩写 |
| 用户可见字符串 | 不内嵌在业务代码，走资源表（ADR-0006 §2） |
| 不臆造 | 不写"由 Documentation Sys 生成"之类工具链声明（ADR-0007） |

## 2. 文件头（每个源码文件必须有）

真实示例，来自 `src/core/layout_tree.h`：

```cpp
// <lang>
// <zh-CN>窗格布局引擎：二叉分割树的定义与操作。
// 分割树是 HIA-Dir 多窗格能力的基础数据结构：每个节点要么是窗格（Pane），
// 要么是分割（Split，恰好两个子节点）。任意 N 格布局都可递归表达。
// 设计依据：design/software/layout-model.md §2。</zh-CN>
// <en>Pane layout engine: binary split tree definition and operations.
// Design reference: design/software/layout-model.md §2.</en>
// </lang>
#pragma once
```

**gate 检查**：`<lang>` 块存在、`<zh-CN>` 在 `<en>` 之前、中文段含 `design/`。

## 3. 结构体 / 类

字段级说明写在结构设计依据之后。用中文说明约束，英文只做对应翻译。

```cpp
// <lang>
// <zh-CN>窗格状态：每个窗格独立持有路径、标签、排序、筛选、视图、树与选中。
// 焦点是全局唯一的，不属于 PaneState。
// 设计依据：design/software/layout-model.md §2.3、§2.0。</zh-CN>
// <en>Per-pane state: path, tabs, sort, filter, view, tree and selection.
// Focus is global and intentionally not part of PaneState.</en>
// </lang>
struct PaneState {
    PaneId id = kInvalidPane;              // 稳定标识，跨布局变化保留
    std::wstring filter_text;              // 窗格级筛选，不含用户可见提示文案
    std::unordered_set<std::uint64_t> selected_frns;  // FRN 键，跨重命名稳定
};
```

## 4. 函数

在函数上方用简短 `<lang>` 块说明职责、边界与失败语义。**不要**只写"获取/设置"之类无信息量的注释。

```cpp
// <lang>
// <zh-CN>执行一次操作。同步执行，调用方负责放到后台线程。
// 返回完整报告；每个失败项都有明确 reason 与 detail，不静默跳过。
// 契约依据：design/software/file-operations-contract.md §4。</zh-CN>
// <en>Execute one operation synchronously; caller moves it to a worker
// thread. Every failure is recorded with an explicit reason.</en>
// </lang>
OperationReport ExecuteOperation(/* ... */);
```

## 5. 常量与枚举

常量说明"为什么是这个值"，而不是"这个值是什么"。

```cpp
// <lang>
// <zh-CN>布局格式版本，用于持久化后的迁移。
// 设计依据：design/software/layout-model.md §2（序列化前缀格式）。</zh-CN>
// <en>Layout format version for migration after persistence.</en>
// </lang>
constexpr std::uint32_t kLayoutVersion = 1;
```

## 6. 跨平台 / ABI 边界

必须写明平台假设与不做什么，避免后续维护者误用。

```cpp
// <lang>
// <zh-CN>批量枚举实现。用 GetFileInformationByHandleEx(FileIdBothDirectoryInfo)
// 一次读多条记录，避免逐条 FindNextFile + malloc。
// 选 FileIdBothDirectoryInfo 而非 FileFullDirectoryInfo：前者含 FileId（FRN），
// 是选中状态跨重命名保持稳定的关键。
// 设计依据：design/software/view-modes.md §5、ADR-0004。</zh-CN>
// <en>Batched directory enumeration with FRN. Design reference:
// design/software/view-modes.md §5, ADR-0004.</en>
// </lang>
```

## 7. 后台线程与 UI 边界

本项目铁律：后台线程只写全局结果或线程安全容器，UI 变更只在 WM_TIMER 中完成。注释必须点明这一点。

```cpp
// <lang>
// <zh-CN>后台操作队列实现。进度写入原子变量，UI 轮询读取；
// 冲突询问通过回调传入（首版默认 OverwriteAll，UI 对话框在后续接入）。
// 设计依据：design/software/file-operations-contract.md §5。</zh-CN>
// <en>Background operation queue. Progress lives in atomics; the UI thread
// polls it. Design reference: contract §5.</en>
// </lang>
```

## 8. 反例（不要这样写）

| 反例 | 问题 |
| --- | --- |
| `// 获取布局` | 无设计依据，gate 会失败 |
| `<en>` 写在 `<zh-CN>` 前面 | 顺序错误，gate 会失败 |
| 中文段只有"实现布局引擎" | 无可追溯标记，gate 会失败 |
| `// 由 Documentation Sys 生成` | 臆造工具链能力，违反 ADR-0007 |
| `// W-P4 中实现` | 工程代号未写全称 |

## 9. 如何验证自己的注释

```powershell
cd C:\Project\HIA-Dir\prjs\HIA-Dir-Win
.\scripts\check-comment-profile.ps1        # 单独检查
.\scripts\build.ps1 -TestOnly              # 构建时自动检查，失败即中止
```

gate 输出真实通过/失败列表，不静默兜底。当前结果：25 个源码文件全部通过。
