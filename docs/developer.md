# HIA-Dir 开发者说明（骨架）

适用版本：`W-hid-P4` 骨架。技术栈：C++20 + Win32 + D2D/DirectWrite。

## 目录结构

```text
src/
  main.cpp              窗口、消息循环、快捷键、演示数据装配
  core/
    layout_tree.h/.cpp  二叉分割树、预设、序列化、焦点路由
    pane_state.h/.cpp   窗格状态、工作区对账
    snapshot.h/.cpp     批量目录枚举到扁平快照
  ui/
    theme.h/.cpp        三层主题 token、对比度校验
  render/
    renderer.h/.cpp     D2D 渲染器
tests/
  layout_tree_test.cpp  核心模块单测
  enum_perf.cpp         枚举性能测量
  enum_perf_full.cpp    对照：FileFullDirectoryInfo
  capture.cpp           窗口截图（屏幕 DC，用于 D2D 视觉验证）
scripts/
  build.ps1             构建脚本（MSVC 直接编译，无 cmake）
```

## 构建

```powershell
.\scripts\build.ps1 -TestOnly   # 注释 gate + 核心单测 + 性能工具
.\scripts\build.ps1             # 加上应用
.\scripts\check-comment-profile.ps1  # 单独运行注释 gate
```

构建第一步是双语 ROP 注释 gate：检查 `src/` 下每个 `.cpp`/`.h` 的 `<lang>` 块、双语齐备、顺序与中文段的可追溯设计依据。失败即中止，输出真实失败文件列表。规则见外层 WorkZone `dev/adr/ADR-0007`。

脚本自动设置 `INCLUDE`/`LIB`/`PATH`，无需 `vcvars64.bat`。产物在 `build/`。

## 核心设计

### 分割树（`layout_tree`）

二叉结构：节点要么是 `Pane`，要么是 `Split`（恰好两个子节点）。`Split.ratio` 控制首子节点占比（夹到 0.10–0.90）。8 个预设都由递归构造，无特判。

`serialize()` / `deserialize()` 使用前缀格式：`v1;H:5000;P0;P1;V:5000;P2;P3;`。版本字段供后续迁移。

`navigate_focus()` 按深度优先（视觉顺序）循环焦点。

### 窗格状态（`pane_state`）

每个 `PaneState` 持有路径/标签/排序/筛选/视图/树/选中。选中以 **FRN**（文件引用号）为键，跨重命名保持稳定。焦点是全局的，不在 PaneState 里。

`Workspace::reconcile_panes()` 在布局变化后保留既有 PaneId 的状态、初始化新增、丢弃移除的。

### 快照（`snapshot`）

`EnumerateDirectory()` 用 `GetFileInformationByHandleEx(FileIdBothDirectoryInfo)` 批量枚举，产出扁平 `FileRecord` 数组 + UTF-16 字符串池。视图只操作索引，不反复分配对象。

**FRN 的代价**：该信息类比 `FileFullDirectoryInfo` 多短名与 FRN 字段，枚举慢约 50%。保留是因为选中稳定性是设计契约。

### 主题（`theme`）

三层：`primitive`（色值）→ `semantic`（角色，不含颜色词）→ `component`。业务代码只引用 `Token` 枚举。`ValidateTheme()` 在加载时检查对比度（正文 ≥4.5:1，焦点环 ≥3:1）。

### 渲染（`renderer`）

`Draw()` 递归遍历分割树，按 ratio 计算每格 bounds。`DrawPane()` 绘制合并行与可见文件行。只绘制 `visible_rows` 条记录（虚拟化）。

**窄窗格降级**：<420px 视图切换折叠为当前项；<240px 全部折叠进 ⋮ 溢出按钮，路径框中段省略。名称列保底 60px。

## 文件操作

`src/core/file_operations.cpp` 实现复制/移动/删除/重命名：

- **冲突判定**：`CompareStringOrdinal(..., TRUE)` 实现 NTFS 大小写等价；不做 Unicode 规范化（ADR-0006）。
- **名称索引**：预建目标目录的大小写不敏感 `unordered_map`，把冲突检测从 O(n²) 降到 O(n)。map 的 value 保存磁盘上的实际大小写，覆盖时用真实名称。
- **权限预检**：操作前创建临时探测文件，失败则整批失败并给明确原因，不逐个试错。
- **删除**：`SHFileOperationW(FOF_ALLOWUNDO)` 进回收站。
- **移动**：`MoveFileExW(MOVEFILE_COPY_ALLOWED)` 同盘走快速重命名路径。
- **失败收口**：每个失败项进入 `OperationReport`，带 `FailureReason` 与系统错误文本，不静默跳过。
- **取消**：`std::atomic<bool>` 标志，语义是"停止后续"，不回滚已完成项。

`src/core/operation_queue.cpp` 把 `ExecuteOperation` 放到工作线程；UI 线程通过 100 ms 定时器轮询原子进度，不阻塞。

`src/ui/hit_test.cpp` 与 renderer 使用相同的几何计算，保证点击位置与绘制位置一致。

性能实测见私有 WorkZone `dev/evidence/W-hid-P5-performance.md`。

## 检索与比较

`src/core/search.cpp`：

- 名称匹配用 `CompareStringOrdinal`，与 NTFS 大小写等价语义一致；不做 Unicode 规范化（ADR-0006）。
- `FilterSnapshot` 只产出索引数组，不改快照。
- `RecursiveSearch` 用显式栈避免深层目录栈溢出；写入 `SearchState`，由后台线程执行。

`src/core/compare.cpp`：两个快照先按大小写不敏感名称排序，再归并遍历，输出仅左/仅右/不同/相同四类。

**性能要点**：`Renderer` 对过滤结果按 `(PaneId, filter_text, snapshot指针)` 缓存。100 万文件全量过滤 212 ms，每帧重算会卡 UI；缓存命中后接近 0。

`EnumerateDirectory` 已排除 `.` 与 `..`——它们是目录项而非真实文件，不应进入过滤、比较或选中。

性能实测见私有 WorkZone `dev/evidence/W-hid-P6-performance.md`。

## 异步化与变更监听

`src/core/async_enumerator.cpp`：单后台线程串行枚举，避免 16 窗格同时枚举争用磁盘。请求带 generation，新请求使旧结果失效。UI 线程只在 `WM_TIMER` 中取回结果并替换快照。

`src/core/directory_watcher.cpp`：`ReadDirectoryChangesW` 监听每个窗格目录，外部程序改动也标记脏窗格，触发异步重枚举（契约 E9 的实用实现，非 USN Journal）。

`src/main.cpp`：100 万文件比较移到后台线程；UI 消息循环采样 `DispatchMessage` 耗时并写入 `ui-latency.txt`（E10 实测）。

**铁律**：后台线程只写全局结果或线程安全容器，不碰 UI 状态；所有 UI 变更在 WM_TIMER 中完成。

`DirectorySnapshot::enumerated` 区分"枚举中"与"真空目录"，列表为空时显示"正在枚举…"。

性能与交接见私有 WorkZone `dev/evidence/W-hid-P7-performance.md` 与 `dev/plans/handover.md`。

## 视觉验证

D2D 是 GPU 合成的，`PrintWindow` 抓到全黑。`tests/capture.cpp` 用屏幕 DC + BitBlt 抓取：

```powershell
.\build\capture.exe "HIA-Dir" .\build\shot.bmp
# 可选：截图前发送 Ctrl+快捷键，如 "t" = Ctrl+T 切树模式
.\build\capture.exe "HIA-Dir" .\build\shot.bmp "ts"
```

## 已知问题

| 项 | 状态 |
| --- | --- |
| 鼠标交互与分隔条拖动 | 未实现 |
| 布局持久化 | 已实现：`Ctrl+G` 保存到 `workspace.txt`，`Ctrl+H` 恢复；待支持多命名工作区 |
| 真实图标缓存 | 未实现，当前画占位框 |
| 批量枚举口径 | 只计数 263 ms vs 完整快照 1.2 s，见私有仓 `dev/evidence/W-hid-P4-perf-baseline-v0.md` |
| 全局状态栏内容 | 占位，信息分工见 `design/software/layout-model.md` |

## 双语 ROP 注释

所有源码文件头部使用项目约定的 `<lang>` 块：中文在前、英文紧随。每个模块说明其设计依据文档位置。
