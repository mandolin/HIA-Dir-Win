# 分层门禁 L0/L1/L2

| 字段 | 内容 |
| --- | --- |
| 工作项 | `W-hid-P20` |
| 周期 | `C-hid-P4` |
| 状态 | 三层可运行，CI 已接入（`W-hid-P20` 收口时确认运行结果） |

## 1. 三层职责

| 层 | 名称 | 检查内容 | 运行环境 |
| --- | --- | --- | --- |
| L0 | 静态/每日 | 双语注释 profile、可访问性与品牌规则、版本一致性、站点链接（先生成产物） | 本地 + CI |
| L1 | 提交阻断 | L0 + 完整构建与全部单测 | 本地 + CI |
| L2 | 发布硬门禁 | L1 + 负向证明 + 性能证据存在性 | **仅本地** |

**CI 实测**（run `47552721376`，2026-12-05）：

| Job | 结果 | 耗时 |
| --- | --- | --- |
| `L0 static + L1 commit gate` | ✅ 通过 | 1m27s |
| `Gate negative proofs` | ✅ 通过 | 14s（后续扩展为 5 项） |

CI 是有效门禁：前两次运行抓出了本机硬编码路径与硬编码 MSVC 版本，修复后才通过。

**L2 不在 CI 自动运行**：ADR-0004 的 10 万/100 万性能门禁档尚未实测，L2 的 `perf-evidence` 只检查证据文件存在并明确输出 `NOTE gate-level (100k/1M) benchmarks not measured`。把它放进 CI 会制造"发布门禁已通过"的假象。

## 2. 运行方式

```powershell
cd C:\Project\HIA-Dir\prjs\HIA-Dir-Win
.\scripts\run-gate.ps1 -Level L0
.\scripts\run-gate.ps1 -Level L1
.\scripts\run-gate.ps1 -Level L2
```

每层独立运行，失败时输出真实诊断并以非零码退出。

## 3. 负向证明（L2）

`scripts/negative-gate-tests.py` 在临时目录注入 4 个已知错误样本，断言门禁实际失败：

| # | 错误样本 | 期望 |
| --- | --- | --- |
| 1 | 源码缺双语标签 | comment profile 失败 |
| 2 | 主题包含 `semantic` 字段 | accessibility 失败 |
| 3 | 删除快捷键代码绑定 | accessibility 失败 |
| 4 | 空 `site/dist` | 站点链接检查失败 |
| 5 | 锚点版本改为 `9.9.9` 但 CHANGELOG 未更新 | 版本一致性门禁失败 |

实测结果：**5/5 全部被抓住**。

这直接回应 `C-hid-P4` 的要求："门禁必须有负向证明，避免结构达标≠语义充分。"

## 4. 已修复的假阳性

实现过程中发现两个"门禁看起来通过但实际没检查"的问题：

| 问题 | 修复 |
| --- | --- |
| `check-site-links.py` 在 `site/dist` 不存在时报告 `pages=0 links_checked=0` + "all internal links resolve" | 0 页或 0 链接改为失败；L0 先运行 `build-site.py`，现在实际检查 14 页 128 链接 |
| CI 只 checkout 公开代码仓，没有外层 WorkZone，注释 gate 的引用存在性检查会全部失败 | 检测到 WorkZone 不存在时输出明确 `SKIP reference-existence: WorkZone not available (CI checkout)`，本地仍完整检查所有 design/ADR 引用 |

第二个处理是**明确跳过而非伪装通过**——CI 日志里能看到 SKIP，不会误以为引用被验证过。

## 5. CI 配置

`.github/workflows/gates.yml`：

| Job | 运行内容 |
| --- | --- |
| `l0-l1` | L0 静态 + L1 构建测试（windows-latest） |
| `negative-proofs` | 4 个负向样本注入与断言（windows-latest） |

触发：`push` 到 `main`、`pull_request` 到 `main`、手动 `workflow_dispatch`。权限 `contents: read`。

## 6. 未达标与移交

| 项 | 状态 |
| --- | --- |
| 10 万/100 万性能门禁档 | 未测（`W-hid-P19`），L2 不宣称通过 |
| L2 接入 CI | 故意不接入，理由见 §1 |
| CI 中的 WorkZone 引用检查 | 明确 SKIP；本地 L2 覆盖 |

## 7. CI 首次接入的真实失败与修复

CI 不是写完配置就算接入。第一次运行暴露了两个本地隐藏的环境依赖：

| 运行 | 失败 | 根因 | 修复 |
| --- | --- | --- | --- |
| 第 1 次 | `cl` 不存在 | `build.ps1` 硬编码本机 MSVC `14.44.35207` 与 SDK `10.0.26100.0` | 改用 `vswhere` 动态定位，选最新 MSVC / SDK 10.x |
| 第 2 次 | `layout_tree_test` 枚举失败 | 测试硬编码 `C:\Project\HIA-Dir\dev` | 改为枚举当前工作目录 |

两个失败都证明 CI 是有效门禁——它抓到了"在我机器上能跑"的假象。修复后本地构建仍全过。

第三次运行（run `47552721376`）两个 job 全部通过。前两次失败是门禁有效的证据，不是配置错误被忽略。

## 8. CI 非阻塞提醒

GitHub 提示 `actions/checkout@v4` 与 `actions/setup-python@v5` 依赖 Node.js 20，在 Runner 上被强制用 Node.js 24 运行。这是上游弃用警告，不影响当前门禁结果；后续可升级到 v4/v5 的新版本时处理。
