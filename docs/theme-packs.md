# 主题包与作用域规则

| 字段 | 内容 |
| --- | --- |
| 工作项 | `W-hid-P16` |
| 规则来源 | ADR-0008（Accepted）、ADR-0007（无生成器） |
| 实现 | `src/ui/theme_pack.*`、`src/ui/theme.h` |

## 1. 主题包格式

`theme.json` 只允许以下顶层字段：

```json
{
  "id": "hid-high-contrast-light",
  "name": "高对比浅色",
  "dark": false,
  "primitive": { "slate.50": "#f8fafc", "...": "..." },
  "metric": { "rowHeight": 22, "iconSize": 18 }
}
```

| 字段 | 类型 | 规则 |
| --- | --- | --- |
| `id` | string | 稳定标识，建议 `hid-<name>` |
| `name` | string | 显示名（本阶段不本地化） |
| `dark` | bool | 决定使用哪套**内置** semantic 映射 |
| `primitive` | object | 必须提供完整色板，值为 `#rrggbb` |
| `metric` | object | 只允许 `rowHeight`/`iconSize`/`headerHeight`/`tabHeight`/`statusHeight` |
| `semantic` | — | **出现即拒绝加载**（ADR-0008 可信来源规则） |

## 2. 加载与校验

```cpp
auto result = hid::LoadThemePack(L"theme-packs/hid-warm-dark.json");
if (!result.loaded) {
    // result.diagnostic 含明确原因，不静默兜底
}
```

校验顺序：

1. JSON 语法（极简内置解析器，无第三方依赖）
2. `semantic` 字段是否存在 → 拒绝
3. primitive 颜色格式 `#rrggbb`
4. metric 键是否为白名单、值是否为正数
5. `ValidateThemeDetailed()`：引用完整性、对比度、metric 正值

失败时返回 `diagnostic` 并回退默认主题。

## 3. 内置皮肤清单（对齐 HIA HugeRTE）

用户要求直接套用 HIA HugeRTE 的内置皮肤。来源：`mandolin/HIA-HugeRTE-Tauri` 的 `src/ui/themes.ts`（2026-12-05 读取），共 18 套（10 浅色 / 8 深色），另有 `system` 跟随系统档位——那是解析规则而非一套皮肤，本项目后续周期承接。

| # | id | 显示名 | dark |
| --- | --- | --- | --- |
| 1 | `huge-light` | 浅色（默认） | 否 |
| 2 | `huge-dark` | 深色 · VS Code | 是 |
| 3 | `huge-github-light` | GitHub 浅色 | 否 |
| 4 | `huge-github-dark` | GitHub 深色 | 是 |
| 5 | `huge-solarized-light` | Solarized 浅色 | 否 |
| 6 | `huge-solarized-dark` | Solarized 深色 | 是 |
| 7 | `huge-nord` | Nord | 是 |
| 8 | `huge-dracula` | Dracula | 是 |
| 9 | `huge-one-dark` | One Dark | 是 |
| 10 | `huge-monokai` | Monokai | 是 |
| 11 | `huge-dimmed` | Dimmed 低对比 | 是 |
| 12 | `huge-one-light` | One 浅色 | 否 |
| 13 | `huge-gruvbox-light` | Gruvbox 浅色 | 否 |
| 14 | `huge-latte` | Catppuccin Latte | 否 |
| 15 | `huge-rose-dawn` | Rosé Pine Dawn | 否 |
| 16 | `huge-quiet` | Quiet Light | 否 |
| 17 | `huge-tokyo-day` | Tokyo Night Day | 否 |
| 18 | `huge-ayu-light` | Ayu 浅色 | 否 |

**映射规则**：HugeRTE 每套只定义 12 个基础 token，其余靠 CSS `color-mix()` 派生。本项目是 C++ D2D，没有 CSS 派生能力，因此把它的 10 个核心色值按明暗分别映射到本项目的 `slate.*` / `blue.*` primitive 名，缺项从相邻 token 派生。`red/amber/green` 状态色沿用本项目值。

**校验**：18 套全部通过 `ValidateThemeDetailed()`（`tests/huge_skins_test.exe`，18/18）。HugeRTE 在它的环境实测 WCAG AA ≥4.5；本项目按 ADR-0008 的门槛（正文 4.5:1、焦点环 3:1）独立复验通过。

**生成方式**：`python scripts/generate-skins.py`。色值表逐条转录自上游 `themes.ts`，改动上游时需同步此脚本并重新生成。

**当前 UI 入口**：`Ctrl+D` 仍循环 3 套内置基线主题；18 套主题包通过 `LoadThemePack()` 加载，UI 切换入口留后续周期。

## 4. 作用域规则

窗格/模块局部覆盖用 `PaneThemeOverride`，**只能覆盖 component token**，且必须经过 semantic 解析：

```cpp
hid::PaneThemeOverride override;
override.pane_id = 1;
override.component_overrides[hid::ComponentToken::PaneBorder] =
    hid::Token::AccentDefault;
```

| 规则 | 说明 |
| --- | --- |
| 粒度 | 单个窗格（`PaneId`） |
| 可写 | `ComponentToken` → `Token` 的映射 |
| 不可写 | primitive 色值、semantic 映射 |
| 解析链 | component → semantic → primitive |
| 未覆盖项 | 回退主题默认值，不影响其他窗格 |
| 原生控件 | 不直接改原生控件主题；只走自绘 token |

渲染器调用 `PaneComponentColor(theme, override, token)` 取色。当前接线点：窗格边框。

## 5. 可信边界

| 项 | 状态 |
| --- | --- |
| 在线主题下载/上传 | **不开放**（ADR-0008 明确） |
| 主题包来源 | 仅本地文件，随仓或用户放置 |
| 许可证登记 | 主题包文件头建议加来源说明；本阶段不强制校验 |
| semantic 覆盖 | 结构性禁止（解析器拒绝 + Token 枚举不可注入） |

## 6. 验证

```powershell
cd C:\Project\HIA-Dir\prjs\HIA-Dir-Win
.\scripts\build.ps1 -TestOnly
.\build\theme_pack_test.exe   # 主题包可信来源规则 + 6 套皮肤加载
.\build\theme_test.exe        # 组件层 + 作用域规则
```

当前结果：主题包测试全过，18 套皮肤加载 18/18，主题测试全部通过。
