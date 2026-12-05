# 视觉回归与可访问性门禁

| 字段 | 内容 |
| --- | --- |
| 工作项 | `W-hid-P17` |
| 周期 | `C-hid-P3` |
| 规则来源 | ADR-0008、ADR-0006、`design/software/layout-model.md` §3 |

## 1. 门禁分层

| 层 | 机制 | 确定性 | 用途 |
| --- | --- | --- | --- |
| 自动门禁 | `scripts/check-accessibility.py` | ✅ | 快捷键绑定、主题包可信边界、焦点/选中可实现性 |
| 自动门禁 | `tests/hit_test_test.exe` | ✅ | metric 覆盖后几何一致性（T5） |
| 自动门禁 | `tests/theme_test.exe` / `huge_skins_test.exe` | ✅ | 对比度、token 解析、18 套皮肤 |
| 人工对稿 | `scripts/generate-visual-baseline.py` | ❌ | 截图参考，不用于自动比对 |

**为什么截图不做自动比对**：D2D 是 GPU 合成的，`PrintWindow` 抓到全黑；只能从屏幕 DC 用 BitBlt 抓。实测两次同场景截图 SHA256 不同（字节差异 71%），原因是窗口 Z 序、异步枚举完成时机与桌面其他窗口叠加。把这种非确定性数据当作自动门禁会持续误报，违反"不静默兜底"原则。因此明确降级为人工对稿参考。

## 2. 自动门禁运行

```powershell
cd C:\Project\HIA-Dir\prjs\HIA-Dir-Win
.\scripts\build.ps1 -TestOnly
python .\scripts\check-accessibility.py
```

当前结果：

```text
shortcuts_checked=15 theme_packs=18
all accessibility checks passed
```

`check-accessibility.py` 检查：

| 检查 | 判据 |
| --- | --- |
| 快捷键文档一致 | `docs/usage.md` 中承诺的 15 个快捷键全部存在 |
| 快捷键代码绑定 | `src/main.cpp` 中有对应按键常量 |
| 主题包数量 | 18 套 `huge-*.json` |
| 主题包可信边界 | 每套含 `dark`，不含 `semantic` |
| 焦点可实现 | 渲染器有 2px 描边绘制 |
| 选中可实现 | 渲染器有 FRN 选中背景绘制 |
| B1 品牌标题 | 窗口类 `HIA-Dir-Window`、标题 `HIA-Dir` |
| B3 皮肤来源 | `theme-packs/` 只有 `huge-*.json` |
| B5/B7 资源边界 | 不分发字体文件、不硬编码第三方字体名 |

## 3. T5：metric 覆盖一致性（已关闭）

ADR-0008 偏差 T5 要求验证 metric 覆盖后行高、命中测试、状态栏高度三处一致。

**结构性修复**：把列表几何抽为单一来源（`src/ui/hit_test.h`）：

| 函数 | 职责 |
| --- | --- |
| `RowTopInPane()` | 列表顶部 = pane.top + header + tab |
| `ListBottomInPane()` | 列表底部 = pane.bottom − status（若启用） |
| `VisibleRowCount()` | 可见行数，渲染与命中共用 |

`renderer.cpp` 与 `hit_test.cpp` 都调用这三个函数，metric 覆盖后不再分叉。

**实测**（`tests/hit_test_test.exe`）：覆盖 `row_height=28`、`header=36`、`tab=30`、`status=26` 后：

| 检查 | 结果 |
| --- | --- |
| 列表顶部 = 66px | ✅ |
| 列表底部 = 800−26 = 774px | ✅ |
| 可见行数 = 26 | ✅ |
| 第一行命中 index 0 | ✅ |
| 超出可见行不命中 | ✅ |
| 状态栏区域不命中文件行 | ✅ |

最后一项曾是真实 bug：命中没有排除状态栏区域，会误判为文件行。

## 4. 人工对稿

```powershell
python .\scripts\generate-visual-baseline.py
```

生成 `design/evidence/visual/`（外层 WorkZone）：`default-four.bmp`、`sixteen-panes.bmp`、`brand-theme.bmp` 与 `baseline-index.md`。

截图只用于人工观察：窗格数量、主题差异、焦点描边、窄窗格降级。哈希记录供追溯，不作为通过/失败判据。

## 5. 已知限制

| 项 | 说明 |
| --- | --- |
| 截图含其他窗口碎片 | 屏幕 DC 抓取的固有局限；本报告不把它当产品 bug |
| 在线 CI 门禁 | 未接入，当前是本地脚本 |
| 键盘可达的实机走查 | 代码绑定已校验；实机按键路径由 capture 工具间接验证，未做完整 accessibility tree 审计 |
