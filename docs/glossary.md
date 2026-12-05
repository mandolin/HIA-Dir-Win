# 中英术语表

| 字段 | 内容 |
| --- | --- |
| 适用 | HIA-Dir 全部文档、代码注释、UI 文案、提交信息 |
| 规则来源 | ADR-0006（locale contract）、ADR-0007（注释 profile） |
| 维护原则 | 术语新增必须同步本表；同一概念不得出现两种译法 |

## 1. 工程代号（始终写全称）

| 代号 | 含义 |
| --- | --- |
| `HIA-Dir` | 项目名 |
| `C-hid-P1` … `C-hid-P6` | 周期组 |
| `W-hid-P1` … `W-hid-P36` | 全局工作项 |
| `M-HID-WORKABLE` | 里程碑：核心可用 |
| `M-HID-DOCUMENTED` | 里程碑：文档齐备 |
| `M-HID-RELEASE-READY` | 里程碑：发布就绪 |

**禁止**：`P4`、`W-P4`、`C-P2` 等缩写，包括同一段内再次提及。

## 2. 架构与布局

| 中文 | 英文 | 备注 |
| --- | --- | --- |
| 窗格 | pane | 不用 panel/view 混指 |
| 分割树 | split tree | 二叉结构 |
| 分割 / 分隔条 | split / splitter | 可见线 2px、命中区 10px |
| 焦点窗格 | focused pane | 全局唯一 |
| 标签条 | tab strip | 窗格内顶部 |
| 合并行 | unified row | 地址栏+工具栏合成的一行 |
| 目录树模式 | tree mode | 共用 / 每窗格独立 / 不用 |
| 状态栏模式 | status bar mode | 全局 / 每窗格 / 两者 |
| 工作区 | workspace | 布局 + 窗格状态 |
| 布局持久化 | layout persistence | `Ctrl+G` / `Ctrl+H` |

## 3. 文件操作与数据

| 中文 | 英文 | 备注 |
| --- | --- | --- |
| 文件引用号 | FRN (file reference number) | 选中状态的稳定键 |
| 批量枚举 | batched enumeration | `GetFileInformationByHandleEx` |
| 快照 | snapshot | 扁平记录 + 字符串池 |
| 操作队列 | operation queue | 后台线程执行 |
| 冲突策略 | conflict policy | 覆盖 / 跳过 / 全部 / 取消 |
| 回收站 | recycle bin | 删除目标 |
| 异步枚举器 | async enumerator | `AsyncEnumerator` |
| 目录变更监听 | directory watcher | `ReadDirectoryChangesW` |
| 脏窗格 | dirty pane | 需要刷新的窗格 |

## 4. 渲染与交互

| 中文 | 英文 | 备注 |
| --- | --- | --- |
| 虚拟化 | virtualization | 只绘制可见行 |
| 主题 token | theme token | primitive / semantic / component |
| 语义角色 | semantic role | 业务代码只引用角色 |
| 命中测试 | hit testing | 与渲染共用几何 |
| 双向箭头光标 | resize cursor | `IDC_SIZEWE` / `IDC_SIZENS` |
| 中段省略 | middle ellipsis | 保留路径尾部 |
| 溢出菜单 | overflow menu | `⋮` |

## 5. 检索与比较

| 中文 | 英文 | 备注 |
| --- | --- | --- |
| 即时过滤 | instant filter | 窗格级，不重新枚举 |
| 递归搜索 | recursive search | 后台线程 |
| 比较结果 | comparison result | 仅左 / 仅右 / 不同 / 相同 |
| 大小写等价 | case equivalence | NTFS 默认不区分大小写 |
| Unicode 规范化 | Unicode normalization | **不做**，保持原始 UTF-16 |

## 6. UI 文案对照

| 键 | zh-CN | en |
| --- | --- | --- |
| `pane.copy.label` | 复制 | Copy |
| `pane.move.label` | 移动 | Move |
| `pane.delete.label` | 删除 | Delete |
| `pane.rename.label` | 重命名 | Rename |
| `filter.placeholder` | 筛选当前目录… | Filter this folder… |
| `search.placeholder` | 搜索文件名… | Search file names… |
| `status.items` | 项 | items |
| `status.selected` | 已选 | selected |
| `error.copy.dest_readonly` | 目标目录不可写 | Target directory is not writable |

**规则**：键值来自 ADR-0006 的点分层级命名；业务代码不写死这些字符串。

## 7. 文档与工具链

| 中文 | 英文 | 备注 |
| --- | --- | --- |
| 双语 ROP 注释 | bilingual ROP comment | 中文在前英文紧随 |
| 注释 profile | comment profile | ADR-0007 定义 |
| 注释 gate | comment gate | `check-comment-profile.ps1` |
| 设计基线 | design baseline | `design/README.md` |
| 架构决策记录 | ADR | `dev/adr/` |
| 交接材料 | handover | `dev/plans/handover.md` |
| 通知源 | notification source | HIA Documentation Sys 只读拉取 |

## 8. 用词纪律

1. **同一概念一种译法**：不混用 panel/pane、filter/search 表达同一能力。
2. **中文优先**：注释与文档中文在前；英文是对应翻译，不是第二份独立文档。
3. **代号全称**：表格、提交信息、对话中每次都写全。
4. **用户数据不翻译**：文件名、路径原样保留 UTF-16（ADR-0006 §4）。
5. **新增术语同步本表**：PR 中引入新概念时一并更新。
