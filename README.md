# HIA-Dir-Win

HIA-Dir 的 Windows 平台实现仓。目标是一个可自定义窗格数量（默认四窗格，支持 1/2/4/8/16 及自定义布局）、性能优先的多窗格资源管理器工具，对标 Q-DIR 与 Just Manager。

## 状态

`W-hid-P4` 进行中。技术栈已定案：C++20 + Win32 + D2D/DirectWrite 自绘，不引入 Qt。

已实现的核心模块（纯逻辑，可独立验证）：

- `src/core/layout_tree.h/.cpp`：二叉分割树、1/2/3/4/8/16 预设、序列化往返、焦点路由。
- `src/core/pane_state.h/.cpp`：窗格状态隔离与工作区对账。
- `src/core/snapshot.h/.cpp`：批量目录枚举到扁平快照（含 FRN）。
- `src/ui/theme.h/.cpp`：三层主题 token（primitive/semantic/component），内置浅色/深色/品牌青，加载时对比度校验。
- `src/render/renderer.h/.cpp`：D2D 渲染器，递归绘制分割树、窗格头部与可见文件行（行级虚拟化）。

应用骨架：默认 4 窗格，Ctrl+1/2/4/8/6 切换 1/2/4/8/16 预设，Ctrl+Tab 循环焦点。

## 构建与验证

```powershell
.\scripts\build.ps1 -TestOnly   # 仅构建并运行核心单测
.\scripts\build.ps1             # 同时构建应用
```

构建直接使用 MSVC (`cl`)，不依赖 cmake。单测覆盖布局预设、序列化、焦点路由、状态对账与批量枚举。

性能实测见私有 WorkZone 的 `dev/evidence/W-hid-P4-perf-baseline-v0.md`。

设计基线入口：私有 WorkZone 的 `design/README.md`。


- 私有 WorkZone 与规划材料：仓库外层的 `c:/Project/HIA-Dir/`（GitHub 私有仓 `HIA-Dir`）。
- 本仓只承载 Windows 平台的源码、公开文档、测试与发布材料。
- Linux、macOS、Android 平板等平台未来各自建仓，不共用本仓的包边界与发布单元。

## 设计约束

1. 窗格数量与布局可配置，四/八/十六窗格是一等能力，不是后期补丁。
2. 极限性能是一级约束：枚举、刷新、窗格切换、批量文件操作都需要可测基线与实测证据。
3. 文件操作的冲突、覆盖、删除、权限必须有明确语义、提示与恢复路径。
4. UI 实现前必须有经确认的原型/设计稿与文件操作契约。

## 首条可运行路径（待里程碑定案）

默认四窗格可独立导航；可切换为 8/16 窗格；至少两个窗格之间完成一次复制/移动闭环；有明确失败路径与性能基线记录。

## 文档

- 使用者说明：`docs/usage.md`
- 开发者说明：`docs/developer.md`

## 必读

- WorkZone 概要：`../../docs/2026-11-26-HIA-Dir-理解与启动概要.md`
- WorkZone 协作规则：`../../AGENTS.md`
- 设计基线入口：`../../design/README.md`
